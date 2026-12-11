#ifndef TOME_OUT_H
#define TOME_OUT_H

#include <stdio.h>

#include "catalog.h"

#define OUT_WIDTH 80

int out_page(FILE *f, const struct catalog *cat, const struct ttome *t,
             int width);
int out_library(FILE *f, const struct catalog *cat);
int out_apropos(FILE *f, const struct catalog *cat, char *const *words, int n);
int out_whatis(FILE *f, const struct catalog *cat, const char *name);

#endif
