#include "build.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

void build_init(struct build *b) {
	memset(b, 0, sizeof(*b));
	b->task = -1;
	b->note = -1;
}

void build_free(struct build *b) {
	for (int i = 0; i < b->nvals; i++)
		free(b->vals[i].s);
	free(b->vals);
	free(b->marks);
	free(b->rest);
	build_init(b);
}

void build_clear(struct build *b) {
	int note = b->note != b->task ? b->note : -1;
	build_free(b);
	b->note = note;
}

int build_marked(const struct build *b, int piece) {
	for (int i = 0; i < b->nmarks; i++)
		if (b->marks[i] == piece)
			return 1;
	return 0;
}

int build_mark(struct build *b, int piece, int on) {
	for (int i = 0; i < b->nmarks; i++) {
		if (b->marks[i] != piece)
			continue;
		if (!on) {
			memmove(&b->marks[i], &b->marks[i + 1],
			        (size_t)(b->nmarks - i - 1) * sizeof(*b->marks));
			b->nmarks--;
		}
		return 0;
	}
	if (!on)
		return 0;
	if (b->nmarks == b->capmarks) {
		int cap = b->capmarks ? b->capmarks * 2 : 8;
		int *v = realloc(b->marks, (size_t)cap * sizeof(*v));
		if (!v)
			return -1;
		b->marks = v;
		b->capmarks = cap;
	}
	b->marks[b->nmarks++] = piece;
	return 0;
}

const char *build_get(const struct build *b, int key) {
	for (int i = 0; i < b->nvals; i++)
		if (b->vals[i].key == key)
			return b->vals[i].s;
	return NULL;
}

int build_set(struct build *b, int key, const char *s, size_t n) {
	int i = 0;
	while (i < b->nvals && b->vals[i].key != key)
		i++;
	if (n == 0) {
		if (i < b->nvals) {
			free(b->vals[i].s);
			b->vals[i] = b->vals[--b->nvals];
		}
		return 0;
	}
	char *v = malloc(n + 1);
	if (!v)
		return -1;
	memcpy(v, s, n);
	v[n] = '\0';
	if (i < b->nvals) {
		free(b->vals[i].s);
		b->vals[i].s = v;
		return 0;
	}
	if (b->nvals == b->capvals) {
		int cap = b->capvals ? b->capvals * 2 : 8;
		struct hval *nv = realloc(b->vals, (size_t)cap * sizeof(*nv));
		if (!nv) {
			free(v);
			return -1;
		}
		b->vals = nv;
		b->capvals = cap;
	}
	b->vals[b->nvals].key = key;
	b->vals[b->nvals].s = v;
	b->nvals++;
	return 0;
}

int build_copy(struct build *dst, const struct build *src) {
	build_free(dst);
	dst->task = src->task;
	dst->note = src->note;
	if (src->rest && !(dst->rest = strdup(src->rest)))
		return -1;
	for (int i = 0; i < src->nmarks; i++)
		if (build_mark(dst, src->marks[i], 1) < 0)
			return -1;
	for (int i = 0; i < src->nvals; i++)
		if (build_set(dst, src->vals[i].key, src->vals[i].s,
		              strlen(src->vals[i].s)) < 0)
			return -1;
	return 0;
}

int build_task(struct build *b, const struct ttome *t, int piece) {
	if (piece < 0 || piece >= t->npieces ||
	    t->pieces[piece].kind != TTOME_TASK || !t->pieces[piece].command.src)
		return -1;
	build_free(b);
	b->task = piece;
	b->note = piece;
	return 0;
}

const struct ttome_pattern *build_base(const struct ttome *t, int mode,
                                       const struct build *b) {
	if (b->task >= 0 && b->task < t->npieces)
		return &t->pieces[b->task].command;
	if (mode >= 0 && mode < t->npieces)
		return &t->pieces[mode].usage;
	return &t->usage;
}

static int build_namech(char c) {
	return isalnum((unsigned char)c) || c == '-' || c == '_';
}

