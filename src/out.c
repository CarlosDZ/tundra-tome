#include "out.h"

#include <stdlib.h>
#include <string.h>

#include "page.h"
#include "search.h"
#include "text.h"

#define OUT_PASSES 16
#define OUT_NAME_COL 20

static void out_indent(FILE *f, int n) {
	for (int i = 0; i < n; i++)
		fputc(' ', f);
}

int out_page(FILE *f, const struct catalog *cat, const struct ttome *t,
             int width) {
	struct openset open = {0};
	struct page pg = {0};
	int rc = 0;
	for (int pass = 0; pass < OUT_PASSES; pass++) {
		if (page_build_text(&pg, cat, t, &open, width) < 0) {
			rc = -1;
			break;
		}
		int added = 0;
		for (int r = 0; r < pg.nrows; r++)
			if (!pg.rows[r].open && page_expands(&pg, r)) {
				if (openset_set(&open, row_key(pg.rows[r].kind, pg.rows[r].ref),
				                1) < 0)
					rc = -1;
				added++;
			}
		if (!added || rc < 0)
			break;
	}
	if (rc == 0) {
		fputs(t->name ? t->name : "", f);
		if (t->section)
			fprintf(f, "(%s)", t->section);
		if (t->brief)
			fprintf(f, " - %s", t->brief);
		fputs("\n\n", f);
		for (int i = 0; i < pg.nusage; i++) {
			out_indent(f, PAGE_GUTTER + pg.usage[i].hang);
			fprintf(f, "%s\n", pg.usage[i].text);
		}
		if (pg.nusage)
			fputc('\n', f);
		for (int i = 0; i < pg.nlines; i++) {
			const struct line *l = &pg.lines[i];
			const struct row *r = &pg.rows[l->row];
			if (i && !l->sub && r->up < 0 &&
			    (r->kind == ROW_GROUP || r->kind == ROW_SECTION ||
			     r->kind == ROW_NOTE))
				fputc('\n', f);
			out_indent(f, PAGE_GUTTER + l->indent * PAGE_INDENT + l->hang);
			fprintf(f, "%s\n", l->text);
		}
		if (pg.nrel) {
			fputs("\nRelated:", f);
			for (int i = 0; i < pg.nrel; i++)
				fprintf(f, "%s %s", i ? "," : "", pg.rel[i]);
			fputc('\n', f);
		}
	}
	page_free(&pg);
	openset_free(&open);
	return rc;
}

int out_library(FILE *f, const struct catalog *cat) {
	int *ids = malloc((size_t)(cat->n ? cat->n : 1) * sizeof(*ids));
	if (!ids)
		return -1;
	for (int s = 0; s < CAT_SHELVES; s++) {
		int n = cat_list(cat, CAT_SHELF, cat_shelf_names[s], ids, cat->n);
		if (!n)
			continue;
		fprintf(f, "%s\n", cat_shelf_titles[s]);
		for (int i = 0; i < n; i++) {
			const struct cat_entry *e = &cat->v[ids[i]];
			fprintf(f, "  %s", e->name);
			if (e->brief)
				fprintf(f, " - %s", e->brief);
			fputc('\n', f);
		}
	}
	free(ids);
	return 0;
}

static void out_entry(FILE *f, const struct cat_entry *e) {
	int n = fprintf(f, "%s (%s)", e->name, e->section ? e->section : "tome");
	out_indent(f, n < OUT_NAME_COL ? OUT_NAME_COL - n : 0);
	fprintf(f, " - %s\n", e->brief ? e->brief : "");
}

struct scored {
	int entry, rank, score;
};

static int out_cmp(const void *a, const void *b) {
	const struct scored *x = a, *y = b;
	if (x->rank != y->rank)
		return x->rank - y->rank;
	if (x->score != y->score)
		return y->score - x->score;
	return x->entry - y->entry;
}

int out_apropos(FILE *f, const struct catalog *cat, char *const *words, int n) {
	struct buf q = {0};
	for (int i = 0; i < n; i++) {
		if (i)
			buf_addc(&q, ' ');
		buf_adds(&q, words[i]);
	}
	struct query query;
	search_query(&query, q.s ? q.s : "");
	buf_free(&q);
	struct scored *v = malloc((size_t)(cat->n ? cat->n : 1) * sizeof(*v));
	if (!v)
		return -1;
	int found = 0;
	for (int i = 0; i < cat->n; i++) {
		int s = search_score(&query, cat->v[i].name, NULL, cat->v[i].brief);
		if (s > 0)
			v[found++] = (struct scored){i, cat->v[i].section ? 1 : 0, s};
	}
	if (found)
		qsort(v, (size_t)found, sizeof(*v), out_cmp);
	for (int i = 0; i < found; i++)
		out_entry(f, &cat->v[v[i].entry]);
	free(v);
	return found;
}

int out_whatis(FILE *f, const struct catalog *cat, const char *name) {
	int found = 0;
	for (int i = 0; i < cat->n; i++)
		if (strcmp(cat->v[i].name, name) == 0) {
			out_entry(f, &cat->v[i]);
			found++;
		}
	return found;
}
