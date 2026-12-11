#include "build.c"
#include "catalog.c"
#include "page.c"
#include "text.c"
#include "width.c"

#include <stdlib.h>
#include <string.h>

#include "test.h"

static const char *const texts[] = {
    "name = ssh\n"
    "brief = OpenSSH remote login client\n"
    "shelf = network\n"
    "usage = ssh [options] <destination:text> [<command:text>]\n"
    "flag -o <option:text> {\n"
    "\tbrief = set an option of [[ssh_config]] for this connection only\n"
    "}\n"
    "flag --color=<when:text> {\n"
    "\tbrief = when to use colours\n"
    "}\n"
    "flag -F <file:file> {\n"
    "\tbrief = configuration file\n"
    "\ttext = \"Uses <file> instead of [[~/.ssh/config]], the file of\n"
    "\tthe user.\"\n"
    "}\n"
    "file ~/.ssh/config {\n"
    "\tbrief = per-user configuration\n"
    "}\n"
    "env SSH_AUTH_SOCK {\n"
    "\tbrief = agent socket\n"
    "}\n"
    "exit 255 {\n"
    "\tbrief = an error occurred\n"
    "}\n",
    "name = scp\n"
    "with = ssh\n"
    "brief = secure copy\n"
    "shelf = network\n"
    "usage = scp [options] <source:file> <target:text>\n",
    "name = ssh_config\n"
    "path = ~/.ssh/config\n"
    "with = ssh\n"
    "brief = client configuration\n"
    "shelf = network\n"
    "usage = Host <alias:text>\n",
    "name = git\n"
    "brief = content tracker\n"
    "shelf = development\n"
    "usage = git <command:text> [options]\n",
    "name = git commit\n"
    "parent = git\n"
    "brief = record changes\n"
    "usage = git commit [options]\n",
    "name = ssh-keygen\n"
    "brief = key generation\n"
    "shelf = security\n"
    "usage = ssh-keygen [options]\n"
    "flag -v {\n"
    "\tbrief = verbose\n"
    "}\n"
    "flag -f <file:file> {\n"
    "\tbrief = key file\n"
    "}\n"
    "flag -b <bits:number> {\n"
    "\tbrief = bits of the key\n"
    "}\n"
    "mode -l {\n"
    "\tbrief = show the fingerprint of a key\n"
    "\tusage = ssh-keygen -l [-v] -f <file:file>\n"
    "}\n",
};

static const char cp_page[] =
    ".TH CP 1\n"
    ".SH NAME\n"
    "cp \\- copy files\n"
    ".SH SYNOPSIS\n"
    ".B cp\n"
    "[\\fIOPTION\\fR]... \\fISOURCE\\fR \\fIDEST\\fR\n"
    ".SH OPTIONS\n"
    ".TP\n"
    "\\fB\\-r\\fR\n"
    ".TQ\n"
    "\\fB\\-\\-recursive\\fR\n"
    "copy directories recursively\n"
    ".SH EXAMPLES\n"
    ".nf\n"
    "cp  -r  a  b\n"
    ".fi\n"
    ".TP\n"
    "backup\n"
    "keep a copy\n"
    ".SH \"SEE ALSO\"\n"
    ".BR mv (1),\n"
    ".BR mv (1),\n"
    ".BR install (1)\n";

#define NTOMES ((int)(sizeof(texts) / sizeof(*texts)))

static struct cat_entry entries[NTOMES];
static struct ttome *tomes[NTOMES];
static struct catalog cat = {entries, NTOMES, NULL, 0};
static struct page pg;
static struct openset open;

static const struct ttome *tome(const char *name) {
	int i = cat_find(&cat, name);
	return i >= 0 ? tomes[i] : NULL;
}

static int piece(const struct ttome *t, const char *head) {
	for (int i = 0; i < t->npieces; i++) {
		const struct ttome_piece *pc = &t->pieces[i];
		if (strcmp(pc->nnames ? pc->names[0] : pc->head, head) == 0)
			return i;
	}
	return -1;
}

static const char *text(int line) {
	return line < pg.nlines ? pg.lines[line].text : "";
}

static const char *row_text(int row) {
	return row < pg.nrows ? text(pg.rows[row].line) : "";
}

