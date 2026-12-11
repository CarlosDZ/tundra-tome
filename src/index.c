#include "index.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "text.h"
#include "trust.h"

#define INDEX_MAGIC "tome-index 1"
#define INDEX_BRIEF 200
#define INDEX_MANPATH "/usr/local/share/man:/usr/share/man"
#define INDEX_SYSTEM "/usr/share/tundra/tome"

struct rec {
	char *file;
	long long mtime;
	long long size;
	char *name;
	char *section;
	char *brief;
};

struct mandir {
	char *path;
	long long sec, nsec;
	struct rec *v;
	int n, cap;
	int seen;
};

struct mancache {
	struct mandir *v;
	int n, cap;
};

static void *index_grow(void *v, int *cap, int n, size_t size) {
	if (n < *cap)
		return v;
	int c = *cap ? *cap * 2 : 32;
	void *nv = realloc(v, (size_t)c * size);
	if (nv)
		*cap = c;
	return nv;
}

static char *index_keep(struct index *ix, char *s) {
	if (!s) {
		ix->oom = 1;
		return NULL;
	}
	char **v = index_grow(ix->strs, &ix->capstrs, ix->nstrs, sizeof(*v));
	if (!v) {
		free(s);
		ix->oom = 1;
		return NULL;
	}
	ix->strs = v;
	ix->strs[ix->nstrs++] = s;
	return s;
}

static int index_entry(struct index *ix, const struct cat_entry *e,
                       const char *file) {
	struct cat_entry *v = index_grow(ix->v, &ix->cap, ix->n, sizeof(*v));
	if (!v) {
		ix->oom = 1;
		return -1;
	}
	ix->v = v;
	char **f = realloc(ix->files, (size_t)ix->cap * sizeof(*f));
	if (!f) {
		ix->oom = 1;
		return -1;
	}
	ix->files = f;
	ix->v[ix->n] = *e;
	ix->files[ix->n] = file ? index_keep(ix, strdup(file)) : NULL;
	return ix->n++;
}

static void index_pieces(struct index *ix, int entry, const struct ttome *t) {
	for (int k = 0; k < t->npieces; k++) {
		struct cat_piece *v = index_grow(ix->p, &ix->capp, ix->np, sizeof(*v));
		if (!v) {
			ix->oom = 1;
			return;
		}
		ix->p = v;
		const struct ttome_piece *pc = &t->pieces[k];
		ix->p[ix->np++] =
		    (struct cat_piece){entry,    pc->kind, pc->head,   pc->brief,
		                       pc->keys, pc->text, pc->values, pc->run};
	}
}

static int index_named(const struct index *ix, const char *name) {
	for (int i = 0; i < ix->n; i++)
		if (!ix->v[i].section && strcmp(ix->v[i].name, name) == 0)
			return 1;
	return 0;
}

static int index_tome_file(const struct dirent *d) {
	size_t n = strlen(d->d_name);
	return d->d_name[0] != '.' && n > 5 &&
	       strcmp(d->d_name + n - 5, ".tome") == 0;
}

static void index_tome_dir(struct index *ix, const char *dir) {
	struct dirent **list;
	int n = scandir(dir, &list, index_tome_file, alphasort);
	if (n < 0)
		return;
	for (int i = 0; i < n; i++) {
		char path[4096];
		int pl = snprintf(path, sizeof(path), "%s/%s", dir, list[i]->d_name);
		free(list[i]);
		if (pl < 0 || (size_t)pl >= sizeof(path))
			continue;
		size_t len;
		char *text = trust_read(path, TTOME_SIZE_MAX, &len);
		if (!text)
			continue;
		struct ttome_error err;
		struct ttome *t = ttome_parse(text, len, &err);
		free(text);
		if (!t) {
			fprintf(stderr, "tome: %s:%d: %s\n", path, err.line, err.msg);
			continue;
		}
		if (index_named(ix, t->name)) {
			ttome_free(t);
			continue;
		}
		struct ttome **tv =
		    index_grow(ix->tomes, &ix->captomes, ix->ntomes, sizeof(*tv));
		if (!tv) {
			ttome_free(t);
			ix->oom = 1;
			continue;
		}
		ix->tomes = tv;
		ix->tomes[ix->ntomes++] = t;
		struct cat_entry e = {t->name, t->brief, t->shelf, t->parent,
		                      t->with, NULL,     t->paths, t->npaths};
		int at = index_entry(ix, &e, path);
		if (at >= 0)
			index_pieces(ix, at, t);
	}
	free(list);
}

