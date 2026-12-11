#include "text.h"

#include <stdlib.h>
#include <string.h>

#include "width.h"

void buf_add(struct buf *b, const char *s, size_t n) {
	if (b->oom)
		return;
	if (b->n + n + 1 > b->cap) {
		size_t cap = b->cap ? b->cap : 64;
		while (cap < b->n + n + 1)
			cap *= 2;
		char *v = realloc(b->s, cap);
		if (!v) {
			b->oom = 1;
			return;
		}
		b->s = v;
		b->cap = cap;
	}
	memcpy(b->s + b->n, s, n);
	b->n += n;
	b->s[b->n] = '\0';
}

void buf_adds(struct buf *b, const char *s) { buf_add(b, s, strlen(s)); }

void buf_addc(struct buf *b, char c) { buf_add(b, &c, 1); }

char *buf_take(struct buf *b) {
	if (!b->oom && !b->s)
		buf_add(b, "", 0);
	char *s = b->oom ? NULL : b->s;
	if (b->oom)
		free(b->s);
	b->s = NULL;
	b->n = b->cap = 0;
	b->oom = 0;
	return s;
}

void buf_free(struct buf *b) {
	free(b->s);
	b->s = NULL;
	b->n = b->cap = 0;
	b->oom = 0;
}

size_t utf8_encode(uint32_t cp, char *out) {
	if (cp < 0x80) {
		out[0] = (char)cp;
		return 1;
	}
	if (cp < 0x800) {
		out[0] = (char)(0xC0 | cp >> 6);
		out[1] = (char)(0x80 | (cp & 0x3F));
		return 2;
	}
	if (cp < 0x10000) {
		out[0] = (char)(0xE0 | cp >> 12);
		out[1] = (char)(0x80 | (cp >> 6 & 0x3F));
		out[2] = (char)(0x80 | (cp & 0x3F));
		return 3;
	}
	out[0] = (char)(0xF0 | cp >> 18);
	out[1] = (char)(0x80 | (cp >> 12 & 0x3F));
	out[2] = (char)(0x80 | (cp >> 6 & 0x3F));
	out[3] = (char)(0x80 | (cp & 0x3F));
	return 4;
}

size_t utf8_decode(const char *s, size_t n, uint32_t *cp) {
	const unsigned char *p = (const unsigned char *)s;
	if (n == 0)
		return 0;
	unsigned c = p[0];
	size_t len = c < 0x80       ? 1
	             : c >> 5 == 6  ? 2
	             : c >> 4 == 14 ? 3
	             : c >> 3 == 30 ? 4
	                            : 0;
	if (len == 0) {
		*cp = 0xFFFD;
		return 1;
	}
	if (len > n) {
		*cp = 0xFFFD;
		return n;
	}
	uint32_t v = len == 1   ? c
	             : len == 2 ? c & 0x1F
	             : len == 3 ? c & 0x0F
	                        : c & 7;
	for (size_t i = 1; i < len; i++) {
		if ((p[i] & 0xC0) != 0x80) {
			*cp = 0xFFFD;
			return i;
		}
		v = v << 6 | (p[i] & 0x3F);
	}
	if (v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF))
		v = 0xFFFD;
	*cp = v;
	return len;
}

int text_width(const char *s, size_t n) {
	int w = 0;
	for (size_t i = 0; i < n;) {
		uint32_t cp;
		i += utf8_decode(s + i, n - i, &cp);
		w += width_of(cp);
	}
	return w;
}

size_t text_fit(const char *s, size_t n, int cols) {
	int w = 0;
	size_t i = 0;
	while (i < n) {
		uint32_t cp;
		size_t l = utf8_decode(s + i, n - i, &cp);
		int cw = width_of(cp);
		if (w + cw > cols)
			break;
		w += cw;
		i += l;
	}
	return i;
}

void text_unhole(struct buf *out, const char *s) {
	int in = 0, skip = 0;
	for (; s && *s; s++) {
		if (*s == '<') {
			in = 1;
			skip = 0;
		} else if (*s == '>') {
			in = skip = 0;
		} else if (*s == ':' && in) {
			skip = 1;
		}
		if (!skip || *s == '>')
			buf_addc(out, *s);
	}
}
