#include "catalog.c"
#include "fx.c"
#include "index.c"
#include "term.c"
#include "text.c"
#include "trust.c"
#include "width.c"

#include "test.h"

static char root[64];

static int capture_is(const char *cmd, int ms, size_t max, const char *want) {
	char *out = NULL;
	int rc = fx_capture(cmd, ms, max, &out);
	int ok = want ? rc == 0 && out && strcmp(out, want) == 0 : rc < 0 && !out;
	free(out);
	return ok;
}

static void test_capture(void) {
	CHECK(capture_is("printf 'a\\nb'", 2000, 100, "a\nb"),
	      "a command gives its output");
	CHECK(capture_is("true", 2000, 100, ""),
	      "an empty output is not a failure");
	CHECK(capture_is("echo x; exit 3", 2000, 100, NULL),
	      "a failing command gives nothing");
	CHECK(capture_is("echo x >&2", 2000, 100, ""), "stderr is dropped");
	CHECK(capture_is("cat", 2000, 100, ""), "stdin is empty");
	long t0 = fx_now_ms();
	CHECK(capture_is("sleep 5", 200, 100, NULL) && fx_now_ms() - t0 < 1500,
	      "a command past its time is cut");
	t0 = fx_now_ms();
	CHECK(capture_is("sleep 5 & echo x", 200, 100, NULL) &&
	          fx_now_ms() - t0 < 1500,
	      "a child left holding the pipe is cut too");
	char *out = NULL;
	CHECK(fx_capture("yes", 2000, 1000, &out) == 0 && out &&
	          strlen(out) == 1000,
	      "the output is capped");
	free(out);
}

static void test_run(void) {
	CHECK(fx_run("exit 3") == 3, "running gives the exit status");
	CHECK(fx_run("kill -9 $$") == 128 + 9, "a killed command gives 128+sig");
	CHECK(fx_run("exec /nonexistent/x 2>/dev/null") == -1,
	      "a command that cannot start is -1");
}

static int values_are(const struct vreq *r, const char *const *want, int n) {
	char **v;
	int got;
	int ok = fx_values(r, &v, &got) == 0 && got == n;
	for (int i = 0; i < got; i++) {
		if (ok && strcmp(v[i], want[i]) != 0) {
			printf("# value %d: %s\n", i, v[i]);
			ok = 0;
		}
		free(v[i]);
	}
	free(v);
	return ok;
}

static void test_values(void) {
	struct vreq r = {"host", "printf 'b\\na\\n  c  \\n\\nb\\n'", ""};
	static const char *const run[] = {"b", "a", "c"};
	CHECK(values_are(&r, run, 3), "a tome command gives one value per line");
	char path[512];
	snprintf(root, sizeof(root), "/tmp/t-fx-XXXXXX");
	if (!mkdtemp(root)) {
		CHECK(0, "a temporary folder");
		return;
	}
	const char *files[] = {"x1", "x2", ".hid"};
	for (int i = 0; i < 3; i++) {
		snprintf(path, sizeof(path), "%s/%s", root, files[i]);
		FILE *f = fopen(path, "w");
		if (f)
			fclose(f);
	}
	snprintf(path, sizeof(path), "%s/d", root);
	mkdir(path, 0700);
	struct vreq fr = {"file", NULL, ""};
	snprintf(fr.prefix, sizeof(fr.prefix), "%s/x", root);
	char a[300], b[300], c[300], d[300];
	snprintf(a, sizeof(a), "%s/d/", root);
	snprintf(b, sizeof(b), "%s/x1", root);
	snprintf(c, sizeof(c), "%s/x2", root);
	snprintf(d, sizeof(d), "%s/.hid", root);
	const char *const all[] = {a, b, c};
	CHECK(values_are(&fr, all, 3),
	      "files come from the folder of what is written");
	snprintf(fr.prefix, sizeof(fr.prefix), "%s/.", root);
	const char *const dots[] = {d, a, b, c};
	CHECK(values_are(&fr, dots, 4), "hidden files when a dot is written");
	struct vreq dr = {"dir", NULL, ""};
	snprintf(dr.prefix, sizeof(dr.prefix), "%s/", root);
	const char *const dirs[] = {a};
	CHECK(values_are(&dr, dirs, 1), "a folder hole lists folders");
	setenv("HOME", root, 1);
	struct vreq hr = {"file", NULL, "~/x"};
	const char *const home[] = {"~/d/", "~/x1", "~/x2"};
	CHECK(values_are(&hr, home, 3), "~ stays as written");
	snprintf(path, sizeof(path), "%s/.ssh", root);
	mkdir(path, 0700);
	snprintf(path, sizeof(path), "%s/.ssh/config", root);
	FILE *f = fopen(path, "w");
	if (f) {
		fputs("Host web db\n  User x\nHost *.corp\nhost mail # mx\n", f);
		fclose(f);
	}
	struct vreq hosts = {"host", NULL, ""};
	char **v;
	int n;
	fx_values(&hosts, &v, &n);
	CHECK(n >= 3 && strcmp(v[0], "web") == 0 && strcmp(v[1], "db") == 0 &&
	          strcmp(v[2], "mail") == 0,
	      "hosts come from ~/.ssh/config first, without patterns");
	for (int i = 0; i < n; i++)
		free(v[i]);
	free(v);
	struct vreq users = {"user", NULL, ""};
	fx_values(&users, &v, &n);
	int root_user = 0;
	for (int i = 0; i < n; i++) {
		root_user |= strcmp(v[i], "root") == 0;
		free(v[i]);
	}
	free(v);
	CHECK(root_user, "users come from the password database");
}

