#ifndef TOME_BUILD_H
#define TOME_BUILD_H

#include <stddef.h>
#include <tundra/tome.h>

#include "text.h"

#define BUILD_KEY(owner, tok) (((owner) + 1) << 16 | (tok))
#define BUILD_OWNER(key) (((key) >> 16) - 1)
#define BUILD_TOK(key) ((key) & 0xffff)

struct hval {
	int key;
	char *s;
};

struct build {
	int task;
	int note;
	int *marks;
	int nmarks, capmarks;
	struct hval *vals;
	int nvals, capvals;
	char *rest;
};

struct lword {
	char *text;
	const char *raw;
	size_t rawn;
};

struct hole {
	int key;
	const char *name;
	const char *type;
	int required;
	int many;
	size_t col, len;
};

struct shape {
	char *text;
	struct hole *holes;
	int nholes;
	char *cmd;
	int missing;
	int block;
};

void build_init(struct build *b);
void build_free(struct build *b);
int build_copy(struct build *dst, const struct build *src);
void build_clear(struct build *b);
int build_marked(const struct build *b, int piece);
int build_mark(struct build *b, int piece, int on);
const char *build_get(const struct build *b, int key);
int build_set(struct build *b, int key, const char *s, size_t n);
int build_task(struct build *b, const struct ttome *t, int piece);
const struct ttome_pattern *build_base(const struct ttome *t, int mode,
                                       const struct build *b);
int build_inline(const struct ttome *t, int mode, const struct build *b,
                 int piece);
int build_shape(const struct ttome *t, int mode, const struct build *b,
                struct shape *s);
void shape_free(struct shape *s);
int build_split(const char *line, struct lword **out, int *n);
void build_split_free(struct lword *w, int n);
int build_mode_of(const struct ttome *t, const struct lword *w, int n,
                  int *at);
int build_load(const struct ttome *t, int mode, struct build *b,
               const struct lword *w, int n, int skip);
int shape_find(const struct shape *s, int key);
int build_first_hole(const struct shape *s, const struct ttome *t, int mode,
                     const struct build *b, int piece);
int build_valid(const char *type, const char *values, const char *v);
void build_quote(struct buf *out, const char *v, size_t n);

#endif
