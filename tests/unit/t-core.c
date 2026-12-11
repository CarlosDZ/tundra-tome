#include "build.c"
#include "catalog.c"
#include "core.c"
#include "page.c"
#include "search.c"
#include "text.c"
#include "width.c"

#include <stdlib.h>
#include <string.h>

#include "fake.h"
#include "test.h"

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

static const struct cmd {
	const char *start;
	const char *keys;
	enum core_act act;
	const char *out;
	const char *page;
	const char *msg;
} cmds[] = {
    {"ssh", " 8080<Tab>localhost<Tab>80<Tab>web<Enter>", CORE_SEND,
     "ssh -L 8080:localhost:80 web", "ssh", ""},
    {"ssh", "<Enter>", CORE_SEND, "ssh <destination>", "ssh", ""},
    {"ssh", "!", CORE_NONE, NULL, "ssh", "fill <destination>"},
    {"ssh", "iweb<Enter>", CORE_SEND, "ssh web", "ssh", ""},
    {"ssh", "j iweb<Tab>uptime -p<Enter>", CORE_SEND, "ssh -v web 'uptime -p'",
     "ssh", ""},
    {"ssh", " 1<Tab>h<Tab>2<Esc>jj cfg<Tab>web<Enter>", CORE_SEND,
     "ssh -L 1:h:2 -F cfg web", "ssh", ""},
    {"ssh", " 99999<Tab>h<Tab>80<Tab>web<Enter>", CORE_NONE, NULL, "ssh",
     "<port> is not a valid port"},
    {"ssh", " 8080<Esc>X<Enter>", CORE_SEND, "ssh <destination>", "ssh", ""},
    {"ssh", " 8080<Esc> iweb<Enter>", CORE_SEND, "ssh web", "ssh", ""},
    {"ssh", " 8080<Esc>  <Tab>h<Tab>1<Tab>w<Enter>", CORE_SEND,
     "ssh -L 8080:h:1 w", "ssh", ""},
    {"ssh", " 8080<Esc>i<BS>1<Tab>h<Tab>1<Tab>w<Enter>", CORE_SEND,
     "ssh -L 8081:h:1 w", "ssh", ""},
    {"ssh", " 80<C-u>9<Tab>h<Tab>1<Tab>w<Enter>", CORE_SEND, "ssh -L 9:h:1 w",
     "ssh", ""},
    {"ssh", "iweb<S-Enter>y", CORE_RUN, "ssh web", "ssh", ""},
    {"ssh", "iweb<Esc>!y", CORE_RUN, "ssh web", "ssh", ""},
    {"ssh", "iweb<Esc>!n", CORE_NONE, NULL, "ssh", ""},
    {"ssh", "id<C-j><Enter><Enter>", CORE_SEND, "ssh db", "ssh", ""},
    {"ssh", "/remote order<Enter>web<Tab>htop<Enter>", CORE_SEND,
     "ssh -t web htop", "ssh", ""},
    {"ssh", "/remote order<Enter><Esc>X<Enter>", CORE_SEND, "ssh <destination>",
     "ssh", ""},
    {"ssh", "/remote ord<Esc>q", CORE_QUIT, NULL, "ssh", ""},
    {"", "/remote order<Enter>web<Tab>ls<Enter>", CORE_SEND, "ssh -t web ls",
     "ssh", ""},
    {"", "/remote login<Enter>", CORE_OPEN, NULL, "ssh", ""},
    {"", "/rmote logn<Enter>", CORE_OPEN, NULL, "ssh", ""},
    {"", "/scure copy<Enter>", CORE_OPEN, NULL, "scp", ""},
    {"ssh_config", "iweb<Enter>", CORE_COPY, "Host web", "ssh_config",
     "block copied"},
    {"ssh_config", " ~/.ssh/id<Tab>web<Enter>", CORE_COPY,
     "Host web\n    IdentityFile ~/.ssh/id", "ssh_config", "block copied"},
    {"ssh_config", "iweb<Esc>!", CORE_NONE, NULL, "ssh_config",
     "a block is copied, not run"},
    {"ssh-keygen", "jjjjlj s<C-j><Enter><Tab>key<Enter>", CORE_SEND,
     "ssh-keygen -l -E sha256 -f key", "ssh-keygen -l", ""},
    {"ssh-keygen", "jjjjlj 1<Tab>k<Enter>", CORE_NONE, NULL, "ssh-keygen -l",
     "<hash> is not a valid hash"},
    {"ssh-keygen", "jjjjlj sha256<Esc>h jjjjl!", CORE_NONE, NULL,
     "ssh-keygen -l", "fill <file>"},
    {"git", "j", CORE_NONE, NULL, "git", ""},
    {"git", "jl <Esc>!", CORE_NONE, NULL, "git commit", "fill <msg>"},
    {"git", "jl fix it<Enter>", CORE_SEND, "git commit -m 'fix it'",
     "git commit", ""},
    {"git", "jl fix<Esc>hl<Enter>", CORE_SEND, "git commit -m fix",
     "git commit", ""},
    {"ls", " <Enter>", CORE_SEND, "ls -a", "ls", ""},
};

