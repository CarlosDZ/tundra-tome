#include "core.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char core_hint_keys[] = "asdfghjklwertyuiopzxcvbnm";

void core_init(struct core *c, const struct catalog *cat, int w, int h) {
	memset(c, 0, sizeof(*c));
	c->cat = cat;
	c->w = w;
	c->h = h;
	c->mode = -1;
}

void core_free(struct core *c) {
	page_free(&c->pg);
	ttome_free(c->t);
	c->t = NULL;
	openset_free(&c->open);
	for (int i = 0; i < c->nplaces; i++)
		openset_free(&c->places[i].open);
	c->nplaces = 0;
}

int core_header(const struct core *c) {
	if (!c->t)
		return 3;
	return (c->pg.up ? 1 : 0) + 4 + (c->pg.nusage ? c->pg.nusage + 1 : 0);
}

int core_list_height(const struct core *c) {
	int lh = c->h - core_header(c);
	return lh > 1 ? lh : 1;
}

int core_rel_height(const struct core *c) {
	int rh = c->h - (c->pg.up ? 1 : 0) - 1;
	return rh > 1 ? rh : 1;
}

int core_row(const struct core *c) {
	return c->pg.nlines ? c->pg.lines[c->cur].row : -1;
}

static void core_scroll(struct core *c) {
	if (c->cur >= c->pg.nlines)
		c->cur = c->pg.nlines ? c->pg.nlines - 1 : 0;
	if (c->cur < 0)
		c->cur = 0;
	int lh = core_list_height(c);
	if (c->top > c->pg.nlines - lh)
		c->top = c->pg.nlines - lh;
	if (c->top < 0)
		c->top = 0;
	if (c->cur < c->top)
		c->top = c->cur;
	if (c->cur >= c->top + lh)
		c->top = c->cur - lh + 1;
	if (c->rcur >= c->pg.nrel)
		c->rcur = c->pg.nrel ? c->pg.nrel - 1 : 0;
	if (c->rcur < 0)
		c->rcur = 0;
	int rh = core_rel_height(c);
	if (c->rcur < c->rtop)
		c->rtop = c->rcur;
	if (c->rcur >= c->rtop + rh)
		c->rtop = c->rcur - rh + 1;
	if (c->focus == FOCUS_RELATED && !c->pg.nrel)
		c->focus = FOCUS_LIST;
}

static void core_cursor_key(const struct core *c, int *key, int *sub) {
	int row = core_row(c);
	*key = row >= 0 ? row_key(c->pg.rows[row].kind, c->pg.rows[row].ref) : -1;
	*sub = row >= 0 ? c->pg.lines[c->cur].sub : 0;
}

static int core_find_row(const struct core *c, int key) {
	for (int r = 0; r < c->pg.nrows; r++)
		if (row_key(c->pg.rows[r].kind, c->pg.rows[r].ref) == key)
			return r;
	return -1;
}

static void core_cursor_set(struct core *c, int key, int sub) {
	int r = key >= 0 ? core_find_row(c, key) : -1;
	if (r < 0)
		return;
	int line = c->pg.rows[r].line;
	while (sub > 0 && line + 1 < c->pg.nlines &&
	       c->pg.lines[line + 1].row == r) {
		line++;
		sub--;
	}
	c->cur = line;
}

static void core_rebuild(struct core *c) {
	int key, sub;
	core_cursor_key(c, &key, &sub);
	if (page_build(&c->pg, c->cat, c->t, c->mode, &c->open, c->w) < 0)
		c->oom = 1;
	core_cursor_set(c, key, sub);
	core_scroll(c);
}

void core_resize(struct core *c, int w, int h) {
	c->w = w > 1 ? w : 1;
	c->h = h > 1 ? h : 1;
	c->hinting = 0;
	if (c->shown)
		core_rebuild(c);
}

static int core_same(const struct target *a, const struct target *b) {
	return strcmp(a->name, b->name) == 0 &&
	       strcmp(a->section, b->section) == 0 && strcmp(a->mode, b->mode) == 0;
}

