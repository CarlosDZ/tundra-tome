#ifndef TOME_CORE_H
#define TOME_CORE_H

#include <tundra/tome.h>

#include "catalog.h"
#include "keys.h"
#include "page.h"

#define CORE_NAME 256
#define CORE_HIST 64
#define CORE_PLACES 16
#define CORE_HINTS 676
#define CORE_MSG 128
#define CORE_COUNT_MAX 9999

enum core_act { CORE_NONE, CORE_QUIT, CORE_OPEN };

enum core_focus { FOCUS_LIST, FOCUS_RELATED };

enum hint_kind { HINT_UP, HINT_LINK, HINT_REL };

struct target {
	char name[CORE_NAME];
	char section[16];
	char mode[64];
	char anchor[128];
};

struct place {
	struct target at;
	int key, sub, top;
	struct openset open;
};

struct hint {
	char label[3];
	enum hint_kind kind;
	int ref;
	int line, col;
};

struct core {
	const struct catalog *cat;
	int w, h;
	struct ttome *t;
	int shown;
	struct target at;
	int mode;
	struct page pg;
	struct openset open;
	int cur, top;
	enum core_focus focus;
	int rcur, rtop;
	int count;
	struct target hist[CORE_HIST];
	int nhist;
	struct place places[CORE_PLACES];
	int nplaces;
	struct target want;
	int back;
	char from[CORE_NAME];
	int hinting;
	struct hint hints[CORE_HINTS];
	int nhints;
	char typed[3];
	int ntyped;
	char msg[CORE_MSG];
	int oom;
};

void core_init(struct core *c, const struct catalog *cat, int w, int h);
void core_free(struct core *c);
void core_resize(struct core *c, int w, int h);
void core_library(struct core *c);
enum core_act core_open(struct core *c, const char *link);
int core_show(struct core *c, struct ttome *t);
void core_fail(struct core *c, const char *msg);
enum core_act core_key(struct core *c, const struct key *k);
int core_row(const struct core *c);
int core_header(const struct core *c);
int core_list_height(const struct core *c);
int core_rel_height(const struct core *c);

#endif
