#include "cli.c"
#include "test.h"

static struct cli c;

static enum cli_mode parse(char **argv) {
	int argc = 0;
	while (argv[argc])
		argc++;
	return cli_parse(argc, argv, &c);
}

int main(void) {
	char *none[] = {"tome", NULL};
	CHECK(parse(none) == CLI_LIBRARY && c.nnames == 0,
	      "no arguments opens the library");

	char *version[] = {"tome", "--version", NULL};
	CHECK(parse(version) == CLI_VERSION, "--version");
	char *help[] = {"tome", "-h", NULL};
	CHECK(parse(help) == CLI_HELP, "-h");
	char *longhelp[] = {"tome", "--help", NULL};
	CHECK(parse(longhelp) == CLI_HELP, "--help");

	char *one[] = {"tome", "ssh", NULL};
	CHECK(parse(one) == CLI_TOME && c.nnames == 1 &&
	          strcmp(c.names[0], "ssh") == 0,
	      "a name opens its tome");
	char *sub[] = {"tome", "git", "commit", NULL};
	CHECK(parse(sub) == CLI_TOME && c.nnames == 2 && c.names == sub + 1,
	      "a name and its subcommand");
	char *file[] = {"tome", "/etc/passwd", NULL};
	CHECK(parse(file) == CLI_TOME && c.nnames == 1 &&
	          strcmp(c.names[0], "/etc/passwd") == 0,
	      "a file is a name too");

	char *dash[] = {"tome", "--", "-weird", NULL};
	CHECK(parse(dash) == CLI_TOME && strcmp(c.names[0], "-weird") == 0,
	      "-- ends the options");
	char *onlydash[] = {"tome", "--", NULL};
	CHECK(parse(onlydash) == CLI_LIBRARY, "-- alone opens the library");

	char *unknown[] = {"tome", "-x", NULL};
	CHECK(parse(unknown) == CLI_USAGE, "an unknown option is usage");
	char *empty[] = {"tome", "", NULL};
	CHECK(parse(empty) == CLI_USAGE, "an empty name too");
	char *late[] = {"tome", "--version", "x", NULL};
	CHECK(parse(late) == CLI_USAGE, "--version takes nothing after it");

	char *man[] = {"/usr/bin/man", "ls", NULL};
	CHECK(parse(man) == CLI_TOME && c.prog == PROG_MAN && !c.section &&
	          strcmp(c.names[0], "ls") == 0,
	      "man opens a page");
	char *man5[] = {"man", "5", "passwd", NULL};
	CHECK(parse(man5) == CLI_TOME && c.section && strcmp(c.section, "5") == 0 &&
	          c.nnames == 1 && strcmp(c.names[0], "passwd") == 0,
	      "man takes a section first");
	char *man3p[] = {"man", "3p", "printf", NULL};
	CHECK(parse(man3p) == CLI_TOME && strcmp(c.section, "3p") == 0,
	      "a section can have a suffix");
	char *man1[] = {"man", "1", NULL};
	CHECK(parse(man1) == CLI_TOME && !c.section && strcmp(c.names[0], "1") == 0,
	      "a lone number is a name");
	char *mank[] = {"man", "-k", "disk", "usage", NULL};
	CHECK(parse(mank) == CLI_APROPOS && c.nnames == 2, "man -k searches");
	char *manf[] = {"man", "-f", "ls", NULL};
	CHECK(parse(manf) == CLI_WHATIS && c.nnames == 1, "man -f is whatis");
	char *mankempty[] = {"man", "-k", NULL};
	CHECK(parse(mankempty) == CLI_USAGE, "man -k needs a word");
	char *apropos[] = {"apropos", "disk", NULL};
	CHECK(parse(apropos) == CLI_APROPOS && c.prog == PROG_APROPOS,
	      "apropos searches");
	char *aproposnone[] = {"apropos", NULL};
	CHECK(parse(aproposnone) == CLI_USAGE, "apropos needs a word");
	char *whatis[] = {"whatis", "ls", "du", NULL};
	CHECK(parse(whatis) == CLI_WHATIS && c.nnames == 2, "whatis names");
	char *tomek[] = {"tome", "-k", "disk", NULL};
	CHECK(parse(tomek) == CLI_USAGE, "-k belongs to man");
	char *line[] = {"tome", "--line", "sudo -u root id", NULL};
	CHECK(parse(line) == CLI_LINE && strcmp(c.line, "sudo -u root id") == 0,
	      "--line takes a command line");
	char *lineblank[] = {"tome", "--line", " \t", NULL};
	CHECK(parse(lineblank) == CLI_USAGE, "a blank line is usage");
	char *linemore[] = {"tome", "--line", "a", "b", NULL};
	CHECK(parse(linemore) == CLI_USAGE, "--line takes one argument");
	char *manline[] = {"man", "--line", "ls", NULL};
	CHECK(parse(manline) == CLI_USAGE, "--line belongs to tome");
	char *mannone[] = {"man", NULL};
	CHECK(parse(mannone) == CLI_LIBRARY, "man alone opens the library");

	return test_summary();
}
