#ifndef TOME_INDEX_H
#define TOME_INDEX_H

#include <stddef.h>

#include "catalog.h"

#define INDEX_DIRS 2

struct index_conf {
	const char *tomes[INDEX_DIRS];
	const char *manpath;
	const char *cache;
};

struct index {
	struct catalog cat;
	struct cat_entry *v;
	int n, cap;
	struct cat_piece *p;
	int np, capp;
	char **files;
	struct ttome **tomes;
	int ntomes, captomes;
	char **strs;
	int nstrs, capstrs;
	int changed;
	int oom;
};

int index_load(struct index *ix, const struct index_conf *conf);
void index_free(struct index *ix);
const char *index_file(const struct index *ix, int entry);
int index_conf_default(struct index_conf *conf, char *cache, size_t size);

#endif
