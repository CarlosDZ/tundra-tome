#ifndef TOME_CORE_H
#define TOME_CORE_H

#include <tundra/tome.h>

#include "build.h"
#include "catalog.h"
#include "keys.h"
#include "page.h"
#include "text.h"

#define CORE_NAME 256
#define CORE_HIST 64
#define CORE_PLACES 16
#define CORE_HINTS 676
#define CORE_MSG 128
#define CORE_COUNT_MAX 9999
#define CORE_HITS 64
#define CORE_TYPE 64

enum core_act {
	CORE_NONE,
	CORE_QUIT,
	CORE_OPEN,
	CORE_SEND,
	CORE_COPY,
	CORE_RUN
};

enum core_focus { FOCUS_LIST, FOCUS_RELATED };

enum core_input { INPUT_LIST, INPUT_HOLE, INPUT_SEARCH, INPUT_CONFIRM };

enum hint_kind { HINT_UP, HINT_LINK, HINT_REL };

enum zone_kind {
	ZONE_NONE,
	ZONE_LINE,
	ZONE_REL,
	ZONE_UP,
	ZONE_LINK,
	ZONE_HOLE,
	ZONE_HIT,
	ZONE_MENU,
	ZONE_SEARCH
};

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
	struct build build;
};

struct hint {
	char label[3];
	enum hint_kind kind;
	int ref;
	int line, col;
};

struct hit {
	int entry;
	int piece;
	int local;
	int rank;
	int score;
};

struct hitview {
	const char *title;
	const char *tome;
	const char *section;
	const char *brief;
	int kind;
};

struct vreq {
	char type[CORE_TYPE];
	const char *run;
	char prefix[CORE_NAME];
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
	struct build build;
	int cur, top;
	enum core_focus focus;
	int rcur, rtop;
	int count;
	enum core_input input;
	int hole_key;
	size_t hpos;
	char **vals;
	int nvals;
	char vtype[CORE_TYPE];
	char vdir[CORE_NAME];
	int *menu;
	int nmenu, msel;
	int need_values;
	struct vreq vreq;
	struct buf query;
	struct hit hits[CORE_HITS];
	int nhits, hsel;
	char *out;
	char *cur_cmd;
	char *cur_out;
	int need_current;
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
void core_line(struct core *c, const struct lword *w, int n);
enum core_act core_key(struct core *c, const struct key *k);
enum core_act core_click(struct core *c, enum zone_kind kind, int ref);
void core_values(struct core *c, char *const *v, int n);
void core_current(struct core *c, const char *out);
void core_ran(struct core *c, int status);
int core_row(const struct core *c);
int core_hole(const struct core *c);
int core_hole_ok(const struct core *c, int hole);
const char *core_value(const struct core *c, int row, char *buf, size_t size);
void core_hit(const struct core *c, int i, struct hitview *v);
int core_header(const struct core *c);
int core_list_height(const struct core *c);
int core_rel_height(const struct core *c);

#endif
