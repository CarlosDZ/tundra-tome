#include "catalog.c"
#include "core.c"
#include "page.c"
#include "text.c"
#include "width.c"

#include <stdlib.h>
#include <string.h>

#include "test.h"

struct fake {
	const char *name;
	const char *text;
};

static const struct fake tomes[] = {
    {"git", "name = git\n"
            "brief = the stupid content tracker\n"
            "shelf = development\n"
            "usage = git <command:text> [options]\n"
            "flag -C <path:dir> {\n"
            "\tbrief = run as if started in <path>\n"
            "}\n"},
    {"git commit", "name = git commit\n"
                   "parent = git\n"
                   "brief = record changes\n"
                   "usage = git commit [options]\n"
                   "flag -m, --message <msg:text> {\n"
                   "\tbrief = the commit message\n"
                   "}\n"},
    {"git push", "name = git push\n"
                 "parent = git\n"
                 "brief = update remote refs\n"
                 "usage = git push [options]\n"},
    {"scp", "name = scp\n"
            "with = ssh\n"
            "brief = secure copy over ssh\n"
            "shelf = network\n"
            "usage = scp [options] <source:file> <target:text>\n"
            "flag -r {\n"
            "\tbrief = copy directories\n"
            "}\n"},
    {"ssh", "name = ssh\n"
            "brief = OpenSSH remote login client\n"
            "shelf = network\n"
            "usage = ssh [options] <destination:text> [<command:text>]\n"
            "flag -L <port:port>:<host:host>:<hostport:port> {\n"
            "\tbrief = local port forwarding\n"
            "\texample = ssh -N -L 8080:localhost:80 web\n"
            "\ttext = \"Connections to <port> on this machine are forwarded\n"
            "\tthrough the server to <host>:<hostport>. See [[ssh_config]].\"\n"
            "}\n"
            "flag -v {\n"
            "\tbrief = verbose\n"
            "}\n"
            "flag -F <file:file> {\n"
            "\tbrief = configuration file\n"
            "\ttext = \"Uses <file> instead of [[~/.ssh/config]].\"\n"
            "}\n"
            "file ~/.ssh/config {\n"
            "\tbrief = per-user configuration\n"
            "}\n"
            "env SSH_AUTH_SOCK {\n"
            "\tbrief = agent socket\n"
            "}\n"
            "exit 255 {\n"
            "\tbrief = an error occurred\n"
            "}\n"},
    {"ssh-keygen", "name = ssh-keygen\n"
                   "brief = key generation\n"
                   "shelf = security\n"
                   "usage = ssh-keygen [options]\n"
                   "flag -v {\n"
                   "\tbrief = verbose\n"
                   "}\n"
                   "flag -E <hash:text> {\n"
                   "\tbrief = hash of the fingerprint\n"
                   "}\n"
                   "flag -f <file:file> {\n"
                   "\tbrief = key file\n"
                   "}\n"
                   "flag -b <bits:number> {\n"
                   "\tbrief = bits of the key\n"
                   "}\n"
                   "mode -l {\n"
                   "\tbrief = show the fingerprint of a key\n"
                   "\tusage = ssh-keygen -l [-v] [-E <hash:text>] -f "
                   "<file:file>\n"
                   "}\n"},
    {"ssh_config", "name = ssh_config\n"
                   "path = ~/.ssh/config\n"
                   "with = ssh\n"
                   "brief = OpenSSH client configuration\n"
                   "shelf = network\n"
                   "usage = Host <alias:text>\n"
                   "key IdentityFile <file:file> {\n"
                   "\tbrief = private key to use\n"
                   "}\n"},
};

static const char ls_page[] = ".TH LS 1\n"
                              ".SH NAME\n"
                              "ls \\- list directory contents\n"
                              ".SH SYNOPSIS\n"
                              ".B ls\n"
                              "[\\fIOPTION\\fR]... [\\fIFILE\\fR]...\n"
                              ".SH DESCRIPTION\n"
                              "List information about the FILEs.\n"
                              ".TP\n"
                              "\\fB\\-a\\fR, \\fB\\-\\-all\\fR\n"
                              "do not ignore entries starting with .\n"
                              ".SH \"SEE ALSO\"\n"
                              ".BR dircolors (1),\n"
                              ".MR ssh 1\n";

