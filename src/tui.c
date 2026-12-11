#include "tui.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "draw.h"
#include "term.h"

#define TUI_ESC_MS 30

static volatile sig_atomic_t tui_resized;

static void tui_winch(int sig) {
	(void)sig;
	tui_resized = 1;
}

void tui_open(struct core *c, const struct tui_ops *ops, enum core_act a) {
	if (a != CORE_OPEN)
		return;
	struct ttome *t = ops->load(ops->ctx, &c->want);
	if (t) {
		core_show(c, t);
		return;
	}
	char msg[CORE_NAME + 16];
	snprintf(msg, sizeof(msg), "no page for %s", c->want.name);
	core_fail(c, msg);
}

void tui_serve(struct core *c, const struct tui_ops *ops) {
	if (c->need_values) {
		char **v = NULL;
		int n = 0;
		if (ops->values(ops->ctx, &c->vreq, &v, &n) < 0)
			n = 0;
		core_values(c, v, n);
		for (int i = 0; i < n; i++)
			free(v[i]);
		free(v);
	}
	if (c->need_current) {
		char *out = c->cur_cmd ? ops->current(ops->ctx, c->cur_cmd) : NULL;
		core_current(c, out);
		free(out);
	}
}

static int tui_run_cmd(struct core *c, const struct tui_ops *ops,
                       struct term *t) {
	if (term_pause(t) < 0)
		return -1;
	term_put(t->out, "$ ", 2);
	term_put(t->out, c->out, strlen(c->out));
	term_put(t->out, "\n", 1);
	int status = ops->run(ops->ctx, c->out);
	static const char wait[] = "\n[press a key to go back to tome]";
	term_put(t->out, wait, sizeof(wait) - 1);
	if (term_resume(t) < 0)
		return -1;
	t->keys.n = 0;
	while (!t->keys.n)
		if (term_read(t, -1) < 0)
			return -1;
	t->keys.n = 0;
	core_ran(c, status);
	return 0;
}

static enum tui_end tui_act(struct core *c, const struct tui_ops *ops,
                            struct term *t, enum core_act a, char **out) {
	switch (a) {
	case CORE_QUIT:
		return TUI_QUIT;
	case CORE_SEND:
		*out = strdup(c->out);
		return *out ? TUI_SEND : TUI_ERROR;
	case CORE_COPY: {
		struct buf b = {0};
		term_copy(&b, c->out, strlen(c->out));
		if (!b.oom)
			term_put(t->out, b.s, b.n);
		buf_free(&b);
		break;
	}
	case CORE_RUN:
		if (tui_run_cmd(c, ops, t) < 0)
			return TUI_ERROR;
		break;
	case CORE_OPEN:
		tui_open(c, ops, a);
		break;
	case CORE_NONE:
		break;
	}
	return (enum tui_end) - 1;
}

static enum core_act tui_key(struct core *c, const struct frame *f,
                             const struct key *k) {
	if (k->code == KEY_MOUSE) {
		const struct zone *z = frame_zone(f, k->x, k->y);
		return core_click(c, z ? z->kind : ZONE_NONE, z ? z->ref : 0);
	}
	if (k->code == 'c' && k->mods == MOD_CTRL)
		return CORE_QUIT;
	return core_key(c, k);
}

enum tui_end tui_run(struct core *c, const struct tui_ops *ops, int ascii,
                     char **out) {
	struct term t;
	struct frame f = {0};
	*out = NULL;
	struct sigaction sa, old;
	memset(&sa, 0, sizeof(sa));
	sigemptyset(&sa.sa_mask);
	sa.sa_handler = tui_winch;
	sigaction(SIGWINCH, &sa, &old);
	sigset_t block, mask;
	sigemptyset(&block);
	sigaddset(&block, SIGWINCH);
	sigprocmask(SIG_BLOCK, &block, &mask);
	sigdelset(&mask, SIGWINCH);
	if (term_open(&t, STDIN_FILENO, STDOUT_FILENO) < 0) {
		sigprocmask(SIG_UNBLOCK, &block, NULL);
		sigaction(SIGWINCH, &old, NULL);
		return TUI_ERROR;
	}
	t.mask = &mask;
	int w, h;
	term_size(&t, &w, &h);
	core_resize(c, w, h);
	enum tui_end end = (enum tui_end) - 1;
	int dirty = 1;
	while (end == (enum tui_end) - 1) {
		if (tui_resized) {
			tui_resized = 0;
			term_size(&t, &w, &h);
			core_resize(c, w, h);
			dirty = 1;
		}
		size_t used = 0;
		struct key k;
		if (t.keys.n) {
			used = key_decode(t.keys.s, t.keys.n, 0, &k);
			if (!used) {
				int r = term_read(&t, TUI_ESC_MS);
				if (r < 0) {
					end = TUI_ERROR;
					break;
				}
				if (r > 0)
					continue;
				used = key_decode(t.keys.s, t.keys.n, 1, &k);
			}
		}
		if (used) {
			if (used == 1 && t.keys.s[0] == '\n') {
				k.code = KEY_ENTER;
				k.mods = 0;
			}
			enum core_act a = tui_key(c, &f, &k);
			memmove(t.keys.s, t.keys.s + used, t.keys.n - used);
			t.keys.n -= used;
			end = tui_act(c, ops, &t, a, out);
			tui_serve(c, ops);
			dirty = 1;
			if (t.keys.n)
				continue;
		}
		if (end != (enum tui_end) - 1)
			break;
		if (c->oom) {
			end = TUI_ERROR;
			break;
		}
		if (dirty) {
			if (draw(c, ascii, &f) < 0 || term_show(&t, &f) < 0) {
				end = TUI_ERROR;
				break;
			}
			dirty = 0;
		}
		if (term_read(&t, -1) < 0)
			end = TUI_ERROR;
	}
	frame_free(&f);
	term_close(&t);
	sigprocmask(SIG_UNBLOCK, &block, NULL);
	sigaction(SIGWINCH, &old, NULL);
	if (end == TUI_ERROR)
		fprintf(stderr, "tome: the terminal failed\n");
	return end;
}
