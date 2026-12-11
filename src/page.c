#include "page.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "text.h"

static const char *const page_group_titles[GROUPS] = {"Files", "Environment",
                                                      "Exit status", "Signals"};

int row_key(enum row_kind kind, int ref) {
	return (int)kind << 24 | (ref & 0xffffff);
}

int openset_has(const struct openset *o, int key) {
	for (int i = 0; i < o->n; i++)
		if (o->v[i] == key)
			return 1;
	return 0;
}

int openset_set(struct openset *o, int key, int on) {
	for (int i = 0; i < o->n; i++) {
		if (o->v[i] != key)
			continue;
		if (!on)
			o->v[i] = o->v[--o->n];
		return 0;
	}
	if (!on)
		return 0;
	if (o->n == o->cap) {
		int cap = o->cap ? o->cap * 2 : 8;
		int *v = realloc(o->v, (size_t)cap * sizeof(*v));
		if (!v)
			return -1;
		o->v = v;
		o->cap = cap;
	}
	o->v[o->n++] = key;
	return 0;
}

int openset_copy(struct openset *dst, const struct openset *src) {
	dst->n = 0;
	for (int i = 0; i < src->n; i++)
		if (openset_set(dst, src->v[i], 1) < 0)
			return -1;
	return 0;
}

void openset_free(struct openset *o) {
	free(o->v);
	o->v = NULL;
	o->n = o->cap = 0;
}

static void *page_push(struct page *pg, void *v, int n, size_t size) {
	if (n != 0 && (n < 8 || (n & (n - 1)) != 0))
		return v;
	size_t cap = n ? (size_t)n * 2 : 8;
	void *nv = realloc(v, cap * size);
	if (!nv)
		pg->oom = 1;
	return nv;
}

static int page_add_string(struct page *pg, char ***v, int *n, char *s) {
	if (!s) {
		pg->oom = 1;
		return -1;
	}
	char **nv = page_push(pg, *v, *n, sizeof(**v));
	if (!nv) {
		free(s);
		return -1;
	}
	*v = nv;
	nv[(*n)++] = s;
	return *n - 1;
}

static int page_add_row(struct page *pg, enum row_kind kind, int ref, int up,
                        const struct openset *open) {
	struct row *v = page_push(pg, pg->rows, pg->nrows, sizeof(*v));
	if (!v)
		return -1;
	pg->rows = v;
	struct row *r = &v[pg->nrows];
	r->kind = kind;
	r->ref = ref;
	r->up = up;
	r->open = openset_has(open, row_key(kind, ref));
	r->mark = 0;
	r->line = -1;
	return pg->nrows++;
}

struct page_at {
	int row, sub, indent, hang, hard, usage;
};

static void page_add_line(struct page *pg, const struct page_at *at, int hang,
                          char *text, struct span *spans, int nspans) {
	struct line **arr = at->usage ? &pg->usage : &pg->lines;
	int *n = at->usage ? &pg->nusage : &pg->nlines;
	struct line *v = text ? page_push(pg, *arr, *n, sizeof(*v)) : NULL;
	if (!v) {
		pg->oom = 1;
		free(text);
		free(spans);
		return;
	}
	*arr = v;
	struct line *l = &v[(*n)++];
	l->row = at->row;
	l->sub = at->sub;
	l->indent = at->indent;
	l->hang = hang;
	l->text = text;
	l->spans = spans;
	l->nspans = nspans;
}

static void page_pattern(struct buf *b, const struct ttome_pattern *p) {
	for (int i = 0; i < p->ntoks; i++) {
		const struct ttome_tok *k = &p->toks[i];
		switch (k->kind) {
		case TTOME_LIT:
			buf_adds(b, k->text);
			break;
		case TTOME_HOLE:
			buf_addc(b, '<');
			buf_adds(b, k->text);
			buf_addc(b, '>');
			break;
		case TTOME_OPEN:
			buf_addc(b, '[');
			break;
		case TTOME_CLOSE:
			buf_addc(b, ']');
			break;
		case TTOME_REPEAT:
			buf_adds(b, "...");
			break;
		case TTOME_OPTIONS:
			buf_adds(b, "[options]");
			break;
		}
	}
}

static int page_namech(char c) {
	return isalnum((unsigned char)c) || c == '-' || c == '_';
}