static void index_unescape(struct buf *out, const char *s, size_t n) {
	for (size_t i = 0; i < n; i++) {
		if (s[i] != '\\') {
			buf_addc(out, s[i] == '\t' ? ' ' : s[i]);
			continue;
		}
		if (++i >= n)
			break;
		char c = s[i];
		if (c == '"')
			break;
		if (c == '-' || c == ' ' || c == '~') {
			buf_addc(out, c == '-' ? '-' : ' ');
		} else if (c == 'e' || c == '\\') {
			buf_addc(out, '\\');
		} else if (c == '(' && i + 2 < n) {
			buf_addc(out, s[i + 1] == 'e' || s[i + 1] == 'm' ? '-' : '\'');
			i += 2;
		} else if (c == 'f' || c == '*' || c == 'n' || c == 'F') {
			if (i + 1 < n && s[i + 1] == '(')
				i += 3;
			else if (i + 1 < n && s[i + 1] == '[')
				while (i < n && s[i] != ']')
					i++;
			else
				i++;
		} else if (c == '[') {
			size_t e = i;
			while (e < n && s[e] != ']')
				e++;
			if (e - i == 3 && s[i + 1] == 'e' && s[i + 2] == 'm')
				buf_addc(out, '-');
			i = e;
		}
	}
}

static int index_request(const char *l, size_t n, const char *req) {
	size_t rl = strlen(req);
	return n >= rl && strncmp(l, req, rl) == 0 &&
	       (n == rl || l[rl] == ' ' || l[rl] == '\t');
}

static int index_heading(const char *l, size_t n) {
	return index_request(l, n, ".SH") || index_request(l, n, ".Sh") ||
	       index_request(l, n, ".SS") || index_request(l, n, ".Ss");
}

static int index_is_name(const char *l, size_t n) {
	size_t i = 3;
	while (i < n && (l[i] == ' ' || l[i] == '\t' || l[i] == '"'))
		i++;
	return n - i >= 4 && strncasecmp(l + i, "name", 4) == 0 &&
	       (n - i == 4 || l[i + 4] == '"' || l[i + 4] == ' ');
}

static char *index_brief(const char *s, size_t n) {
	struct buf b = {0};
	int in = 0;
	for (size_t p = 0; p < n;) {
		const char *l = s + p;
		const char *e = memchr(l, '\n', n - p);
		size_t ln = e ? (size_t)(e - l) : n - p;
		p += ln + 1;
		if (index_heading(l, ln)) {
			if (in)
				break;
			in = index_is_name(l, ln);
			continue;
		}
		if (!in || !ln)
			continue;
		if (l[0] == '.' || l[0] == '\'') {
			size_t a = 1;
			while (a < ln && l[a] != ' ' && l[a] != '\t')
				a++;
			if (index_request(l, ln, ".Nm") || a >= ln)
				continue;
			int font = a <= 3;
			for (size_t k = 1; k < a; k++)
				font = font && strchr("BIRSM", l[k]) != NULL;
			if (index_request(l, ln, ".Nd"))
				buf_adds(&b, " - ");
			else if (!font)
				continue;
			l += a + 1;
			ln -= a + 1;
		}
		if (b.n)
			buf_addc(&b, ' ');
		index_unescape(&b, l, ln);
		if (b.n > 4 * INDEX_BRIEF)
			break;
	}
	if (!b.s) {
		buf_free(&b);
		return NULL;
	}
	char *d = strstr(b.s, " - ");
	char *start = d ? d + 3 : NULL;
	if (!start) {
		d = strstr(b.s, " -- ");
		start = d ? d + 4 : NULL;
	}
	char *out = NULL;
	if (start) {
		while (*start == ' ' || *start == '-')
			start++;
		size_t l = strlen(start);
		while (l && start[l - 1] == ' ')
			l--;
		if (l > INDEX_BRIEF)
			l = text_fit(start, l, INDEX_BRIEF);
		out = strndup(start, l);
	}
	buf_free(&b);
	return out;
}