static void test_heads(void) {
	const struct ttome *t = tome("ssh");
	page_build(&pg, &cat, t, -1, &open, 120, NULL);
	CHECK(strcmp(row_text(0), "-o <option> -- set an option of ssh_config for "
	                          "this connection only") == 0,
	      "a flag with an argument shows it after a space");
	CHECK(strcmp(row_text(1), "--color=<when> -- when to use colours") == 0,
	      "an argument after = stays joined");
	CHECK(pg.lines[0].nspans == 1 && pg.lines[0].spans[0].col == 32 &&
	          pg.lines[0].spans[0].len == 10 &&
	          strcmp(pg.links[pg.lines[0].spans[0].link], "ssh_config") == 0,
	      "a link in a brief is marked on the head");
	CHECK(pg.nrows == 6 && pg.rows[3].kind == ROW_GROUP &&
	          strcmp(row_text(3), "Files") == 0 &&
	          strcmp(row_text(4), "Environment") == 0 &&
	          strcmp(row_text(5), "Exit status") == 0,
	      "files, environment and exit status close the cover, folded");
	CHECK(!page_expands(&pg, 0) && page_expands(&pg, 2) && page_expands(&pg, 3),
	      "a flag with only a brief does not unfold");

	page_build(&pg, &cat, t, -1, &open, 50, NULL);
	CHECK(pg.rel_width == 16 && pg.list_width == 32,
	      "Related takes a third of a narrow screen");
	int r0 = pg.rows[0].line, r1 = pg.rows[1].line;
	CHECK(r1 - r0 == 4 && pg.lines[r0 + 1].hang == 15 &&
	          strcmp(text(r0), "-o <option> -- set an option of") == 0 &&
	          strcmp(text(r0 + 1), "ssh_config for") == 0,
	      "a long head hangs under its brief");
	CHECK(pg.lines[r0 + 1].nspans == 1 && pg.lines[r0 + 1].spans[0].col == 0,
	      "the link moves with the wrapped text");
}

static void test_detail(void) {
	const struct ttome *t = tome("ssh");
	openset_set(&open, row_key(ROW_FLAG, piece(t, "-F")), 1);
	page_build(&pg, &cat, t, -1, &open, 80, NULL);
	int l = pg.rows[2].line;
	CHECK(pg.rows[2].open && pg.lines[l + 1].indent == 1 &&
	          pg.lines[l + 1].row == 2 && pg.lines[l + 1].sub == 1 &&
	          strcmp(text(l + 1),
	                 "Uses <file> instead of ~/.ssh/config, the file of") == 0,
	      "an open flag shows its text below, one level in");
	CHECK(pg.lines[l + 1].nspans == 1 &&
	          strcmp(pg.links[pg.lines[l + 1].spans[0].link],
	                 "~/.ssh/config") == 0,
	      "a link to a path keeps its target");
	openset_set(&open, row_key(ROW_GROUP, GROUP_FILES), 1);
	openset_set(&open, row_key(ROW_FLAG, piece(t, "-F")), 0);
	page_build(&pg, &cat, t, -1, &open, 80, NULL);
	CHECK(pg.nrows == 7 && pg.rows[4].kind == ROW_ITEM && pg.rows[4].up == 3 &&
	          pg.lines[pg.rows[4].line].indent == 1 &&
	          strcmp(row_text(4), "~/.ssh/config -- per-user configuration") ==
	              0,
	      "an open group lists its entries one level in");
	open.n = 0;
}

static void test_modes(void) {
	const struct ttome *t = tome("ssh-keygen");
	int l = piece(t, "-l");
	page_build(&pg, &cat, t, -1, &open, 80, NULL);
	CHECK(pg.nrows == 4 && pg.rows[3].kind == ROW_MODE &&
	          strcmp(page_row_name(&pg, 3), "-l") == 0 &&
	          strcmp(pg.up, "library") == 0,
	      "a mode is listed after the flags");
	page_build(&pg, &cat, t, l, &open, 80, NULL);
	CHECK(pg.nrows == 2 && strcmp(row_text(0), "-v -- verbose") == 0 &&
	          strcmp(row_text(1), "-f <file> -- key file") == 0,
	      "a mode lists only the flags of its usage");
	CHECK(pg.nusage == 1 &&
	          strcmp(pg.usage[0].text, "ssh-keygen -l [-v] -f <file>") == 0 &&
	          strcmp(pg.up, "ssh-keygen") == 0,
	      "a mode shows its own usage and goes up to its tome");
	page_build(&pg, &cat, tome("ssh"), -1, &open, 80, NULL);
	int w = pg.list_width;
	page_build(&pg, &cat, tome("ssh"), 0, &open, 80, NULL);
	CHECK(pg.list_width == w && pg.nrel == 2,
	      "a mode keeps the Related of its tome");
}

static void test_usage(void) {
	page_build(&pg, &cat, tome("ssh"), -1, &open, 44, NULL);
	CHECK(pg.nusage == 2 &&
	          strcmp(pg.usage[0].text, "ssh [options] <destination>") == 0 &&
	          strcmp(pg.usage[1].text, "[<command>]") == 0 &&
	          pg.usage[1].hang == 4,
	      "a long usage hangs after the name of the command");
}

static void test_family(void) {
	page_build(&pg, &cat, tome("ssh"), -1, &open, 80, NULL);
	CHECK(pg.nrel == 2 && strcmp(pg.rel[0], "scp") == 0 &&
	          strcmp(pg.rel[1], "ssh_config") == 0,
	      "a tome relates to the tomes linked to it");
	page_build(&pg, &cat, tome("ssh_config"), -1, &open, 80, NULL);
	CHECK(pg.nrel == 2 && strcmp(pg.rel[0], "ssh") == 0 &&
	          strcmp(pg.rel[1], "scp") == 0 && strcmp(pg.up, "ssh") == 0,
	      "a linked tome relates to its book and the other linked");
	page_build(&pg, &cat, tome("git"), -1, &open, 80, NULL);
	CHECK(pg.nrel == 0 && pg.list_width == 78 && pg.nrows == 1 &&
	          pg.rows[0].kind == ROW_SUB &&
	          strcmp(row_text(0), "commit -- record changes") == 0 &&
	          strcmp(page_row_name(&pg, 0), "git commit") == 0,
	      "a command lists its subcommands without its own name");
	page_build(&pg, &cat, tome("git commit"), -1, &open, 80, NULL);
	CHECK(strcmp(pg.up, "git") == 0, "a subcommand goes up to its command");
}

