#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "cli.h"
#include "core.h"
#include "fx.h"
#include "index.h"
#include "out.h"
#include "tui.h"

static struct ttome *main_load(void *ctx, const struct target *want) {
	return fx_load(ctx, want);
}

static int main_values(void *ctx, const struct vreq *r, char ***v, int *n) {
	(void)ctx;
	return fx_values(r, v, n);
}

static char *main_current(void *ctx, const char *cmd) {
	(void)ctx;
	char *out;
	return fx_capture(cmd, FX_TIMEOUT_MS, FX_OUT_MAX, &out) == 0 ? out : NULL;
}

static int main_run(void *ctx, const char *cmd) {
	(void)ctx;
	return fx_run(cmd);
}

struct cmdline {
	struct lword *w;
	int n, used;
};

static int main_assign(const char *s) {
	if (!isalpha((unsigned char)*s) && *s != '_')
		return 0;
	while (isalnum((unsigned char)*s) || *s == '_')
		s++;
	return *s == '=';
}

static int main_line(const struct catalog *cat, const char *text,
                     struct cmdline *l, struct target *want) {
	memset(want, 0, sizeof(*want));
	if (build_split(text, &l->w, &l->n) < 0)
		return -1;
	int first = 0;
	while (first < l->n && main_assign(l->w[first].text))
		first++;
	if (first == l->n)
		return -1;
	const char *cmd = l->w[first].text;
	const char *slash = strrchr(cmd, '/');
	if (slash && slash[1])
		cmd = slash + 1;
	l->used = first + 1;
	snprintf(want->name, sizeof(want->name), "%s", cmd);
	if (first + 1 < l->n && l->w[first + 1].text[0] != '-') {
		char two[CORE_NAME];
		int k = snprintf(two, sizeof(two), "%s %s", cmd, l->w[first + 1].text);
		int i = k > 0 && (size_t)k < sizeof(two) ? cat_find(cat, two) : -1;
		if (i >= 0 && cat->v[i].parent) {
			snprintf(want->name, sizeof(want->name), "%s", cat->v[i].name);
			l->used = first + 2;
		}
	}
	return 0;
}

static int main_target(const struct cli *cl, struct target *want) {
	memset(want, 0, sizeof(*want));
	size_t n = 0;
	for (int i = 0; i < cl->nnames; i++) {
		size_t l = strlen(cl->names[i]);
		if (n + l + 2 > sizeof(want->name))
			return -1;
		if (i)
			want->name[n++] = ' ';
		memcpy(want->name + n, cl->names[i], l);
		n += l;
	}
	want->name[n] = '\0';
	if (cl->section) {
		if (strlen(cl->section) >= sizeof(want->section))
			return -1;
		strcpy(want->section, cl->section);
	}
	return 0;
}

static int main_text(const struct cli *cl, const struct fx *fx,
                     const struct target *want) {
	const struct catalog *cat = &fx->ix->cat;
	if (cl->nnames == 0 && !cl->line)
		return out_library(stdout, cat) < 0 ? 1 : 0;
	struct ttome *t = fx_load(fx, want);
	if (!t) {
		fprintf(stderr, "%s: no page for %s\n",
		        cl->prog == PROG_MAN ? "man" : "tome", want->name);
		return 1;
	}
	int rc = out_page(stdout, cat, t, OUT_WIDTH);
	ttome_free(t);
	return rc < 0 ? 1 : 0;
}

static int main_tui(const struct cli *cl, const struct fx *fx,
                    const struct target *want, const struct cmdline *l) {
	struct tui_ops ops = {(void *)fx, main_load, main_values, main_current,
	                      main_run};
	struct core c;
	core_init(&c, &fx->ix->cat, 80, 24);
	if (cl->nnames == 0 && !l) {
		core_library(&c);
	} else {
		c.want = *want;
		struct ttome *t = fx_load(fx, want);
		if (!t) {
			fprintf(stderr, "%s: no page for %s\n",
			        cl->prog == PROG_MAN ? "man" : "tome", want->name);
			core_free(&c);
			return 1;
		}
		core_show(&c, t);
		if (l)
			core_line(&c, l->w + l->used, l->n - l->used);
		tui_serve(&c, &ops);
	}
	const char *term = getenv("TERM");
	int ascii = term && strcmp(term, "linux") == 0;
	char *out = NULL;
	enum tui_end end = tui_run(&c, &ops, ascii, &out);
	core_free(&c);
	if (end == TUI_SEND) {
		fx_send(out, 1);
		free(out);
	}
	return end == TUI_ERROR ? 1 : 0;
}

int main(int argc, char **argv) {
	struct cli cl;
	enum cli_mode mode = cli_parse(argc, argv, &cl);
	switch (mode) {
	case CLI_VERSION:
		printf("tundra-tome %s\n", TUNDRA_TOME_VERSION);
		return 0;
	case CLI_HELP:
		cli_usage(stdout, cl.prog);
		return 0;
	case CLI_USAGE:
		cli_usage(stderr, cl.prog);
		return 2;
	default:
		break;
	}
	struct target want;
	if (mode != CLI_LINE && main_target(&cl, &want) < 0) {
		fprintf(stderr, "tome: name too long\n");
		return 2;
	}
	char cache[4096];
	struct index_conf conf;
	index_conf_default(&conf, cache, sizeof(cache));
	struct index ix;
	if (index_load(&ix, &conf) < 0) {
		fprintf(stderr, "tome: out of memory\n");
		index_free(&ix);
		return 1;
	}
	struct fx fx = {&ix, conf.manpath};
	struct cmdline line = {0};
	int rc;
	if (mode == CLI_LINE && main_line(&ix.cat, cl.line, &line, &want) < 0) {
		build_split_free(line.w, line.n);
		index_free(&ix);
		cli_usage(stderr, cl.prog);
		return 2;
	}
	if (mode == CLI_APROPOS) {
		int n = out_apropos(stdout, &ix.cat, cl.names, cl.nnames);
		if (n == 0)
			fprintf(stderr, "%s: nothing appropriate\n",
			        cl.prog == PROG_MAN ? "man" : "apropos");
		rc = n > 0 ? 0 : 1;
	} else if (mode == CLI_WHATIS) {
		int miss = 0;
		for (int i = 0; i < cl.nnames; i++)
			if (out_whatis(stdout, &ix.cat, cl.names[i]) == 0) {
				fprintf(stderr, "%s: nothing appropriate\n", cl.names[i]);
				miss = 1;
			}
		rc = miss;
	} else if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
		rc = main_text(&cl, &fx, &want);
	} else {
		rc = main_tui(&cl, &fx, &want, mode == CLI_LINE ? &line : NULL);
	}
	build_split_free(line.w, line.n);
	index_free(&ix);
	return rc;
}
