#include "core.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "search.h"

static const char core_hint_keys[] = "asdfghjklwertyuiopzxcvbnm";

void core_init(struct core *c, const struct catalog *cat, int w, int h) {
	memset(c, 0, sizeof(*c));
	c->cat = cat;
	c->w = w;
	c->h = h;
	c->mode = -1;
	c->msel = -1;
	c->hsel = -1;
	build_init(&c->build);
}

static void core_vals_free(struct core *c) {
	for (int i = 0; i < c->nvals; i++)
		free(c->vals[i]);
	free(c->vals);
	free(c->menu);
	c->vals = NULL;
	c->menu = NULL;
	c->nvals = c->nmenu = 0;
	c->msel = -1;
	c->vtype[0] = '\0';
	c->vdir[0] = '\0';
}

void core_free(struct core *c) {
	page_free(&c->pg);
	ttome_free(c->t);
	c->t = NULL;
	openset_free(&c->open);
	build_free(&c->build);
	for (int i = 0; i < c->nplaces; i++) {
		openset_free(&c->places[i].open);
		build_free(&c->places[i].build);
	}
	c->nplaces = 0;
	core_vals_free(c);
	buf_free(&c->query);
	free(c->out);
	free(c->cur_cmd);
	free(c->cur_out);
	c->out = c->cur_cmd = c->cur_out = NULL;
}

int core_header(const struct core *c) {
	if (!c->t)
		return 3;
	return (c->pg.up ? 1 : 0) + 4 + (c->pg.nusage ? c->pg.nusage + 1 : 0);
}

int core_list_height(const struct core *c) {
	int lh = c->h - core_header(c) - 1;
	return lh > 1 ? lh : 1;
}

int core_rel_height(const struct core *c) {
	int rh = c->h - 2;
	return rh > 1 ? rh : 1;
}

int core_row(const struct core *c) {
	return c->pg.nlines ? c->pg.lines[c->cur].row : -1;
}