static void test_library(void) {
	page_build(&pg, &cat, NULL, -1, &open, 80, NULL);
	CHECK(pg.nrows == 3 && strcmp(row_text(0), "Network") == 0 &&
	          strcmp(row_text(1), "Security") == 0 &&
	          strcmp(row_text(2), "Development") == 0 && !pg.up,
	      "the library shows its shelves in order, without the empty ones");
	openset_set(&open, row_key(ROW_SHELF, 0), 1);
	page_build(&pg, &cat, NULL, -1, &open, 80, NULL);
	CHECK(pg.nrows == 6 && strcmp(row_text(1), "ssh") == 0 &&
	          strcmp(row_text(3), "ssh_config") == 0 && pg.rows[1].up == 0 &&
	          pg.lines[pg.rows[1].line].indent == 1,
	      "an open shelf lists the names of its tomes");
	openset_set(&open, row_key(ROW_SHELF, 6), 1);
	page_build(&pg, &cat, NULL, -1, &open, 80, NULL);
	CHECK(pg.nrows == 7 && strcmp(row_text(6), "git") == 0,
	      "a subcommand is not on a shelf");
	open.n = 0;
}

static void test_troff(void) {
	struct ttome_error err;
	struct ttome *t = ttome_troff(cp_page, sizeof(cp_page) - 1, &err);
	if (!t) {
		CHECK(0, "the troff page parses");
		return;
	}
	page_build(&pg, &cat, t, -1, &open, 80, NULL);
	CHECK(pg.nrows == 2 &&
	          strcmp(row_text(0),
	                 "-r, --recursive -- copy directories recursively") == 0 &&
	          strcmp(row_text(1), "EXAMPLES") == 0,
	      "a page shows its options and its sections, without SEE ALSO");
	CHECK(pg.nrel == 2 && strcmp(pg.rel[0], "mv(1)") == 0 &&
	          strcmp(pg.rel[1], "install(1)") == 0 &&
	          strcmp(pg.up, "library") == 0,
	      "SEE ALSO fills Related once per page");
	openset_set(&open, row_key(ROW_SECTION, piece(t, "EXAMPLES")), 1);
	page_build(&pg, &cat, t, -1, &open, 80, NULL);
	int l = pg.rows[1].line;
	CHECK(pg.nlines == l + 4 && strcmp(text(l + 1), "cp  -r  a  b") == 0 &&
	          strcmp(text(l + 2), "backup") == 0 &&
	          strcmp(text(l + 3), "keep a copy") == 0 &&
	          pg.lines[l + 3].indent == pg.lines[l + 2].indent + 1,
	      "preformatted text keeps its spaces and an item indents its text");
	CHECK(page_find(&pg, "--recursive") == row_key(ROW_FLAG, 1) &&
	          page_find(&pg, "examples") ==
	              row_key(ROW_SECTION, piece(t, "EXAMPLES")) &&
	          page_find(&pg, "SEE ALSO") < 0 && page_find(&pg, "nope") < 0,
	      "an anchor finds an option or a section");
	open.n = 0;
	page_free(&pg);
	ttome_free(t);
}

static void test_openset(void) {
	struct openset o = {0};
	openset_set(&o, 5, 1);
	openset_set(&o, 5, 1);
	openset_set(&o, 9, 1);
	CHECK(o.n == 2 && openset_has(&o, 5) && openset_has(&o, 9),
	      "an open row is kept once");
	openset_set(&o, 5, 0);
	struct openset copy = {0};
	openset_copy(&copy, &o);
	CHECK(copy.n == 1 && !openset_has(&copy, 5) && openset_has(&copy, 9),
	      "folding drops the row and a copy keeps the rest");
	openset_free(&o);
	openset_free(&copy);
}

int main(void) {
	for (int i = 0; i < NTOMES; i++) {
		struct ttome_error err;
		tomes[i] = ttome_parse(texts[i], strlen(texts[i]), &err);
		if (!tomes[i]) {
			printf("# tome %d: %d: %s\n", i, err.line, err.msg);
			return 1;
		}
		entries[i].name = tomes[i]->name;
		entries[i].brief = tomes[i]->brief;
		entries[i].shelf = tomes[i]->shelf;
		entries[i].parent = tomes[i]->parent;
		entries[i].with = tomes[i]->with;
	}
	test_heads();
	test_detail();
	test_modes();
	test_usage();
	test_family();
	test_library();
	test_troff();
	test_openset();
	page_free(&pg);
	openset_free(&open);
	for (int i = 0; i < NTOMES; i++)
		ttome_free(tomes[i]);
	return test_summary();
}