static int build_has_word(const char *s, const char *word) {
	size_t n = strlen(word);
	if (!n)
		return 0;
	for (const char *p = s; (p = strstr(p, word)); p++)
		if ((p == s || !build_namech(p[-1])) && !build_namech(p[n]))
			return 1;
	return 0;
}

static int build_lit_names(const struct ttome_piece *pc, const char *lit) {
	for (int k = 0; k < pc->nnames; k++)
		if (build_has_word(lit, pc->names[k]))
			return 1;
	return 0;
}

int build_inline(const struct ttome *t, int mode, const struct build *b,
                 int piece) {
	const struct ttome_pattern *p = build_base(t, mode, b);
	if (piece < 0 || piece >= t->npieces)
		return -1;
	for (int i = 0; i < p->ntoks; i++)
		if (p->toks[i].kind == TTOME_LIT &&
		    build_lit_names(&t->pieces[piece], p->toks[i].text))
			return i;
	return -1;
}

struct walk {
	const struct ttome *t;
	const struct build *b;
	int mode;
	struct buf disp, cmd;
	struct hole *holes;
	int nholes, cap;
	int missing;
	int pending;
	int form, chosen;
	int inserted, options, block;
	int oom;
};

static int walk_marked_lit(const struct walk *w, const char *lit) {
	for (int i = 0; i < w->b->nmarks; i++) {
		int m = w->b->marks[i];
		if (m >= 0 && m < w->t->npieces &&
		    build_lit_names(&w->t->pieces[m], lit))
			return 1;
	}
	return 0;
}

static int walk_active(const struct walk *w, const struct ttome_pattern *p,
                       int owner, int i, int *act, int *end) {
	int a = 0;
	for (; i < p->ntoks; i++) {
		const struct ttome_tok *k = &p->toks[i];
		if (k->kind == TTOME_OPEN) {
			int e;
			int inner = walk_active(w, p, owner, i + 1, act, &e);
			act[i] = inner;
			if (e < p->ntoks)
				act[e] = inner;
			a |= inner;
			i = e;
		} else if (k->kind == TTOME_CLOSE) {
			*end = i;
			return a;
		} else if (k->kind == TTOME_HOLE) {
			const char *v = build_get(w->b, BUILD_KEY(owner, i));
			if (v && *v)
				a = 1;
		} else if (k->kind == TTOME_LIT && walk_marked_lit(w, k->text)) {
			a = 1;
		}
	}
	*end = i;
	return a;
}

static void walk_flush(struct walk *w) {
	if (w->pending && w->cmd.n && w->cmd.s[w->cmd.n - 1] != '\n')
		buf_addc(&w->cmd, ' ');
	w->pending = 0;
}

static int walk_safe(char c) {
	return isalnum((unsigned char)c) || strchr("@%+=:,./-_", c);
}

void build_quote(struct buf *out, const char *v, size_t n) {
	size_t i = 0;
	if (n >= 2 && v[0] == '~' && v[1] == '/') {
		buf_add(out, "~/", 2);
		i = 2;
	} else if (n == 1 && v[0] == '~') {
		buf_addc(out, '~');
		return;
	}
	int safe = i < n;
	for (size_t j = i; j < n && safe; j++)
		safe = walk_safe(v[j]);
	if (safe) {
		buf_add(out, v + i, n - i);
		return;
	}
	if (i == n)
		return;
	buf_addc(out, '\'');
	for (size_t j = i; j < n; j++) {
		if (v[j] == '\'')
			buf_adds(out, "'\\''");
		else
			buf_addc(out, v[j]);
	}
	buf_addc(out, '\'');
}

static void walk_value(struct walk *w, const char *v, int many) {
	walk_flush(w);
	size_t n = strlen(v);
	if (!many) {
		build_quote(&w->cmd, v, n);
		return;
	}
	int first = 1;
	for (size_t i = 0; i < n;) {
		while (i < n && isspace((unsigned char)v[i]))
			i++;
		size_t s = i;
		while (i < n && !isspace((unsigned char)v[i]))
			i++;
		if (i == s)
			break;
		if (!first)
			buf_addc(&w->cmd, ' ');
		build_quote(&w->cmd, v + s, i - s);
		first = 0;
	}
}