int core_hole(const struct core *c) {
	if (c->input != INPUT_HOLE || !c->t)
		return -1;
	return shape_find(&c->pg.shape, c->hole_key);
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

static void core_page(struct core *c) {
	if (page_build(&c->pg, c->cat, c->t, c->mode, &c->open, c->w, &c->build) <
	    0)
		c->oom = 1;
}

static void core_rebuild(struct core *c) {
	int key, sub;
	core_cursor_key(c, &key, &sub);
	core_page(c);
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
		build_init(&p.build);
		if (c->nplaces == CORE_PLACES) {
			openset_free(&c->places[CORE_PLACES - 1].open);
			build_free(&c->places[CORE_PLACES - 1].build);
			c->nplaces--;
		}
		i = c->nplaces++;
	}
	memmove(&c->places[1], &c->places[0], (size_t)i * sizeof(*c->places));
	p.at = c->at;
	p.at.anchor[0] = '\0';
	core_cursor_key(c, &p.key, &p.sub);
	p.top = c->top;
	if (openset_copy(&p.open, &c->open) < 0 ||
	    build_copy(&p.build, &c->build) < 0)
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

static void core_copy(char *dst, size_t size, const char *s, size_t n) {
	if (n >= size) {
		n = size - 1;
		while (n > 0 && ((unsigned char)s[n] & 0xc0) == 0x80)
			n--;
	}
	memcpy(dst, s, n);
	dst[n] = '\0';
}

static void core_set_msg(struct core *c, const char *msg) {
	core_copy(c->msg, sizeof(c->msg), msg, strlen(msg));
}

static void core_current_check(struct core *c) {
	if (!c->t || !c->t->current.src || !c->pg.shape.text ||
	    strcmp(c->t->current.src, "libconf") == 0)
		return;
	struct buf cmd = {0};
	const struct ttome_pattern *p = &c->t->current;
	for (int i = 0; i < p->ntoks; i++) {
		const struct ttome_tok *k = &p->toks[i];
		if (k->kind == TTOME_LIT) {
			buf_adds(&cmd, k->text);
			continue;
		}
		if (k->kind != TTOME_HOLE)
			continue;
		const char *v = NULL;
		for (int h = 0; h < c->pg.shape.nholes && !v; h++)
			if (BUILD_OWNER(c->pg.shape.holes[h].key) == -1 &&
			    strcmp(c->pg.shape.holes[h].name, k->text) == 0)
				v = build_get(&c->build, c->pg.shape.holes[h].key);
		if (!v) {
			buf_free(&cmd);
			return;
		}
		build_quote(&cmd, v, strlen(v));
	}
	char *s = buf_take(&cmd);
	if (!s) {
		c->oom = 1;
		return;
	}
	if (c->cur_cmd && strcmp(c->cur_cmd, s) == 0) {
		free(s);
		return;
	}
	free(c->cur_cmd);
	free(c->cur_out);
	c->cur_cmd = s;
	c->cur_out = NULL;
	c->need_current = 1;
}

static void core_enter(struct core *c) {
	c->shown = 1;
	c->focus = FOCUS_LIST;
	c->input = INPUT_LIST;
	c->hinting = 0;
	c->count = 0;
	c->need_values = 0;
	c->cur = c->top = c->rcur = c->rtop = 0;
	c->mode = -1;
	core_vals_free(c);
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
	build_free(&c->build);
	if (p && (openset_copy(&c->open, &p->open) < 0 ||
	          build_copy(&c->build, &p->build) < 0))
		c->oom = 1;
	if (!c->t && c->from[0]) {
		int i = cat_find(c->cat, c->from);
		for (int s = 0; i >= 0 && c->cat->v[i].shelf && s < CAT_SHELVES; s++)
			if (strcmp(c->cat->v[i].shelf, cat_shelf_names[s]) == 0 &&
			    openset_set(&c->open, row_key(ROW_SHELF, s), 1) < 0)
				c->oom = 1;
	}
	core_page(c);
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
	if (!c->cur_cmd || !c->t || !c->t->current.src) {
		free(c->cur_cmd);
		free(c->cur_out);
		c->cur_cmd = c->cur_out = NULL;
	}
	core_current_check(c);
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

static const char *core_type_info(const struct core *c, const char *type,
                                  const char **values, const char **run) {
	*values = *run = NULL;
	for (int i = 0; c->t && i < c->t->npieces; i++) {
		const struct ttome_piece *pc = &c->t->pieces[i];
		if (pc->kind == TTOME_TYPE && strcmp(pc->head, type) == 0) {
			*values = pc->values;
			*run = pc->run;
			return type;
		}
	}
	const char *up =
	    c->t && !c->t->troff ? (c->t->with ? c->t->with : c->t->parent) : NULL;
	const struct cat_piece *p = up ? cat_type(c->cat, up, type) : NULL;
	if (p) {
		*values = p->values;
		*run = p->run;
	}
	return type;
}

int core_hole_ok(const struct core *c, int hole) {
	if (!c->t || hole < 0 || hole >= c->pg.shape.nholes)
		return 1;
	const struct hole *h = &c->pg.shape.holes[hole];
	const char *values, *run;
	core_type_info(c, h->type, &values, &run);
	return build_valid(h->type, run ? NULL : values,
	                   build_get(&c->build, h->key));
}

static int core_files(const char *type) {
	return strcmp(type, "file") == 0 || strcmp(type, "dir") == 0;
}

static void core_menu_filter(struct core *c) {
	free(c->menu);
	c->menu = NULL;
	c->nmenu = 0;
	c->msel = -1;
	int i = core_hole(c);
	if (i < 0 || !c->nvals)
		return;
	const char *v = build_get(&c->build, c->hole_key);
	size_t n = v ? strlen(v) : 0;
	int exact = core_files(c->pg.shape.holes[i].type);
	c->menu = malloc((size_t)c->nvals * sizeof(*c->menu));
	if (!c->menu) {
		c->oom = 1;
		return;
	}
	for (int k = 0; k < c->nvals; k++)
		if (exact ? strncmp(c->vals[k], v ? v : "", n) == 0
		          : strncasecmp(c->vals[k], v ? v : "", n) == 0)
			c->menu[c->nmenu++] = k;
}

static size_t core_dir_len(const char *v) {
	const char *slash = v ? strrchr(v, '/') : NULL;
	return slash ? (size_t)(slash - v) + 1 : 0;
}

static void core_vals_set(struct core *c, const char *type, char *const *v,
                          int n) {
	core_vals_free(c);
	c->vals = n ? calloc((size_t)n, sizeof(*c->vals)) : NULL;
	if (n && !c->vals) {
		c->oom = 1;
		return;
	}
	for (int i = 0; i < n; i++) {
		c->vals[i] = strdup(v[i]);
		if (!c->vals[i]) {
			c->oom = 1;
			break;
		}
		c->nvals++;
	}
	core_copy(c->vtype, sizeof(c->vtype), type, strlen(type));
}

static void core_menu_load(struct core *c) {
	int i = core_hole(c);
	if (i < 0)
		return;
	const char *type = c->pg.shape.holes[i].type;
	const char *v = build_get(&c->build, c->hole_key);
	const char *values, *run;
	core_type_info(c, type, &values, &run);
	if (values && !run) {
		char *list[64] = {0};
		int n = 0;
		char word[CORE_NAME];
		for (const char *p = values; *p && n < 64;) {
			while (*p == ' ' || *p == '\t')
				p++;
			const char *e = p;
			while (*e && *e != ' ' && *e != '\t')
				e++;
			if (e > p) {
				core_copy(word, sizeof(word), p, (size_t)(e - p));
				list[n] = strdup(word);
				if (!list[n])
					break;
				n++;
			}
			p = e;
		}
		core_vals_set(c, type, list, n);
		for (int k = 0; k < n; k++)
			free(list[k]);
		core_menu_filter(c);
		return;
	}
	int builtin = core_files(type) || strcmp(type, "user") == 0 ||
	              strcmp(type, "host") == 0;
	if (!run && !builtin) {
		core_vals_free(c);
		return;
	}
	size_t dl = core_files(type) ? core_dir_len(v) : 0;
	if (strcmp(c->vtype, type) == 0 &&
	    (!core_files(type) ||
	     (strlen(c->vdir) == dl && strncmp(c->vdir, v ? v : "", dl) == 0))) {
		core_menu_filter(c);
		return;
	}
	core_vals_free(c);
	c->need_values = 1;
	core_copy(c->vreq.type, sizeof(c->vreq.type), type, strlen(type));
	c->vreq.run = run;
	core_copy(c->vreq.prefix, sizeof(c->vreq.prefix), v ? v : "",
	          v ? strlen(v) : 0);
}

void core_values(struct core *c, char *const *v, int n) {
	c->need_values = 0;
	core_vals_set(c, c->vreq.type, v, n);
	size_t dl = core_dir_len(c->vreq.prefix);
	core_copy(c->vdir, sizeof(c->vdir), c->vreq.prefix, dl);
	core_menu_filter(c);
}

static void core_hole_enter(struct core *c, int i) {
	if (!c->t || i < 0 || i >= c->pg.shape.nholes)
		return;
	c->input = INPUT_HOLE;
	c->focus = FOCUS_LIST;
	c->hole_key = c->pg.shape.holes[i].key;
	const char *v = build_get(&c->build, c->hole_key);
	c->hpos = v ? strlen(v) : 0;
	if (strcmp(c->vtype, c->pg.shape.holes[i].type) != 0)
		core_vals_free(c);
	core_menu_load(c);
}

static void core_hole_leave(struct core *c) {
	c->input = INPUT_LIST;
	c->msel = -1;
	core_current_check(c);
}

static void core_reveal(struct core *c, int key) {
	int kind = key >> 24, piece = key & 0xffffff;
	if (kind == ROW_NOTE) {
		if (c->t->pieces[piece].kind == TTOME_TASK) {
			int note = c->build.note;
			if (build_task(&c->build, c->t, piece) < 0)
				return;
			if (note >= 0 && note != piece)
				openset_set(&c->open, row_key(ROW_NOTE, note), 0);
		} else {
			c->build.note = piece;
		}
	}
	if (kind == ROW_ITEM) {
		enum ttome_piece_kind k = c->t->pieces[piece].kind;
		int g = k == TTOME_FILE   ? GROUP_FILES
		        : k == TTOME_ENV  ? GROUP_ENV
		        : k == TTOME_EXIT ? GROUP_EXIT
		                          : GROUP_SIGNALS;
		if (openset_set(&c->open, row_key(ROW_GROUP, g), 1) < 0)
			c->oom = 1;
	}
	if (openset_set(&c->open, key, 1) < 0)
		c->oom = 1;
	core_page(c);
	core_cursor_set(c, key, 0);
	c->top = c->cur;
	core_scroll(c);
	if (kind == ROW_NOTE && c->t->pieces[piece].kind == TTOME_TASK) {
		c->input = INPUT_LIST;
		core_hole_enter(c, 0);
	}
}

static void core_anchor(struct core *c, const char *anchor) {
	int key = page_find(&c->pg, anchor);
	if (key >= 0)
		core_reveal(c, key);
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
	core_set_msg(c, msg);
	c->back = 0;
	c->from[0] = '\0';
}

void core_current(struct core *c, const char *out) {
	c->need_current = 0;
	free(c->cur_out);
	c->cur_out = out ? strdup(out) : NULL;
}

void core_ran(struct core *c, int status) {
	char msg[CORE_MSG];
	if (status == 0)
		snprintf(msg, sizeof(msg), "done");
	else if (status > 0)
		snprintf(msg, sizeof(msg), "exit %d", status);
	else
		snprintf(msg, sizeof(msg), "could not run the command");
	core_set_msg(c, msg);
}

const char *core_value(const struct core *c, int row, char *buf, size_t size) {
	if (!c->cur_out || !c->t || row < 0 || row >= c->pg.nrows ||
	    c->pg.rows[row].kind != ROW_FLAG || !size)
		return NULL;
	const struct ttome_piece *pc = &c->t->pieces[c->pg.rows[row].ref];
	if (pc->kind != TTOME_KEY)
		return NULL;
	size_t n = 0;
	buf[0] = '\0';
	for (const char *l = c->cur_out; *l;) {
		const char *e = strchr(l, '\n');
		size_t len = e ? (size_t)(e - l) : strlen(l);
		size_t w = 0;
		while (w < len && l[w] != ' ' && l[w] != '\t' && l[w] != '=')
			w++;
		for (int k = 0; k < pc->nnames; k++) {
			if (strlen(pc->names[k]) != w ||
			    strncasecmp(pc->names[k], l, w) != 0)
				continue;
			size_t v = w;
			while (v < len && (l[v] == ' ' || l[v] == '\t' || l[v] == '='))
				v++;
			if (n && n + 2 < size) {
				memcpy(buf + n, ", ", 2);
				n += 2;
			}
			size_t take = len - v;
			if (n + take >= size)
				take = size - n - 1;
			memcpy(buf + n, l + v, take);
			n += take;
			buf[n] = '\0';
			break;
		}
		l += len + (e ? 1 : 0);
	}
	return n ? buf : NULL;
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
		core_set_msg(c, "no previous page");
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
	case ROW_NOTE:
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
			if (c->pg.lines[i].spans[k].link >= 0)
				core_hint_add(c, HINT_LINK, c->pg.lines[i].spans[k].link, i,
				              c->pg.lines[i].spans[k].col);
	end = c->rtop + core_rel_height(c);
	for (int i = c->rtop; i < end && i < c->pg.nrel; i++)
		core_hint_add(c, HINT_REL, i, i, 0);
	if (!c->nhints) {
		core_set_msg(c, "no links");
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

static enum core_act core_send(struct core *c, int run) {
	if (!c->t)
		return CORE_NONE;
	const struct shape *s = &c->pg.shape;
	if (s->missing >= 0 && run) {
		char msg[CORE_MSG];
		snprintf(msg, sizeof(msg), "fill <%.60s>", s->holes[s->missing].name);
		core_hole_enter(c, s->missing);
		core_set_msg(c, msg);
		return CORE_NONE;
	}
	for (int i = 0; i < s->nholes; i++) {
		if (!s->holes[i].required || core_hole_ok(c, i))
			continue;
		char msg[CORE_MSG];
		snprintf(msg, sizeof(msg), "<%.40s> is not a valid %.40s",
		         s->holes[i].name, s->holes[i].type);
		core_hole_enter(c, i);
		core_set_msg(c, msg);
		return CORE_NONE;
	}
	if (run && s->block) {
		core_set_msg(c, "a block is copied, not run");
		return CORE_NONE;
	}
	free(c->out);
	c->out = strdup(s->cmd);
	if (!c->out) {
		c->oom = 1;
		return CORE_NONE;
	}
	if (run) {
		c->input = INPUT_CONFIRM;
		return CORE_NONE;
	}
	if (s->block) {
		core_set_msg(c, "block copied");
		return CORE_COPY;
	}
	return CORE_SEND;
}

static void core_value_set(struct core *c, const char *v, size_t n,
                           size_t pos) {
	if (build_set(&c->build, c->hole_key, v, n) < 0) {
		c->oom = 1;
		return;
	}
	c->hpos = pos;
	core_rebuild(c);
	core_menu_load(c);
}

static void core_edit(struct core *c, size_t from, size_t to, const char *ins,
                      size_t nins) {
	const char *v = build_get(&c->build, c->hole_key);
	size_t n = v ? strlen(v) : 0;
	if (to > n)
		to = n;
	if (from > to)
		from = to;
	struct buf b = {0};
	buf_add(&b, v ? v : "", from);
	buf_add(&b, ins, nins);
	buf_add(&b, v ? v + to : "", n - to);
	if (b.oom) {
		c->oom = 1;
		buf_free(&b);
		return;
	}
	core_value_set(c, b.s ? b.s : "", b.n, from + nins);
	buf_free(&b);
}

static size_t core_prev(const char *s, size_t pos) {
	while (pos > 0 && ((unsigned char)s[--pos] & 0xc0) == 0x80)
		;
	return pos;
}

static size_t core_next(const char *s, size_t n, size_t pos) {
	if (pos >= n)
		return n;
	pos++;
	while (pos < n && ((unsigned char)s[pos] & 0xc0) == 0x80)
		pos++;
	return pos;
}

static void core_menu_pick(struct core *c) {
	if (c->msel < 0 || c->msel >= c->nmenu)
		return;
	const char *v = c->vals[c->menu[c->msel]];
	size_t n = strlen(v);
	core_value_set(c, v, n, n);
	c->msel = -1;
}

static void core_menu_move(struct core *c, int d) {
	if (!c->nmenu)
		return;
	if (c->msel < 0)
		c->msel = d > 0 ? 0 : c->nmenu - 1;
	else
		c->msel = (c->msel + d + c->nmenu) % c->nmenu;
}

static void core_hole_step(struct core *c, int d) {
	int n = c->pg.shape.nholes;
	int i = core_hole(c);
	if (n <= 0 || i < 0)
		return;
	core_current_check(c);
	core_hole_enter(c, (i + d + n) % n);
}

static enum core_act core_hole_key(struct core *c, const struct key *k) {
	if (core_hole(c) < 0) {
		c->input = INPUT_LIST;
		return CORE_NONE;
	}
	const char *v = build_get(&c->build, c->hole_key);
	size_t n = v ? strlen(v) : 0;
	if (c->hpos > n)
		c->hpos = n;
	unsigned mods = k->mods & ~(unsigned)MOD_SHIFT;
	int shift = (k->mods & MOD_SHIFT) != 0;
	if (k->code == KEY_ESC && !k->mods) {
		if (c->msel >= 0)
			c->msel = -1;
		else
			core_hole_leave(c);
		return CORE_NONE;
	}
	if (k->code == KEY_ENTER && !mods) {
		if (!shift && c->msel >= 0) {
			core_menu_pick(c);
			return CORE_NONE;
		}
		return core_send(c, shift);
	}
	if (k->code == KEY_TAB && !mods) {
		core_menu_pick(c);
		core_hole_step(c, shift ? -1 : 1);
		return CORE_NONE;
	}
	if (mods == MOD_CTRL) {
		switch (k->code) {
		case 'j':
		case 'n':
			core_menu_move(c, 1);
			break;
		case 'k':
		case 'p':
			core_menu_move(c, -1);
			break;
		case 'u':
			core_edit(c, 0, c->hpos, "", 0);
			break;
		case 'w': {
			size_t p = c->hpos;
			while (p > 0 && v[p - 1] == ' ')
				p--;
			while (p > 0 && v[p - 1] != ' ' && v[p - 1] != '/')
				p--;
			core_edit(c, p, c->hpos, "", 0);
			break;
		}
		case 'a':
			c->hpos = 0;
			break;
		case 'e':
			c->hpos = n;
			break;
		}
		return CORE_NONE;
	}
	if (mods)
		return CORE_NONE;
	switch (k->code) {
	case KEY_DOWN:
		core_menu_move(c, 1);
		return CORE_NONE;
	case KEY_UP:
		core_menu_move(c, -1);
		return CORE_NONE;
	case KEY_LEFT:
		c->hpos = core_prev(v ? v : "", c->hpos);
		return CORE_NONE;
	case KEY_RIGHT:
		c->hpos = core_next(v ? v : "", n, c->hpos);
		return CORE_NONE;
	case KEY_HOME:
		c->hpos = 0;
		return CORE_NONE;
	case KEY_END:
		c->hpos = n;
		return CORE_NONE;
	case KEY_BACKSPACE:
		if (c->hpos)
			core_edit(c, core_prev(v, c->hpos), c->hpos, "", 0);
		return CORE_NONE;
	case KEY_DELETE:
		if (c->hpos < n)
			core_edit(c, c->hpos, core_next(v, n, c->hpos), "", 0);
		return CORE_NONE;
	case KEY_PASTE: {
		struct buf b = {0};
		for (size_t i = 0; i < k->len; i++)
			if ((unsigned char)k->text[i] >= 0x20 && k->text[i] != 0x7f)
				buf_addc(&b, k->text[i]);
		core_edit(c, c->hpos, c->hpos, b.s ? b.s : "", b.n);
		buf_free(&b);
		return CORE_NONE;
	}
	}
	if (k->code >= 0x20 && k->code < 0x110000 && k->code != 0x7f) {
		char u[4];
		size_t len = utf8_encode(k->code, u);
		core_edit(c, c->hpos, c->hpos, u, len);
	}
	return CORE_NONE;
}

static int core_hit_cmp(const void *a, const void *b) {
	const struct hit *x = a, *y = b;
	if (x->rank != y->rank)
		return x->rank - y->rank;
	if (x->score != y->score)
		return y->score - x->score;
	if (x->entry != y->entry)
		return x->entry - y->entry;
	return x->piece - y->piece;
}

struct hits {
	struct hit *v;
	int n, cap;
	int oom;
};

static void core_hit_add(struct hits *h, int entry, int piece, int local,
                         int rank, int score) {
	if (score <= 0)
		return;
	if (h->n == h->cap) {
		int cap = h->cap ? h->cap * 2 : 64;
		struct hit *v = realloc(h->v, (size_t)cap * sizeof(*v));
		if (!v) {
			h->oom = 1;
			return;
		}
		h->v = v;
		h->cap = cap;
	}
	h->v[h->n++] = (struct hit){entry, piece, local, rank, score};
}

static const char *core_book(const struct catalog *cat, const char *name) {
	const char *r = name;
	for (int depth = 0; depth < 8; depth++) {
		int i = cat_find(cat, r);
		if (i < 0)
			break;
		const char *up = cat->v[i].parent ? cat->v[i].parent : cat->v[i].with;
		if (!up)
			break;
		r = up;
	}
	return r;
}

static int core_searchable(enum ttome_piece_kind k) { return k != TTOME_TYPE; }

static void core_search_run(struct core *c) {
	c->nhits = 0;
	c->hsel = -1;
	struct query q;
	search_query(&q, c->query.s ? c->query.s : "");
	if (!q.n)
		return;
	struct hits h = {0};
	const struct catalog *cat = c->cat;
	if (!c->t) {
		for (int i = 0; i < cat->n; i++)
			core_hit_add(
			    &h, i, -1, 0, cat->v[i].section ? 1 : 0,
			    search_score(&q, cat->v[i].name, NULL, cat->v[i].brief));
		for (int i = 0; i < cat->np; i++) {
			const struct cat_piece *p = &cat->p[i];
			if (p->kind == TTOME_TASK || p->kind == TTOME_CONCEPT)
				core_hit_add(&h, p->entry, i, 0, 0,
				             search_score(&q, p->head, p->keys, p->text));
		}
	} else {
		int self = c->t->troff ? -1 : cat_find(cat, c->t->name);
		const char *book = c->t->troff ? NULL : core_book(cat, c->t->name);
		for (int i = 0; book && i < cat->n; i++) {
			if (i == self || cat->v[i].section ||
			    strcmp(core_book(cat, cat->v[i].name), book) != 0)
				continue;
			core_hit_add(
			    &h, i, -1, 0, 0,
			    search_score(&q, cat->v[i].name, NULL, cat->v[i].brief));
			for (int k = 0; k < cat->np; k++) {
				const struct cat_piece *p = &cat->p[k];
				if (p->entry == i && core_searchable(p->kind))
					core_hit_add(&h, i, k, 0, 0,
					             search_score(&q, p->head, p->keys,
					                          p->brief ? p->brief : p->text));
			}
		}
		for (int k = 0; k < c->t->npieces; k++) {
			const struct ttome_piece *pc = &c->t->pieces[k];
			if (core_searchable(pc->kind))
				core_hit_add(&h, self, k, 1, 0,
				             search_score(&q, pc->head, pc->keys,
				                          pc->brief ? pc->brief : pc->text));
		}
	}
	if (h.oom)
		c->oom = 1;
	if (h.n)
		qsort(h.v, (size_t)h.n, sizeof(*h.v), core_hit_cmp);
	c->nhits = h.n < CORE_HITS ? h.n : CORE_HITS;
	if (c->nhits)
		memcpy(c->hits, h.v, (size_t)c->nhits * sizeof(*h.v));
	free(h.v);
	c->hsel = c->nhits ? 0 : -1;
}

void core_hit(const struct core *c, int i, struct hitview *v) {
	memset(v, 0, sizeof(*v));
	if (i < 0 || i >= c->nhits)
		return;
	const struct hit *h = &c->hits[i];
	if (h->local) {
		const struct ttome_piece *pc = &c->t->pieces[h->piece];
		v->title = pc->head;
		v->tome = c->t->name;
		v->brief = pc->brief ? pc->brief : pc->text;
		v->kind = pc->kind;
		return;
	}
	const struct cat_entry *e = &c->cat->v[h->entry];
	if (h->piece < 0) {
		v->title = e->name;
		v->section = e->section;
		v->brief = e->brief;
		v->kind = -1;
		return;
	}
	const struct cat_piece *p = &c->cat->p[h->piece];
	v->title = p->head;
	v->tome = e->name;
	v->brief = p->brief ? p->brief : p->text;
	v->kind = p->kind;
}

static enum core_act core_choose(struct core *c) {
	c->input = INPUT_LIST;
	if (c->hsel < 0 || c->hsel >= c->nhits)
		return CORE_NONE;
	const struct hit h = c->hits[c->hsel];
	if (h.local) {
		int key = page_piece_key(&c->pg, h.piece);
		if (key >= 0)
			core_reveal(c, key);
		return CORE_NONE;
	}
	const struct cat_entry *e = &c->cat->v[h.entry];
	memset(&c->want, 0, sizeof(c->want));
	core_copy(c->want.name, sizeof(c->want.name), e->name, strlen(e->name));
	if (e->section)
		core_copy(c->want.section, sizeof(c->want.section), e->section,
		          strlen(e->section));
	if (h.piece >= 0) {
		const char *head = c->cat->p[h.piece].head;
		core_copy(c->want.anchor, sizeof(c->want.anchor), head, strlen(head));
	}
	return CORE_OPEN;
}

static void core_query_cut(struct core *c, size_t to) {
	if (to < c->query.n) {
		c->query.n = to;
		if (c->query.s)
			c->query.s[to] = '\0';
	}
	core_search_run(c);
}

static enum core_act core_search_key(struct core *c, const struct key *k) {
	unsigned mods = k->mods & ~(unsigned)MOD_SHIFT;
	int shift = (k->mods & MOD_SHIFT) != 0;
	if (k->code == KEY_ESC && !k->mods) {
		c->input = INPUT_LIST;
		return CORE_NONE;
	}
	if (k->code == KEY_ENTER && !mods)
		return core_choose(c);
	int step = 0;
	if (mods == MOD_CTRL && (k->code == 'j' || k->code == 'n'))
		step = 1;
	else if (mods == MOD_CTRL && (k->code == 'k' || k->code == 'p'))
		step = -1;
	else if (!mods && k->code == KEY_DOWN)
		step = 1;
	else if (!mods && k->code == KEY_UP)
		step = -1;
	else if (!mods && k->code == KEY_TAB)
		step = shift ? -1 : 1;
	if (step) {
		if (c->nhits)
			c->hsel = (c->hsel + step + c->nhits) % c->nhits;
		return CORE_NONE;
	}
	const char *s = c->query.s ? c->query.s : "";
	if (mods == MOD_CTRL && k->code == 'u') {
		core_query_cut(c, 0);
		return CORE_NONE;
	}
	if (mods == MOD_CTRL && k->code == 'w') {
		size_t p = c->query.n;
		while (p > 0 && s[p - 1] == ' ')
			p--;
		while (p > 0 && s[p - 1] != ' ')
			p--;
		core_query_cut(c, p);
		return CORE_NONE;
	}
	if (mods)
		return CORE_NONE;
	if (k->code == KEY_BACKSPACE) {
		core_query_cut(c, core_prev(s, c->query.n));
		return CORE_NONE;
	}
	if (k->code == KEY_PASTE) {
		for (size_t i = 0; i < k->len; i++)
			if ((unsigned char)k->text[i] >= 0x20)
				buf_addc(&c->query, k->text[i]);
	} else if (k->code >= 0x20 && k->code < 0x110000 && k->code != 0x7f) {
		char u[4];
		buf_add(&c->query, u, utf8_encode(k->code, u));
	} else {
		return CORE_NONE;
	}
	if (c->query.oom)
		c->oom = 1;
	core_search_run(c);
	return CORE_NONE;
}

static void core_search_open(struct core *c) {
	buf_free(&c->query);
	buf_addc(&c->query, '\0');
	c->query.n = 0;
	c->nhits = 0;
	c->hsel = -1;
	c->input = INPUT_SEARCH;
}

static enum core_act core_confirm_key(struct core *c, const struct key *k) {
	c->input = INPUT_LIST;
	if (!(k->mods & ~(unsigned)MOD_SHIFT) && (k->code == 'y' || k->code == 'Y'))
		return CORE_RUN;
	return CORE_NONE;
}

static void core_mark(struct core *c) {
	int row = core_row(c);
	if (!c->t || row < 0 || c->pg.rows[row].kind != ROW_FLAG)
		return;
	int piece = c->pg.rows[row].ref;
	int on = !build_marked(&c->build, piece);
	if (build_mark(&c->build, piece, on) < 0) {
		c->oom = 1;
		return;
	}
	core_rebuild(c);
	if (!on) {
		core_current_check(c);
		return;
	}
	int hole = build_first_hole(&c->pg.shape, c->t, c->mode, &c->build, piece);
	if (hole >= 0)
		core_hole_enter(c, hole);
}

static void core_insert(struct core *c) {
	if (!c->t)
		return;
	int row = core_row(c);
	const struct shape *s = &c->pg.shape;
	int hole = -1;
	if (row >= 0 && c->pg.rows[row].kind == ROW_FLAG && c->pg.rows[row].mark)
		hole =
		    build_first_hole(s, c->t, c->mode, &c->build, c->pg.rows[row].ref);
	if (hole < 0)
		hole = s->missing >= 0 ? s->missing : 0;
	if (hole >= s->nholes) {
		core_set_msg(c, "no holes");
		return;
	}
	core_hole_enter(c, hole);
}

static void core_drop(struct core *c) {
	if (!c->t)
		return;
	if (c->build.note >= 0 && c->build.note == c->build.task)
		openset_set(&c->open, row_key(ROW_NOTE, c->build.note), 0);
	build_clear(&c->build);
	core_rebuild(c);
	core_current_check(c);
}

static void core_wheel(struct core *c, int d) {
	if (c->input == INPUT_SEARCH && c->nhits) {
		c->hsel += d;
		if (c->hsel < 0)
			c->hsel = 0;
		if (c->hsel >= c->nhits)
			c->hsel = c->nhits - 1;
	} else if (c->input == INPUT_HOLE && c->nmenu) {
		core_menu_move(c, d);
	} else if (c->input == INPUT_LIST && !c->hinting) {
		core_move(c, 3 * d);
	}
}

enum core_act core_key(struct core *c, const struct key *k) {
	if (!c->shown)
		return k->code == 'q' && !k->mods ? CORE_QUIT : CORE_NONE;
	c->msg[0] = '\0';
	if (k->code == KEY_WHEEL_UP || k->code == KEY_WHEEL_DOWN) {
		core_wheel(c, k->code == KEY_WHEEL_UP ? -1 : 1);
		return CORE_NONE;
	}
	if (k->code == KEY_MOUSE || k->code == KEY_UNKNOWN)
		return CORE_NONE;
	switch (c->input) {
	case INPUT_CONFIRM:
		return core_confirm_key(c, k);
	case INPUT_SEARCH:
		return core_search_key(c, k);
	case INPUT_HOLE:
		return core_hole_key(c, k);
	case INPUT_LIST:
		break;
	}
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
	case '/':
		core_search_open(c);
		return CORE_NONE;
	case ' ':
		if (c->focus == FOCUS_LIST)
			core_mark(c);
		return CORE_NONE;
	case 'i':
		core_insert(c);
		return CORE_NONE;
	case 'X':
		core_drop(c);
		return CORE_NONE;
	case '!':
		return core_send(c, 1);
	case KEY_ENTER:
		if (!c->t || c->focus == FOCUS_RELATED)
			return core_right(c);
		return core_send(c, (k->mods & MOD_SHIFT) != 0);
	}
	return CORE_NONE;
}

enum core_act core_click(struct core *c, enum zone_kind kind, int ref) {
	if (!c->shown)
		return CORE_NONE;
	c->msg[0] = '\0';
	c->hinting = 0;
	c->count = 0;
	if (c->input == INPUT_CONFIRM)
		c->input = INPUT_LIST;
	if (c->input == INPUT_HOLE && kind != ZONE_HOLE && kind != ZONE_MENU)
		core_hole_leave(c);
	if (c->input == INPUT_SEARCH && kind != ZONE_HIT && kind != ZONE_SEARCH)
		c->input = INPUT_LIST;
	switch (kind) {
	case ZONE_LINE: {
		if (ref < 0 || ref >= c->pg.nlines)
			return CORE_NONE;
		int again = c->focus == FOCUS_LIST && c->cur == ref;
		c->focus = FOCUS_LIST;
		c->cur = ref;
		core_scroll(c);
		int row = core_row(c);
		if (again && row >= 0 && c->pg.rows[row].open) {
			core_set_open(c, row, 0);
			return CORE_NONE;
		}
		return core_right(c);
	}
	case ZONE_REL:
		if (ref < 0 || ref >= c->pg.nrel)
			return CORE_NONE;
		return core_open(c, c->pg.rel[ref]);
	case ZONE_UP:
		return core_up(c);
	case ZONE_LINK:
		if (ref < 0 || ref >= c->pg.nlinks)
			return CORE_NONE;
		return core_open(c, c->pg.links[ref]);
	case ZONE_HOLE:
		core_hole_enter(c, ref);
		return CORE_NONE;
	case ZONE_HIT:
		if (c->input != INPUT_SEARCH || ref < 0 || ref >= c->nhits)
			return CORE_NONE;
		c->hsel = ref;
		return core_choose(c);
	case ZONE_MENU:
		if (c->input != INPUT_HOLE || ref < 0 || ref >= c->nmenu)
			return CORE_NONE;
		c->msel = ref;
		core_menu_pick(c);
		return CORE_NONE;
	case ZONE_SEARCH:
		if (c->input != INPUT_SEARCH)
			core_search_open(c);
		return CORE_NONE;
	case ZONE_NONE:
		return CORE_NONE;
	}
	return CORE_NONE;
}

void core_line(struct core *c, const struct lword *w, int n) {
	if (!c->t || c->t->troff)
		return;
	int at;
	int m = build_mode_of(c->t, w, n, &at);
	if (m >= 0) {
		snprintf(c->at.mode, sizeof(c->at.mode), "%s", c->t->pieces[m].head);
		core_enter(c);
	}
	build_free(&c->build);
	if (build_load(c->t, c->mode, &c->build, w, n, at) < 0)
		c->oom = 1;
	core_rebuild(c);
	core_current_check(c);
}
