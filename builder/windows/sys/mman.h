/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Anonymous memory alone, which is all that the generator maps. */
#pragma once
#include <stddef.h>
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4
#define PROT_NONE 0
#define MAP_PRIVATE 2
#define MAP_ANON 0x20
#define MAP_ANONYMOUS 0x20
#define MAP_FIXED 0x10
#define MAP_NORESERVE 0
#define MAP_FAILED ((void *)-1)
__declspec(dllimport) void *__stdcall VirtualAlloc(void *, size_t, unsigned long, unsigned long);
static inline void *mmap(void *at, size_t size, int prot, int flags, int fd, long long offset) {
    (void)prot; (void)flags; (void)fd; (void)offset;
    void *p = VirtualAlloc(at, size, 0x3000, 4); /* reserved and committed, to read and write */
    return p ? p : MAP_FAILED;
}
static inline int munmap(void *p, size_t size) { (void)p; (void)size; return 0; }
static inline int mprotect(void *p, size_t size, int prot) { (void)p; (void)size; (void)prot; return 0; }
