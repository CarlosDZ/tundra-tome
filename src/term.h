#ifndef TOME_TERM_H
#define TOME_TERM_H

#include <signal.h>
#include <stddef.h>
#include <termios.h>

#include "draw.h"
#include "text.h"

struct term {
	int in, out;
	int raw;
	struct termios saved;
	char **prev;
	int pw, ph;
	struct buf keys;
	const sigset_t *mask;
};

int term_open(struct term *t, int in, int out);
void term_close(struct term *t);
int term_pause(struct term *t);
int term_resume(struct term *t);
void term_size(const struct term *t, int *w, int *h);
int term_show(struct term *t, const struct frame *f);
void term_forget(struct term *t);
int term_read(struct term *t, int ms);
int term_put(int fd, const char *s, size_t n);
void term_copy(struct buf *out, const char *s, size_t n);

#endif