static int page_names_word(const char *s, const char *word) {
	size_t n = strlen(word);
	for (const char *p = s; (p = strstr(p, word)); p++)
		if ((p == s || !page_namech(p[-1])) && !page_namech(p[n]))
			return 1;
	return 0;
}

static int page_in_mode(const struct page *pg, const struct ttome_piece *pc) {
	if (pg->mode < 0)
		return 1;
	const struct ttome_piece *m = &pg->t->pieces[pg->mode];
	if (!m->usage.src)
		return 1;
	struct buf b = {0};
	page_pattern(&b, &m->usage);
	int in = 0;
	for (int k = 0; b.s && k < pc->nnames && !in; k++)
		in = page_names_word(b.s, pc->names[k]);
	buf_free(&b);
	return in;
}

static void page_flag_head(struct buf *b, const struct ttome *t,
                           const struct ttome_piece *pc) {
	if (t->troff || !pc->nnames) {
		for (const char *c = pc->head; *c; c++) {
			if (*c == '\n')
				buf_adds(b, ", ");
			else
				buf_addc(b, *c);
		}
		return;
	}
	for (int k = 0; k < pc->nnames; k++) {
		if (k)
			buf_adds(b, ", ");
		buf_adds(b, pc->names[k]);
	}
	if (pc->arg.src) {
		if (pc->sep)
			buf_addc(b, ' ');
		page_pattern(b, &pc->arg);
	}
}

static void page_brief(struct buf *b, const char *brief) {
	if (brief && *brief) {
		buf_adds(b, " -- ");
		buf_adds(b, brief);
	}
}

const char *page_row_name(const struct page *pg, int row) {
	const struct row *r = &pg->rows[row];
	switch (r->kind) {
	case ROW_TOME:
	case ROW_SUB:
		return pg->cat->v[r->ref].name;
	case ROW_MODE:
		return pg->t->pieces[r->ref].head;
	default:
		return NULL;
	}
}

static char *page_head(const struct page *pg, const struct row *r) {
	struct buf b = {0};
	const struct ttome_piece *pc = pg->t && r->kind >= ROW_FLAG &&
	                                       r->kind != ROW_SUB &&
	                                       r->kind != ROW_GROUP
	                                   ? &pg->t->pieces[r->ref]
	                                   : NULL;
	switch (r->kind) {
	case ROW_SHELF:
		buf_adds(&b, cat_shelf_titles[r->ref]);
		break;
	case ROW_TOME:
		buf_adds(&b, pg->cat->v[r->ref].name);
		break;
	case ROW_SUB: {
		const struct cat_entry *e = &pg->cat->v[r->ref];
		const char *n = e->name;
		size_t pl = strlen(pg->t->name);
		if (strncmp(n, pg->t->name, pl) == 0 && n[pl] == ' ')
			n += pl + 1;
		buf_adds(&b, n);
		page_brief(&b, e->brief);
		break;
	}
	case ROW_FLAG:
		page_flag_head(&b, pg->t, pc);
		page_brief(&b, pc->brief);
		break;
	case ROW_MODE:
	case ROW_ITEM:
		buf_adds(&b, pc->head);
		page_brief(&b, pc->brief);
		break;
	case ROW_GROUP:
		buf_adds(&b, page_group_titles[r->ref]);
		break;
	case ROW_SECTION:
		buf_adds(&b, pc->head && *pc->head ? pc->head : "TEXT");
		break;
	case ROW_NOTE:
		buf_adds(&b, pc->head);
		break;
	}
	return buf_take(&b);
}

static void page_flatten(struct page *pg, const char *s, struct buf *out,
                         struct span **spans, int *nspans) {
	while (*s) {
		const char *a = strstr(s, "[[");
		const char *e = a ? strstr(a + 2, "]]") : NULL;
		if (!a || !e) {
			buf_adds(out, s);
			return;
		}
		buf_add(out, s, (size_t)(a - s));
		size_t tl = (size_t)(e - a - 2);
		char *target = malloc(tl + 1);
		if (target) {
			memcpy(target, a + 2, tl);
			target[tl] = '\0';
		}
		int link = page_add_string(pg, &pg->links, &pg->nlinks, target);
		struct span *v =
		    link >= 0 ? page_push(pg, *spans, *nspans, sizeof(*v)) : NULL;
		if (v) {
			*spans = v;
			v[*nspans].col = (int)out->n;
			v[*nspans].len = (int)tl;
			v[*nspans].link = link;
			(*nspans)++;
		}
		buf_add(out, a + 2, tl);
		s = e + 2;
	}
}

