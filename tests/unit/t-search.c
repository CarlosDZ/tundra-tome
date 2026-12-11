#include "search.c"

#include <string.h>

#include "test.h"

static int stem_is(const char *word, const char *want) {
	char out[SEARCH_WLEN];
	search_stem(word, out, sizeof(out));
	if (strcmp(out, want) == 0)
		return 1;
	printf("# %s: got %s, want %s\n", word, out, want);
	return 0;
}

static int score(const char *query, const char *title, const char *keys,
                 const char *brief) {
	struct query q;
	search_query(&q, query);
	return search_score(&q, title, keys, brief);
}

static void test_stems(void) {
	CHECK(stem_is("copies", "copy") && stem_is("copied", "copy") &&
	          stem_is("files", "file") && stem_is("boxes", "box"),
	      "plurals reduce to the word");
	CHECK(stem_is("running", "run") && stem_is("executed", "execut") &&
	          stem_is("execute", "execut") && stem_is("forwarding", "forward"),
	      "verbs reduce to their root");
	CHECK(stem_is("class", "class") && stem_is("status", "status") &&
	          stem_is("ls", "ls"),
	      "short words and words in -ss or -us stay");
}

static void test_typos(void) {
	CHECK(search_typo("remote", "remtoe", 1) &&
	          search_typo("conect", "connect", 1) &&
	          !search_typo("abc", "xyz", 1) &&
	          !search_typo("forward", "backward", 2),
	      "one change or a swap is a typo");
}

static void test_scores(void) {
	const char *title = "Run a command on another machine";
	const char *keys = "remote command execute";
	int task = score("remote order", title, keys, NULL);
	int tome =
	    score("remote order", "ssh", NULL, "OpenSSH remote login client");
	CHECK(task / 100 == 2 && tome / 100 == 1 && task > tome,
	      "remote order finds the task of remote command first");
	CHECK(score("remote login", "ssh", NULL, "OpenSSH remote login client") /
	              100 ==
	          2,
	      "remote login finds ssh by its brief");
	CHECK(score("disk", "du", NULL, "estimate file space usage") > 0,
	      "a common synonym finds what the text says otherwise");
	CHECK(score("rem", "ssh", NULL, "remote login") > 0 &&
	          score("rem ", "ssh", NULL, "remote login") == 0,
	      "the word being typed matches as a prefix");
	CHECK(score("conection", "x", NULL, "persistent connections") > 0,
	      "a typo still finds the word");
	CHECK(score("l", "-L <port>:<host>:<hostport>", NULL, NULL) > 0 &&
	          score("l", "x", NULL, "local port forwarding") == 0,
	      "a short word matches only whole");
	CHECK(score("remote", "x", "remote", NULL) >
	          score("remote", "x", NULL, "remote"),
	      "the title and the keys weigh more than the brief");
	CHECK(score("", "ssh", NULL, NULL) == 0 &&
	          score("zzzz", "ssh", NULL, "remote") == 0,
	      "nothing in common scores nothing");
}

int main(void) {
	test_stems();
	test_typos();
	test_scores();
	return test_summary();
}
