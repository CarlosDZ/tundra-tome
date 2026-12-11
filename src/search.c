#include "search.h"

#include <ctype.h>
#include <string.h>

static const char *const search_groups[] = {
    "command order run execute exec launch invoke",
    "remote distant",
    "machine host server computer node",
    "file document",
    "folder directory dir",
    "delete remove erase rm unlink",
    "copy duplicate cp clone",
    "move rename mv",
    "show display print list view see",
    "find search locate lookup seek",
    "connect login logon access signin",
    "create make new generate add init",
    "edit modify change alter set",
    "start begin launch enable",
    "stop end kill terminate halt disable quit",
    "user account",
    "password passphrase passwd secret",
    "verbose debug detail",
    "help usage manual doc documentation",
    "disk drive storage space volume partition",
    "size space usage length",
    "network net internet connection",
    "tunnel forward proxy",
    "download fetch get pull",
    "upload send push put",
    "install setup",
    "uninstall remove purge",
    "update upgrade refresh",
    "compress zip pack archive",
    "extract unzip unpack decompress",
    "permission mode access",
    "owner ownership",
    "process program job",
    "memory ram",
    "time date clock",
    "wifi wireless wlan",
    "address ip addr",
    "output stdout",
    "sort order",
    "compare diff difference",
    "replace substitute",
    "secure encrypt crypto",
    "sign signature verify",
    "background daemon service",
    "log journal history",
    "recursive recursively subdirectory tree",
    "link symlink shortcut",
    "key keypair",
};

#define SEARCH_NGROUPS ((int)(sizeof(search_groups) / sizeof(*search_groups)))
#define SEARCH_TABLE 512

static struct {
	int group;
	char stem[SEARCH_WLEN];
} search_table[SEARCH_TABLE];
static int search_ntable = -1;

static int search_wordch(unsigned char c) { return isalnum(c) || c >= 0x80; }

static int search_vowel(char c) { return strchr("aeiouy", c) != NULL; }

static int search_ends(const char *w, size_t n, const char *suf) {
	size_t k = strlen(suf);
	return n >= k && memcmp(w + n - k, suf, k) == 0;
}

void search_stem(const char *word, char *out, size_t size) {
	size_t n = strlen(word);
	if (n >= size)
		n = size - 1;
	memcpy(out, word, n);
	out[n] = '\0';
	if (n <= 3)
		return;
	if (search_ends(out, n, "ies") && n > 4) {
		n -= 2;
		out[n - 1] = 'y';
	} else if (search_ends(out, n, "sses")) {
		n -= 2;
	} else if (search_ends(out, n, "ches") || search_ends(out, n, "shes") ||
	           search_ends(out, n, "xes") || search_ends(out, n, "zes")) {
		n -= 2;
	} else if (out[n - 1] == 's' && !search_ends(out, n, "ss") &&
	           !search_ends(out, n, "us") && !search_ends(out, n, "is")) {
		n--;
	}
	if (search_ends(out, n, "ied") && n > 4) {
		n -= 2;
		out[n - 1] = 'y';
	} else if ((search_ends(out, n, "ing") && n > 5) ||
	           (search_ends(out, n, "ed") && n > 4)) {
		n -= out[n - 1] == 'g' ? 3 : 2;
		if (n > 2 && out[n - 1] == out[n - 2] && !search_vowel(out[n - 1]) &&
		    !strchr("lsz", out[n - 1]))
			n--;
	} else if (search_ends(out, n, "ly") && n > 5) {
		n -= 2;
	}
	if (n > 4 && out[n - 1] == 'e')
		n--;
	out[n] = '\0';
}

static void search_init(void) {
	if (search_ntable >= 0)
		return;
	search_ntable = 0;
	for (int g = 0; g < SEARCH_NGROUPS; g++) {
		for (const char *p = search_groups[g]; *p;) {
			while (*p == ' ')
				p++;
			const char *e = p;
			while (*e && *e != ' ')
				e++;
			char w[SEARCH_WLEN];
			size_t n = (size_t)(e - p);
			if (n && n < sizeof(w) && search_ntable < SEARCH_TABLE) {
				memcpy(w, p, n);
				w[n] = '\0';
				search_table[search_ntable].group = g;
				search_stem(w, search_table[search_ntable].stem,
				            sizeof(search_table[search_ntable].stem));
				search_ntable++;
			}
			p = e;
		}
	}
}