static int index_page_name(const char *file, char **name, char **section) {
	size_t n = strlen(file);
	if (n > 3 && strcmp(file + n - 3, ".gz") == 0)
		n -= 3;
	const char *dot = NULL;
	for (size_t i = n; i > 0; i--)
		if (file[i - 1] == '.') {
			dot = file + i - 1;
			break;
		}
	if (!dot || dot == file || (size_t)(dot - file) + 1 >= n)
		return -1;
	*name = strndup(file, (size_t)(dot - file));
	*section = strndup(dot + 1, n - (size_t)(dot - file) - 1);
	if (!*name || !*section) {
		free(*name);
		free(*section);
		return -1;
	}
	return 0;
}

static void rec_free(struct rec *r) {
	free(r->file);
	free(r->name);
	free(r->section);
	free(r->brief);
}

static void mancache_free(struct mancache *mc) {
	for (int i = 0; i < mc->n; i++) {
		for (int k = 0; k < mc->v[i].n; k++)
			rec_free(&mc->v[i].v[k]);
		free(mc->v[i].v);
		free(mc->v[i].path);
	}
	free(mc->v);
	memset(mc, 0, sizeof(*mc));
}

static struct mandir *mancache_dir(struct mancache *mc, const char *path) {
	for (int i = 0; i < mc->n; i++)
		if (strcmp(mc->v[i].path, path) == 0)
			return &mc->v[i];
	struct mandir *v = index_grow(mc->v, &mc->cap, mc->n, sizeof(*v));
	if (!v)
		return NULL;
	mc->v = v;
	struct mandir *d = &mc->v[mc->n];
	memset(d, 0, sizeof(*d));
	d->path = strdup(path);
	if (!d->path)
		return NULL;
	mc->n++;
	return d;
}

static int mandir_add(struct mandir *d, struct rec *r) {
	struct rec *v = index_grow(d->v, &d->cap, d->n, sizeof(*v));
	if (!v) {
		rec_free(r);
		return -1;
	}
	d->v = v;
	d->v[d->n++] = *r;
	return 0;
}

static char *index_field(char **p) {
	char *s = *p;
	char *tab = s ? strchr(s, '\t') : NULL;
	if (tab) {
		*tab = '\0';
		*p = tab + 1;
	} else {
		*p = NULL;
	}
	return s;
}

static void mancache_read(struct mancache *mc, const char *path) {
	FILE *f = path ? fopen(path, "re") : NULL;
	if (!f)
		return;
	char *line = NULL;
	size_t cap = 0;
	ssize_t n = getline(&line, &cap, f);
	struct mandir *d = NULL;
	if (n > 0 && strncmp(line, INDEX_MAGIC "\n", (size_t)n) == 0) {
		while ((n = getline(&line, &cap, f)) > 0) {
			if (line[n - 1] == '\n')
				line[n - 1] = '\0';
			char *p = line + 2;
			if (line[0] == 'D' && line[1] == '\t') {
				char *dir = index_field(&p);
				char *sec = index_field(&p);
				char *nsec = index_field(&p);
				d = nsec ? mancache_dir(mc, dir) : NULL;
				if (d) {
					d->sec = atoll(sec);
					d->nsec = atoll(nsec);
				}
			} else if (line[0] == 'P' && line[1] == '\t' && d) {
				char *file = index_field(&p);
				char *mt = index_field(&p);
				char *sz = index_field(&p);
				char *name = index_field(&p);
				char *sect = index_field(&p);
				char *brief = index_field(&p);
				if (!sect)
					continue;
				struct rec r = {
				    strdup(file), atoll(mt),
				    atoll(sz),    strdup(name),
				    strdup(sect), brief && *brief ? strdup(brief) : NULL};
				if (!r.file || !r.name || !r.section)
					rec_free(&r);
				else
					mandir_add(d, &r);
			}
		}
	}
	free(line);
	fclose(f);
}

static int index_mkdirs(const char *path) {
	char *dir = strdup(path);
	if (!dir)
		return -1;
	char *slash = strrchr(dir, '/');
	if (slash)
		*slash = '\0';
	for (char *p = dir + 1; *p; p++) {
		if (*p != '/')
			continue;
		*p = '\0';
		mkdir(dir, 0700);
		*p = '/';
	}
	int rc = mkdir(dir, 0700) < 0 && errno != EEXIST ? -1 : 0;
	free(dir);
	return rc;
}

