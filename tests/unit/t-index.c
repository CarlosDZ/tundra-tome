#include "catalog.c"
#include "index.c"
#include "text.c"
#include "trust.c"
#include "width.c"

#include <sys/stat.h>

#include "test.h"

static char root[256];

static void put(const char *rel, const char *text, mode_t mode) {
	char path[512];
	snprintf(path, sizeof(path), "%s/%s", root, rel);
	FILE *f = fopen(path, "w");
	if (f) {
		fputs(text, f);
		fclose(f);
	}
	chmod(path, mode);
}

static int brief_is(const char *page, const char *want) {
	char *b = index_brief(page, strlen(page));
	int ok = want ? b && strcmp(b, want) == 0 : !b;
	if (!ok)
		printf("# got \"%s\"\n", b ? b : "(null)");
	free(b);
	return ok;
}

static void test_brief(void) {
	CHECK(brief_is(".TH LS 1\n.SH NAME\nls \\- list directory contents\n"
	               ".SH SYNOPSIS\n.B ls\n",
	               "list directory contents"),
	      "the NAME line of a man page");
	CHECK(brief_is(".Dd x\n.Sh NAME\n.Nm ls\n.Nd list directory contents\n"
	               ".Sh SYNOPSIS\n",
	               "list directory contents"),
	      "the NAME of an mdoc page");
	CHECK(brief_is(".SH \"NAME\"\n.IX Header \"NAME\"\nperl \\- The Perl 5 "
	               "language interpreter\n",
	               "The Perl 5 language interpreter"),
	      "pod2man pages");
	CHECK(brief_is(".SH NAME\n.B foo\n\\- does \\fBbig\\fR \\(lqthings\\(rq\n",
	               "does big 'things'"),
	      "fonts and special characters are cleaned");
	CHECK(brief_is(".SH Name\ngrep, egrep \\(em print lines\n", "print lines"),
	      "an em dash also splits");
	CHECK(brief_is(".SH SYNOPSIS\nfoo\n", NULL), "no NAME, no brief");
	char big[2048];
	int n = snprintf(big, sizeof(big), ".SH NAME\nx \\- ");
	while (n < (int)sizeof(big) - 8)
		n += snprintf(big + n, sizeof(big) - (size_t)n, "word ");
	char *b = index_brief(big, strlen(big));
	CHECK(b && text_width(b, strlen(b)) <= INDEX_BRIEF, "a long NAME is cut");
	free(b);
}

static int name_is(const char *file, const char *name, const char *section) {
	char *n = NULL, *s = NULL;
	int rc = index_page_name(file, &n, &s);
	int ok = name ? rc == 0 && strcmp(n, name) == 0 && strcmp(s, section) == 0
	              : rc < 0;
	if (rc == 0) {
		free(n);
		free(s);
	}
	return ok;
}

static void test_names(void) {
	CHECK(name_is("ls.1.gz", "ls", "1"), "a gzipped page");
	CHECK(name_is("printf.3p", "printf", "3p"), "a section with a suffix");
	CHECK(name_is("Tie::File.3perl.gz", "Tie::File", "3perl"),
	      "names with colons");
	CHECK(name_is("git-commit.1", "git-commit", "1"), "names with dashes");
	CHECK(name_is("noext", NULL, NULL) && name_is(".1", NULL, NULL) &&
	          name_is("x.", NULL, NULL),
	      "a file without a section is skipped");
}

static const char tome_ssh[] = "name = ssh\n"
                               "brief = remote login\n"
                               "shelf = network\n"
                               "usage = ssh <destination:host>\n"
                               "task Log in to a machine {\n"
                               "\tkeys = remote login\n"
                               "\tcommand = ssh <host:host>\n"
                               "}\n";

static int entry(const struct index *ix, const char *name, const char *sec) {
	for (int i = 0; i < ix->n; i++)
		if (strcmp(ix->v[i].name, name) == 0 &&
		    (sec ? ix->v[i].section && strcmp(ix->v[i].section, sec) == 0
		         : !ix->v[i].section))
			return i;
	return -1;
}

