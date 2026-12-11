#ifndef TOME_SEARCH_H
#define TOME_SEARCH_H

#include <stddef.h>

#define SEARCH_WORDS 8
#define SEARCH_WLEN 32
#define SEARCH_SYNS 48

struct sword {
	char word[SEARCH_WLEN];
	char stem[SEARCH_WLEN];
	const char *syns[SEARCH_SYNS];
	int nsyns;
	int open;
};

struct query {
	struct sword w[SEARCH_WORDS];
	int n;
};

void search_stem(const char *word, char *out, size_t size);
void search_query(struct query *q, const char *s);
int search_score(const struct query *q, const char *title, const char *keys,
                 const char *brief);
int search_typo(const char *a, const char *b, int max);

#endif
