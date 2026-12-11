#include "draw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "text.h"
#include "width.h"

#define DRAW_HITS 10
#define DRAW_MENU 6

struct syms {
	const char *up, *mark, *open, *closed, *enter, *rule;
};

static const struct syms draw_utf8 = {"←", "●", "▾", "▸", "›", "─"};
static const struct syms draw_ascii = {"<-", "*", "v", ">", ">", "-"};

static struct cell *draw_at(struct frame *f, int y, int x) {
	return &f->cells[(size_t)y * (size_t)f->w + (size_t)x];
}

static void draw_blank(struct cell *c) {
	memset(c, 0, sizeof(*c));
	c->ch[0] = ' ';
}

static void draw_clear(struct frame *f, int y, int x) {
	if (x < 0 || x >= f->w)
		return;
	struct cell *c = draw_at(f, y, x);
	if (c->cont && x > 0)
		draw_blank(draw_at(f, y, x - 1));
	else if (x + 1 < f->w && draw_at(f, y, x + 1)->cont)
		draw_blank(draw_at(f, y, x + 1));
	draw_blank(c);
}

static int draw_put(struct frame *f, int y, int x, int xend, const char *s,
                    size_t n, int attr, int fg) {
	if (y < 0 || y >= f->h || !s)
		return x;
	if (xend > f->w)
		xend = f->w;
	for (size_t i = 0; i < n && x < xend;) {
		uint32_t cp;
		size_t l = utf8_decode(s + i, n - i, &cp);
		if (!l) {
			l = 1;
			cp = 0xFFFD;
		}
		int ctl = cp < 0x20 || cp == 0x7f;
		int w = ctl ? 1 : width_of(cp);
		if (w == 0) {
			i += l;
			continue;
		}
		if (x + w > xend)
			break;
		draw_clear(f, y, x);
		if (w == 2)
			draw_clear(f, y, x + 1);
		struct cell *c = draw_at(f, y, x);
		if (ctl || l > 4) {
			c->ch[0] = ctl && cp == '\t' ? ' ' : '?';
			c->ch[1] = '\0';
		} else {
			memcpy(c->ch, s + i, l);
			c->ch[l] = '\0';
		}
		c->attr = (unsigned char)attr;
		c->fg = (unsigned char)fg;
		if (w == 2) {
			struct cell *d = draw_at(f, y, x + 1);
			d->ch[0] = '\0';
			d->attr = (unsigned char)attr;
			d->fg = (unsigned char)fg;
			d->cont = 1;
		}
		x += w;
		i += l;
	}
	return x;
}

static int draw_puts(struct frame *f, int y, int x, int xend, const char *s,
                     int attr, int fg) {
	return draw_put(f, y, x, xend, s, s ? strlen(s) : 0, attr, fg);
}

static void draw_style(struct frame *f, int y, int x0, int x1, int attr) {
	if (y < 0 || y >= f->h)
		return;
	for (int x = x0 < 0 ? 0 : x0; x < x1 && x < f->w; x++)
		draw_at(f, y, x)->attr |= (unsigned char)attr;
}

static void draw_wipe(struct frame *f, int y, int x0, int x1) {
	if (y < 0 || y >= f->h)
		return;
	for (int x = x0 < 0 ? 0 : x0; x < x1 && x < f->w; x++)
		draw_clear(f, y, x);
}

static void draw_zone(struct frame *f, int y, int x0, int x1,
                      enum zone_kind kind, int ref) {
	if (x0 < 0)
		x0 = 0;
	if (x1 > f->w)
		x1 = f->w;
	if (x1 <= x0 || y < 0 || y >= f->h)
		return;
	if (f->nzones == f->cap) {
		int cap = f->cap ? f->cap * 2 : 64;
		struct zone *v = realloc(f->zones, (size_t)cap * sizeof(*v));
		if (!v) {
			f->oom = 1;
			return;
		}
		f->zones = v;
		f->cap = cap;
	}
	f->zones[f->nzones++] = (struct zone){y, x0, x1, kind, ref};
}

const struct zone *frame_zone(const struct frame *f, int x, int y) {
	for (int i = f->nzones - 1; i >= 0; i--) {
		const struct zone *z = &f->zones[i];
		if (z->y == y && x >= z->x0 && x < z->x1)
			return z;
	}
	return NULL;
}