static void core_save_place(struct core *c) {
	if (!c->shown)
		return;
	int i = 0;
	while (i < c->nplaces && !core_same(&c->places[i].at, &c->at))
		i++;
	struct place p;
	if (i < c->nplaces) {
		p = c->places[i];
	} else {
		memset(&p, 0, sizeof(p));
		if (c->nplaces == CORE_PLACES) {
			openset_free(&c->places[CORE_PLACES - 1].open);
			c->nplaces--;
		}
		i = c->nplaces++;
	}
	memmove(&c->places[1], &c->places[0], (size_t)i * sizeof(*c->places));
	p.at = c->at;
	p.at.anchor[0] = '\0';
	core_cursor_key(c, &p.key, &p.sub);
	p.top = c->top;
	if (openset_copy(&p.open, &c->open) < 0)
		c->oom = 1;
	c->places[0] = p;
}

static void core_push(struct core *c) {
	if (!c->shown)
		return;
	if (c->nhist == CORE_HIST) {
		memmove(&c->hist[0], &c->hist[1], (CORE_HIST - 1) * sizeof(*c->hist));
		c->nhist--;
	}
	c->hist[c->nhist] = c->at;
	c->hist[c->nhist].anchor[0] = '\0';
	c->nhist++;
}

static int core_row_named(const struct core *c, const char *name) {
	for (int r = 0; r < c->pg.nrows; r++) {
		const char *n = page_row_name(&c->pg, r);
		if (n && strcmp(n, name) == 0)
			return r;
	}
	return -1;
}

static void core_enter(struct core *c) {
	c->shown = 1;
	c->focus = FOCUS_LIST;
	c->hinting = 0;
	c->count = 0;
	c->cur = c->top = c->rcur = c->rtop = 0;
	c->mode = -1;
	for (int i = 0; c->t && c->at.mode[0] && i < c->t->npieces; i++)
		if (c->t->pieces[i].kind == TTOME_MODE &&
		    strcmp(c->t->pieces[i].head, c->at.mode) == 0)
			c->mode = i;
	if (c->mode < 0)
		c->at.mode[0] = '\0';
	const struct place *p = NULL;
	for (int i = 0; i < c->nplaces && !p; i++)
		if (core_same(&c->places[i].at, &c->at))
			p = &c->places[i];
	c->open.n = 0;
	if (p && openset_copy(&c->open, &p->open) < 0)
		c->oom = 1;
	if (!c->t && c->from[0]) {
		int i = cat_find(c->cat, c->from);
		for (int s = 0; i >= 0 && c->cat->v[i].shelf && s < CAT_SHELVES; s++)
			if (strcmp(c->cat->v[i].shelf, cat_shelf_names[s]) == 0 &&
			    openset_set(&c->open, row_key(ROW_SHELF, s), 1) < 0)
				c->oom = 1;
	}
	if (page_build(&c->pg, c->cat, c->t, c->mode, &c->open, c->w) < 0)
		c->oom = 1;
	if (p) {
		core_cursor_set(c, p->key, p->sub);
		c->top = p->top;
	}
	if (c->from[0]) {
		int r = core_row_named(c, c->from);
		if (r >= 0)
			c->cur = c->pg.rows[r].line;
		c->from[0] = '\0';
	}
	core_scroll(c);
}

static void core_copy(char *dst, size_t size, const char *s, size_t n) {
	if (n >= size) {
		n = size - 1;
		while (n > 0 && ((unsigned char)s[n] & 0xc0) == 0x80)
			n--;
	}
	memcpy(dst, s, n);
	dst[n] = '\0';
}

static void core_to_library(struct core *c, int push) {
	core_save_place(c);
	if (push)
		core_push(c);
	ttome_free(c->t);
	c->t = NULL;
	memset(&c->at, 0, sizeof(c->at));
	core_enter(c);
}

void core_library(struct core *c) { core_to_library(c, 1); }

