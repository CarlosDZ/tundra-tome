#ifndef TOME_CATALOG_H
#define TOME_CATALOG_H

#define CAT_SHELVES 9

struct cat_entry {
	const char *name;
	const char *brief;
	const char *shelf;
	const char *parent;
	const char *with;
};

struct catalog {
	const struct cat_entry *v;
	int n;
};

enum cat_field { CAT_SHELF, CAT_PARENT, CAT_WITH };

extern const char *const cat_shelf_names[CAT_SHELVES];
extern const char *const cat_shelf_titles[CAT_SHELVES];

int cat_find(const struct catalog *c, const char *name);
int cat_list(const struct catalog *c, enum cat_field f, const char *value,
             int *out, int max);
const char *cat_root(const struct catalog *c, const char *name);

#endif