static void page_emit(struct page *pg, struct page_at *at, int hang,
                      const char *f, size_t from, size_t to,
                      const struct span *sp, int nsp) {
	while (to > from && f[to - 1] == ' ')
		to--;
	char *text = malloc(to - from + 1);
	if (!text) {
		pg->oom = 1;
		return;
	}
	memcpy(text, f + from, to - from);
	text[to - from] = '\0';
	struct span *spans = NULL;
	int n = 0;
	for (int k = 0; k < nsp; k++) {
		size_t a = (size_t)sp[k].col, b = a + (size_t)sp[k].len;
		if (b <= from || a >= to)
			continue;
		struct span *v = page_push(pg, spans, n, sizeof(*v));
		if (!v)
			break;
		spans = v;
		v[n].col = (int)((a > from ? a : from) - from);
		v[n].len = (int)((b < to ? b : to) - (a > from ? a : from));
		v[n].link = sp[k].link;
		n++;
	}
	page_add_line(pg, at, hang, text, spans, n);
	at->sub++;
}

static size_t page_one(const char *s, size_t n) {
	uint32_t cp;
	size_t l = utf8_decode(s, n, &cp);
	return l ? l : 1;
}

static void page_wrap_flat(struct page *pg, struct page_at *at, const char *f,
                           size_t n, const struct span *sp, int nsp) {
	int avail = pg->list_width - at->indent * PAGE_INDENT;
	int hang = at->hang <= avail / 2 ? at->hang : PAGE_INDENT;
	for (size_t i = 0; i <= n && !pg->oom;) {
		size_t end = i;
		while (end < n && f[end] != '\n')
			end++;
		size_t p = i;
		if (p == end)
			page_emit(pg, at, 0, f, p, p, sp, nsp);
		for (int first = 1; p < end && !pg->oom; first = 0) {
			if (!at->hard)
				while (p < end && f[p] == ' ')
					p++;
			if (p >= end)
				break;
			int width = avail - (first ? 0 : hang);
			if (width < 8)
				width = 8;
			size_t fit = p + text_fit(f + p, end - p, width);
			size_t cut = fit;
			if (fit >= end) {
				cut = end;
			} else if (!at->hard) {
				size_t space = fit;
				while (space > p && f[space] != ' ')
					space--;
				if (space > p)
					cut = space;
			}
			if (cut == p)
				cut = p + page_one(f + p, end - p);
			page_emit(pg, at, first ? 0 : hang, f, p, cut, sp, nsp);
			p = cut;
		}
		i = end + 1;
	}
}

static void page_wrap(struct page *pg, struct page_at *at, const char *s) {
	if (!s)
		return;
	struct buf flat = {0};
	struct span *sp = NULL;
	int nsp = 0;
	page_flatten(pg, s, &flat, &sp, &nsp);
	page_wrap_flat(pg, at, flat.s ? flat.s : "", flat.n, sp, nsp);
	if (flat.oom)
		pg->oom = 1;
	buf_free(&flat);
	free(sp);
}

static void page_usage(struct page *pg) {
	const struct shape *sh = &pg->shape;
	if (!sh->text || !*sh->text)
		return;
	struct span *sp =
	    sh->nholes ? malloc((size_t)sh->nholes * sizeof(*sp)) : NULL;
	if (sh->nholes && !sp) {
		pg->oom = 1;
		return;
	}
	for (int i = 0; i < sh->nholes; i++) {
		sp[i].col = (int)sh->holes[i].col;
		sp[i].len = (int)sh->holes[i].len;
		sp[i].link = -(i + 1);
	}
	struct page_at at = {-1, 0, 0, PAGE_INDENT, 0, 1};
	if (pg->t->name)
		at.hang = text_width(pg->t->name, strlen(pg->t->name)) + 1;
	page_wrap_flat(pg, &at, sh->text, strlen(sh->text), sp, sh->nholes);
	free(sp);
}

static void page_blocks(struct page *pg, struct page_at *at,
                        const struct ttome_block *b, int n) {
	int base = at->indent;
	for (int i = 0; i < n && !pg->oom; i++) {
		at->indent = base + b[i].depth;
		at->hard = b[i].kind == TTOME_PRE;
		if (b[i].kind == TTOME_ITEM) {
			page_wrap(pg, at, b[i].tag);
			at->indent++;
			if (!b[i].text || !*b[i].text)
				continue;
		}
		page_wrap(pg, at, b[i].text);
	}
	at->indent = base;
	at->hard = 0;
}

