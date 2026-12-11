#ifndef TOME_FAKE_H
#define TOME_FAKE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "keys.h"

struct fake {
	const char *name;
	const char *text;
};

static const struct fake tomes[] = {
    {"git", "name = git\n"
            "brief = the stupid content tracker\n"
            "shelf = development\n"
            "usage = git <command:text> [options]\n"
            "flag -C <path:dir> {\n"
            "\tbrief = run as if started in <path>\n"
            "}\n"},
    {"git commit", "name = git commit\n"
                   "parent = git\n"
                   "brief = record changes\n"
                   "usage = git commit [options]\n"
                   "flag -m, --message <msg:text> {\n"
                   "\tbrief = the commit message\n"
                   "}\n"},
    {"git push", "name = git push\n"
                 "parent = git\n"
                 "brief = update remote refs\n"
                 "usage = git push [options]\n"},
    {"scp", "name = scp\n"
            "with = ssh\n"
            "brief = secure copy over ssh\n"
            "shelf = network\n"
            "usage = scp [options] <source:file> <target:text>\n"
            "flag -r {\n"
            "\tbrief = copy directories\n"
            "}\n"},
    {"ssh", "name = ssh\n"
            "brief = OpenSSH remote login client\n"
            "shelf = network\n"
            "usage = ssh [options] <destination:ssh-host> [<command:text>]\n"
            "type ssh-host {\n"
            "\trun = echo web\n"
            "}\n"
            "task Run a command on another machine {\n"
            "\tkeys = remote command execute\n"
            "\tcommand = ssh -t <alias:ssh-host> <command:text>\n"
            "\ttext = \"Runs <command> on <alias>.\"\n"
            "}\n"
            "concept known hosts {\n"
            "\tkeys = fingerprint host key\n"
            "\ttext = \"The keys of the machines you know.\"\n"
            "}\n"
            "flag -L <port:port>:<host:host>:<hostport:port> {\n"
            "\tbrief = local port forwarding\n"
            "\texample = ssh -N -L 8080:localhost:80 web\n"
            "\ttext = \"Connections to <port> on this machine are forwarded\n"
            "\tthrough the server to <host>:<hostport>. See [[ssh_config]].\"\n"
            "}\n"
            "flag -v {\n"
            "\tbrief = verbose\n"
            "}\n"
            "flag -F <file:file> {\n"
            "\tbrief = configuration file\n"
            "\ttext = \"Uses <file> instead of [[~/.ssh/config]].\"\n"
            "}\n"
            "file ~/.ssh/config {\n"
            "\tbrief = per-user configuration\n"
            "}\n"
            "env SSH_AUTH_SOCK {\n"
            "\tbrief = agent socket\n"
            "}\n"
            "exit 255 {\n"
            "\tbrief = an error occurred\n"
            "}\n"},
    {"ssh-keygen", "name = ssh-keygen\n"
                   "brief = key generation\n"
                   "shelf = security\n"
                   "usage = ssh-keygen [options]\n"
                   "type hash {\n"
                   "\tvalues = md5 sha256\n"
                   "}\n"
                   "flag -v {\n"
                   "\tbrief = verbose\n"
                   "}\n"
                   "flag -E <hash:hash> {\n"
                   "\tbrief = hash of the fingerprint\n"
                   "}\n"
                   "flag -f <file:file> {\n"
                   "\tbrief = key file\n"
                   "}\n"
                   "flag -b <bits:number> {\n"
                   "\tbrief = bits of the key\n"
                   "}\n"
                   "mode -l {\n"
                   "\tbrief = show the fingerprint of a key\n"
                   "\tusage = ssh-keygen -l [-v] [-E <hash:hash>] -f "
                   "<file:file>\n"
                   "}\n"},
    {"ssh_config", "name = ssh_config\n"
                   "path = ~/.ssh/config\n"
                   "with = ssh\n"
                   "brief = OpenSSH client configuration\n"
                   "shelf = network\n"
                   "usage = Host <alias:text>\n"
                   "current = ssh -G <alias:ssh-host>\n"
                   "key IdentityFile <file:file> {\n"
                   "\tbrief = private key to use\n"
                   "}\n"},
};

static const char ls_page[] = ".TH LS 1\n"
                              ".SH NAME\n"
                              "ls \\- list directory contents\n"
                              ".SH SYNOPSIS\n"
                              ".B ls\n"
                              "[\\fIOPTION\\fR]... [\\fIFILE\\fR]...\n"
                              ".SH DESCRIPTION\n"
                              "List information about the FILEs.\n"
                              ".TP\n"
                              "\\fB\\-a\\fR, \\fB\\-\\-all\\fR\n"
                              "do not ignore entries starting with .\n"
                              ".SH \"SEE ALSO\"\n"
                              ".BR dircolors (1),\n"
                              ".MR ssh 1\n";

#define NTOMES ((int)(sizeof(tomes) / sizeof(*tomes)))

