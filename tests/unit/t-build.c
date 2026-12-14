#include "build.c"
#include "text.c"
#include "width.c"

#include <stdlib.h>
#include <string.h>

#include "test.h"

static const char ssh_text[] =
    "name = ssh\n"
    "brief = OpenSSH remote login client\n"
    "shelf = network\n"
    "usage = ssh [options] <destination:ssh-host> [<command:text>]\n"
    "type ssh-host {\n"
    "\trun = echo web\n"
    "}\n"
    "flag -L <port:port>:<host:host>:<hostport:port> {\n"
    "\tbrief = local port forwarding\n"
    "}\n"
    "flag -v {\n"
    "\tbrief = verbose\n"
    "}\n"
    "task Run a command on another machine {\n"
    "\tkeys = remote command execute\n"
    "\tcommand = ssh -t <alias:ssh-host> <command:text>\n"
    "}\n";

static const char keygen_text[] =
    "name = ssh-keygen\n"
    "brief = key generation\n"
    "shelf = security\n"
    "usage = ssh-keygen [options]\n"
    "type hash {\n"
    "\tvalues = md5 sha256\n"
    "}\n"
    "flag -v {\n"
    "\tbrief = verbose\n"
    "}\n"
    "flag -E <hash:hash> {\n"
    "\tbrief = hash of the fingerprint\n"
    "}\n"
    "flag -f <file:file> {\n"
    "\tbrief = key file\n"
    "}\n"
    "mode -l {\n"
    "\tbrief = show the fingerprint of a key\n"
    "\tusage = ssh-keygen -l [-v] [-E <hash:hash>] -f <file:file>\n"
    "}\n";

static const char config_text[] = "name = ssh_config\n"
                                  "path = ~/.ssh/config\n"
                                  "with = ssh\n"
                                  "brief = client configuration\n"
                                  "shelf = network\n"
                                  "usage = Host <alias:text>\n"
                                  "key IdentityFile <file:file> {\n"
                                  "\tbrief = private key to use\n"
                                  "}\n"
                                  "key ForwardAgent <yes:text> {\n"
                                  "\tbrief = forward the agent\n"
                                  "}\n";

static const char cp_page[] =
    ".TH CP 1\n"
    ".SH NAME\n"
    "cp \\- copy files\n"
    ".SH SYNOPSIS\n"
    ".B cp\n"
    "[\\fIOPTION\\fR]... \\fISOURCE\\fR \\fIDEST\\fR\n"
    ".br\n"
    ".B cp\n"
    "[\\fIOPTION\\fR]... \\fISOURCE\\fR... "
    "\\fIDIRECTORY\\fR\n"
    ".SH OPTIONS\n"
    ".TP\n"
    "\\fB\\-r\\fR\n"
    "copy directories recursively\n";

static const char sudo_text[] = "name = sudo\n"
                                "brief = run as another user\n"
                                "shelf = security\n"
                                "usage = sudo [options] <command:text>...\n"
                                "flag -u, --user <user:user> {\n"
                                "\tbrief = run as <user>\n"
                                "}\n"
                                "flag -E, --preserve-env {\n"
                                "\tbrief = keep the environment\n"
                                "}\n"
                                "flag -i {\n"
                                "\tbrief = login shell\n"
                                "}\n"
                                "flag --chdir=<dir:dir> {\n"
                                "\tbrief = run in <dir>\n"
                                "}\n"
                                "mode -l {\n"
                                "\tbrief = list\n"
                                "\tusage = sudo -l [-u <user:user>]\n"
                                "}\n";

static struct ttome *ssh, *keygen, *config, *cp, *sudo;
static struct build b;
static struct shape s;

static int piece(const struct ttome *t, const char *name) {
	for (int i = 0; i < t->npieces; i++) {
		const struct ttome_piece *pc = &t->pieces[i];
		if (strcmp(pc->nnames ? pc->names[0] : pc->head, name) == 0)
			return i;
	}
	return -1;
}

static void shape(const struct ttome *t, int mode) {
	shape_free(&s);
	if (build_shape(t, mode, &b, &s) < 0)
		printf("# build_shape failed\n");
}

