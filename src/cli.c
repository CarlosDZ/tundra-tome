#include <ctype.h>
#include <string.h>

#include "cli.h"

static enum cli_prog cli_prog_of(const char *argv0) {
	const char *slash = argv0 ? strrchr(argv0, '/') : NULL;
	const char *base = slash ? slash + 1 : argv0 ? argv0 : "";
	if (strcmp(base, "man") == 0)
		return PROG_MAN;
	if (strcmp(base, "apropos") == 0)
		return PROG_APROPOS;
	if (strcmp(base, "whatis") == 0)
		return PROG_WHATIS;
	return PROG_TOME;
}

static int cli_section(const char *s) {
	if (!isdigit((unsigned char)s[0]) && strcmp(s, "n") != 0 &&
	    strcmp(s, "l") != 0)
		return 0;
	if (strlen(s) > 8)
		return 0;
	for (const char *p = s; *p; p++)
		if (!isalnum((unsigned char)*p))
			return 0;
	return 1;
}

enum cli_mode cli_parse(int argc, char **argv, struct cli *c) {
	c->prog = cli_prog_of(argc > 0 ? argv[0] : NULL);
	c->names = argv + argc;
	c->nnames = 0;
	c->section = NULL;
	c->line = NULL;
	if (argc == 2 && strcmp(argv[1], "--version") == 0)
		return CLI_VERSION;
	if (c->prog == PROG_TOME && argc >= 2 && strcmp(argv[1], "--line") == 0) {
		if (argc != 3 || !argv[2][strspn(argv[2], " \t\n")])
			return CLI_USAGE;
		c->line = argv[2];
		return CLI_LINE;
	}
	if (argc == 2 &&
	    (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0))
		return CLI_HELP;
	enum cli_mode mode = c->prog == PROG_APROPOS  ? CLI_APROPOS
	                     : c->prog == PROG_WHATIS ? CLI_WHATIS
	                                              : CLI_TOME;
	int i = 1;
	if (c->prog == PROG_MAN && i < argc &&
	    (strcmp(argv[i], "-k") == 0 || strcmp(argv[i], "-f") == 0)) {
		mode = argv[i][1] == 'k' ? CLI_APROPOS : CLI_WHATIS;
		i++;
	}
	if (i < argc && strcmp(argv[i], "--") == 0)
		i++;
	else if (i < argc && argv[i][0] == '-')
		return CLI_USAGE;
	for (int j = i; j < argc; j++)
		if (argv[j][0] == '\0')
			return CLI_USAGE;
	if (mode == CLI_TOME && c->prog == PROG_MAN && argc - i >= 2 &&
	    cli_section(argv[i]))
		c->section = argv[i++];
	c->names = argv + i;
	c->nnames = argc - i;
	if (mode != CLI_TOME)
		return c->nnames ? mode : CLI_USAGE;
	return c->nnames ? CLI_TOME : CLI_LIBRARY;
}

void cli_usage(FILE *f, enum cli_prog prog) {
	switch (prog) {
	case PROG_TOME:
		fprintf(f, "usage: tome [name [subcommand...]]\n"
		           "       tome file\n"
		           "       tome --line command\n"
		           "       tome --version\n");
		break;
	case PROG_MAN:
		fprintf(f, "usage: man [section] name [subcommand...]\n"
		           "       man -k word...\n"
		           "       man -f name...\n");
		break;
	case PROG_APROPOS:
		fprintf(f, "usage: apropos word...\n");
		break;
	case PROG_WHATIS:
		fprintf(f, "usage: whatis name...\n");
		break;
	}
}
