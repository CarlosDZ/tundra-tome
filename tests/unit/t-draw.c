#include "build.c"
#include "catalog.c"
#include "core.c"
#include "draw.c"
#include "page.c"
#include "search.c"
#include "text.c"
#include "width.c"

#include "fake.h"
#include "test.h"

static struct frame f;

static void paint(int ascii) {
	if (draw(&c, ascii, &f) < 0)
		memset(&f, 0, sizeof(f));
}

static const char *row(int y) {
	static char line[4096];
	line[0] = '\0';
	frame_text(&f, y, line, sizeof(line));
	return line;
}

static int find(const char *s) {
	for (int y = 0; y < f.h; y++)
		if (strstr(row(y), s))
			return y;
	return -1;
}

static int col(int y, const char *s) {
	const char *r = row(y);
	const char *p = strstr(r, s);
	return p ? text_width(r, (size_t)(p - r)) : -1;
}

static enum core_act click(int x, int y) {
	const struct zone *z = frame_zone(&f, x, y);
	enum core_act a = core_click(&c, z ? z->kind : ZONE_NONE, z ? z->ref : 0);
	resolve(a);
	paint(0);
	return a;
}

static void test_cover(void) {
	start("ssh", 90, 24);
	paint(0);
	CHECK(strncmp(row(0), "← library", strlen("← library")) == 0 &&
	          strstr(row(0), "Related") && strncmp(row(1), "ssh ", 4) == 0 &&
	          strstr(row(1), "scp") &&
	          strcmp(row(2) + strlen(row(2)) - strlen("ssh_config"),
	                 "ssh_config") == 0,
	      "the cover has the way up, the name and Related");
	CHECK(strncmp(row(2), "OpenSSH remote login client", 27) == 0 &&
	          strcmp(row(3), "/ search this book") == 0,
	      "the brief and the search box sit under the name");
	CHECK(strcmp(row(5), "  ssh [options] <destination> [<command>]") == 0,
	      "the usage is drawn without types");
	int y = find("-L <port>");
	CHECK(y == core_header(&c) &&
	          strncmp(row(y), " ▸-L", strlen(" ▸-L")) == 0 &&
	          strncmp(row(y + 1), "  -v", 4) == 0,
	      "a flag with detail shows its fold");
	CHECK(f.rows && strstr(f.rows[y], "\x1b[0;7m"),
	      "the cursor line is drawn reversed");
	CHECK(!f.cursor, "the terminal cursor is hidden on the list");
	paint(1);
	CHECK(strncmp(row(0), "<- library", 10) == 0 &&
	          strncmp(row(core_header(&c)), " >-L", 4) == 0,
	      "the Linux console gets ASCII symbols");
	start("", 60, 20);
	feed("jl");
	paint(0);
	CHECK(strcmp(row(0), "Library") == 0 &&
	          strcmp(row(1), "/ search the library") == 0 &&
	          strcmp(row(3), " ▸Network") == 0 &&
	          strcmp(row(4), " ▾Security") == 0 &&
	          strcmp(row(5), "   ›ssh-keygen") == 0,
	      "the library shows its shelves");
}

static void test_builder(void) {
	start("ssh", 90, 24);
	feed(" 80");
	paint(0);
	int y = find("ssh -L 80:");
	CHECK(y == 5 && f.cursor && f.cy == 5 && f.cx == col(5, ":<host>"),
	      "the cursor stands at the end of the hole being written");
	CHECK(strcmp(row(f.h - 1), "<port> port") == 0,
	      "the bottom line names the hole and its type");
	CHECK(strncmp(row(core_header(&c)), "●▸-L", strlen("●▸-L")) == 0,
	      "a marked flag carries its mark");
	start("ssh", 90, 24);
	feed(" 99999");
	paint(0);
	CHECK(strstr(row(f.h - 1), "not valid") != NULL,
	      "a wrong value is flagged on the bottom line");
	start("ssh", 90, 24);
	feed("<Enter>");
	paint(0);
	CHECK(strstr(row(6), "web") && strstr(row(7), "db") &&
	          col(6, "web") == col(5, "<destination>") + 1,
	      "the values hang under the hole");
	feed("<C-j>");
	paint(0);
	CHECK(f.rows && strstr(f.rows[6], "\x1b[0;7m"),
	      "the chosen value is reversed");
	feed("<Enter><Esc>!");
	paint(0);
	CHECK(strcmp(row(f.h - 1), "run \"ssh web\"? y/n") == 0,
	      "running asks first");
	start("ssh", 90, 24);
	feed("X<Enter><Esc><Enter>");
	paint(0);
	CHECK(strcmp(row(f.h - 1), "fill <destination>") == 0,
	      "messages go to the bottom line");
	start("ssh_config", 90, 24);
	feed("<Enter>web<Esc>");
	paint(0);
	CHECK(strstr(row(core_header(&c)), "= ~/.ssh/id_ed") != NULL,
	      "a key shows its current value");
}

static void test_search(void) {
	start("ssh", 90, 24);
	feed("/remote");
	paint(0);
	CHECK(strcmp(row(3), "/ remote") == 0 && f.cursor && f.cy == 3 && f.cx == 8,
	      "the search box takes the cursor");
	CHECK(strstr(row(4), "Run a command on another machine") &&
	          strstr(row(6), "Runs <command> on <alias>."),
	      "the results float over the list with the brief below");
	click(4, 4);
	CHECK(c.input == INPUT_HOLE && c.build.task >= 0,
	      "clicking a task loads it");
	start("", 90, 24);
	feed("/zzzz");
	paint(0);
	CHECK(strcmp(row(2), "  no results") == 0, "an empty search says so");
}