#define NTOMES ((int)(sizeof(tomes) / sizeof(*tomes)))

static struct cat_entry entries[NTOMES];
static struct ttome *parsed[NTOMES];
static struct catalog cat = {entries, NTOMES};
static struct core c;
static enum core_act last;

static struct ttome *load(const char *name, const char *section) {
	struct ttome_error err;
	if (strcmp(name, "ls") == 0)
		return ttome_troff(ls_page, sizeof(ls_page) - 1, &err);
	int i = cat_find(&cat, name);
	for (int k = 0; i < 0 && k < NTOMES; k++)
		for (int p = 0; p < parsed[k]->npaths; p++)
			if (strcmp(parsed[k]->paths[p], name) == 0)
				i = k;
	(void)section;
	if (i < 0)
		return NULL;
	return ttome_parse(tomes[i].text, strlen(tomes[i].text), &err);
}

static void resolve(enum core_act a) {
	last = a;
	if (a != CORE_OPEN)
		return;
	struct ttome *t = load(c.want.name, c.want.section);
	if (t) {
		core_show(&c, t);
	} else {
		char msg[300];
		snprintf(msg, sizeof(msg), "no page for %s", c.want.name);
		core_fail(&c, msg);
	}
}

static const struct {
	const char *name;
	uint32_t code;
	unsigned mods;
} names[] = {
    {"Tab", KEY_TAB, 0}, {"Esc", KEY_ESC, 0},    {"Down", KEY_DOWN, 0},
    {"Up", KEY_UP, 0},   {"C-o", 'o', MOD_CTRL}, {"Enter", KEY_ENTER, 0},
};

static void feed(const char *keys) {
	for (const char *p = keys; *p;) {
		struct key k = {0};
		if (*p == '<' && strchr(p, '>')) {
			const char *e = strchr(p, '>');
			for (size_t i = 0; i < sizeof(names) / sizeof(*names); i++)
				if (strlen(names[i].name) == (size_t)(e - p - 1) &&
				    strncmp(names[i].name, p + 1, (size_t)(e - p - 1)) == 0) {
					k.code = names[i].code;
					k.mods = names[i].mods;
				}
			p = e + 1;
		} else {
			k.code = (unsigned char)*p++;
		}
		resolve(core_key(&c, &k));
	}
}

static void start(const char *page, int w, int h) {
	core_free(&c);
	core_init(&c, &cat, w, h);
	if (!*page)
		core_library(&c);
	else
		resolve(core_open(&c, page));
	last = CORE_NONE;
}

static const char *page_name(void) {
	static char buf[600];
	if (!c.t)
		return "library";
	snprintf(buf, sizeof(buf), "%s%s%s", c.at.name, c.at.mode[0] ? " " : "",
	         c.at.mode);
	return buf;
}

static const char *cursor(void) {
	if (c.focus == FOCUS_RELATED)
		return c.pg.nrel ? c.pg.rel[c.rcur] : "";
	return c.pg.nlines ? c.pg.lines[c.cur].text : "";
}