static void walk_pattern(struct walk *w, const struct ttome_pattern *p,
                         int owner, int top);

static int walk_outside(const struct walk *w) {
	for (int i = 0; i < w->b->nmarks; i++)
		if (build_inline(w->t, w->mode, w->b, w->b->marks[i]) < 0)
			return 1;
	return 0;
}

static void walk_form(struct walk *w, const struct ttome_piece *pc, int owner) {
	buf_adds(&w->disp, pc->nnames ? pc->names[0] : pc->head);
	walk_flush(w);
	buf_adds(&w->cmd, pc->nnames ? pc->names[0] : pc->head);
	if (!pc->nnames || !pc->arg.src)
		return;
	if (pc->sep == ' ') {
		buf_addc(&w->disp, ' ');
		w->pending = 1;
	}
	walk_pattern(w, &pc->arg, owner, 0);
}

static void walk_insert(struct walk *w, int trailing) {
	w->inserted = 1;
	int any = 0;
	for (int i = 0; i < w->b->nmarks; i++) {
		int m = w->b->marks[i];
		if (m < 0 || m >= w->t->npieces ||
		    build_inline(w->t, w->mode, w->b, m) >= 0)
			continue;
		if (w->block) {
			buf_adds(&w->disp, w->disp.n ? "\n    " : "");
			walk_flush(w);
			buf_adds(&w->cmd, w->cmd.n ? "\n    " : "");
		} else if (any || (w->disp.n && w->disp.s[w->disp.n - 1] != ' ' &&
		                   w->disp.s[w->disp.n - 1] != '\n')) {
			buf_addc(&w->disp, ' ');
			w->pending = 1;
		}
		walk_form(w, &w->t->pieces[m], m);
		any = 1;
	}
	if (any && trailing) {
		buf_addc(&w->disp, ' ');
		w->pending = 1;
	}
}

static void walk_lit(struct walk *w, const char *s, int quiet, int top) {
	for (; *s; s++) {
		int live = !quiet && w->form == w->chosen;
		if (*s == '\n' && top) {
			if (live && !w->inserted && !w->options && !w->block)
				walk_insert(w, 0);
			buf_addc(&w->disp, '\n');
			w->form++;
			w->pending = 0;
			continue;
		}
		buf_addc(&w->disp, *s);
		if (!live)
			continue;
		if (*s == ' ' || *s == '\t') {
			w->pending = 1;
		} else {
			walk_flush(w);
			buf_addc(&w->cmd, *s);
		}
	}
}

static void walk_hole(struct walk *w, const struct ttome_pattern *p, int owner,
                      int i, int quiet) {
	const struct ttome_tok *k = &p->toks[i];
	if (w->nholes == w->cap) {
		int cap = w->cap ? w->cap * 2 : 8;
		struct hole *v = realloc(w->holes, (size_t)cap * sizeof(*v));
		if (!v) {
			w->oom = 1;
			return;
		}
		w->holes = v;
		w->cap = cap;
	}
	struct hole *h = &w->holes[w->nholes];
	int live = !quiet && w->form == w->chosen;
	h->key = BUILD_KEY(owner, i);
	h->name = k->text;
	h->type = k->type && *k->type ? k->type : "text";
	h->required = live;
	h->many = (i + 1 < p->ntoks && p->toks[i + 1].kind == TTOME_REPEAT) ||
	          (i + 2 < p->ntoks && p->toks[i + 1].kind == TTOME_CLOSE &&
	           p->toks[i + 2].kind == TTOME_REPEAT);
	h->col = w->disp.n;
	const char *v = build_get(w->b, h->key);
	if (v) {
		buf_adds(&w->disp, v);
	} else {
		buf_addc(&w->disp, '<');
		buf_adds(&w->disp, k->text);
		buf_addc(&w->disp, '>');
	}
	h->len = w->disp.n - h->col;
	if (live && v) {
		walk_value(w, v, h->many);
	} else if (live) {
		walk_flush(w);
		buf_addc(&w->cmd, '<');
		buf_adds(&w->cmd, k->text);
		buf_addc(&w->cmd, '>');
		if (w->missing < 0)
			w->missing = w->nholes;
	}
	w->nholes++;
}