static void core_switch(struct core *c, const struct target *to) {
	core_save_place(c);
	core_push(c);
	c->at = *to;
	core_enter(c);
}

static void core_anchor(struct core *c, const char *anchor) {
	int key = page_find(&c->pg, anchor);
	if (key < 0)
		return;
	if ((key >> 24) == ROW_ITEM) {
		enum ttome_piece_kind k = c->t->pieces[key & 0xffffff].kind;
		int g = k == TTOME_FILE   ? GROUP_FILES
		        : k == TTOME_ENV  ? GROUP_ENV
		        : k == TTOME_EXIT ? GROUP_EXIT
		                          : GROUP_SIGNALS;
		if (openset_set(&c->open, row_key(ROW_GROUP, g), 1) < 0)
			c->oom = 1;
	}
	if (openset_set(&c->open, key, 1) < 0)
		c->oom = 1;
	if (page_build(&c->pg, c->cat, c->t, c->mode, &c->open, c->w) < 0)
		c->oom = 1;
	core_cursor_set(c, key, 0);
	c->top = c->cur;
	core_scroll(c);
}

enum core_act core_open(struct core *c, const char *link) {
	struct target t;
	memset(&t, 0, sizeof(t));
	size_t n = strlen(link);
	const char *hash = strchr(link, '#');
	const char *paren = n > 2 && link[n - 1] == ')' ? strrchr(link, '(') : NULL;
	if (paren && paren > link && paren + 2 < link + n &&
	    (isdigit((unsigned char)paren[1]) || paren[1] == 'n' ||
	     paren[1] == 'l')) {
		core_copy(t.name, sizeof(t.name), link, (size_t)(paren - link));
		core_copy(t.section, sizeof(t.section), paren + 1,
		          n - (size_t)(paren - link) - 2);
	} else if (hash) {
		core_copy(t.name, sizeof(t.name), link, (size_t)(hash - link));
		core_copy(t.anchor, sizeof(t.anchor), hash + 1, strlen(hash + 1));
		if (!t.name[0])
			memcpy(t.name, c->at.name, sizeof(t.name));
	} else {
		core_copy(t.name, sizeof(t.name), link, n);
	}
	if (!t.name[0])
		return CORE_NONE;
	if (c->t && t.anchor[0] && strcmp(t.name, c->at.name) == 0) {
		core_anchor(c, t.anchor);
		return CORE_NONE;
	}
	c->want = t;
	return CORE_OPEN;
}

int core_show(struct core *c, struct ttome *t) {
	if (!t) {
		core_fail(c, "no page");
		return -1;
	}
	core_save_place(c);
	if (!c->back)
		core_push(c);
	ttome_free(c->t);
	c->t = t;
	char anchor[sizeof(c->want.anchor)];
	memcpy(anchor, c->want.anchor, sizeof(anchor));
	c->at = c->want;
	c->at.anchor[0] = '\0';
	if (!t->troff && t->name)
		snprintf(c->at.name, sizeof(c->at.name), "%s", t->name);
	core_enter(c);
	if (anchor[0])
		core_anchor(c, anchor);
	c->back = 0;
	c->msg[0] = '\0';
	return c->oom ? -1 : 0;
}

void core_fail(struct core *c, const char *msg) {
	core_copy(c->msg, sizeof(c->msg), msg, strlen(msg));
	c->back = 0;
	c->from[0] = '\0';
}

static enum core_act core_up(struct core *c) {
	if (!c->t)
		return CORE_NONE;
	if (c->mode >= 0) {
		struct target to = c->at;
		snprintf(c->from, sizeof(c->from), "%s", c->at.mode);
		to.mode[0] = '\0';
		core_switch(c, &to);
		return CORE_NONE;
	}
	const char *up = c->t->troff    ? NULL
	                 : c->t->parent ? c->t->parent
	                                : c->t->with;
	snprintf(c->from, sizeof(c->from), "%s", c->t->name ? c->t->name : "");
	if (!up) {
		core_to_library(c, 1);
		return CORE_NONE;
	}
	memset(&c->want, 0, sizeof(c->want));
	snprintf(c->want.name, sizeof(c->want.name), "%s", up);
	return CORE_OPEN;
}