static void set(int hole, const char *v) {
	build_set(&b, s.holes[hole].key, v, strlen(v));
}

static int is(const char *got, const char *want) {
	if (got && strcmp(got, want) == 0)
		return 1;
	printf("# got \"%s\", want \"%s\"\n", got ? got : "(null)", want);
	return 0;
}

static void test_usage(void) {
	build_init(&b);
	shape(ssh, -1);
	CHECK(is(s.text, "ssh [options] <destination> [<command>]") &&
	          is(s.cmd, "ssh <destination>") && s.nholes == 2 &&
	          s.missing == 0 && s.holes[0].required && !s.holes[1].required &&
	          strcmp(s.holes[0].type, "ssh-host") == 0,
	      "the bare usage is the structure, with its holes");
	int L = piece(ssh, "-L");
	build_mark(&b, L, 1);
	shape(ssh, -1);
	CHECK(is(s.text, "ssh -L <port>:<host>:<hostport> <destination> "
	                 "[<command>]") &&
	          s.nholes == 5 && build_first_hole(&s, ssh, -1, &b, L) == 0,
	      "a marked flag takes the place of [options]");
	set(0, "8080");
	set(1, "localhost");
	set(2, "80");
	set(3, "web");
	shape(ssh, -1);
	CHECK(is(s.cmd, "ssh -L 8080:localhost:80 web") && s.missing < 0,
	      "the holes fill the command");
	set(4, "ls -la");
	build_mark(&b, piece(ssh, "-v"), 1);
	shape(ssh, -1);
	CHECK(is(s.text, "ssh -L 8080:localhost:80 -v web ls -la") &&
	          is(s.cmd, "ssh -L 8080:localhost:80 -v web 'ls -la'"),
	      "a filled optional hole joins, quoted");
	build_mark(&b, L, 0);
	shape(ssh, -1);
	CHECK(is(s.cmd, "ssh -v web 'ls -la'"),
	      "an unmarked flag leaves with its values");
	build_clear(&b);
	shape(ssh, -1);
	CHECK(is(s.text, "ssh [options] <destination> [<command>]"),
	      "clearing gives back the structure");
	build_free(&b);
}

static void test_mode(void) {
	build_init(&b);
	int l = piece(keygen, "-l");
	shape(keygen, l);
	CHECK(is(s.text, "ssh-keygen -l [-v] [-E <hash>] -f <file>") &&
	          is(s.cmd, "ssh-keygen -l -f <file>") && s.missing == 1,
	      "a mode builds from its own usage");
	build_mark(&b, piece(keygen, "-v"), 1);
	int E = piece(keygen, "-E");
	build_mark(&b, E, 1);
	shape(keygen, l);
	CHECK(is(s.text, "ssh-keygen -l -v -E <hash> -f <file>") &&
	          build_first_hole(&s, keygen, l, &b, E) == 0 &&
	          build_first_hole(&s, keygen, l, &b, piece(keygen, "-v")) < 0 &&
	          s.holes[0].required,
	      "a flag of the usage opens its brackets");
	set(0, "sha256");
	set(1, "~/.ssh/id_ed25519.pub");
	shape(keygen, l);
	CHECK(is(s.cmd, "ssh-keygen -l -v -E sha256 -f ~/.ssh/id_ed25519.pub"),
	      "the mode command is complete");
	build_free(&b);
}

static void test_task(void) {
	build_init(&b);
	build_mark(&b, piece(ssh, "-v"), 1);
	int task = piece(ssh, "Run a command on another machine");
	CHECK(build_task(&b, ssh, task) == 0 && b.note == task && !b.nmarks,
	      "a task replaces what was built");
	shape(ssh, -1);
	set(0, "web");
	set(1, "htop");
	shape(ssh, -1);
	CHECK(is(s.text, "ssh -t web htop") && is(s.cmd, "ssh -t web htop"),
	      "a task builds from its command");
	build_mark(&b, piece(ssh, "-v"), 1);
	shape(ssh, -1);
	CHECK(is(s.cmd, "ssh -t -v web htop"),
	      "a flag marked on a task goes after its words");
	build_clear(&b);
	CHECK(b.task < 0 && b.note < 0, "clearing drops the task");
	CHECK(build_task(&b, ssh, piece(ssh, "-v")) < 0, "only a task loads");
	build_free(&b);
}