void frame_free(struct frame *f) {
	for (int y = 0; f->rows && y < f->h; y++)
		free(f->rows[y]);
	free(f->rows);
	free(f->cells);
	free(f->zones);
	memset(f, 0, sizeof(*f));
}

int frame_text(const struct frame *f, int y, char *out, size_t size) {
	size_t n = 0;
	if (!size)
		return -1;
	for (int x = 0; y >= 0 && y < f->h && x < f->w; x++) {
		const struct cell *c = &f->cells[(size_t)y * (size_t)f->w + (size_t)x];
		size_t l = strlen(c->ch);
		if (n + l >= size)
			break;
		memcpy(out + n, c->ch, l);
		n += l;
	}
	while (n > 0 && out[n - 1] == ' ')
		n--;
	out[n] = '\0';
	return 0;
}

static void draw_rows(struct frame *f) {
	f->rows = calloc((size_t)f->h, sizeof(*f->rows));
	if (!f->rows) {
		f->oom = 1;
		return;
	}
	for (int y = 0; y < f->h; y++) {
		struct buf b = {0};
		int attr = 0, fg = 0;
		buf_adds(&b, "\x1b[0m");
		for (int x = 0; x < f->w; x++) {
			const struct cell *c = draw_at(f, y, x);
			if (c->cont)
				continue;
			if (c->attr != attr || c->fg != fg) {
				attr = c->attr;
				fg = c->fg;
				char sgr[32];
				snprintf(sgr, sizeof(sgr), "\x1b[0%s%s%s%s",
				         attr & A_BOLD ? ";1" : "", attr & A_DIM ? ";2" : "",
				         attr & A_UNDER ? ";4" : "", attr & A_REV ? ";7" : "");
				buf_adds(&b, sgr);
				if (fg) {
					snprintf(sgr, sizeof(sgr), ";3%d", fg);
					buf_adds(&b, sgr);
				}
				buf_addc(&b, 'm');
			}
			buf_adds(&b, c->ch);
		}
		buf_adds(&b, "\x1b[0m");
		f->rows[y] = buf_take(&b);
		if (!f->rows[y])
			f->oom = 1;
	}
}

static int draw_width(const char *s, size_t n) { return text_width(s, n); }

struct draw_ctx {
	const struct core *c;
	const struct syms *sy;
	struct frame *f;
	int lend, rx;
	int uy;
	int hole_x, hole_y;
};

static void draw_usage(struct draw_ctx *d, int y, const struct line *l) {
	const struct core *c = d->c;
	struct frame *f = d->f;
	int x = PAGE_GUTTER + l->hang;
	size_t pos = 0, n = strlen(l->text);
	int cur = core_hole(c);
	for (int k = 0; k < l->nspans; k++) {
		const struct span *sp = &l->spans[k];
		int hi = -(sp->link + 1);
		if (sp->link >= 0 || hi >= c->pg.shape.nholes)
			continue;
		x = draw_put(f, y, x, d->lend, l->text + pos, (size_t)sp->col - pos, 0,
		             0);
		const struct hole *h = &c->pg.shape.holes[hi];
		const char *v = build_get(&c->build, h->key);
		int attr = v ? A_BOLD : A_DIM;
		int fg = core_hole_ok(c, hi) ? FG_DEFAULT : FG_RED;
		if (hi == cur)
			attr |= A_REV;
		int x0 = x;
		x = draw_put(f, y, x, d->lend, l->text + sp->col, (size_t)sp->len, attr,
		             fg);
		draw_zone(f, y, x0, x, ZONE_HOLE, hi);
		if (hi == cur && (size_t)sp->col >= pos) {
			size_t at = c->hpos;
			if (v && at > strlen(v))
				at = strlen(v);
			d->hole_x = x0 + (v ? draw_width(v, at) : 0);
			d->hole_y = y;
		}
		pos = (size_t)(sp->col + sp->len);
	}
	if (pos < n)
		draw_put(f, y, x, d->lend, l->text + pos, n - pos, 0, 0);
}