static enum core_act core_back(struct core *c) {
	if (!c->nhist) {
		snprintf(c->msg, sizeof(c->msg), "no previous page");
		return CORE_NONE;
	}
	struct target to = c->hist[--c->nhist];
	if (!to.name[0]) {
		core_to_library(c, 0);
		return CORE_NONE;
	}
	if (c->t && strcmp(to.name, c->at.name) == 0 &&
	    strcmp(to.section, c->at.section) == 0) {
		core_save_place(c);
		c->at = to;
		core_enter(c);
		return CORE_NONE;
	}
	c->want = to;
	c->back = 1;
	return CORE_OPEN;
}

static void core_move(struct core *c, int n) {
	if (c->focus == FOCUS_RELATED)
		c->rcur += n;
	else
		c->cur += n;
	core_scroll(c);
}

static void core_set_open(struct core *c, int row, int on) {
	const struct row *r = &c->pg.rows[row];
	int key = row_key(r->kind, r->ref);
	if (openset_set(&c->open, key, on) < 0) {
		c->oom = 1;
		return;
	}
	c->cur = r->line;
	core_rebuild(c);
	core_cursor_set(c, key, 0);
	core_scroll(c);
}

static enum core_act core_want_name(struct core *c, const char *name) {
	memset(&c->want, 0, sizeof(c->want));
	snprintf(c->want.name, sizeof(c->want.name), "%s", name);
	return CORE_OPEN;
}

static enum core_act core_right(struct core *c) {
	if (c->focus == FOCUS_RELATED)
		return c->pg.nrel ? core_open(c, c->pg.rel[c->rcur]) : CORE_NONE;
	int row = core_row(c);
	if (row < 0)
		return CORE_NONE;
	const struct row *r = &c->pg.rows[row];
	switch (r->kind) {
	case ROW_TOME:
	case ROW_SUB:
		return core_want_name(c, page_row_name(&c->pg, row));
	case ROW_MODE: {
		struct target to = c->at;
		snprintf(to.mode, sizeof(to.mode), "%s", page_row_name(&c->pg, row));
		core_switch(c, &to);
		return CORE_NONE;
	}
	case ROW_FLAG:
	case ROW_ITEM:
		if (!r->open && page_expands(&c->pg, row))
			core_set_open(c, row, 1);
		return CORE_NONE;
	case ROW_SHELF:
	case ROW_GROUP:
	case ROW_SECTION:
		if (!r->open) {
			core_set_open(c, row, 1);
		} else if (c->cur + 1 < c->pg.nlines &&
		           (c->pg.lines[c->cur + 1].row == row ||
		            c->pg.rows[c->pg.lines[c->cur + 1].row].up == row)) {
			c->cur++;
			core_scroll(c);
		}
		return CORE_NONE;
	}
	return CORE_NONE;
}

static enum core_act core_left(struct core *c) {
	int row = c->focus == FOCUS_LIST ? core_row(c) : -1;
	if (row >= 0 && c->pg.rows[row].open) {
		core_set_open(c, row, 0);
		return CORE_NONE;
	}
	if (row >= 0 && c->pg.rows[row].up >= 0) {
		core_set_open(c, c->pg.rows[row].up, 0);
		return CORE_NONE;
	}
	return core_up(c);
}

static void core_hint_add(struct core *c, enum hint_kind kind, int ref,
                          int line, int col) {
	if (c->nhints == CORE_HINTS)
		return;
	struct hint *h = &c->hints[c->nhints++];
	h->kind = kind;
	h->ref = ref;
	h->line = line;
	h->col = col;
}