static void test_load(void) {
	char path[512];
	snprintf(root, sizeof(root), "/tmp/t-index-XXXXXX");
	if (!mkdtemp(root)) {
		CHECK(0, "a temporary folder");
		return;
	}
	const char *dirs[] = {"sys",      "user",  "man",       "man/man1",
	                      "man/man8", "local", "local/man1"};
	for (size_t i = 0; i < sizeof(dirs) / sizeof(*dirs); i++) {
		snprintf(path, sizeof(path), "%s/%s", root, dirs[i]);
		mkdir(path, 0755);
	}
	put("sys/ssh.tome", tome_ssh, 0644);
	put("sys/scp.tome",
	    "name = scp\nbrief = system copy\nshelf = network\nusage = scp\n",
	    0644);
	put("user/scp.tome",
	    "name = scp\nbrief = my copy\nshelf = network\nusage = scp\n", 0644);
	put("user/evil.tome",
	    "name = evil\nbrief = writable\nshelf = network\nusage = evil\n", 0664);
	put("user/broken.tome", "name = broken\n", 0644);
	put("man/man1/du.1", ".SH NAME\ndu \\- estimate file space usage\n", 0644);
	put("man/man1/ls.1", ".SH NAME\nls \\- list directory contents\n", 0644);
	put("man/man8/mount.8", ".SH NAME\nmount \\- mount a filesystem\n", 0644);
	put("local/man1/ls.1", ".SH NAME\nls \\- the local ls\n", 0644);
	char sys[512], user[512], man[1100], cache[512];
	snprintf(sys, sizeof(sys), "%s/sys", root);
	snprintf(user, sizeof(user), "%s/user", root);
	snprintf(man, sizeof(man), "%s/local:%s/man", root, root);
	snprintf(cache, sizeof(cache), "%s/cache/a/man", root);
	struct index_conf conf = {{sys, user}, man, cache};
	struct index ix;
	CHECK(index_load(&ix, &conf) == 0 && ix.changed, "the index loads");
	int scp = entry(&ix, "scp", NULL);
	CHECK(entry(&ix, "ssh", NULL) >= 0 && scp >= 0 &&
	          strcmp(ix.v[scp].brief, "my copy") == 0,
	      "a tome of the user wins over the system's");
	CHECK(entry(&ix, "evil", NULL) < 0,
	      "a tome writable by others is left out");
	CHECK(entry(&ix, "broken", NULL) < 0, "a broken tome is left out");
	int ls = entry(&ix, "ls", "1");
	CHECK(entry(&ix, "du", "1") >= 0 && entry(&ix, "mount", "8") >= 0 &&
	          ls >= 0 && strcmp(ix.v[ls].brief, "the local ls") == 0,
	      "pages come from MANPATH, first root first");
	int tasks = 0;
	for (int i = 0; i < ix.np; i++)
		tasks += ix.p[i].kind == TTOME_TASK;
	CHECK(tasks == 1 && index_file(&ix, entry(&ix, "ssh", NULL)) &&
	          strstr(index_file(&ix, entry(&ix, "ssh", NULL)), "sys/ssh.tome"),
	      "tomes bring their pieces and their file");
	struct stat st;
	CHECK(stat(cache, &st) == 0 && (st.st_mode & 0777) == 0600,
	      "the cache is written for the user alone");
	index_free(&ix);
	put("man/man1/du.new", ".SH NAME\ndu \\- changed brief\n", 0644);
	char from[600], to[600];
	snprintf(from, sizeof(from), "%s/man/man1/du.new", root);
	snprintf(to, sizeof(to), "%s/man/man1/du.1", root);
	rename(from, to);
	index_load(&ix, &conf);
	int du = entry(&ix, "du", "1");
	CHECK(du >= 0 && strcmp(ix.v[du].brief, "changed brief") == 0 && ix.changed,
	      "a changed page is read again");
	index_free(&ix);
	index_load(&ix, &conf);
	CHECK(!ix.changed && entry(&ix, "mount", "8") >= 0,
	      "an unchanged tree comes from the cache");
	index_free(&ix);
	snprintf(path, sizeof(path), "%s/man/man8/mount.8", root);
	unlink(path);
	index_load(&ix, &conf);
	CHECK(entry(&ix, "mount", "8") < 0, "a removed page leaves the index");
	index_free(&ix);
	put("cache/a/man", "tome-index 1\nD\tbroken\nP\tx\n", 0600);
	struct index_conf nocache = {{sys, user}, man, cache};
	CHECK(index_load(&ix, &nocache) == 0 && entry(&ix, "ls", "1") >= 0,
	      "a broken cache is rebuilt");
	index_free(&ix);
	char cmd[600];
	snprintf(cmd, sizeof(cmd), "rm -rf %s", root);
	if (system(cmd) != 0)
		printf("# could not remove %s\n", root);
}

int main(void) {
	test_brief();
	test_names();
	test_load();
	return test_summary();
}
