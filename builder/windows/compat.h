/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Before each source of the generator on Windows. It runs no game code, so nothing jumps back. */
#pragma once
#include <direct.h>
#include <io.h>
#include <setjmp.h>
#include <stdlib.h>
#undef _setjmp
#define _setjmp(buffer) ((void)(buffer), 0)
#define _longjmp(buffer, value) abort()
#define mkdir(path, mode) _mkdir(path)
#include <stdio.h>
#include <string.h>

static inline void *memmem(const void *in, size_t in_size, const void *what, size_t size) {
    for (size_t i = 0; size <= in_size && i <= in_size - size; ++i)
        if (!memcmp((const char *)in + i, what, size)) return (char *)in + i;
    return NULL;
}
static inline char *strndup(const char *s, size_t most) {
    const size_t n = strnlen(s, most);
    char *copy = malloc(n + 1);
    if (copy) { memcpy(copy, s, n); copy[n] = 0; }
    return copy;
}
/* One stream into memory at a time: a temporary file, read as it is closed. */
static struct { FILE *file; char **text; size_t *size; } compat_memory;
static inline FILE *open_memstream(char **text, size_t *size) {
    compat_memory.text = text;
    compat_memory.size = size;
    return compat_memory.file = tmpfile();
}
static inline int compat_close(FILE *file) {
    if (file && file == compat_memory.file) {
        fflush(file);
        const size_t size = (size_t)ftell(file);
        char *text = malloc(size + 1);
        rewind(file);
        *compat_memory.size = text ? fread(text, 1, size, file) : 0;
        if (text) text[*compat_memory.size] = 0;
        *compat_memory.text = text;
        compat_memory.file = NULL;
    }
    return fclose(file);
}
#define fclose compat_close
