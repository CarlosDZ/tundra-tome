#ifndef TOME_PAGE_H
#define TOME_PAGE_H

#include <tundra/tome.h>

#include "build.h"
#include "catalog.h"

#define PAGE_INDENT 2
#define PAGE_GUTTER 2
#define PAGE_LIST_MIN 20
#define PAGE_REL_MAX 32

enum row_kind {
	ROW_SHELF,
	ROW_TOME,
	ROW_FLAG,
	ROW_SUB,
	ROW_MODE,
	ROW_GROUP,
	ROW_ITEM,
	ROW_SECTION,
	ROW_NOTE
};

enum page_group { GROUP_FILES, GROUP_ENV, GROUP_EXIT, GROUP_SIGNALS, GROUPS };

struct row {
	enum row_kind kind;
	int ref;
	int up;
	int open;
	int mark;
	int line;
};

struct span {
	int col, len, link;
};

struct line {
	int row;
	int sub;
	int indent;
	int hang;
	char *text;
	struct span *spans;
	int nspans;
};

struct openset {
	int *v;
	int n, cap;
};

struct page {
	const struct catalog *cat;
	const struct ttome *t;
	int mode;
	int width, list_width, rel_width;
	const char *up;
	struct line *usage;
	int nusage;
	char **links;
	int nlinks;
	char **rel;
	int nrel;
	struct row *rows;
	int nrows;
	struct line *lines;
	int nlines;
	struct shape shape;
	int oom;
};

int row_key(enum row_kind kind, int ref);
int openset_has(const struct openset *o, int key);
int openset_set(struct openset *o, int key, int on);
int openset_copy(struct openset *dst, const struct openset *src);
void openset_free(struct openset *o);

int page_build(struct page *pg, const struct catalog *cat,
               const struct ttome *t, int mode, const struct openset *open,
               int width, const struct build *b);
int page_build_text(struct page *pg, const struct catalog *cat,
                    const struct ttome *t, const struct openset *open,
                    int width);
void page_free(struct page *pg);
int page_expands(const struct page *pg, int row);
int page_find(const struct page *pg, const char *anchor);
int page_piece_key(const struct page *pg, int piece);
const char *page_row_name(const struct page *pg, int row);
const char *page_up(const struct ttome *t, int mode);

#endif