static void mancache_write(const struct mancache *mc, const char *path) {
	if (!path || index_mkdirs(path) < 0)
		return;
	char tmp[4096];
	int tl = snprintf(tmp, sizeof(tmp), "%s.%ld", path, (long)getpid());
	if (tl < 0 || (size_t)tl >= sizeof(tmp))
		return;
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	FILE *f = fd < 0 ? NULL : fdopen(fd, "w");
	if (!f) {
		if (fd >= 0)
			close(fd);
		return;
	}
	fprintf(f, INDEX_MAGIC "\n");
	for (int i = 0; i < mc->n; i++) {
		const struct mandir *d = &mc->v[i];
		if (!d->seen)
			continue;
		fprintf(f, "D\t%s\t%lld\t%lld\n", d->path, d->sec, d->nsec);
		for (int k = 0; k < d->n; k++) {
			const struct rec *r = &d->v[k];
			fprintf(f, "P\t%s\t%lld\t%lld\t%s\t%s\t%s\n", r->file, r->mtime,
			        r->size, r->name, r->section, r->brief ? r->brief : "");
		}
	}
	int bad = ferror(f);
	if (fclose(f) != 0 || bad || rename(tmp, path) < 0)
		unlink(tmp);
}

static const struct rec *mandir_find(const struct mandir *d, const char *file) {
	for (int i = 0; d && i < d->n; i++)
		if (strcmp(d->v[i].file, file) == 0)
			return &d->v[i];
	return NULL;
}

static int index_clean(const char *s) {
	for (; *s; s++)
		if (*s == '\t' || *s == '\n')
			return 0;
	return 1;
}

static void mandir_scan(struct index *ix, struct mandir *d,
                        const struct stat *ds) {
	DIR *dir = opendir(d->path);
	if (!dir)
		return;
	struct mandir fresh = {0};
	struct dirent *e;
	while ((e = readdir(dir))) {
		if (e->d_name[0] == '.' || !index_clean(e->d_name))
			continue;
		char path[4096];
		int pl = snprintf(path, sizeof(path), "%s/%s", d->path, e->d_name);
		struct stat st;
		if (pl < 0 || (size_t)pl >= sizeof(path) || stat(path, &st) < 0 ||
		    !S_ISREG(st.st_mode))
			continue;
		const struct rec *old = mandir_find(d, e->d_name);
		struct rec r = {0};
		if (old && old->mtime == (long long)st.st_mtime &&
		    old->size == (long long)st.st_size) {
			r = (struct rec){strdup(old->file),
			                 old->mtime,
			                 old->size,
			                 strdup(old->name),
			                 strdup(old->section),
			                 old->brief ? strdup(old->brief) : NULL};
		} else {
			r.file = strdup(e->d_name);
			r.mtime = (long long)st.st_mtime;
			r.size = (long long)st.st_size;
			if (index_page_name(e->d_name, &r.name, &r.section) < 0 ||
			    !index_clean(r.name)) {
				rec_free(&r);
				continue;
			}
			struct ttome_error err;
			size_t len;
			char *text = ttome_man_read(path, &len, &err);
			if (text) {
				r.brief = index_brief(text, len);
				free(text);
			}
		}
		if (!r.file || !r.name || !r.section || mandir_add(&fresh, &r) < 0)
			ix->oom = 1;
	}
	closedir(dir);
	for (int k = 0; k < d->n; k++)
		rec_free(&d->v[k]);
	free(d->v);
	d->v = fresh.v;
	d->n = fresh.n;
	d->cap = fresh.cap;
	d->sec = (long long)ds->st_mtim.tv_sec;
	d->nsec = (long long)ds->st_mtim.tv_nsec;
	ix->changed = 1;
}

struct pick {
	const struct rec *r;
	int seq;
};

static int index_pick_cmp(const void *a, const void *b) {
	const struct pick *x = a, *y = b;
	int c = strcmp(x->r->name, y->r->name);
	if (!c)
		c = strcmp(x->r->section, y->r->section);
	return c ? c : x->seq - y->seq;
}

static void index_man_root(struct index *ix, struct mancache *mc,
                           const char *root) {
	struct dirent **list;
	int n = scandir(root, &list, NULL, alphasort);
	for (int i = 0; i < n; i++) {
		const char *sub = list[i]->d_name;
		char path[4096];
		int pl = snprintf(path, sizeof(path), "%s/%s", root, sub);
		struct stat ds;
		if (strncmp(sub, "man", 3) != 0 || !sub[3] || pl < 0 ||
		    (size_t)pl >= sizeof(path) || stat(path, &ds) < 0 ||
		    !S_ISDIR(ds.st_mode) || !index_clean(path)) {
			free(list[i]);
			continue;
		}
		free(list[i]);
		struct mandir *d = mancache_dir(mc, path);
		if (!d) {
			ix->oom = 1;
			continue;
		}
		d->seen = 1;
		if (d->sec != (long long)ds.st_mtim.tv_sec ||
		    d->nsec != (long long)ds.st_mtim.tv_nsec)
			mandir_scan(ix, d, &ds);
	}
	if (n >= 0)
		free(list);
}

