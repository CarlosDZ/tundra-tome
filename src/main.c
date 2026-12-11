#include <stdio.h>

#include "cli.h"

int main(int argc, char **argv) {
	struct cli c;
	switch (cli_parse(argc, argv, &c)) {
	case CLI_VERSION:
		printf("tundra-tome %s\n", TUNDRA_TOME_VERSION);
		return 0;
	case CLI_HELP:
		cli_usage(stdout);
		return 0;
	case CLI_USAGE:
		cli_usage(stderr);
		return 2;
	case CLI_LIBRARY:
	case CLI_TOME:
		break;
	}
	fprintf(stderr, "tome: no tomes yet\n");
	return 1;
}