static void walk_pattern(struct walk *w, const struct ttome_pattern *p,
                         int owner, int top) {
	if (!p->ntoks)
		return;
	int *act = calloc((size_t)p->ntoks, sizeof(*act));
	if (!act) {
		w->oom = 1;
		return;
	}
	int end;
	walk_active(w, p, owner, 0, act, &end);
	int quiet = 0;
	for (int i = 0; i < p->ntoks && !w->oom; i++) {
		const struct ttome_tok *k = &p->toks[i];
		if (top && !quiet && !w->inserted && !w->options && !w->block &&
		    w->form == w->chosen && k->kind != TTOME_LIT && walk_outside(w))
			walk_insert(w, 1);
		switch (k->kind) {
		case TTOME_LIT:
			walk_lit(w, k->text, quiet, top);
			break;
		case TTOME_HOLE:
			walk_hole(w, p, owner, i, quiet);
			break;
		case TTOME_OPEN:
			if (!act[i]) {
				buf_addc(&w->disp, '[');
				quiet++;
			}
			break;
		case TTOME_CLOSE:
			if (!act[i]) {
				buf_addc(&w->disp, ']');
				if (quiet)
					quiet--;
			}
			break;
		case TTOME_REPEAT:
			if (quiet ||
			    (i > 0 && p->toks[i - 1].kind == TTOME_CLOSE && !act[i - 1]) ||
			    (i > 0 && p->toks[i - 1].kind == TTOME_HOLE &&
			     !build_get(w->b, BUILD_KEY(owner, i - 1))))
				buf_adds(&w->disp, "...");
			break;
		case TTOME_OPTIONS:
			if (top && !quiet && !w->block && walk_outside(w))
				walk_insert(w, 0);
			else
				buf_adds(&w->disp, "[options]");
			break;
		}
	}
	free(act);
}

static int walk_chosen(const struct walk *w, const struct ttome_pattern *p) {
	int form = 0;
	for (int i = 0; i < p->ntoks; i++) {
		const struct ttome_tok *k = &p->toks[i];
		if (k->kind == TTOME_LIT) {
			for (const char *s = k->text; *s; s++)
				form += *s == '\n';
		} else if (k->kind == TTOME_HOLE) {
			const char *v = build_get(w->b, BUILD_KEY(-1, i));
			if (v && *v)
				return form;
		}
	}
	return 0;
}

int build_shape(const struct ttome *t, int mode, const struct build *b,
                struct shape *s) {
	memset(s, 0, sizeof(*s));
	struct walk w;
	memset(&w, 0, sizeof(w));
	w.t = t;
	w.b = b;
	w.mode = mode;
	w.missing = -1;
	w.block = t->npaths > 0;
	const struct ttome_pattern *p = build_base(t, mode, b);
	for (int i = 0; i < p->ntoks; i++)
		w.options |= p->toks[i].kind == TTOME_OPTIONS;
	w.chosen = walk_chosen(&w, p);
	if (!p->src && !w.block && t->name) {
		buf_adds(&w.disp, t->name);
		buf_adds(&w.cmd, t->name);
	}
	walk_pattern(&w, p, -1, 1);
	if (!w.inserted && walk_outside(&w))
		walk_insert(&w, 0);
	if (b->rest && *b->rest && !w.block) {
		buf_addc(&w.disp, ' ');
		buf_adds(&w.disp, b->rest);
		w.pending = 1;
		walk_flush(&w);
		buf_adds(&w.cmd, b->rest);
	}
	s->text = buf_take(&w.disp);
	s->cmd = buf_take(&w.cmd);
	s->holes = w.holes;
	s->nholes = w.nholes;
	s->missing = w.missing;
	s->block = w.block;
	if (w.oom || !s->text || !s->cmd) {
		shape_free(s);
		return -1;
	}
	return 0;
}