static void index_pages(struct index *ix, const struct index_conf *conf) {
	struct mancache mc = {0};
	mancache_read(&mc, conf->cache);
	int before = mc.n;
	const char *mp =
	    conf->manpath && *conf->manpath ? conf->manpath : INDEX_MANPATH;
	while (*mp) {
		const char *e = strchr(mp, ':');
		size_t l = e ? (size_t)(e - mp) : strlen(mp);
		char root[4096];
		if (l && l < sizeof(root)) {
			memcpy(root, mp, l);
			root[l] = '\0';
			index_man_root(ix, &mc, root);
		}
		mp += l + (e ? 1 : 0);
	}
	int total = 0;
	for (int i = 0; i < mc.n; i++) {
		if (!mc.v[i].seen)
			ix->changed = ix->changed || i < before;
		else
			total += mc.v[i].n;
	}
	struct pick *pk = total ? malloc((size_t)total * sizeof(*pk)) : NULL;
	int np = 0;
	for (int i = 0; pk && i < mc.n; i++)
		for (int k = 0; mc.v[i].seen && k < mc.v[i].n; k++, np++)
			pk[np] = (struct pick){&mc.v[i].v[k], np};
	if (total && !pk)
		ix->oom = 1;
	if (np)
		qsort(pk, (size_t)np, sizeof(*pk), index_pick_cmp);
	for (int i = 0; i < np && !ix->oom; i++) {
		const struct rec *r = pk[i].r;
		if (i && strcmp(r->name, pk[i - 1].r->name) == 0 &&
		    strcmp(r->section, pk[i - 1].r->section) == 0)
			continue;
		struct cat_entry ce = {0};
		ce.name = index_keep(ix, strdup(r->name));
		ce.section = index_keep(ix, strdup(r->section));
		ce.brief = r->brief ? index_keep(ix, strdup(r->brief)) : NULL;
		if (ce.name && ce.section)
			index_entry(ix, &ce, NULL);
	}
	free(pk);
	if (ix->changed)
		mancache_write(&mc, conf->cache);
	mancache_free(&mc);
}

int index_load(struct index *ix, const struct index_conf *conf) {
	memset(ix, 0, sizeof(*ix));
	for (int i = INDEX_DIRS - 1; i >= 0; i--)
		if (conf->tomes[i])
			index_tome_dir(ix, conf->tomes[i]);
	index_pages(ix, conf);
	ix->cat.v = ix->v;
	ix->cat.n = ix->n;
	ix->cat.p = ix->p;
	ix->cat.np = ix->np;
	return ix->oom ? -1 : 0;
}

void index_free(struct index *ix) {
	for (int i = 0; i < ix->ntomes; i++)
		ttome_free(ix->tomes[i]);
	for (int i = 0; i < ix->nstrs; i++)
		free(ix->strs[i]);
	free(ix->tomes);
	free(ix->strs);
	free(ix->v);
	free(ix->p);
	free(ix->files);
	memset(ix, 0, sizeof(*ix));
}

const char *index_file(const struct index *ix, int entry) {
	return entry >= 0 && entry < ix->n ? ix->files[entry] : NULL;
}

int index_conf_default(struct index_conf *conf, char *cache, size_t size) {
	static char user[4096];
	memset(conf, 0, sizeof(*conf));
	conf->tomes[0] = INDEX_SYSTEM;
	conf->manpath = getenv("MANPATH");
	const char *home = getenv("HOME");
	const char *xdg = getenv("XDG_CACHE_HOME");
	int n;
	if (home && *home == '/') {
		n = snprintf(user, sizeof(user), "%s/.local/share/tundra/tome", home);
		if (n > 0 && (size_t)n < sizeof(user))
			conf->tomes[1] = user;
	}
	if (xdg && *xdg == '/')
		n = snprintf(cache, size, "%s/tundra/tome/man", xdg);
	else if (home && *home == '/')
		n = snprintf(cache, size, "%s/.cache/tundra/tome/man", home);
	else
		n = -1;
	if (n > 0 && (size_t)n < size)
		conf->cache = cache;
	return 0;
}
