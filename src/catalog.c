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
		if (!c->v[i].section && strcmp(c->v[i].name, name) == 0)
			return i;
	for (int i = 0; i < c->n; i++)
		if (!c->v[i].section && cat_loose(c->v[i].name, name))
			return i;
	return -1;
}

int cat_page(const struct catalog *c, const char *name, const char *section) {
	for (int i = 0; i < c->n; i++)
		if (c->v[i].section && strcmp(c->v[i].name, name) == 0 &&
		    (!section || !*section ||
		     strncmp(c->v[i].section, section, strlen(section)) == 0))
			return i;
	return -1;
}

int cat_path(const struct catalog *c, const char *path) {
	for (int i = 0; i < c->n; i++)
		for (int k = 0; k < c->v[i].npaths; k++)
			if (strcmp(c->v[i].paths[k], path) == 0)
				return i;
	return -1;
}

int cat_file(const struct catalog *c, const char *base) {
	for (int i = 0; i < c->n; i++) {
		for (int k = 0; k < c->v[i].npaths; k++) {
			const char *p = c->v[i].paths[k];
			const char *slash = strrchr(p, '/');
			if (strcmp(slash ? slash + 1 : p, base) == 0)
				return i;
		}
	}
	return -1;
}

static const struct cat_piece *cat_type_of(const struct catalog *c, int entry,
                                           const char *type) {
	for (int i = 0; i < c->np; i++)
		if (c->p[i].entry == entry && c->p[i].kind == TTOME_TYPE &&
		    strcmp(c->p[i].head, type) == 0)
			return &c->p[i];
	return NULL;
}

const struct cat_piece *cat_type(const struct catalog *c, const char *tome,
                                 const char *type) {
	const char *name = tome;
	for (int depth = 0; name && depth < 8; depth++) {
		int i = cat_find(c, name);
		if (i < 0)
			return NULL;
		const struct cat_piece *p = cat_type_of(c, i, type);
		if (p)
			return p;
		name = c->v[i].with ? c->v[i].with : c->v[i].parent;
	}
	return NULL;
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
		if (f == CAT_SHELF && (e->parent || e->section))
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