static const struct step {
	const char *start;
	const char *keys;
	const char *page;
	const char *line;
} steps[] = {
    {"", "", "library", "Network"},
    {"", "l", "library", "Network"},
    {"", "lj", "library", "scp"},
    {"", "ll", "library", "scp"},
    {"", "ljj", "library", "ssh"},
    {"", "ljjl", "ssh", "-L <port>:<host>:<hostport> -- local port forwarding"},
    {"", "ljjlh", "library", "ssh"},
    {"", "ljh", "library", "Network"},
    {"", "lh", "library", "Network"},
    {"", "h", "library", "Network"},
    {"", "jjlj", "library", "git"},
    {"", "jljl", "ssh-keygen", "-v -- verbose"},
    {"ssh", "", "ssh", "-L <port>:<host>:<hostport> -- local port forwarding"},
    {"ssh", "lj", "ssh", "Connections to <port> on this machine are"},
    {"ssh", "ljh", "ssh",
     "-L <port>:<host>:<hostport> -- local port forwarding"},
    {"ssh", "ljjjj", "ssh", "$ ssh -N -L 8080:localhost:80 web"},
    {"ssh", "jjj", "ssh", "Files"},
    {"ssh", "jjjlj", "ssh", "~/.ssh/config -- per-user configuration"},
    {"ssh", "jjjljh", "ssh", "Files"},
    {"ssh", "jjjjlj", "ssh", "SSH_AUTH_SOCK -- agent socket"},
    {"ssh", "jjjjjlj", "ssh", "255 -- an error occurred"},
    {"ssh", "2j", "ssh", "-F <file> -- configuration file"},
    {"ssh", "50j", "ssh", "Exit status"},
    {"ssh", "50j3k", "ssh", "-F <file> -- configuration file"},
    {"ssh", "<Down><Down><Up>", "ssh", "-v -- verbose"},
    {"ssh", "h", "library", "ssh"},
    {"ssh", "<Tab>", "ssh", "scp"},
    {"ssh", "<Tab>j", "ssh", "ssh_config"},
    {"ssh", "<Tab><Tab>", "ssh",
     "-L <port>:<host>:<hostport> -- local port forwarding"},
    {"ssh", "<Tab>l", "scp", "-r -- copy directories"},
    {"ssh", "<Tab>jl", "ssh_config",
     "IdentityFile <file> -- private key to use"},
    {"ssh", "<Tab>lh", "ssh",
     "-L <port>:<host>:<hostport> -- local port forwarding"},
    {"ssh", "j<Tab>l<C-o>", "ssh", "-v -- verbose"},
    {"ssh", "fs", "scp", "-r -- copy directories"},
    {"ssh", "fa", "library", "ssh"},
    {"ssh", "lfs", "ssh_config", "IdentityFile <file> -- private key to use"},
    {"ssh", "jjlfs", "ssh_config", "IdentityFile <file> -- private key to use"},
    {"ssh", "f<Esc>", "ssh",
     "-L <port>:<host>:<hostport> -- local port forwarding"},
    {"ssh", "fz", "ssh",
     "-L <port>:<host>:<hostport> -- local port forwarding"},
    {"ssh", "q", "ssh", "-L <port>:<host>:<hostport> -- local port forwarding"},
    {"ssh_config", "h", "ssh",
     "-L <port>:<host>:<hostport> -- local port forwarding"},
    {"scp", "<Tab>", "scp", "ssh"},
    {"scp", "<Tab>j", "scp", "ssh_config"},
    {"git", "j", "git", "commit -- record changes"},
    {"git", "jl", "git commit", "-m, --message <msg> -- the commit message"},
    {"git", "jlh", "git", "commit -- record changes"},
    {"git", "jjlh", "git", "push -- update remote refs"},
    {"git commit", "h", "git", "commit -- record changes"},
    {"git-commit", "", "git commit",
     "-m, --message <msg> -- the commit message"},
    {"git", "h", "library", "git"},
    {"ssh-keygen", "jjjj", "ssh-keygen", "-l -- show the fingerprint of a key"},
    {"ssh-keygen", "jjjjl", "ssh-keygen -l", "-v -- verbose"},
    {"ssh-keygen", "jjjjl9j", "ssh-keygen -l", "-f <file> -- key file"},
    {"ssh-keygen", "jjjjlh", "ssh-keygen",
     "-l -- show the fingerprint of a key"},
    {"ssh-keygen", "jjjjl<C-o>", "ssh-keygen",
     "-l -- show the fingerprint of a key"},
    {"ls", "", "ls", "-a, --all -- do not ignore entries starting with ."},
    {"ls", "j", "ls", "DESCRIPTION"},
    {"ls", "jlj", "ls", "List information about the FILEs."},
    {"ls", "<Tab>", "ls", "dircolors(1)"},
    {"ls", "<Tab>j", "ls", "ssh(1)"},
    {"ls", "<Tab>jl", "ssh",
     "-L <port>:<host>:<hostport> -- local port forwarding"},
    {"ls", "<Tab>l", "ls", "dircolors(1)"},
    {"ls", "h", "library", "Network"},
    {"", "ljjl<Tab>l<C-o>", "ssh",
     "-L <port>:<host>:<hostport> -- local port forwarding"},
    {"", "ljjl<Tab>l<C-o><C-o>", "library", "ssh"},
    {"", "ljjl<Tab>l<C-o><C-o><C-o>", "library", "ssh"},
};