static void test_block(void) {
	build_init(&b);
	build_mark(&b, piece(config, "IdentityFile"), 1);
	build_mark(&b, piece(config, "ForwardAgent"), 1);
	shape(config, -1);
	CHECK(s.block && is(s.text, "Host <alias>\n    IdentityFile <file>\n"
	                            "    ForwardAgent <yes>"),
	      "a file tome builds a block of keys");
	set(0, "web");
	set(1, "~/.ssh/my key");
	set(2, "yes");
	shape(config, -1);
	CHECK(is(s.cmd, "Host web\n    IdentityFile ~/'.ssh/my key'\n"
	                "    ForwardAgent yes"),
	      "the block keeps its lines");
	build_free(&b);
}

static void test_troff(void) {
	build_init(&b);
	shape(cp, -1);
	CHECK(is(s.text, "cp [<OPTION>]... <SOURCE> <DEST>\n"
	                 "cp [<OPTION>]... <SOURCE>... <DIRECTORY>") &&
	          is(s.cmd, "cp <SOURCE> <DEST>"),
	      "a page with two forms builds the first");
	build_mark(&b, piece(cp, "-r"), 1);
	shape(cp, -1);
	CHECK(is(s.text, "cp -r [<OPTION>]... <SOURCE> <DEST>\n"
	                 "cp [<OPTION>]... <SOURCE>... <DIRECTORY>"),
	      "a flag goes after the name when there is no [options]");
	set(4, "a b");
	set(5, "out");
	shape(cp, -1);
	CHECK(is(s.cmd, "cp -r a b out") &&
	          is(s.text, "cp [<OPTION>]... <SOURCE> <DEST>\n"
	                     "cp -r [<OPTION>]... a b out") &&
	          s.holes[4].many,
	      "filling the second form builds it, a repeated hole by words");
	build_free(&b);
}

static void test_values(void) {
	struct buf q = {0};
	build_quote(&q, "it's", 4);
	buf_addc(&q, ' ');
	build_quote(&q, "~", 1);
	buf_addc(&q, ' ');
	build_quote(&q, "a=b,c", 5);
	buf_addc(&q, '\0');
	CHECK(is(q.s, "'it'\\''s' ~ a=b,c"), "values are quoted for the shell");
	buf_free(&q);
	CHECK(!build_valid("port", NULL, "99999") &&
	          build_valid("port", NULL, "22") &&
	          !build_valid("port", NULL, "0") &&
	          build_valid("number", NULL, "-3") &&
	          !build_valid("number", NULL, "3x"),
	      "numbers and ports are checked");
	CHECK(build_valid("user", NULL, "root") &&
	          !build_valid("user", NULL, "1x") &&
	          build_valid("host", NULL, "[::1]") &&
	          !build_valid("host", NULL, "a b"),
	      "users and hosts are checked");
	CHECK(build_valid("hash", "md5 sha256", "sha256") &&
	          !build_valid("hash", "md5 sha256", "sha1") &&
	          build_valid("ssh-host", NULL, "anything") &&
	          build_valid("port", NULL, ""),
	      "a type with values takes only those");
}

static void test_split(void) {
	struct lword *w;
	int n;
	CHECK(build_split("  a 'b c' \"d \\\"e\\\"\" f\\ g '' ", &w, &n) == 0 &&
	          n == 5 && strcmp(w[0].text, "a") == 0 &&
	          strcmp(w[1].text, "b c") == 0 &&
	          strcmp(w[2].text, "d \"e\"") == 0 &&
	          strcmp(w[3].text, "f g") == 0 && strcmp(w[4].text, "") == 0 &&
	          w[1].rawn == 5 && strncmp(w[1].raw, "'b c'", 5) == 0,
	      "a line splits into words as the shell does");
	build_split_free(w, n);
	CHECK(build_split(" \t ", &w, &n) == 0 && n == 0, "a blank line has none");
	build_split_free(w, n);
	CHECK(build_split("'it''s' '' x", &w, &n) == 0 && n == 3 &&
	          strcmp(w[0].text, "it's") == 0 && strcmp(w[1].text, "") == 0,
	      "two quotes inside quotes are one, as in hermit");
	build_split_free(w, n);
}

