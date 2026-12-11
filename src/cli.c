#include <string.h>

#include "cli.h"

enum cli_mode cli_parse(int argc, char **argv, struct cli *c) {
	c->names = argv + argc;
	c->nnames = 0;
	if (argc == 2 && strcmp(argv[1], "--version") == 0)
		return CLI_VERSION;
	if (argc == 2 &&
	    (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0))
		return CLI_HELP;
	int i = 1;
	if (i < argc && strcmp(argv[i], "--") == 0)
		i++;
	else if (i < argc && argv[i][0] == '-')
		return CLI_USAGE;
	for (int j = i; j < argc; j++)
		if (argv[j][0] == '\0')
			return CLI_USAGE;
	c->names = argv + i;
	c->nnames = argc - i;
	return c->nnames ? CLI_TOME : CLI_LIBRARY;
}

void cli_usage(FILE *f) {
	fprintf(f, "usage: tome [name [subcommand...]]\n"
	           "       tome file\n"
	           "       tome --version\n");
}
