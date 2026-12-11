#ifndef TOME_DRAW_H
#define TOME_DRAW_H

#include <stddef.h>

#include "core.h"

enum { A_BOLD = 1, A_DIM = 2, A_REV = 4, A_UNDER = 8 };

enum { FG_DEFAULT, FG_RED, FG_GREEN, FG_YELLOW, FG_BLUE, FG_MAGENTA, FG_CYAN };

struct cell {
	char ch[5];
	unsigned char attr;
	unsigned char fg;
	unsigned char cont;
};

struct zone {
	int y, x0, x1;
	enum zone_kind kind;
	int ref;
};

struct frame {
	int w, h;
	struct cell *cells;
	char **rows;
	int cx, cy, cursor;
	struct zone *zones;
	int nzones, cap;
	int oom;
};

int draw(const struct core *c, int ascii, struct frame *f);
void frame_free(struct frame *f);
int frame_text(const struct frame *f, int y, char *out, size_t size);
const struct zone *frame_zone(const struct frame *f, int x, int y);

#endif
