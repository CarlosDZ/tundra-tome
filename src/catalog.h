#ifndef TOME_CATALOG_H
#define TOME_CATALOG_H

#include <tundra/tome.h>

#define CAT_SHELVES 9

struct cat_entry {
	const char *name;
	const char *brief;
	const char *shelf;
	const char *parent;
	const char *with;
	const char *section;
	const char *const *paths;
	int npaths;
};

struct cat_piece {
	int entry;
	enum ttome_piece_kind kind;
	const char *head;
	const char *brief;
	const char *keys;
	const char *text;
	const char *values;
	const char *run;
};

struct catalog {
	const struct cat_entry *v;
	int n;
	const struct cat_piece *p;
	int np;
};

enum cat_field { CAT_SHELF, CAT_PARENT, CAT_WITH };

extern const char *const cat_shelf_names[CAT_SHELVES];
extern const char *const cat_shelf_titles[CAT_SHELVES];

int cat_find(const struct catalog *c, const char *name);
int cat_list(const struct catalog *c, enum cat_field f, const char *value,
             int *out, int max);
const char *cat_root(const struct catalog *c, const char *name);
int cat_page(const struct catalog *c, const char *name, const char *section);
int cat_path(const struct catalog *c, const char *path);
int cat_file(const struct catalog *c, const char *base);
const struct cat_piece *cat_type(const struct catalog *c, const char *tome,
                                 const char *type);

#endif