static void draw_line(struct draw_ctx *d, int y, int i) {
	const struct core *c = d->c;
	const struct page *pg = &c->pg;
	struct frame *f = d->f;
	const struct line *l = &pg->lines[i];
	const struct row *r = &pg->rows[l->row];
	int x = PAGE_GUTTER + l->indent * PAGE_INDENT + l->hang;
	draw_zone(f, y, 0, d->lend, ZONE_LINE, i);
	if (l->sub == 0) {
		if (r->mark)
			draw_puts(f, y, 0, 1, d->sy->mark, A_BOLD, FG_GREEN);
		const char *fold = NULL;
		if (r->kind == ROW_SUB || r->kind == ROW_MODE || r->kind == ROW_TOME)
			fold = d->sy->enter;
		else if (page_expands(pg, l->row))
			fold = r->open ? d->sy->open : d->sy->closed;
		if (fold)
			draw_puts(f, y, x - 1, x, fold, A_DIM, 0);
	}
	int attr = r->kind == ROW_SHELF || r->kind == ROW_GROUP ||
	                   r->kind == ROW_SECTION || r->kind == ROW_NOTE
	               ? A_BOLD
	               : 0;
	if (l->sub)
		attr = 0;
	size_t pos = 0, n = strlen(l->text);
	for (int k = 0; k < l->nspans; k++) {
		const struct span *sp = &l->spans[k];
		x = draw_put(f, y, x, d->lend, l->text + pos, (size_t)sp->col - pos,
		             attr, 0);
		int x0 = x;
		x = draw_put(f, y, x, d->lend, l->text + sp->col, (size_t)sp->len,
		             attr | A_UNDER, FG_CYAN);
		if (sp->link >= 0)
			draw_zone(f, y, x0, x, ZONE_LINK, sp->link);
		pos = (size_t)(sp->col + sp->len);
	}
	if (pos < n)
		x = draw_put(f, y, x, d->lend, l->text + pos, n - pos, attr, 0);
	char value[256];
	if (l->sub == 0 && core_value(c, l->row, value, sizeof(value))) {
		x = draw_puts(f, y, x, d->lend, " = ", A_DIM, 0);
		draw_puts(f, y, x, d->lend, value, A_DIM, FG_GREEN);
	}
	if (c->input == INPUT_LIST && c->focus == FOCUS_LIST && i == c->cur)
		draw_style(f, y, 0, d->lend, A_REV);
}

static void draw_related(struct draw_ctx *d) {
	const struct core *c = d->c;
	const struct page *pg = &c->pg;
	struct frame *f = d->f;
	if (!pg->nrel || d->rx >= f->w)
		return;
	draw_puts(f, 0, d->rx + 2, f->w, "Related", A_BOLD, 0);
	int rh = core_rel_height(c);
	for (int i = c->rtop; i < pg->nrel && i < c->rtop + rh; i++) {
		int y = 1 + i - c->rtop;
		if (y >= f->h - 1)
			break;
		draw_puts(f, y, d->rx + 2, f->w, pg->rel[i], 0, FG_CYAN);
		draw_zone(f, y, d->rx, f->w, ZONE_REL, i);
		if (c->input == INPUT_LIST && c->focus == FOCUS_RELATED && i == c->rcur)
			draw_style(f, y, d->rx, f->w, A_REV);
	}
}

static void draw_search_line(struct draw_ctx *d, int y) {
	const struct core *c = d->c;
	struct frame *f = d->f;
	int x = draw_puts(f, y, 0, d->lend, "/ ", A_BOLD, FG_CYAN);
	if (c->input == INPUT_SEARCH) {
		f->cursor = 1;
		f->cx = draw_put(f, y, x, d->lend, c->query.s, c->query.n, 0, 0);
		f->cy = y;
	} else {
		draw_puts(f, y, x, d->lend,
		          c->t ? "search this book" : "search the library", A_DIM, 0);
	}
	draw_zone(f, y, 0, d->lend, ZONE_SEARCH, 0);
}