static void test_steps(void) {
	for (size_t i = 0; i < sizeof(steps) / sizeof(*steps); i++) {
		const struct step *s = &steps[i];
		start(s->start, 80, 40);
		feed(s->keys);
		int ok =
		    strcmp(page_name(), s->page) == 0 && strcmp(cursor(), s->line) == 0;
		char desc[200];
		snprintf(desc, sizeof(desc), "%s + %s: %s, on \"%s\"",
		         *s->start ? s->start : "library", *s->keys ? s->keys : "-",
		         s->page, s->line);
		if (!ok)
			printf("# got %s, on \"%s\"\n", page_name(), cursor());
		CHECK(ok, desc);
	}
}

static void test_actions(void) {
	start("ssh", 80, 40);
	feed("q");
	CHECK(last == CORE_QUIT, "q closes tome from a cover");
	start("", 80, 40);
	feed("q");
	CHECK(last == CORE_QUIT, "q closes tome from the library");
	start("ssh", 80, 40);
	feed("fq");
	CHECK(last == CORE_QUIT, "q closes tome while the hints are up");
	start("ls", 80, 40);
	feed("<Tab>l");
	CHECK(strcmp(c.msg, "no page for dircolors") == 0 && c.t,
	      "a missing page leaves a message and the page as it was");
	start("", 80, 40);
	feed("<C-o>");
	CHECK(strcmp(c.msg, "no previous page") == 0,
	      "Ctrl+O with nothing behind says so");
	start("ssh", 80, 40);
	feed("lj");
	CHECK(c.pg.lines[c.cur].sub == 1 && c.pg.lines[c.cur].row == 0,
	      "j moves into the explanation of a flag");
}

static void test_places(void) {
	start("ssh", 80, 40);
	feed("l<Tab>lh");
	CHECK(strcmp(page_name(), "ssh") == 0 && c.pg.rows[0].open,
	      "a flag stays open after a trip to scp and back");
	start("", 80, 40);
	feed("ljjlh");
	CHECK(c.pg.rows[0].open && c.pg.nrows == 6,
	      "the library comes back with the shelf of the tome open");
	start("git", 80, 40);
	feed("jl");
	CHECK(strcmp(c.pg.up, "git") == 0, "a subcommand goes up to its command");
	start("scp", 80, 40);
	CHECK(strcmp(c.pg.up, "ssh") == 0, "a linked tome goes up to its book");
	start("ssh", 80, 40);
	CHECK(strcmp(c.pg.up, "library") == 0 && c.pg.nusage == 1 &&
	          strcmp(c.pg.usage[0].text,
	                 "ssh [options] <destination> [<command>]") == 0,
	      "a tome goes up to the library and shows its usage");
}

static void test_hints(void) {
	start("ssh", 80, 40);
	feed("lf");
	CHECK(c.hinting && c.nhints == 4 && c.hints[0].kind == HINT_UP &&
	          c.hints[1].kind == HINT_LINK && c.hints[2].kind == HINT_REL &&
	          strcmp(c.hints[1].label, "s") == 0,
	      "f labels the button, the visible links and Related");
	start("ssh", 80, 6);
	feed("lf");
	CHECK(c.hinting && c.nhints == 3 && c.hints[1].kind == HINT_REL,
	      "a link below the screen gets no label");
	start("", 80, 40);
	feed("f");
	CHECK(!c.hinting && strcmp(c.msg, "no links") == 0,
	      "without links f says so");

	static char big[4096];
	size_t n =
	    (size_t)snprintf(big, sizeof(big),
	                     "name = many\nbrief = x\nshelf = text\nusage = many\n"
	                     "flag -x {\n\tbrief = links\n\ttext = \"");
	for (int i = 0; i < 30; i++)
		n += (size_t)snprintf(big + n, sizeof(big) - n, "[[t%d]] ", i);
	snprintf(big + n, sizeof(big) - n, "\"\n}\n");
	struct ttome_error err;
	start("", 80, 60);
	memset(&c.want, 0, sizeof(c.want));
	snprintf(c.want.name, sizeof(c.want.name), "many");
	core_show(&c, ttome_parse(big, strlen(big), &err));
	feed("lf");
	CHECK(c.nhints == 31 && strcmp(c.hints[0].label, "aa") == 0 &&
	          strcmp(c.hints[30].label, "sh") == 0,
	      "over 26 links the labels take two letters");
	feed("sa");
	CHECK(strcmp(c.msg, "no page for t24") == 0, "two letters follow the link");
	feed("faa");
	CHECK(strcmp(page_name(), "library") == 0, "aa is the button");
}

