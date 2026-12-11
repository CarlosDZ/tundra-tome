#include "keys.c"
#include "term.c"
#include "text.c"
#include "width.c"

#include <string.h>

#include "test.h"

static void test_hermit(void) {
	struct key k;
	size_t n;
	n = key_decode("\x1b[A", 3, 0, &k);
	CHECK(n == 3 && k.code == KEY_UP && !k.mods, "classic up arrow");
	n = key_decode("\x1b[1;5C", 6, 0, &k);
	CHECK(n == 6 && k.code == KEY_RIGHT && k.mods == MOD_CTRL,
	      "ctrl right arrow");
	n = key_decode("\x1bOH", 3, 0, &k);
	CHECK(n == 3 && k.code == KEY_HOME, "SS3 home");
	n = key_decode("\x1b[3~", 4, 0, &k);
	CHECK(n == 4 && k.code == KEY_DELETE, "delete");
	n = key_decode("\x1b[27u", 5, 0, &k);
	CHECK(n == 5 && k.code == KEY_ESC, "kitty escape");
	n = key_decode("\x1b[99;5u", 7, 0, &k);
	CHECK(n == 7 && k.code == 'c' && k.mods == MOD_CTRL, "kitty ctrl+c");
	n = key_decode("\x1b[108;3u", 8, 0, &k);
	CHECK(n == 8 && k.code == 'l' && k.mods == MOD_ALT, "kitty alt+l");
	n = key_decode("\x1b[13;2u", 7, 0, &k);
	CHECK(n == 7 && k.code == KEY_ENTER && k.mods == MOD_SHIFT,
	      "kitty shift+enter");
	n = key_decode("\x1b[97;5:3u", 9, 0, &k);
	CHECK(n == 9 && k.code == KEY_NONE, "kitty release events are dropped");
	n = key_decode("\x1b", 1, 0, &k);
	CHECK(n == 0, "a lone escape waits for more");
	n = key_decode("\x1b", 1, 1, &k);
	CHECK(n == 1 && k.code == KEY_ESC, "after the wait it is escape");
	n = key_decode("\x1bl", 2, 0, &k);
	CHECK(n == 2 && k.code == 'l' && k.mods == MOD_ALT, "classic alt+l");
	n = key_decode("\x1b\r", 2, 0, &k);
	CHECK(n == 2 && k.code == KEY_ENTER && k.mods == MOD_ALT,
	      "classic alt+enter");
	n = key_decode("\x03", 1, 0, &k);
	CHECK(n == 1 && k.code == 'c' && k.mods == MOD_CTRL, "classic ctrl+c");
	n = key_decode("\n", 1, 0, &k);
	CHECK(n == 1 && k.code == 'j' && k.mods == MOD_CTRL, "newline is ctrl+j");
	n = key_decode("\r", 1, 0, &k);
	CHECK(n == 1 && k.code == KEY_ENTER, "carriage return is enter");
	n = key_decode("\x7f", 1, 0, &k);
	CHECK(n == 1 && k.code == KEY_BACKSPACE, "backspace");
	n = key_decode("\xc3\xb1", 2, 0, &k);
	CHECK(n == 2 && k.code == 0xf1, "two byte utf-8");
	n = key_decode("\xc3", 1, 0, &k);
	CHECK(n == 0, "a cut utf-8 waits");
	n = key_decode("\x1b[200~a\nb\x1b[201~x", 16, 0, &k);
	CHECK(n == 15 && k.code == KEY_PASTE && k.len == 3 &&
	          memcmp(k.text, "a\nb", 3) == 0,
	      "bracketed paste");
	n = key_decode("\x1b[200~abc", 9, 0, &k);
	CHECK(n == 0, "a paste waits for its end");
	n = key_decode("\x1b[?1u", 5, 0, &k);
	CHECK(n == 5 && k.code == KEY_UNKNOWN, "terminal replies are skipped");
	n = key_decode("\x1b[", 2, 0, &k);
	CHECK(n == 0, "a cut sequence waits");
	n = key_decode("\x1b[Z", 3, 0, &k);
	CHECK(n == 3 && k.code == KEY_TAB && k.mods == MOD_SHIFT, "shift+tab");
}

static void test_mouse(void) {
	struct key k;
	size_t n, used;
	used = strlen("\x1b[<0;5;3M");
	n = key_decode("\x1b[<0;5;3M", used, 0, &k);
	CHECK(n == used && k.code == KEY_MOUSE && k.x == 4 && k.y == 2,
	      "a left click carries its cell");
	used = strlen("\x1b[<0;5;3m");
	n = key_decode("\x1b[<0;5;3m", used, 0, &k);
	CHECK(n == used && k.code == KEY_NONE, "the release is dropped");
	used = strlen("\x1b[<2;5;3M");
	n = key_decode("\x1b[<2;5;3M", used, 0, &k);
	CHECK(n == used && k.code == KEY_NONE, "a right click is dropped");
	used = strlen("\x1b[<16;5;3M");
	n = key_decode("\x1b[<16;5;3M", used, 0, &k);
	CHECK(n == used && k.code == KEY_MOUSE, "a click with ctrl still clicks");
	used = strlen("\x1b[<64;1;1M");
	n = key_decode("\x1b[<64;1;1M", used, 0, &k);
	CHECK(n == used && k.code == KEY_WHEEL_UP, "wheel up");
	used = strlen("\x1b[<65;120;40M");
	n = key_decode("\x1b[<65;120;40M", used, 0, &k);
	CHECK(n == used && k.code == KEY_WHEEL_DOWN && k.x == 119 && k.y == 39,
	      "wheel down");
	used = strlen("\x1b[<0;5");
	n = key_decode("\x1b[<0;5", used, 0, &k);
	CHECK(n == 0, "a cut click waits");
	used = strlen("\x1b[<0;99999999;1M");
	n = key_decode("\x1b[<0;99999999;1M", used, 0, &k);
	CHECK(n == used && k.code == KEY_MOUSE && k.x >= 0,
	      "a huge column is clamped");
}

static void test_copy(void) {
	struct buf b = {0};
	term_copy(&b, "Host web", 8);
	CHECK(b.s && strcmp(b.s, "\x1b]52;c;SG9zdCB3ZWI=\x1b\\") == 0,
	      "OSC 52 carries the text in base64");
	buf_free(&b);
	term_copy(&b, "ab", 2);
	CHECK(b.s && strcmp(b.s, "\x1b]52;c;YWI=\x1b\\") == 0,
	      "base64 pads a short tail");
	buf_free(&b);
}

int main(void) {
	test_hermit();
	test_mouse();
	test_copy();
	return test_summary();
}
