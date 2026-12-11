#include "catalog.h"

#include <string.h>

const char *const cat_shelf_names[CAT_SHELVES] = {
    "network",  "files",       "text",    "packages", "system",
    "security", "development", "desktop", "tundra",
};

const char *const cat_shelf_titles[CAT_SHELVES] = {
    "Network",  "Files",       "Text",    "Packages", "System",
    "Security", "Development", "Desktop", "Tundra",
};

static int cat_loose(const char *a, const char *b) {
	for (; *a && *b; a++, b++)
		if (*a != *b && !((*a == ' ' || *a == '-') && (*b == ' ' || *b == '-')))
			return 0;
	return *a == *b;
}

int cat_find(const struct catalog *c, const char *name) {
	for (int i = 0; i < c->n; i++)
		if (strcmp(c->v[i].name, name) == 0)
			return i;
	for (int i = 0; i < c->n; i++)
		if (cat_loose(c->v[i].name, name))
			return i;
	return -1;
}

int cat_list(const struct catalog *c, enum cat_field f, const char *value,
             int *out, int max) {
	int n = 0;
	for (int i = 0; i < c->n && n < max; i++) {
		const struct cat_entry *e = &c->v[i];
		const char *v = f == CAT_SHELF    ? e->shelf
		                : f == CAT_PARENT ? e->parent
		                                  : e->with;
		if (!v || strcmp(v, value) != 0)
			continue;
		if (f == CAT_SHELF && e->parent)
			continue;
		out[n++] = i;
	}
	return n;
}

const char *cat_root(const struct catalog *c, const char *name) {
	const char *r = name;
	for (int depth = 0; depth < 8; depth++) {
		int i = cat_find(c, r);
		if (i < 0 || !c->v[i].with)
			break;
		r = c->v[i].with;
	}
	return r;
}