static void test_layout(void) {
	start("ssh", 80, 40);
	CHECK(c.pg.list_width == 52 && c.pg.rel_width == 26,
	      "Related takes a third of the width, up to 32");
	feed("l");
	int wide = c.pg.nlines;
	core_resize(&c, 40, 40);
	CHECK(c.pg.nlines > wide && c.cur == 0, "a narrower screen wraps more");
	int ok = 1;
	for (int i = 0; i < c.pg.nlines; i++)
		ok &= c.pg.lines[i].hang +
		          text_width(c.pg.lines[i].text, strlen(c.pg.lines[i].text)) +
		          c.pg.lines[i].indent * PAGE_INDENT <=
		      c.pg.list_width;
	CHECK(ok, "no line is wider than the list");
	start("ssh", 80, 12);
	feed("9j");
	CHECK(c.top > 0 && c.cur >= c.top && c.cur < c.top + core_list_height(&c),
	      "the list scrolls with the cursor");
}

static int sane(void) {
	if (!c.shown || c.cur < 0 || (c.pg.nlines && c.cur >= c.pg.nlines) ||
	    c.top < 0 || c.top > c.cur || c.cur >= c.top + core_list_height(&c) ||
	    c.rcur < 0 || (c.pg.nrel && c.rcur >= c.pg.nrel) ||
	    c.nhist > CORE_HIST || c.nplaces > CORE_PLACES)
		return 0;
	for (int r = 0; r < c.pg.nrows; r++)
		if (c.pg.rows[r].line < 0 || c.pg.rows[r].line >= c.pg.nlines ||
		    c.pg.lines[c.pg.rows[r].line].row != r)
			return 0;
	return 1;
}

static void test_walk(void) {
	static const char *const starts[] = {"",           "ssh", "git",
	                                     "ssh-keygen", "ls",  "scp"};
	static const char keys[] = "jjjkkllhhh2fasq\tO";
	unsigned seed = 1;
	int ok = 1, quits = 0;
	for (int round = 0; round < 60 && ok; round++) {
		start(starts[round % 6], 40 + round % 50, 6 + round % 30);
		for (int i = 0; i < 400 && ok; i++) {
			seed = seed * 1103515245u + 12345u;
			char ch = keys[(seed >> 16) % (sizeof(keys) - 1)];
			struct key k = {0};
			k.code = (unsigned char)ch;
			if (ch == '\t')
				k.code = KEY_TAB;
			if (ch == 'O') {
				k.code = 'o';
				k.mods = MOD_CTRL;
			}
			resolve(core_key(&c, &k));
			quits += last == CORE_QUIT;
			if ((seed >> 8) % 97 == 0)
				core_resize(&c, 20 + (int)(seed % 90), 3 + (int)(seed % 40));
			ok = sane();
		}
	}
	if (!ok)
		printf("# broke on %s at cur %d top %d of %d\n", page_name(), c.cur,
		       c.top, c.pg.nlines);
	CHECK(ok && quits, "a random walk keeps the cursor on the page");
}

int main(void) {
	for (int i = 0; i < NTOMES; i++) {
		struct ttome_error err;
		parsed[i] = ttome_parse(tomes[i].text, strlen(tomes[i].text), &err);
		if (!parsed[i]) {
			printf("# %s: %d: %s\n", tomes[i].name, err.line, err.msg);
			return 1;
		}
		entries[i].name = parsed[i]->name;
		entries[i].brief = parsed[i]->brief;
		entries[i].shelf = parsed[i]->shelf;
		entries[i].parent = parsed[i]->parent;
		entries[i].with = parsed[i]->with;
	}
	test_steps();
	test_actions();
	test_places();
	test_hints();
	test_layout();
	test_walk();
	core_free(&c);
	for (int i = 0; i < NTOMES; i++)
		ttome_free(parsed[i]);
	return test_summary();
}
