#ifndef TOME_TUI_H
#define TOME_TUI_H

#include "core.h"

struct tui_ops {
	void *ctx;
	struct ttome *(*load)(void *ctx, const struct target *want);
	int (*values)(void *ctx, const struct vreq *r, char ***v, int *n);
	char *(*current)(void *ctx, const char *cmd);
	int (*run)(void *ctx, const char *cmd);
};

enum tui_end { TUI_QUIT, TUI_SEND, TUI_ERROR };

void tui_open(struct core *c, const struct tui_ops *ops, enum core_act a);
void tui_serve(struct core *c, const struct tui_ops *ops);
enum tui_end tui_run(struct core *c, const struct tui_ops *ops, int ascii,
                     char **out);

#endif