static struct cat_entry entries[NTOMES];
static struct ttome *parsed[NTOMES];
static struct cat_piece cpieces[256];
static struct catalog cat = {entries, NTOMES, cpieces, 0};
static struct core c;
static enum core_act last;

static struct ttome *load(const char *name, const char *section) {
	struct ttome_error err;
	if (strcmp(name, "ls") == 0)
		return ttome_troff(ls_page, sizeof(ls_page) - 1, &err);
	int i = cat_find(&cat, name);
	for (int k = 0; i < 0 && k < NTOMES; k++)
		for (int p = 0; p < parsed[k]->npaths; p++)
			if (strcmp(parsed[k]->paths[p], name) == 0)
				i = k;
	(void)section;
	if (i < 0)
		return NULL;
	return ttome_parse(tomes[i].text, strlen(tomes[i].text), &err);
}

static void answer(void) {
	static char web[] = "web", db[] = "db";
	char *v[] = {web, db};
	if (c.need_values)
		core_values(&c, v, 2);
	if (c.need_current)
		core_current(&c, "identityfile ~/.ssh/id_ed25519\nport 22\n"
		                 "identityfile ~/.ssh/id_rsa\n");
}

static void resolve(enum core_act a) {
	last = a;
	if (a == CORE_OPEN) {
		struct ttome *t = load(c.want.name, c.want.section);
		if (t) {
			core_show(&c, t);
		} else {
			char msg[300];
			snprintf(msg, sizeof(msg), "no page for %s", c.want.name);
			core_fail(&c, msg);
		}
	}
	answer();
}

static const struct {
	const char *name;
	uint32_t code;
	unsigned mods;
} names[] = {
    {"Tab", KEY_TAB, 0},
    {"Esc", KEY_ESC, 0},
    {"Down", KEY_DOWN, 0},
    {"Up", KEY_UP, 0},
    {"C-o", 'o', MOD_CTRL},
    {"Enter", KEY_ENTER, 0},
    {"S-Enter", KEY_ENTER, MOD_SHIFT},
    {"S-Tab", KEY_TAB, MOD_SHIFT},
    {"C-j", 'j', MOD_CTRL},
    {"C-k", 'k', MOD_CTRL},
    {"C-u", 'u', MOD_CTRL},
    {"BS", KEY_BACKSPACE, 0},
};

static void feed(const char *keys) {
	for (const char *p = keys; *p;) {
		struct key k = {0};
		if (*p == '<' && strchr(p, '>')) {
			const char *e = strchr(p, '>');
			for (size_t i = 0; i < sizeof(names) / sizeof(*names); i++)
				if (strlen(names[i].name) == (size_t)(e - p - 1) &&
				    strncmp(names[i].name, p + 1, (size_t)(e - p - 1)) == 0) {
					k.code = names[i].code;
					k.mods = names[i].mods;
				}
			p = e + 1;
		} else {
			k.code = (unsigned char)*p++;
		}
		resolve(core_key(&c, &k));
	}
}

static void start(const char *page, int w, int h) {
	core_free(&c);
	core_init(&c, &cat, w, h);
	if (!*page)
		core_library(&c);
	else
		resolve(core_open(&c, page));
	last = CORE_NONE;
}

static inline const char *page_name(void) {
	static char buf[600];
	if (!c.t)
		return "library";
	snprintf(buf, sizeof(buf), "%s%s%s", c.at.name, c.at.mode[0] ? " " : "",
	         c.at.mode);
	return buf;
}

static inline const char *cursor(void) {
	if (c.focus == FOCUS_RELATED)
		return c.pg.nrel ? c.pg.rel[c.rcur] : "";
	return c.pg.nlines ? c.pg.lines[c.cur].text : "";
}

static int fake_setup(void) {
	for (int i = 0; i < NTOMES; i++) {
		struct ttome_error err;
		parsed[i] = ttome_parse(tomes[i].text, strlen(tomes[i].text), &err);
		if (!parsed[i]) {
			printf("# %s: %d: %s\n", tomes[i].name, err.line, err.msg);
			return -1;
		}
		entries[i].name = parsed[i]->name;
		entries[i].brief = parsed[i]->brief;
		entries[i].shelf = parsed[i]->shelf;
		entries[i].parent = parsed[i]->parent;
		entries[i].with = parsed[i]->with;
		entries[i].paths = parsed[i]->paths;
		entries[i].npaths = parsed[i]->npaths;
		for (int k = 0; k < parsed[i]->npieces; k++) {
			const struct ttome_piece *pc = &parsed[i]->pieces[k];
			struct cat_piece *cp = &cpieces[cat.np++];
			cp->entry = i;
			cp->kind = pc->kind;
			cp->head = pc->head;
			cp->brief = pc->brief;
			cp->keys = pc->keys;
			cp->text = pc->text;
			cp->values = pc->values;
			cp->run = pc->run;
		}
	}
	return 0;
}

static void fake_free(void) {
	core_free(&c);
	for (int i = 0; i < NTOMES; i++)
		ttome_free(parsed[i]);
}

#endif