void shape_free(struct shape *s) {
	free(s->text);
	free(s->cmd);
	free(s->holes);
	memset(s, 0, sizeof(*s));
	s->missing = -1;
}

int shape_find(const struct shape *s, int key) {
	for (int i = 0; i < s->nholes; i++)
		if (s->holes[i].key == key)
			return i;
	return -1;
}

int build_first_hole(const struct shape *s, const struct ttome *t, int mode,
                     const struct build *b, int piece) {
	int li = build_inline(t, mode, b, piece);
	const struct ttome_pattern *p = build_base(t, mode, b);
	for (int i = 0; i < s->nholes; i++) {
		int owner = BUILD_OWNER(s->holes[i].key);
		int tok = BUILD_TOK(s->holes[i].key);
		if (li < 0 && owner == piece)
			return i;
		if (li < 0 || owner != -1 || tok <= li)
			continue;
		for (int j = li + 1; j < tok; j++)
			if (p->toks[j].kind == TTOME_OPEN || p->toks[j].kind == TTOME_CLOSE)
				return -1;
		return i;
	}
	return -1;
}

static int build_in_list(const char *list, const char *v) {
	size_t n = strlen(v);
	for (const char *p = list; *p;) {
		while (*p == ' ' || *p == '\t')
			p++;
		const char *e = p;
		while (*e && *e != ' ' && *e != '\t')
			e++;
		if ((size_t)(e - p) == n && memcmp(p, v, n) == 0)
			return 1;
		p = e;
	}
	return 0;
}

int build_valid(const char *type, const char *values, const char *v) {
	if (!v || !*v)
		return 1;
	if (strcmp(type, "number") == 0) {
		const char *p = v + (*v == '-');
		if (!*p)
			return 0;
		for (; *p; p++)
			if (!isdigit((unsigned char)*p))
				return 0;
		return 1;
	}
	if (strcmp(type, "port") == 0) {
		long n = 0;
		for (const char *p = v; *p; p++) {
			if (!isdigit((unsigned char)*p) || p - v > 5)
				return 0;
			n = n * 10 + (*p - '0');
		}
		return n >= 1 && n <= 65535;
	}
	if (strcmp(type, "host") == 0) {
		for (const char *p = v; *p; p++)
			if (!isalnum((unsigned char)*p) && !strchr(".-:_[]%", *p))
				return 0;
		return 1;
	}
	if (strcmp(type, "user") == 0) {
		if (!isalpha((unsigned char)*v) && *v != '_')
			return 0;
		for (const char *p = v + 1; *p; p++)
			if (!isalnum((unsigned char)*p) && !strchr("_.-", *p) &&
			    !(*p == '$' && !p[1]))
				return 0;
		return 1;
	}
	if (values)
		return build_in_list(values, v);
	return 1;
}

static void load_push(struct lword **v, int *n, int *cap, char *text,
                      const char *raw, size_t rawn, int *oom) {
	if (!text) {
		*oom = 1;
		return;
	}
	if (*n == *cap) {
		int nc = *cap ? *cap * 2 : 8;
		struct lword *nv = realloc(*v, (size_t)nc * sizeof(*nv));
		if (!nv) {
			free(text);
			*oom = 1;
			return;
		}
		*v = nv;
		*cap = nc;
	}
	(*v)[(*n)++] = (struct lword){text, raw, rawn};
}