static void draw_hits(struct draw_ctx *d, int by) {
	const struct core *c = d->c;
	struct frame *f = d->f;
	int bx1 = d->lend > 40 ? d->lend : (f->w < 60 ? f->w : 60);
	int room = f->h - 1 - by - 3;
	int n = c->nhits < DRAW_HITS ? c->nhits : DRAW_HITS;
	if (n > room)
		n = room;
	if (n < 1)
		n = c->nhits ? 1 : 0;
	int first = c->hsel >= n ? c->hsel - n + 1 : 0;
	for (int k = 0; k < n; k++) {
		int i = first + k, y = by + k;
		struct hitview v;
		core_hit(c, i, &v);
		draw_wipe(f, y, 0, bx1);
		struct buf t = {0};
		text_unhole(&t, v.title);
		if (v.section) {
			buf_addc(&t, '(');
			buf_adds(&t, v.section);
			buf_addc(&t, ')');
		}
		int x = draw_put(f, y, 2, bx1, t.s, t.n, A_BOLD, 0);
		buf_free(&t);
		if (v.tome)
			draw_puts(f, y, x + 2, bx1, v.tome, A_DIM, FG_CYAN);
		if (i == c->hsel)
			draw_style(f, y, 0, bx1, A_REV);
		draw_zone(f, y, 0, bx1, ZONE_HIT, i);
	}
	if (!c->nhits) {
		if (!c->query.n)
			return;
		draw_wipe(f, by, 0, bx1);
		draw_puts(f, by, 2, bx1, "no results", A_DIM, 0);
		n = 1;
	}
	int y = by + n;
	draw_wipe(f, y, 0, bx1);
	for (int x = 0; x < bx1; x++)
		draw_puts(f, y, x, bx1, d->sy->rule, A_DIM, 0);
	struct hitview v;
	core_hit(c, c->hsel, &v);
	const char *s = v.brief ? v.brief : "";
	size_t len = strlen(s);
	for (int k = 1; k <= 2 && y + k < f->h - 1; k++) {
		draw_wipe(f, y + k, 0, bx1);
		size_t take = text_fit(s, len, bx1 - 2);
		if (take < len) {
			size_t cut = take;
			while (cut > 0 && s[cut] != ' ')
				cut--;
			if (cut > 0)
				take = cut;
		}
		draw_put(f, y + k, 2, bx1, s, take, A_DIM, 0);
		s += take;
		len -= take;
		while (len && *s == ' ') {
			s++;
			len--;
		}
	}
}

static void draw_menu(struct draw_ctx *d) {
	const struct core *c = d->c;
	struct frame *f = d->f;
	if (core_hole(c) < 0 || !c->nmenu || d->hole_y < 0)
		return;
	int n = c->nmenu < DRAW_MENU ? c->nmenu : DRAW_MENU;
	int first = c->msel >= n ? c->msel - n + 1 : 0;
	int wid = 12;
	for (int k = 0; k < n; k++) {
		const char *v = c->vals[c->menu[first + k]];
		int vw = draw_width(v, strlen(v)) + 2;
		if (vw > wid)
			wid = vw;
	}
	int x0 = d->hole_x, x1 = x0 + wid;
	if (x1 > d->lend) {
		x1 = d->lend;
		x0 = x1 - wid < 0 ? 0 : x1 - wid;
	}
	for (int k = 0; k < n; k++) {
		int y = d->hole_y + 1 + k, i = first + k;
		if (y >= f->h - 1)
			break;
		draw_wipe(f, y, x0, x1);
		draw_puts(f, y, x0 + 1, x1, c->vals[c->menu[i]], 0, 0);
		draw_style(f, y, x0, x1, i == c->msel ? A_REV : A_UNDER);
		draw_zone(f, y, x0, x1, ZONE_MENU, i);
	}
}

static void draw_hints(struct draw_ctx *d, int y0) {
	const struct core *c = d->c;
	struct frame *f = d->f;
	for (int i = 0; i < c->nhints; i++) {
		const struct hint *h = &c->hints[i];
		if (c->ntyped && strncmp(h->label, c->typed, (size_t)c->ntyped) != 0)
			continue;
		int x = 0, y = 0;
		if (h->kind == HINT_UP) {
			x = 0;
			y = 0;
		} else if (h->kind == HINT_REL) {
			x = d->rx + 2;
			y = 1 + h->line - c->rtop;
		} else {
			const struct line *l = &c->pg.lines[h->line];
			x = PAGE_GUTTER + l->indent * PAGE_INDENT + l->hang +
			    draw_width(l->text, (size_t)h->col);
			y = y0 + h->line - c->top;
		}
		draw_puts(f, y, x, f->w, h->label, A_BOLD | A_REV, FG_YELLOW);
	}
}

