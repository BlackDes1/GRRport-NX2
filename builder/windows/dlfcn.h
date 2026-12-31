/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The generator loads no library. */
#pragma once
#define RTLD_NOW 0
#define RTLD_LOCAL 0
#define RTLD_LAZY 0
#define RTLD_GLOBAL 0
#define RTLD_DEFAULT ((void *)0)
static inline void *dlopen(const char *p, int m) { (void)p; (void)m; return 0; }
static inline void *dlsym(void *h, const char *n) { (void)h; (void)n; return 0; }
static inline char *dlerror(void) { return (char *)"none"; }
typedef struct { const char *dli_fname; void *dli_fbase; const char *dli_sname; void *dli_saddr; } Dl_info;
static inline int dladdr(const void *a, Dl_info *i) { (void)a; (void)i; return 0; }