int build_split(const char *line, struct lword **out, int *n) {
	int cap = 0, oom = 0;
	*out = NULL;
	*n = 0;
	const char *p = line;
	for (;;) {
		while (*p == ' ' || *p == '\t' || *p == '\n')
			p++;
		if (!*p)
			break;
		const char *start = p;
		struct buf b = {0};
		while (*p && *p != ' ' && *p != '\t' && *p != '\n') {
			if (*p == '\'') {
				for (p++; *p && (*p != '\'' || p[1] == '\''); p++) {
					if (*p == '\'')
						p++;
					buf_addc(&b, *p);
				}
				if (*p)
					p++;
			} else if (*p == '"') {
				for (p++; *p && *p != '"'; p++) {
					if (*p == '\\' && p[1] && strchr("\"\\$`", p[1]))
						p++;
					buf_addc(&b, *p);
				}
				if (*p)
					p++;
			} else if (*p == '\\' && p[1]) {
				buf_addc(&b, p[1]);
				p += 2;
			} else {
				buf_addc(&b, *p++);
			}
		}
		char *text = b.s ? buf_take(&b) : strdup("");
		oom |= b.oom;
		load_push(out, n, &cap, text, start, (size_t)(p - start), &oom);
	}
	if (oom) {
		build_split_free(*out, *n);
		*out = NULL;
		*n = 0;
		return -1;
	}
	return 0;
}

void build_split_free(struct lword *w, int n) {
	for (int i = 0; i < n; i++)
		free(w[i].text);
	free(w);
}

static int mode_takes_word(const struct ttome *t, const char *w) {
	for (int k = 0; k < t->npieces; k++) {
		const struct ttome_piece *pc = &t->pieces[k];
		for (int m = 0; pc->kind == TTOME_FLAG && m < pc->nnames; m++) {
			if (strcmp(pc->names[m], w) != 0 || pc->sep != ' ')
				continue;
			for (int j = 0; j < pc->arg.ntoks; j++)
				if (pc->arg.toks[j].kind == TTOME_HOLE)
					return 1;
		}
	}
	return 0;
}

int build_mode_of(const struct ttome *t, const struct lword *w, int n,
                  int *at) {
	*at = -1;
	for (int i = 0; i < n; i++) {
		const char *s = w[i].text;
		if (s[0] != '-' || strcmp(s, "--") == 0)
			return -1;
		for (int k = 0; k < t->npieces; k++)
			if (t->pieces[k].kind == TTOME_MODE &&
			    strcmp(t->pieces[k].head, s) == 0) {
				*at = i;
				return k;
			}
		if (mode_takes_word(t, s))
			i++;
	}
	return -1;
}

struct load {
	const struct ttome *t;
	int mode;
	struct build *b;
	const struct ttome_pattern *p;
	const struct lword *w;
	int n, skip;
	int oom;
};

static int load_next(const struct load *l, int i) {
	for (i++; i < l->n && i == l->skip; i++)
		;
	return i < l->n ? i : -1;
}

static int load_hole_after(const struct ttome_pattern *p, int lit) {
	if (lit < 0 || lit + 1 >= p->ntoks || p->toks[lit + 1].kind != TTOME_HOLE)
		return -1;
	return lit + 1;
}

static int load_flag_arg(const struct ttome_pattern *p, int tok) {
	if (tok < 1 || p->toks[tok - 1].kind != TTOME_LIT)
		return 0;
	const char *lit = p->toks[tok - 1].text;
	size_t n = strlen(lit);
	while (n && lit[n - 1] == ' ')
		n--;
	size_t s = n;
	while (s && lit[s - 1] != ' ' && lit[s - 1] != '[' && lit[s - 1] != '\n')
		s--;
	return s < n && lit[s] == '-';
}

static int load_mark(const char *s, size_t n) {
	if (n < 3 || s[0] != '<' || s[n - 1] != '>')
		return 0;
	for (size_t i = 1; i + 1 < n; i++)
		if (!isalnum((unsigned char)s[i]) && s[i] != '_' && s[i] != '-')
			return 0;
	return 1;
}