static void page_detail(struct page *pg, struct page_at *at) {
	const struct ttome_piece *pc = &pg->t->pieces[pg->rows[at->row].ref];
	at->indent++;
	at->hang = 0;
	if (pc->nblocks) {
		page_blocks(pg, at, pc->blocks, pc->nblocks);
		return;
	}
	page_wrap(pg, at, pc->text);
	for (int k = 0; k < pc->nexamples && !pg->oom; k++) {
		struct buf b = {0};
		buf_adds(&b, "$ ");
		buf_adds(&b, pc->examples[k]);
		char *s = buf_take(&b);
		if (!s) {
			pg->oom = 1;
			break;
		}
		page_wrap(pg, at, s);
		free(s);
	}
}

static int page_hang(const char *head) {
	const char *b = head ? strstr(head, " -- ") : NULL;
	return b ? text_width(head, (size_t)(b - head) + 4) : PAGE_INDENT;
}

static int page_same(const char *a, const char *b) {
	for (;;) {
		while (*a == ' ' || *a == '\n' || *a == '\t')
			a++;
		while (*b == ' ' || *b == '\n' || *b == '\t')
			b++;
		if (!*a || !*b)
			return !*a && !*b;
		if (*a++ != *b++)
			return 0;
	}
}

int page_expands(const struct page *pg, int row) {
	const struct row *r = &pg->rows[row];
	if (r->kind == ROW_SHELF || r->kind == ROW_GROUP || r->kind == ROW_SECTION)
		return 1;
	if (r->kind != ROW_FLAG && r->kind != ROW_ITEM && r->kind != ROW_NOTE)
		return 0;
	const struct ttome_piece *pc = &pg->t->pieces[r->ref];
	const char *only = pc->nblocks == 1 && pc->blocks[0].kind == TTOME_PARA
	                       ? pc->blocks[0].text
	                   : !pc->nblocks ? pc->text
	                                  : NULL;
	if (!pc->nexamples && pc->brief && only && page_same(only, pc->brief))
		return 0;
	return (pc->text && *pc->text) || pc->nexamples || pc->nblocks;
}

static int page_see_also(const struct ttome_piece *pc) {
	return pc->kind == TTOME_SECTION && pc->head &&
	       strcasecmp(pc->head, "SEE ALSO") == 0;
}

static void page_rel_add(struct page *pg, const char *s, size_t n) {
	for (int i = 0; i < pg->nrel; i++)
		if (strlen(pg->rel[i]) == n && memcmp(pg->rel[i], s, n) == 0)
			return;
	char *v = malloc(n + 1);
	if (v) {
		memcpy(v, s, n);
		v[n] = '\0';
	}
	page_add_string(pg, &pg->rel, &pg->nrel, v);
}

static int page_refch(char c) {
	return isalnum((unsigned char)c) || strchr("_.:+-", c);
}

static void page_refs(struct page *pg, const char *s) {
	if (!s)
		return;
	for (const char *p = s; *p; p++) {
		if (p[0] == '[' && p[1] == '[') {
			const char *e = strstr(p + 2, "]]");
			if (e) {
				page_rel_add(pg, p + 2, (size_t)(e - p - 2));
				p = e + 1;
			}
			continue;
		}
		if (*p != '(' || p == s || !page_refch(p[-1]))
			continue;
		const char *a = p;
		while (a > s && page_refch(a[-1]))
			a--;
		while (a < p && !isalnum((unsigned char)*a) && *a != '_')
			a++;
		const char *e = p + 1;
		if (!isdigit((unsigned char)*e) && *e != 'n' && *e != 'l')
			continue;
		while (isalnum((unsigned char)*e))
			e++;
		if (*e != ')' || a == p)
			continue;
		page_rel_add(pg, a, (size_t)(e + 1 - a));
	}
}

