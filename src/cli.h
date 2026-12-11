#ifndef TOME_CLI_H
#define TOME_CLI_H

#include <stdio.h>

enum cli_mode { CLI_LIBRARY, CLI_TOME, CLI_VERSION, CLI_HELP, CLI_USAGE };

struct cli {
	char **names;
	int nnames;
};

enum cli_mode cli_parse(int argc, char **argv, struct cli *c);
void cli_usage(FILE *f);

#endif
