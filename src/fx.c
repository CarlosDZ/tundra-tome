#include "fx.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "term.h"
#include "trust.h"

static void fx_child_signals(void) {
	sigset_t none;
	sigemptyset(&none);
	sigprocmask(SIG_SETMASK, &none, NULL);
	signal(SIGINT, SIG_DFL);
	signal(SIGQUIT, SIG_DFL);
	signal(SIGPIPE, SIG_DFL);
	signal(SIGWINCH, SIG_DFL);
}

static long fx_now_ms(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

int fx_capture(const char *cmd, int ms, size_t max, char **out) {
	*out = NULL;
	int p[2];
	if (pipe2(p, O_CLOEXEC) < 0) {
		perror("pipe error");
		return -1;
	}
	pid_t pid = fork();
	if (pid < 0) {
		perror("fork error");
		close(p[0]);
		close(p[1]);
		return -1;
	}
	if (pid == 0) {
		setpgid(0, 0);
		fx_child_signals();
		int null = open("/dev/null", O_RDWR);
		if (null < 0 || dup2(null, 0) < 0 || dup2(p[1], 1) < 0 ||
		    dup2(null, 2) < 0)
			_exit(127);
		execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
		_exit(127);
	}
	setpgid(pid, pid);
	close(p[1]);
	struct buf b = {0};
	long end = fx_now_ms() + ms;
	int timed = 0, full = 0;
	for (;;) {
		long left = end - fx_now_ms();
		if (left <= 0) {
			timed = 1;
			break;
		}
		struct pollfd pf = {p[0], POLLIN, 0};
		int r = poll(&pf, 1, (int)left);
		if (r < 0 && errno == EINTR)
			continue;
		if (r <= 0) {
			timed = r == 0;
			break;
		}
		char chunk[4096];
		ssize_t n = read(p[0], chunk, sizeof(chunk));
		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			break;
		if (b.n + (size_t)n > max)
			n = (ssize_t)(max - b.n);
		buf_add(&b, chunk, (size_t)n);
		if (b.n >= max) {
			full = 1;
			break;
		}
	}
	close(p[0]);
	int st = 0;
	pid_t got = 0;
	while (!timed && !full && (got = waitpid(pid, &st, WNOHANG)) == 0) {
		if (fx_now_ms() >= end) {
			timed = 1;
			break;
		}
		struct timespec nap = {0, 5000000};
		nanosleep(&nap, NULL);
	}
	kill(-pid, SIGKILL);
	if (got != pid)
		while (waitpid(pid, &st, 0) < 0 && errno == EINTR)
			;
	if (timed || b.oom || (!full && (!WIFEXITED(st) || WEXITSTATUS(st) != 0))) {
		buf_free(&b);
		return -1;
	}
	*out = b.s ? buf_take(&b) : strdup("");
	return *out ? 0 : -1;
}

int fx_run(const char *cmd) {
	struct sigaction ign, oint, oquit;
	memset(&ign, 0, sizeof(ign));
	sigemptyset(&ign.sa_mask);
	ign.sa_handler = SIG_IGN;
	sigaction(SIGINT, &ign, &oint);
	sigaction(SIGQUIT, &ign, &oquit);
	pid_t pid = fork();
	if (pid == 0) {
		fx_child_signals();
		execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
		_exit(127);
	}
	int st = 0, rc = -1;
	if (pid < 0) {
		perror("fork error");
	} else {
		while (waitpid(pid, &st, 0) < 0 && errno == EINTR)
			;
		rc = WIFEXITED(st)     ? WEXITSTATUS(st)
		     : WIFSIGNALED(st) ? 128 + WTERMSIG(st)
		                       : -1;
		if (rc == 127)
			rc = -1;
	}
	sigaction(SIGINT, &oint, NULL);
	sigaction(SIGQUIT, &oquit, NULL);
	return rc;
}

struct list {
	char **v;
	int n, cap;
	int oom;
};

static void list_add(struct list *l, const char *s, size_t n) {
	if (l->n >= FX_VALUES_MAX || !n)
		return;
	for (int i = 0; i < l->n; i++)
		if (strlen(l->v[i]) == n && strncmp(l->v[i], s, n) == 0)
			return;
	if (l->n == l->cap) {
		int cap = l->cap ? l->cap * 2 : 32;
		char **v = realloc(l->v, (size_t)cap * sizeof(*v));
		if (!v) {
			l->oom = 1;
			return;
		}
		l->v = v;
		l->cap = cap;
	}
	l->v[l->n] = strndup(s, n);
	if (l->v[l->n])
		l->n++;
	else
		l->oom = 1;
}

static void list_lines(struct list *l, const char *s) {
	while (*s) {
		const char *e = strchr(s, '\n');
		size_t n = e ? (size_t)(e - s) : strlen(s);
		size_t a = 0;
		while (a < n && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r'))
			a++;
		size_t z = n;
		while (z > a &&
		       (s[z - 1] == ' ' || s[z - 1] == '\t' || s[z - 1] == '\r'))
			z--;
		list_add(l, s + a, z - a);
		s += n + (e ? 1 : 0);
	}
}

static int fx_str_cmp(const void *a, const void *b) {
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static void fx_files(struct list *l, const char *prefix, int dirs) {
	const char *slash = strrchr(prefix, '/');
	size_t dl = slash ? (size_t)(slash - prefix) + 1 : 0;
	char dir[4096];
	const char *home = getenv("HOME");
	int n;
	if (dl >= 2 && prefix[0] == '~' && prefix[1] == '/' && home)
		n = snprintf(dir, sizeof(dir), "%s/%.*s", home, (int)(dl - 2),
		             prefix + 2);
	else if (dl)
		n = snprintf(dir, sizeof(dir), "%.*s", (int)dl, prefix);
	else
		n = snprintf(dir, sizeof(dir), ".");
	if (n < 0 || (size_t)n >= sizeof(dir))
		return;
	DIR *d = opendir(dir);
	if (!d)
		return;
	int dots = prefix[dl] == '.';
	struct dirent *e;
	while ((e = readdir(d)) && l->n < FX_VALUES_MAX) {
		const char *name = e->d_name;
		if (!strcmp(name, ".") || !strcmp(name, "..") ||
		    (name[0] == '.' && !dots))
			continue;
		char path[4096];
		struct stat st;
		int pl = snprintf(path, sizeof(path), "%s/%s", dir, name);
		int isdir = pl > 0 && (size_t)pl < sizeof(path) &&
		            stat(path, &st) == 0 && S_ISDIR(st.st_mode);
		if (dirs && !isdir)
			continue;
		char v[4096];
		int vl = snprintf(v, sizeof(v), "%.*s%s%s", (int)dl, prefix, name,
		                  isdir ? "/" : "");
		if (vl > 0 && (size_t)vl < sizeof(v))
			list_add(l, v, (size_t)vl);
	}
	closedir(d);
}

static void fx_users(struct list *l) {
	setpwent();
	struct passwd *pw;
	while ((pw = getpwent()) && l->n < FX_VALUES_MAX)
		list_add(l, pw->pw_name, strlen(pw->pw_name));
	endpwent();
}

static void fx_words(struct list *l, const char *path, const char *key,
                     int skip) {
	FILE *f = fopen(path, "re");
	if (!f)
		return;
	char line[1024];
	while (fgets(line, sizeof(line), f) && l->n < FX_VALUES_MAX) {
		char *hash = strchr(line, '#');
		if (hash)
			*hash = '\0';
		char *save = NULL;
		char *w = strtok_r(line, " \t\r\n", &save);
		if (!w || (key && strcasecmp(w, key) != 0))
			continue;
		for (int i = 0; i < skip && w; i++)
			w = strtok_r(NULL, " \t\r\n", &save);
		for (; w; w = strtok_r(NULL, " \t\r\n", &save))
			if (!strpbrk(w, "*?!"))
				list_add(l, w, strlen(w));
	}
	fclose(f);
}

static void fx_hosts(struct list *l) {
	const char *home = getenv("HOME");
	if (home) {
		char path[4096];
		int n = snprintf(path, sizeof(path), "%s/.ssh/config", home);
		if (n > 0 && (size_t)n < sizeof(path))
			fx_words(l, path, "Host", 1);
	}
	fx_words(l, "/etc/hosts", NULL, 1);
}

int fx_values(const struct vreq *r, char ***v, int *n) {
	struct list l = {0};
	if (r->run) {
		char *out;
		if (fx_capture(r->run, FX_TIMEOUT_MS, FX_OUT_MAX, &out) == 0) {
			list_lines(&l, out);
			free(out);
		}
	} else if (strcmp(r->type, "file") == 0 || strcmp(r->type, "dir") == 0) {
		fx_files(&l, r->prefix, r->type[0] == 'd');
		if (l.n)
			qsort(l.v, (size_t)l.n, sizeof(*l.v), fx_str_cmp);
	} else if (strcmp(r->type, "user") == 0) {
		fx_users(&l);
	} else if (strcmp(r->type, "host") == 0) {
		fx_hosts(&l);
	}
	*v = l.v;
	*n = l.n;
	return l.oom ? -1 : 0;
}

static struct ttome *fx_tome(const char *path) {
	size_t len;
	char *text = path ? trust_read(path, TTOME_SIZE_MAX, &len) : NULL;
	if (!text)
		return NULL;
	struct ttome_error err;
	struct ttome *t = ttome_parse(text, len, &err);
	free(text);
	return t;
}

static struct ttome *fx_troff(const struct fx *fx, const char *section,
                              const char *name) {
	char path[4096];
	if (ttome_man_find(fx->manpath, section, name, path, sizeof(path)) < 0)
		return NULL;
	struct ttome_error err;
	size_t len;
	char *text = ttome_man_read(path, &len, &err);
	if (!text)
		return NULL;
	struct ttome *t = ttome_troff(text, len, &err);
	free(text);
	return t;
}

static int fx_by_path(const struct catalog *cat, const char *name) {
	int i = cat_path(cat, name);
	const char *home = getenv("HOME");
	size_t hl = home ? strlen(home) : 0;
	if (i < 0 && hl && strncmp(name, home, hl) == 0 && name[hl] == '/') {
		char tilde[4096];
		int n = snprintf(tilde, sizeof(tilde), "~%s", name + hl);
		if (n > 0 && (size_t)n < sizeof(tilde))
			i = cat_path(cat, tilde);
	}
	if (i < 0 && name[0] == '~' && name[1] == '/' && home) {
		char full[4096];
		int n = snprintf(full, sizeof(full), "%s%s", home, name + 1);
		if (n > 0 && (size_t)n < sizeof(full))
			i = cat_path(cat, full);
	}
	return i;
}

struct ttome *fx_load(const struct fx *fx, const struct target *want) {
	const struct catalog *cat = &fx->ix->cat;
	const char *name = want->name;
	if (want->section[0]) {
		if (want->section[0] == '5') {
			int i = cat_file(cat, name);
			if (i >= 0)
				return fx_tome(index_file(fx->ix, i));
		}
		return fx_troff(fx, want->section, name);
	}
	int i = cat_find(cat, name);
	if (i < 0 && (name[0] == '/' || name[0] == '~'))
		i = fx_by_path(cat, name);
	if (i >= 0)
		return fx_tome(index_file(fx->ix, i));
	return fx_troff(fx, NULL, name);
}

int fx_send(const char *cmd, int tty) {
	const char *path = getenv("HERMIT_LINE");
	if (path && *path == '/') {
		int fd = open(
		    path, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
		if (fd >= 0) {
			int rc = term_put(fd, cmd, strlen(cmd));
			if (close(fd) == 0 && rc == 0)
				return 0;
		}
	}
	printf("%s\n", cmd);
	fflush(stdout);
	if (tty) {
		struct buf b = {0};
		term_copy(&b, cmd, strlen(cmd));
		if (!b.oom)
			term_put(STDOUT_FILENO, b.s, b.n);
		buf_free(&b);
	}
	return 0;
}