static void page_related(struct page *pg) {
	const struct ttome *t = pg->t;
	if (t->troff) {
		for (int i = 0; i < t->npieces; i++) {
			if (!page_see_also(&t->pieces[i]))
				continue;
			for (int b = 0; b < t->pieces[i].nblocks; b++) {
				page_refs(pg, t->pieces[i].blocks[b].tag);
				page_refs(pg, t->pieces[i].blocks[b].text);
			}
		}
		return;
	}
	if (!t->name)
		return;
	const char *root = cat_root(pg->cat, t->name);
	if (strcmp(root, t->name) != 0)
		page_rel_add(pg, root, strlen(root));
	int *ids = pg->cat->n ? malloc((size_t)pg->cat->n * sizeof(*ids)) : NULL;
	if (pg->cat->n && !ids) {
		pg->oom = 1;
		return;
	}
	int n = cat_list(pg->cat, CAT_WITH, root, ids, pg->cat->n);
	for (int i = 0; i < n; i++) {
		const char *name = pg->cat->v[ids[i]].name;
		if (strcmp(name, t->name) != 0)
			page_rel_add(pg, name, strlen(name));
	}
	free(ids);
}

static void page_widths(struct page *pg, int width, int column) {
	pg->width = width;
	pg->rel_width = 0;
	if (pg->nrel && column) {
		int rw = width / 3;
		if (rw > PAGE_REL_MAX)
			rw = PAGE_REL_MAX;
		if (width - rw - 2 < PAGE_LIST_MIN)
			rw = width - PAGE_LIST_MIN - 2;
		pg->rel_width = rw > 0 ? rw : 0;
	}
	pg->list_width = width - PAGE_GUTTER - pg->rel_width;
}

static int page_group_of(enum ttome_piece_kind k) {
	switch (k) {
	case TTOME_FILE:
		return GROUP_FILES;
	case TTOME_ENV:
		return GROUP_ENV;
	case TTOME_EXIT:
		return GROUP_EXIT;
	case TTOME_SIGNAL:
		return GROUP_SIGNALS;
	default:
		return -1;
	}
}

static void page_library_rows(struct page *pg, const struct openset *open) {
	int *ids = pg->cat->n ? malloc((size_t)pg->cat->n * sizeof(*ids)) : NULL;
	if (pg->cat->n && !ids) {
		pg->oom = 1;
		return;
	}
	for (int s = 0; s < CAT_SHELVES && !pg->oom; s++) {
		int n =
		    cat_list(pg->cat, CAT_SHELF, cat_shelf_names[s], ids, pg->cat->n);
		if (!n)
			continue;
		int r = page_add_row(pg, ROW_SHELF, s, -1, open);
		if (r < 0 || !pg->rows[r].open)
			continue;
		for (int i = 0; i < n; i++)
			page_add_row(pg, ROW_TOME, ids[i], r, open);
	}
	free(ids);
}

static void page_cover_rows(struct page *pg, const struct openset *open,
                            const struct build *b) {
	const struct ttome *t = pg->t;
	if (b->note >= 0 && b->note < t->npieces)
		page_add_row(pg, ROW_NOTE, b->note, -1, open);
	for (int i = 0; i < t->npieces; i++) {
		const struct ttome_piece *pc = &t->pieces[i];
		if ((pc->kind == TTOME_FLAG || pc->kind == TTOME_KEY) &&
		    page_in_mode(pg, pc))
			page_add_row(pg, ROW_FLAG, i, -1, open);
	}
	if (pg->mode >= 0)
		return;
	if (!t->troff && t->name) {
		int *ids =
		    pg->cat->n ? malloc((size_t)pg->cat->n * sizeof(*ids)) : NULL;
		int n =
		    ids ? cat_list(pg->cat, CAT_PARENT, t->name, ids, pg->cat->n) : 0;
		for (int i = 0; i < n; i++)
			page_add_row(pg, ROW_SUB, ids[i], -1, open);
		free(ids);
	}
	for (int i = 0; i < t->npieces; i++)
		if (t->pieces[i].kind == TTOME_MODE)
			page_add_row(pg, ROW_MODE, i, -1, open);
	for (int g = 0; g < GROUPS; g++) {
		int r = -1;
		for (int i = 0; i < t->npieces; i++) {
			if (page_group_of(t->pieces[i].kind) != g)
				continue;
			if (r < 0)
				r = page_add_row(pg, ROW_GROUP, g, -1, open);
			if (r >= 0 && pg->rows[r].open)
				page_add_row(pg, ROW_ITEM, i, r, open);
		}
	}
	for (int i = 0; i < t->npieces; i++) {
		const struct ttome_piece *pc = &t->pieces[i];
		if (pc->kind == TTOME_SECTION && pc->nblocks && !page_see_also(pc))
			page_add_row(pg, ROW_SECTION, i, -1, open);
	}
}