static void test_commands(void) {
	for (size_t i = 0; i < sizeof(cmds) / sizeof(*cmds); i++) {
		const struct cmd *s = &cmds[i];
		start(s->start, 100, 40);
		feed(s->keys);
		int ok = last == s->act && strcmp(page_name(), s->page) == 0 &&
		         strcmp(c.msg, s->msg) == 0 &&
		         (!s->out || (c.out && strcmp(c.out, s->out) == 0));
		char desc[200];
		snprintf(desc, sizeof(desc), "%s + %s: %s",
		         *s->start ? s->start : "library", s->keys,
		         s->out    ? s->out
		         : *s->msg ? s->msg
		                   : s->page);
		for (char *d = desc; *d; d++)
			if (*d == '\n')
				*d = ' ';
		if (!ok)
			printf("# got act %d on %s, out \"%s\", msg \"%s\"\n", last,
			       page_name(), c.out ? c.out : "", c.msg);
		CHECK(ok, desc);
	}
}

static void test_builder(void) {
	start("ssh", 100, 40);
	feed("i");
	CHECK(c.input == INPUT_HOLE && strcmp(c.vreq.type, "ssh-host") == 0 &&
	          c.vreq.run && strcmp(c.vreq.run, "echo web") == 0 &&
	          c.nvals == 2 && c.nmenu == 2,
	      "a hole with a typed command asks the shell for its values");
	feed("w");
	CHECK(c.nmenu == 1 && c.msel < 0 && strcmp(c.vals[c.menu[0]], "web") == 0,
	      "the menu keeps the values that start with what is written");
	start("ssh", 100, 40);
	feed(" 8080<Esc>");
	CHECK(
	    c.input == INPUT_LIST && c.pg.rows[0].mark &&
	        strcmp(c.pg.usage[0].text,
	               "ssh -L 8080:<host>:<hostport> <destination> [<command>]") ==
	            0,
	    "Esc goes back to the list and keeps what was written");
	feed("<Tab>l<C-o>");
	CHECK(strcmp(page_name(), "ssh") == 0 && c.pg.rows[0].mark &&
	          build_get(&c.build, c.pg.shape.holes[0].key) &&
	          strcmp(build_get(&c.build, c.pg.shape.holes[0].key), "8080") == 0,
	      "what was built survives a trip to another page");
	start("ssh", 100, 40);
	feed(" 99999");
	CHECK(!core_hole_ok(&c, 0) && core_hole_ok(&c, 1),
	      "a port out of range is marked");
	start("ssh_config", 100, 40);
	feed("iweb<Esc>");
	char buf[128];
	const char *v = core_value(&c, 0, buf, sizeof(buf));
	CHECK(c.cur_cmd && strcmp(c.cur_cmd, "ssh -G web") == 0 && v &&
	          strcmp(v, "~/.ssh/id_ed25519, ~/.ssh/id_rsa") == 0,
	      "a file tome shows the current value of each key");
	start("", 100, 40);
	feed("/remote");
	struct hitview hv;
	core_hit(&c, 0, &hv);
	int tasks = 0, tomes = 0;
	for (int i = 0; i < c.nhits; i++) {
		core_hit(&c, i, &hv);
		tasks += hv.kind == TTOME_TASK;
		tomes += hv.kind == -1;
	}
	CHECK(c.input == INPUT_SEARCH && c.nhits >= 2 && tasks && tomes,
	      "the library search lists tomes and tasks");
	start("scp", 100, 40);
	feed("/known<Enter>");
	CHECK(strcmp(page_name(), "ssh") == 0 && c.build.note >= 0 &&
	          strcmp(cursor(), "known hosts") == 0,
	      "a concept of the book opens as a note");
	start("ssh", 100, 40);
	feed("/forward<Enter>");
	CHECK(strcmp(cursor(),
	             "-L <port>:<host>:<hostport> -- local port forwarding") == 0,
	      "a flag found by its brief takes the cursor");
	start("ssh", 100, 40);
	feed("/zzzz<Enter>");
	CHECK(c.input == INPUT_LIST && c.nhits == 0,
	      "Enter without results closes the box");
}

