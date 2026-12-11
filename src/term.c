#include "term.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define TERM_ENTER                                                             \
	"\x1b[?1049h\x1b[?25l\x1b[?1000h\x1b[?1006h\x1b[?2004h\x1b[>1u"
#define TERM_LEAVE                                                             \
	"\x1b[<u\x1b[?2004l\x1b[?1006l\x1b[?1000l\x1b[0m\x1b[?25h\x1b[?1049l"

int term_put(int fd, const char *s, size_t n) {
	while (n) {
		ssize_t w = write(fd, s, n);
		if (w < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		s += w;
		n -= (size_t)w;
	}
	return 0;
}

static int term_puts(const struct term *t, const char *s) {
	return term_put(t->out, s, strlen(s));
}

static int term_raw(struct term *t) {
	struct termios r = t->saved;
	r.c_iflag &= ~(tcflag_t)(BRKINT | ICRNL | INLCR | IGNCR | ISTRIP | IXON);
	r.c_lflag &= ~(tcflag_t)(ECHO | ICANON | ISIG | IEXTEN);
	r.c_cc[VMIN] = 1;
	r.c_cc[VTIME] = 0;
	if (tcsetattr(t->in, TCSADRAIN, &r) < 0) {
		perror("tcsetattr error");
		return -1;
	}
	t->raw = 1;
	term_forget(t);
	return term_puts(t, TERM_ENTER);
}

int term_open(struct term *t, int in, int out) {
	memset(t, 0, sizeof(*t));
	t->in = in;
	t->out = out;
	if (tcgetattr(in, &t->saved) < 0) {
		perror("tcgetattr error");
		return -1;
	}
	return term_raw(t);
}

int term_pause(struct term *t) {
	if (!t->raw)
		return 0;
	t->raw = 0;
	int rc = term_puts(t, TERM_LEAVE);
	if (tcsetattr(t->in, TCSADRAIN, &t->saved) < 0)
		rc = -1;
	return rc;
}

int term_resume(struct term *t) { return t->raw ? 0 : term_raw(t); }

void term_close(struct term *t) {
	term_pause(t);
	term_forget(t);
	buf_free(&t->keys);
}

void term_size(const struct term *t, int *w, int *h) {
	struct winsize ws;
	*w = 80;
	*h = 24;
	if (ioctl(t->out, TIOCGWINSZ, &ws) == 0) {
		if (ws.ws_col > 0)
			*w = ws.ws_col;
		if (ws.ws_row > 0)
			*h = ws.ws_row;
	}
}

void term_forget(struct term *t) {
	for (int y = 0; t->prev && y < t->ph; y++)
		free(t->prev[y]);
	free(t->prev);
	t->prev = NULL;
	t->pw = t->ph = 0;
}

int term_show(struct term *t, const struct frame *f) {
	if (!f->rows)
		return -1;
	struct buf b = {0};
	int full = !t->prev || t->pw != f->w || t->ph != f->h;
	buf_adds(&b, "\x1b[?25l");
	if (full)
		buf_adds(&b, "\x1b[0m\x1b[2J");
	for (int y = 0; y < f->h; y++) {
		if (!full && t->prev[y] && strcmp(t->prev[y], f->rows[y]) == 0)
			continue;
		char at[32];
		snprintf(at, sizeof(at), "\x1b[%d;1H", y + 1);
		buf_adds(&b, at);
		buf_adds(&b, f->rows[y]);
	}
	if (f->cursor) {
		char at[48];
		snprintf(at, sizeof(at), "\x1b[%d;%dH\x1b[5 q\x1b[?25h", f->cy + 1,
		         f->cx + 1);
		buf_adds(&b, at);
	}
	int rc = b.oom ? -1 : term_put(t->out, b.s, b.n);
	buf_free(&b);
	term_forget(t);
	t->prev = calloc((size_t)f->h, sizeof(*t->prev));
	if (!t->prev)
		return -1;
	t->pw = f->w;
	t->ph = f->h;
	for (int y = 0; y < f->h; y++)
		t->prev[y] = strdup(f->rows[y]);
	return rc;
}

int term_read(struct term *t, int ms) {
	struct pollfd p = {t->in, POLLIN, 0};
	struct timespec ts = {ms / 1000, (long)(ms % 1000) * 1000000};
	int r = ppoll(&p, 1, ms < 0 ? NULL : &ts, t->mask);
	if (r < 0)
		return errno == EINTR ? 0 : -1;
	if (r == 0)
		return 0;
	char chunk[4096];
	ssize_t n = read(t->in, chunk, sizeof(chunk));
	if (n < 0)
		return errno == EINTR || errno == EAGAIN ? 0 : -1;
	if (n == 0)
		return -1;
	buf_add(&t->keys, chunk, (size_t)n);
	return t->keys.oom ? -1 : 1;
}

void term_copy(struct buf *out, const char *s, size_t n) {
	static const char b64[] =
	    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	buf_adds(out, "\x1b]52;c;");
	for (size_t i = 0; i < n; i += 3) {
		unsigned v = (unsigned char)s[i] << 16;
		if (i + 1 < n)
			v |= (unsigned char)s[i + 1] << 8;
		if (i + 2 < n)
			v |= (unsigned char)s[i + 2];
		buf_addc(out, b64[v >> 18 & 63]);
		buf_addc(out, b64[v >> 12 & 63]);
		buf_addc(out, i + 1 < n ? b64[v >> 6 & 63] : '=');
		buf_addc(out, i + 2 < n ? b64[v & 63] : '=');
	}
	buf_adds(out, "\x1b\\");
}