static void core_hints(struct core *c) {
	c->nhints = 0;
	if (c->t && c->pg.up)
		core_hint_add(c, HINT_UP, 0, -1, 0);
	int end = c->top + core_list_height(c);
	for (int i = c->top; i < end && i < c->pg.nlines; i++)
		for (int k = 0; k < c->pg.lines[i].nspans; k++)
			core_hint_add(c, HINT_LINK, c->pg.lines[i].spans[k].link, i,
			              c->pg.lines[i].spans[k].col);
	end = c->rtop + core_rel_height(c);
	for (int i = c->rtop; i < end && i < c->pg.nrel; i++)
		core_hint_add(c, HINT_REL, i, i, 0);
	if (!c->nhints) {
		snprintf(c->msg, sizeof(c->msg), "no links");
		return;
	}
	int keys = (int)sizeof(core_hint_keys) - 1;
	for (int i = 0; i < c->nhints; i++) {
		char *l = c->hints[i].label;
		if (c->nhints <= keys) {
			l[0] = core_hint_keys[i];
			l[1] = '\0';
		} else {
			l[0] = core_hint_keys[i / keys];
			l[1] = core_hint_keys[i % keys];
			l[2] = '\0';
		}
	}
	c->hinting = 1;
	c->ntyped = 0;
}

static enum core_act core_follow(struct core *c, const struct hint *h) {
	switch (h->kind) {
	case HINT_UP:
		return core_up(c);
	case HINT_LINK:
		return core_open(c, c->pg.links[h->ref]);
	case HINT_REL:
		return core_open(c, c->pg.rel[h->ref]);
	}
	return CORE_NONE;
}

static enum core_act core_hint_key(struct core *c, const struct key *k) {
	if (!k->mods && k->code == 'q') {
		c->hinting = 0;
		return CORE_QUIT;
	}
	if (k->mods || k->code >= 128 || !islower((int)k->code) || c->ntyped == 2) {
		c->hinting = 0;
		return CORE_NONE;
	}
	c->typed[c->ntyped++] = (char)k->code;
	c->typed[c->ntyped] = '\0';
	int matches = 0, hit = -1;
	for (int i = 0; i < c->nhints; i++) {
		if (strncmp(c->hints[i].label, c->typed, (size_t)c->ntyped) != 0)
			continue;
		matches++;
		if (strlen(c->hints[i].label) == (size_t)c->ntyped)
			hit = i;
	}
	if (!matches || hit >= 0)
		c->hinting = 0;
	return hit >= 0 ? core_follow(c, &c->hints[hit]) : CORE_NONE;
}

enum core_act core_key(struct core *c, const struct key *k) {
	if (!c->shown)
		return k->code == 'q' && !k->mods ? CORE_QUIT : CORE_NONE;
	c->msg[0] = '\0';
	if (c->hinting)
		return core_hint_key(c, k);
	if (!k->mods && k->code >= '0' && k->code <= '9' &&
	    (k->code != '0' || c->count)) {
		c->count = c->count * 10 + (int)(k->code - '0');
		if (c->count > CORE_COUNT_MAX)
			c->count = CORE_COUNT_MAX;
		return CORE_NONE;
	}
	int n = c->count ? c->count : 1;
	c->count = 0;
	if (k->mods == MOD_CTRL && k->code == 'o')
		return core_back(c);
	if (k->mods & ~(unsigned)MOD_SHIFT)
		return CORE_NONE;
	switch (k->code) {
	case 'q':
		return CORE_QUIT;
	case 'j':
	case KEY_DOWN:
		core_move(c, n);
		return CORE_NONE;
	case 'k':
	case KEY_UP:
		core_move(c, -n);
		return CORE_NONE;
	case 'l':
	case KEY_RIGHT:
		return core_right(c);
	case 'h':
	case KEY_LEFT:
		return core_left(c);
	case KEY_TAB:
		if (c->pg.nrel)
			c->focus = c->focus == FOCUS_LIST ? FOCUS_RELATED : FOCUS_LIST;
		return CORE_NONE;
	case 'f':
		core_hints(c);
		return CORE_NONE;
	}
	return CORE_NONE;
}