static void line(const char *text) {
	struct lword *w;
	int n;
	if (build_split(text, &w, &n) == 0) {
		core_line(&c, w, n);
		build_split_free(w, n);
	}
}

static void test_line(void) {
	start("ssh", 100, 40);
	line("-L 8080:localhost:80 web");
	CHECK(c.pg.rows[0].mark &&
	          strcmp(c.pg.usage[0].text,
	                 "ssh -L 8080:localhost:80 web [<command>]") == 0,
	      "a loaded line marks its flags and fills its holes");
	feed("<Enter>");
	CHECK(last == CORE_SEND &&
	          strcmp(c.out, "ssh -L 8080:localhost:80 web") == 0,
	      "and Enter sends it back");
	start("ssh-keygen", 100, 40);
	line("-l -E md5 -f k");
	feed("<Enter>");
	CHECK(strcmp(page_name(), "ssh-keygen -l") == 0 && last == CORE_SEND &&
	          strcmp(c.out, "ssh-keygen -l -E md5 -f k") == 0,
	      "a mode word opens the cover of the mode");
	start("ssh", 100, 40);
	line("web --weird");
	feed("X<Enter>");
	CHECK(last == CORE_SEND && strcmp(c.out, "ssh <destination>") == 0,
	      "X drops what the line brought");
	start("ls", 100, 40);
	line("-a");
	CHECK(c.build.nmarks == 0 && !c.build.rest, "a troff page loads nothing");
}

static int sane(void) {
	if (!c.shown || c.cur < 0 || (c.pg.nlines && c.cur >= c.pg.nlines) ||
	    c.top < 0 || c.top > c.cur || c.cur >= c.top + core_list_height(&c) ||
	    c.rcur < 0 || (c.pg.nrel && c.rcur >= c.pg.nrel) ||
	    c.nhist > CORE_HIST || c.nplaces > CORE_PLACES ||
	    (c.input == INPUT_HOLE && core_hole(&c) < 0) ||
	    (c.input == INPUT_SEARCH && c.hsel >= c.nhits) || (c.msel >= c.nmenu))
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
	static const char keys[] = "jjjkkllhhh2fasq\tO /iX!EwN";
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
			if (ch == 'E')
				k.code = KEY_ESC;
			if (ch == 'N')
				k.code = KEY_ENTER;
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
	if (fake_setup() < 0)
		return 1;
	test_steps();
	test_actions();
	test_places();
	test_hints();
	test_layout();
	test_commands();
	test_builder();
	test_line();
	test_walk();
	fake_free();
	return test_summary();
}