static void search_syns(struct sword *w) {
	search_init();
	w->nsyns = 0;
	for (int i = 0; i < search_ntable; i++) {
		if (strcmp(search_table[i].stem, w->stem) != 0)
			continue;
		int g = search_table[i].group;
		for (int j = 0; j < search_ntable && w->nsyns < SEARCH_SYNS; j++)
			if (search_table[j].group == g &&
			    strcmp(search_table[j].stem, w->stem) != 0)
				w->syns[w->nsyns++] = search_table[j].stem;
	}
}

static const char *search_next(const char *s, char *word) {
	while (*s && !search_wordch((unsigned char)*s))
		s++;
	size_t n = 0;
	while (*s && search_wordch((unsigned char)*s)) {
		if (n + 1 < SEARCH_WLEN)
			word[n++] = (char)tolower((unsigned char)*s);
		s++;
	}
	word[n] = '\0';
	return s;
}

void search_query(struct query *q, const char *s) {
	memset(q, 0, sizeof(*q));
	char word[SEARCH_WLEN];
	while (q->n < SEARCH_WORDS) {
		s = search_next(s, word);
		if (!*word)
			break;
		struct sword *w = &q->w[q->n++];
		memcpy(w->word, word, sizeof(word));
		search_stem(word, w->stem, sizeof(w->stem));
		search_syns(w);
		w->open = *s == '\0';
	}
}

int search_typo(const char *a, const char *b, int max) {
	int la = (int)strlen(a), lb = (int)strlen(b);
	if (la - lb > max || lb - la > max || la >= SEARCH_WLEN ||
	    lb >= SEARCH_WLEN)
		return 0;
	int d[SEARCH_WLEN + 1][SEARCH_WLEN + 1];
	for (int i = 0; i <= la; i++)
		d[i][0] = i;
	for (int j = 0; j <= lb; j++)
		d[0][j] = j;
	for (int i = 1; i <= la; i++) {
		int low = max + 1;
		for (int j = 1; j <= lb; j++) {
			int cost = a[i - 1] != b[j - 1];
			int v = d[i - 1][j] + 1;
			if (d[i][j - 1] + 1 < v)
				v = d[i][j - 1] + 1;
			if (d[i - 1][j - 1] + cost < v)
				v = d[i - 1][j - 1] + cost;
			if (i > 1 && j > 1 && a[i - 1] == b[j - 2] &&
			    a[i - 2] == b[j - 1] && d[i - 2][j - 2] + 1 < v)
				v = d[i - 2][j - 2] + 1;
			d[i][j] = v;
			if (v < low)
				low = v;
		}
		if (low > max)
			return 0;
	}
	return d[la][lb] <= max;
}

static int search_match(const struct sword *w, const char *word,
                        const char *stem) {
	if (strcmp(w->word, word) == 0)
		return 4;
	size_t n = strlen(w->word);
	if (n <= 2)
		return 0;
	if (strcmp(w->stem, stem) == 0)
		return 3;
	if (w->open && strncmp(word, w->word, n) == 0)
		return 3;
	for (int k = 0; k < w->nsyns; k++)
		if (strcmp(w->syns[k], stem) == 0)
			return 2;
	int max = n >= 8 ? 2 : n >= 4 ? 1 : 0;
	if (max && search_typo(w->stem, stem, max))
		return 1;
	return 0;
}

static void search_field(const struct query *q, const char *s, int weight,
                         int *best) {
	if (!s)
		return;
	char word[SEARCH_WLEN], stem[SEARCH_WLEN];
	for (;;) {
		s = search_next(s, word);
		if (!*word)
			return;
		search_stem(word, stem, sizeof(stem));
		for (int i = 0; i < q->n; i++) {
			int m = search_match(&q->w[i], word, stem) * weight;
			if (m > best[i])
				best[i] = m;
		}
	}
}

int search_score(const struct query *q, const char *title, const char *keys,
                 const char *brief) {
	int best[SEARCH_WORDS] = {0};
	search_field(q, title, 2, best);
	search_field(q, keys, 2, best);
	search_field(q, brief, 1, best);
	int matched = 0, points = 0;
	for (int i = 0; i < q->n; i++) {
		if (best[i]) {
			matched++;
			points += best[i];
		}
	}
	return matched ? matched * 100 + points : 0;
}