static void test_clicks(void) {
	start("ssh", 90, 24);
	paint(0);
	int y = find("-F <file>");
	click(10, y);
	CHECK(c.cur == y - core_header(&c) && strstr(row(y + 1), "Uses <file>") &&
	          c.pg.rows[core_row(&c)].open,
	      "clicking a flag selects and opens it");
	click(10, y);
	CHECK(!c.pg.rows[core_row(&c)].open, "clicking it again folds it");
	enum core_act a = click(70, 1);
	CHECK(a == CORE_OPEN && strcmp(c.at.name, "scp") == 0,
	      "clicking Related opens that tome");
	click(1, 0);
	CHECK(strcmp(c.at.name, "ssh") == 0, "clicking the way up goes up");
	click(1, 0);
	CHECK(!c.t, "and from a top tome to the library");
	start("ssh", 90, 24);
	paint(0);
	click(col(5, "<destination>") + 2, 5);
	CHECK(c.input == INPUT_HOLE && core_hole(&c) >= 0 &&
	          strcmp(c.pg.shape.holes[core_hole(&c)].name, "destination") == 0,
	      "clicking a hole writes in it");
	click(col(7, "db") + 1, 7);
	CHECK(c.input == INPUT_HOLE &&
	          strcmp(build_get(&c.build, c.hole_key), "db") == 0,
	      "clicking a value fills the hole");
	click(5, 3);
	CHECK(c.input == INPUT_SEARCH, "clicking the box searches");
	click(5, 15);
	CHECK(c.input == INPUT_LIST, "clicking outside closes it");
	start("ssh", 90, 24);
	feed("f");
	paint(0);
	CHECK(row(0)[0] == 'a' && c.hinting, "hint labels cover their links");
}

static void test_wide(void) {
	struct frame w = {0};
	w.w = 5;
	w.h = 1;
	w.cells = calloc(5, sizeof(*w.cells));
	for (int i = 0; i < 5; i++)
		draw_blank(&w.cells[i]);
	int x = draw_puts(&w, 0, 0, 5, "日本語", 0, 0);
	char out[64];
	frame_text(&w, 0, out, sizeof(out));
	CHECK(x == 4 && strcmp(out, "日本") == 0,
	      "a wide character that does not fit is left out");
	draw_puts(&w, 0, 1, 5, "a", 0, 0);
	frame_text(&w, 0, out, sizeof(out));
	CHECK(strcmp(out, " a本") == 0, "writing over half of one clears it");
	draw_puts(&w, 0, 0, 5, "x\ty\x01", 0, 0);
	frame_text(&w, 0, out, sizeof(out));
	CHECK(strcmp(out, "x y?") == 0,
	      "control characters do not reach the screen");
	frame_free(&w);
}

static int frame_sane(void) {
	if (!f.rows ||
	    (f.cursor && (f.cx < 0 || f.cx >= f.w || f.cy < 0 || f.cy >= f.h)))
		return 0;
	for (int y = 0; y < f.h; y++)
		if (text_width(row(y), strlen(row(y))) > f.w)
			return 0;
	for (int i = 0; i < f.nzones; i++) {
		const struct zone *z = &f.zones[i];
		if (z->y < 0 || z->y >= f.h || z->x0 < 0 || z->x1 > f.w ||
		    z->x0 >= z->x1)
			return 0;
	}
	return 1;
}

static void test_walk(void) {
	static const char *const starts[] = {"",   "ssh", "git",       "ssh-keygen",
	                                     "ls", "scp", "ssh_config"};
	static const char keys[] = "jjkkllhh fwasX/iENT!re";
	unsigned seed = 7;
	int ok = 1;
	for (int round = 0; round < 70 && ok; round++) {
		start(starts[round % 7], 1 + round % 97, 1 + round % 41);
		paint(round % 2);
		for (int i = 0; i < 300 && ok; i++) {
			seed = seed * 1103515245u + 12345u;
			unsigned r = seed >> 16;
			if (r % 5 == 0) {
				click((int)(r / 5 % (unsigned)(f.w + 1)),
				      (int)(r / 7 % (unsigned)(f.h + 1)));
			} else {
				char ch = keys[r % (sizeof(keys) - 1)];
				struct key k = {0};
				k.code = (unsigned char)ch;
				if (ch == 'E')
					k.code = KEY_ESC;
				if (ch == 'N')
					k.code = KEY_ENTER;
				if (ch == 'T')
					k.code = KEY_TAB;
				resolve(core_key(&c, &k));
			}
			if (r % 89 == 0)
				core_resize(&c, 1 + (int)(r % 130), 1 + (int)(r % 50));
			paint(round % 2);
			ok = frame_sane();
			if (!ok) {
				printf("# broke at %dx%d on %s: rows %p cursor %d %d,%d\n", f.w,
				       f.h, page_name(), (void *)f.rows, f.cursor, f.cx, f.cy);
				for (int y = 0; y < f.h; y++)
					printf("# %2d|%s\n", y, row(y));
				for (int z = 0; z < f.nzones; z++)
					printf("# zone %d y%d %d-%d\n", f.zones[z].kind,
					       f.zones[z].y, f.zones[z].x0, f.zones[z].x1);
			}
		}
	}
	CHECK(ok, "any state draws inside the screen at any size");
}

int main(void) {
	if (fake_setup() < 0)
		return 1;
	test_cover();
	test_builder();
	test_search();
	test_clicks();
	test_wide();
	test_walk();
	frame_free(&f);
	fake_free();
	return test_summary();
}
