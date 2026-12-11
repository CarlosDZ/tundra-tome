#ifndef TOME_TRUST_H
#define TOME_TRUST_H

#include <stddef.h>
#include <sys/types.h>

int trust_stat(uid_t owner, mode_t mode, uid_t uid);
char *trust_read(const char *path, size_t max, size_t *len);

#endif