static void draw_status(struct draw_ctx *d) {
	const struct core *c = d->c;
	struct frame *f = d->f;
	int y = f->h - 1;
	draw_wipe(f, y, 0, f->w);
	if (c->input == INPUT_CONFIRM) {
		int x = draw_puts(f, y, 0, f->w, "run \"", A_BOLD, 0);
		x = draw_puts(f, y, x, f->w, c->out, A_BOLD, FG_YELLOW);
		draw_puts(f, y, x, f->w, "\"? y/n", A_BOLD, 0);
		return;
	}
	if (c->msg[0]) {
		draw_puts(f, y, 0, f->w, c->msg, 0, FG_YELLOW);
		return;
	}
	if (c->count) {
		char n[16];
		snprintf(n, sizeof(n), "%d", c->count);
		draw_puts(f, y, 0, f->w, n, A_DIM, 0);
		return;
	}
	int hi = core_hole(c);
	if (hi >= 0) {
		const struct hole *h = &c->pg.shape.holes[hi];
		int x = draw_puts(f, y, 0, f->w, "<", A_DIM, 0);
		x = draw_puts(f, y, x, f->w, h->name, A_DIM, 0);
		x = draw_puts(f, y, x, f->w, "> ", A_DIM, 0);
		x = draw_puts(f, y, x, f->w, h->type, A_DIM, FG_CYAN);
		if (!core_hole_ok(c, hi))
			draw_puts(f, y, x, f->w, "  not valid", 0, FG_RED);
	}
}

int draw(const struct core *c, int ascii, struct frame *f) {
	frame_free(f);
	if (c->w < 1 || c->h < 1)
		return -1;
	f->w = c->w;
	f->h = c->h;
	f->cells = malloc((size_t)f->w * (size_t)f->h * sizeof(*f->cells));
	if (!f->cells)
		return -1;
	for (int i = 0; i < f->w * f->h; i++)
		draw_blank(&f->cells[i]);
	const struct page *pg = &c->pg;
	struct draw_ctx d = {c, ascii ? &draw_ascii : &draw_utf8, f, 0, 0, 0, -1,
	                     -1};
	d.lend = PAGE_GUTTER + pg->list_width;
	if (d.lend > f->w)
		d.lend = f->w;
	d.rx = pg->rel_width ? f->w - pg->rel_width : f->w;
	int y = 0, sy;
	if (c->t) {
		if (pg->up) {
			int x = draw_puts(f, 0, 0, d.lend, d.sy->up, 0, FG_CYAN);
			x = draw_puts(f, 0, x + 1, d.lend, pg->up, 0, FG_CYAN);
			draw_zone(f, 0, 0, x, ZONE_UP, 0);
			y = 1;
		}
		int x = draw_puts(f, y, 0, d.lend, c->t->name ? c->t->name : c->at.name,
		                  A_BOLD, 0);
		if (c->at.section[0]) {
			x = draw_puts(f, y, x, d.lend, "(", A_BOLD, 0);
			x = draw_puts(f, y, x, d.lend, c->at.section, A_BOLD, 0);
			x = draw_puts(f, y, x, d.lend, ")", A_BOLD, 0);
		}
		if (c->mode >= 0)
			draw_puts(f, y, x + 1, d.lend, c->t->pieces[c->mode].head, A_BOLD,
			          0);
		draw_puts(f, y + 1, 0, d.lend, c->t->brief, 0, 0);
		sy = y + 2;
		d.uy = y + 4;
		for (int i = 0; i < pg->nusage; i++)
			draw_usage(&d, d.uy + i, &pg->usage[i]);
	} else {
		draw_puts(f, 0, 0, d.lend, "Library", A_BOLD, 0);
		sy = 1;
	}
	draw_search_line(&d, sy);
	int y0 = core_header(c), lh = core_list_height(c);
	for (int i = c->top; i < pg->nlines && i < c->top + lh; i++) {
		int yy = y0 + i - c->top;
		if (yy >= f->h - 1)
			break;
		draw_line(&d, yy, i);
	}
	draw_related(&d);
	if (c->input == INPUT_SEARCH)
		draw_hits(&d, sy + 1);
	draw_menu(&d);
	if (c->hinting)
		draw_hints(&d, y0);
	draw_status(&d);
	if (core_hole(c) >= 0 && d.hole_y >= 0) {
		f->cursor = 1;
		f->cx = d.hole_x;
		f->cy = d.hole_y;
	}
	if (f->cx >= f->w)
		f->cx = f->w - 1;
	if (f->cy < 0 || f->cy >= f->h)
		f->cursor = 0;
	draw_rows(f);
	return f->oom ? -1 : 0;
}
