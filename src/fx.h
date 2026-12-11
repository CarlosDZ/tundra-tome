#ifndef TOME_FX_H
#define TOME_FX_H

#include <stddef.h>

#include "core.h"
#include "index.h"

#define FX_TIMEOUT_MS 2000
#define FX_OUT_MAX (64 << 10)
#define FX_VALUES_MAX 2048

struct fx {
	const struct index *ix;
	const char *manpath;
};

int fx_capture(const char *cmd, int ms, size_t max, char **out);
int fx_run(const char *cmd);
int fx_values(const struct vreq *r, char ***v, int *n);
struct ttome *fx_load(const struct fx *fx, const struct target *want);
int fx_send(const char *cmd, int tty);

#endif