static void load_set(struct load *l, int key, const char *s, size_t n,
                     int join) {
	if (load_mark(s, n))
		return;
	const char *old = join ? build_get(l->b, key) : NULL;
	if (!old) {
		if (build_set(l->b, key, s, n) < 0)
			l->oom = 1;
		return;
	}
	struct buf v = {0};
	buf_adds(&v, old);
	buf_addc(&v, ' ');
	buf_add(&v, s, n);
	if (v.oom || build_set(l->b, key, v.s, v.n) < 0)
		l->oom = 1;
	buf_free(&v);
}

static void load_arg(struct load *l, int piece, const char *text) {
	const struct ttome_pattern *ap = &l->t->pieces[piece].arg;
	size_t len = strlen(text), pos = 0;
	int pending = -1;
	for (int k = 0; k < ap->ntoks; k++) {
		const struct ttome_tok *tok = &ap->toks[k];
		if (tok->kind == TTOME_HOLE) {
			pending = k;
			continue;
		}
		if (tok->kind != TTOME_LIT || !*tok->text)
			continue;
		size_t ll = strlen(tok->text);
		if (pending >= 0) {
			const char *at = strstr(text + pos, tok->text);
			if (!at)
				break;
			load_set(l, BUILD_KEY(piece, pending), text + pos,
			         (size_t)(at - text) - pos, 0);
			pending = -1;
			pos = (size_t)(at - text) + ll;
		} else if (strncmp(text + pos, tok->text, ll) == 0) {
			pos += ll;
		} else if (k > 0) {
			break;
		}
	}
	if (pending >= 0 && pos < len)
		load_set(l, BUILD_KEY(piece, pending), text + pos, len - pos, 0);
}

static int load_has_hole(const struct ttome_pattern *p) {
	for (int k = 0; k < p->ntoks; k++)
		if (p->toks[k].kind == TTOME_HOLE)
			return 1;
	return 0;
}

static int load_target(const struct load *l, int piece) {
	int li = build_inline(l->t, l->mode, l->b, piece);
	if (li >= 0)
		return load_hole_after(l->p, li);
	return load_has_hole(&l->t->pieces[piece].arg) ? -2 : -1;
}

static void load_value(struct load *l, int piece, int target, const char *v) {
	if (target >= 0)
		load_set(l, BUILD_KEY(-1, target), v, strlen(v), 0);
	else if (target == -2)
		load_arg(l, piece, v);
}

static int load_short(struct load *l, int *i) {
	const char *s = l->w[*i].text;
	if (s[1] == '-' || strlen(s) < 3)
		return 0;
	int pieces[32];
	int n = 0;
	for (const char *c = s + 1; *c && n < 32; c++) {
		int found = -1;
		for (int k = 0; k < l->t->npieces && found < 0; k++) {
			const struct ttome_piece *pc = &l->t->pieces[k];
			for (int m = 0; pc->kind == TTOME_FLAG && m < pc->nnames; m++)
				if (pc->names[m][0] == '-' && pc->names[m][1] == *c &&
				    !pc->names[m][2])
					found = k;
		}
		if (found < 0)
			return 0;
		pieces[n++] = found;
		if (load_target(l, found) != -1) {
			for (int k = 0; k < n; k++)
				if (build_mark(l->b, pieces[k], 1) < 0)
					l->oom = 1;
			const char *v = c[1] ? c + 1 : NULL;
			int j = v ? -1 : load_next(l, *i);
			if (!v && j >= 0) {
				v = l->w[j].text;
				*i = j;
			}
			if (v)
				load_value(l, found, load_target(l, found), v);
			return 1;
		}
	}
	for (int k = 0; k < n; k++)
		if (build_mark(l->b, pieces[k], 1) < 0)
			l->oom = 1;
	return 1;
}

