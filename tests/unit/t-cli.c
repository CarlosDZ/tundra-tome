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

	return test_summary();
}