const char *page_up(const struct ttome *t, int mode) {
	if (!t)
		return NULL;
	if (mode >= 0)
		return t->name;
	if (!t->troff && t->parent)
		return t->parent;
	if (!t->troff && t->with)
		return t->with;
	return "library";
}

static int page_make(struct page *pg, const struct catalog *cat,
                     const struct ttome *t, int mode,
                     const struct openset *open, int width,
                     const struct build *b, int column) {
	page_free(pg);
	pg->cat = cat;
	pg->t = t;
	pg->mode = t ? mode : -1;
	pg->up = page_up(t, pg->mode);
	if (t)
		page_related(pg);
	page_widths(pg, width, column);
	if (t) {
		struct build none;
		build_init(&none);
		if (!b)
			b = &none;
		if (build_shape(t, pg->mode, b, &pg->shape) < 0)
			pg->oom = 1;
		else
			page_usage(pg);
		page_cover_rows(pg, open, b);
		for (int r = 0; r < pg->nrows; r++)
			pg->rows[r].mark = pg->rows[r].kind == ROW_FLAG &&
			                   build_marked(b, pg->rows[r].ref);
	} else {
		page_library_rows(pg, open);
	}
	for (int r = 0; r < pg->nrows && !pg->oom; r++) {
		struct row *row = &pg->rows[r];
		struct page_at at = {r, 0, row->up >= 0 ? 1 : 0, 0, 0, 0};
		char *head = page_head(pg, row);
		if (!head)
			pg->oom = 1;
		row->line = pg->nlines;
		at.hang = page_hang(head);
		page_wrap(pg, &at, head);
		free(head);
		if (row->open && t &&
		    (row->kind == ROW_FLAG || row->kind == ROW_ITEM ||
		     row->kind == ROW_SECTION || row->kind == ROW_NOTE))
			page_detail(pg, &at);
	}
	return pg->oom ? -1 : 0;
}

int page_build(struct page *pg, const struct catalog *cat,
               const struct ttome *t, int mode, const struct openset *open,
               int width, const struct build *b) {
	return page_make(pg, cat, t, mode, open, width, b, 1);
}

int page_build_text(struct page *pg, const struct catalog *cat,
                    const struct ttome *t, const struct openset *open,
                    int width) {
	return page_make(pg, cat, t, -1, open, width, NULL, 0);
}

void page_free(struct page *pg) {
	for (int i = 0; i < pg->nlines; i++) {
		free(pg->lines[i].text);
		free(pg->lines[i].spans);
	}
	for (int i = 0; i < pg->nlinks; i++)
		free(pg->links[i]);
	for (int i = 0; i < pg->nrel; i++)
		free(pg->rel[i]);
	for (int i = 0; i < pg->nusage; i++) {
		free(pg->usage[i].text);
		free(pg->usage[i].spans);
	}
	free(pg->lines);
	free(pg->links);
	free(pg->rel);
	free(pg->usage);
	free(pg->rows);
	shape_free(&pg->shape);
	memset(pg, 0, sizeof(*pg));
}

static int page_anchor_row(const struct page *pg, const struct ttome_piece *pc,
                           int i) {
	switch (pc->kind) {
	case TTOME_FLAG:
	case TTOME_KEY:
		return row_key(ROW_FLAG, i);
	case TTOME_MODE:
		return row_key(ROW_MODE, i);
	case TTOME_SECTION:
		return page_see_also(pc) ? -1 : row_key(ROW_SECTION, i);
	case TTOME_TASK:
	case TTOME_CONCEPT:
		return row_key(ROW_NOTE, i);
	default:
		return page_group_of(pc->kind) >= 0 ? row_key(ROW_ITEM, i) : -1;
	}
	(void)pg;
}

int page_piece_key(const struct page *pg, int piece) {
	if (!pg->t || piece < 0 || piece >= pg->t->npieces)
		return -1;
	return page_anchor_row(pg, &pg->t->pieces[piece], piece);
}

int page_find(const struct page *pg, const char *anchor) {
	const struct ttome *t = pg->t;
	if (!t || !anchor || !*anchor)
		return -1;
	for (int i = 0; i < t->npieces; i++) {
		const struct ttome_piece *pc = &t->pieces[i];
		int hit = pc->head && strcasecmp(pc->head, anchor) == 0;
		for (int k = 0; !hit && k < pc->nnames; k++)
			hit = strcmp(pc->names[k], anchor) == 0;
		if (hit)
			return page_anchor_row(pg, pc, i);
	}
	return -1;
}