static void test_send(void) {
	char line[300], link[300], target[300];
	snprintf(line, sizeof(line), "%s/line", root);
	setenv("HERMIT_LINE", line, 1);
	fflush(stdout);
	CHECK(fx_send("ssh web", 0) == 0, "sending works");
	size_t len = 0;
	FILE *f = fopen(line, "r");
	char got[64] = {0};
	if (f) {
		len = fread(got, 1, sizeof(got) - 1, f);
		fclose(f);
	}
	CHECK(len == 7 && strcmp(got, "ssh web") == 0,
	      "the command is left in the file of hermit");
	snprintf(link, sizeof(link), "%s/link", root);
	snprintf(target, sizeof(target), "%s/target", root);
	if (symlink(target, link) < 0)
		printf("# no symlink\n");
	setenv("HERMIT_LINE", link, 1);
	printf("# ");
	fx_send("ls", 0);
	struct stat st;
	CHECK(stat(target, &st) < 0, "a link in its place is not followed");
	unsetenv("HERMIT_LINE");
}

static void test_load(void) {
	char path[512];
	snprintf(path, sizeof(path), "%s/passwd.tome", root);
	FILE *f = fopen(path, "w");
	if (f) {
		fputs("name = passwd-file\nbrief = users\nshelf = system\n"
		      "path = /etc/passwd\nusage = x\n",
		      f);
		fclose(f);
	}
	struct index_conf conf = {{root, NULL}, "/nonexistent", NULL};
	struct index ix;
	index_load(&ix, &conf);
	struct fx fx = {&ix, "/nonexistent"};
	struct target want;
	memset(&want, 0, sizeof(want));
	strcpy(want.name, "passwd");
	strcpy(want.section, "5");
	struct ttome *t = fx_load(&fx, &want);
	CHECK(t && strcmp(t->name, "passwd-file") == 0,
	      "man 5 passwd opens the tome of the file");
	ttome_free(t);
	memset(&want, 0, sizeof(want));
	strcpy(want.name, "/etc/passwd");
	t = fx_load(&fx, &want);
	CHECK(t && strcmp(t->name, "passwd-file") == 0, "a path opens its tome");
	ttome_free(t);
	strcpy(want.name, "nosuch");
	CHECK(!fx_load(&fx, &want), "an unknown name gives nothing");
	index_free(&ix);
}

int main(void) {
	test_capture();
	test_run();
	test_values();
	test_send();
	test_load();
	char cmd[300];
	snprintf(cmd, sizeof(cmd), "rm -rf %s", root);
	if (system(cmd) != 0)
		printf("# could not remove %s\n", root);
	return test_summary();
}
