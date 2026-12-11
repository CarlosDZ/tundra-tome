#ifndef TOME_CLI_H
#define TOME_CLI_H

#include <stdio.h>

enum cli_mode {
	CLI_LIBRARY,
	CLI_TOME,
	CLI_LINE,
	CLI_APROPOS,
	CLI_WHATIS,
	CLI_VERSION,
	CLI_HELP,
	CLI_USAGE
};

enum cli_prog { PROG_TOME, PROG_MAN, PROG_APROPOS, PROG_WHATIS };

struct cli {
	enum cli_prog prog;
	char **names;
	int nnames;
	const char *section;
	const char *line;
};

enum cli_mode cli_parse(int argc, char **argv, struct cli *c);
void cli_usage(FILE *f, enum cli_prog prog);

#endif
