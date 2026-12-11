#include "trust.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int trust_stat(uid_t owner, mode_t mode, uid_t uid) {
	return (owner == 0 || owner == uid) && !(mode & (S_IWGRP | S_IWOTH));
}

static int trust_dir(const char *path, uid_t uid) {
	char *dir = strdup(path);
	if (!dir)
		return 0;
	char *slash = strrchr(dir, '/');
	int ok = 1;
	if (slash) {
		*slash = '\0';
		struct stat st;
		ok = stat(*dir ? dir : "/", &st) == 0 &&
		     trust_stat(st.st_uid, st.st_mode, uid);
	}
	free(dir);
	return ok;
}

char *trust_read(const char *path, size_t max, size_t *len) {
	uid_t uid = getuid();
	if (!trust_dir(path, uid))
		return NULL;
	int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
	if (fd < 0)
		return NULL;
	struct stat st;
	if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) ||
	    !trust_stat(st.st_uid, st.st_mode, uid) || (size_t)st.st_size > max) {
		close(fd);
		return NULL;
	}
	char *buf = malloc((size_t)st.st_size + 1);
	size_t n = 0;
	while (buf) {
		ssize_t r = read(fd, buf + n, (size_t)st.st_size + 1 - n);
		if (r < 0 && errno == EINTR)
			continue;
		if (r < 0 || (r > 0 && n + (size_t)r > (size_t)st.st_size)) {
			free(buf);
			buf = NULL;
			break;
		}
		if (r == 0)
			break;
		n += (size_t)r;
	}
	close(fd);
	if (buf) {
		buf[n] = '\0';
		*len = n;
	}
	return buf;
}