static int loads(const struct ttome *t, const char *line, const char *want) {
	struct lword *w;
	int n, at;
	if (build_split(line, &w, &n) < 0)
		return 0;
	int mode = build_mode_of(t, w, n, &at);
	build_free(&b);
	int rc = build_load(t, mode, &b, w, n, at);
	build_split_free(w, n);
	shape(t, mode);
	return rc == 0 && is(s.cmd, want);
}

static void test_load(void) {
	CHECK(loads(sudo, "-u root id", "sudo -u root id") &&
	          build_marked(&b, piece(sudo, "-u")),
	      "a flag and its value are loaded");
	CHECK(loads(sudo, "--user=root id -a", "sudo -u root id -a"),
	      "a long name with = and the words of the command");
	CHECK(loads(sudo, "-uroot -E vim /etc/hosts",
	            "sudo -u root -E vim /etc/hosts"),
	      "a value glued to a short flag");
	CHECK(loads(sudo, "-iE", "sudo -i -E <command>"), "short flags together");
	CHECK(loads(sudo, "--chdir=/tmp ls", "sudo --chdir=/tmp ls") &&
	          loads(sudo, "--chdir /tmp ls", "sudo --chdir=/tmp ls"),
	      "a value after = in the pattern");
	CHECK(loads(sudo, "-x --weird='a b' id", "sudo id -x --weird='a b'"),
	      "what is not known goes to the end as written");
	CHECK(loads(sudo, "-u root -- -weird", "sudo -u root -weird"),
	      "-- ends the flags");
	CHECK(
	    loads(ssh, "-L 8080:localhost:80 web", "ssh -L 8080:localhost:80 web"),
	    "a value is split along the literals of the flag");
	CHECK(loads(ssh, "-vL8080:h:80 web uptime -p",
	            "ssh -v -L 8080:h:80 web 'uptime -p'"),
	      "the last hole takes the rest of the line");
	CHECK(loads(ssh, "", "ssh <destination>"), "an empty line loads nothing");
	CHECK(loads(sudo, "-u <user> <command>", "sudo -u <user> <command>") &&
	          build_marked(&b, piece(sudo, "-u")) && b.nvals == 0,
	      "a mark is an empty hole");
	CHECK(loads(keygen, "-l -f key -E md5", "ssh-keygen -l -E md5 -f key"),
	      "a mode is chosen by its word, and its holes filled");
	CHECK(loads(keygen, "-v -l -f k", "ssh-keygen -l -v -f k"),
	      "the flags written in a mode mark its groups");
	CHECK(loads(keygen, "-f -x -l", "ssh-keygen -l -f -x"),
	      "a mode after the argument of a flag");
	CHECK(loads(sudo, "-u root -l", "sudo -l -u root"),
	      "a mode after a flag and its value");
	CHECK(loads(sudo, "-u root ls -l", "sudo -u root ls -l"),
	      "a word after the command is not a mode of the tome");
}

static struct ttome *load(const char *text, size_t n, int troff) {
	struct ttome_error err;
	struct ttome *t =
	    troff ? ttome_troff(text, n, &err) : ttome_parse(text, n, &err);
	if (!t)
		printf("# %d: %s\n", err.line, err.msg);
	return t;
}

int main(void) {
	ssh = load(ssh_text, sizeof(ssh_text) - 1, 0);
	keygen = load(keygen_text, sizeof(keygen_text) - 1, 0);
	config = load(config_text, sizeof(config_text) - 1, 0);
	cp = load(cp_page, sizeof(cp_page) - 1, 1);
	sudo = load(sudo_text, sizeof(sudo_text) - 1, 0);
	if (!ssh || !keygen || !config || !cp || !sudo)
		return 1;
	test_usage();
	test_mode();
	test_task();
	test_block();
	test_troff();
	test_values();
	test_split();
	test_load();
	shape_free(&s);
	build_free(&b);
	ttome_free(sudo);
	ttome_free(ssh);
	ttome_free(keygen);
	ttome_free(config);
	ttome_free(cp);
	return test_summary();
}