static int load_flag(struct load *l, int *i) {
	const char *s = l->w[*i].text;
	for (int k = 0; k < l->t->npieces; k++) {
		const struct ttome_piece *pc = &l->t->pieces[k];
		if (pc->kind != TTOME_FLAG && pc->kind != TTOME_KEY)
			continue;
		for (int m = 0; m < pc->nnames; m++) {
			size_t nl = strlen(pc->names[m]);
			if (strncmp(s, pc->names[m], nl) != 0)
				continue;
			const char *tail = s + nl;
			int target = load_target(l, k);
			const struct ttome_tok *lead =
			    pc->arg.ntoks ? &pc->arg.toks[0] : NULL;
			if (*tail) {
				if (target == -1 ||
				    (pc->sep == ' ' && nl > 2 && *tail != '=') ||
				    (!pc->sep && nl > 2 && lead && lead->kind == TTOME_LIT &&
				     strncmp(tail, lead->text, strlen(lead->text)) != 0))
					continue;
				if (pc->sep == ' ' && *tail == '=')
					tail++;
			}
			if (build_mark(l->b, k, 1) < 0)
				l->oom = 1;
			if (target == -1)
				return 1;
			int j = *tail ? -1 : load_next(l, *i);
			if (*tail) {
				load_value(l, k, target, tail);
			} else if (j >= 0) {
				load_value(l, k, target, l->w[j].text);
				*i = j;
			}
			return 1;
		}
	}
	return load_short(l, i);
}

static int load_literal(struct load *l, int *i) {
	for (int k = 0; k < l->p->ntoks; k++) {
		if (l->p->toks[k].kind != TTOME_LIT ||
		    !build_has_word(l->p->toks[k].text, l->w[*i].text))
			continue;
		int hole = load_hole_after(l->p, k);
		int j = load_next(l, *i);
		if (hole >= 0 && j >= 0) {
			load_value(l, -1, hole, l->w[j].text);
			*i = j;
		}
		return 1;
	}
	return 0;
}

static int load_many(const struct ttome_pattern *p, int tok) {
	return (tok + 1 < p->ntoks && p->toks[tok + 1].kind == TTOME_REPEAT) ||
	       (tok + 2 < p->ntoks && p->toks[tok + 1].kind == TTOME_CLOSE &&
	        p->toks[tok + 2].kind == TTOME_REPEAT);
}

int build_load(const struct ttome *t, int mode, struct build *b,
               const struct lword *w, int n, int skip) {
	struct load l = {t, mode, b, build_base(t, mode, b), w, n, skip, 0};
	int pos[64], npos = 0;
	for (int k = 0; k < l.p->ntoks && npos < 64; k++)
		if (l.p->toks[k].kind == TTOME_HOLE && !load_flag_arg(l.p, k))
			pos[npos++] = k;
	struct buf rest = {0};
	int next = 0, tail = 0, dashdash = 0;
	for (int i = 0; i < n && !l.oom; i++) {
		if (i == skip)
			continue;
		const char *s = w[i].text;
		if (tail) {
			load_set(&l, BUILD_KEY(-1, pos[npos - 1]), s, strlen(s), 1);
			continue;
		}
		if (!dashdash && s[0] == '-' && s[1]) {
			if (strcmp(s, "--") == 0) {
				dashdash = 1;
				continue;
			}
			if (load_flag(&l, &i) || load_literal(&l, &i))
				continue;
		} else if (next < npos) {
			int key = BUILD_KEY(-1, pos[next]);
			load_set(&l, key, s, strlen(s), 1);
			if (next == npos - 1) {
				tail = 1;
			} else if (!load_many(l.p, pos[next])) {
				next++;
			} else {
				int left = 0;
				for (int j = load_next(&l, i); j >= 0; j = load_next(&l, j))
					left += w[j].text[0] != '-';
				if (left <= npos - next - 1)
					next++;
			}
			continue;
		}
		if (rest.n)
			buf_addc(&rest, ' ');
		buf_add(&rest, w[i].raw, w[i].rawn);
	}
	free(b->rest);
	b->rest = rest.n ? buf_take(&rest) : NULL;
	buf_free(&rest);
	return l.oom ? -1 : 0;
}
