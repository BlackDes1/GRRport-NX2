// SPDX-License-Identifier: GPL-2.0-or-later
// The kept finds of gr2_direct.c agree with the table while it changes.
//   cc -Iswitch2/host switch2/tests/direct-map-test.c switch2/host/gr2_direct.c switch2/host/direct.c -lpthread
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>

#include "gr2_direct.h"

enum { Page = 0x4000 };
static void *stable;
static atomic_int stop;

static void *reader(void *unused) {
    (void)unused;
    unsigned long checks = 0;
    char stack[64];
    while (!atomic_load(&stop)) {
        assert(gr2FlexContains(stable, 4 * Page, 3));
        assert(gr2FlexContains((char *)stable + 4 * Page - 1, 1, 1));
        assert(!gr2FlexContains((char *)stable + 4 * Page - 1, 2, 1));
        assert(!gr2DirectContains(stable, 8, 1));
        assert(!gr2FlexContains(stack, sizeof(stack), 1));
        assert(!gr2FlexContains(NULL, 8, 1));
        checks += 6;
    }
    printf("%lu checks\n", checks);
    return NULL;
}

int main(void) {
    assert(gr2DirectInit(1u << 26) && gr2FlexInit(1u << 26));
    assert(gr2FlexMap(&stable, 4 * Page, 3, 0) == 0);
    pthread_t threads[4];
    for (int i = 0; i < 4; ++i) pthread_create(&threads[i], NULL, reader, NULL);
    for (int i = 0; i < 20000; ++i) {
        void *a = NULL, *b = NULL;
        assert(gr2FlexMap(&a, 2 * Page, 3, 0) == 0);
        assert(gr2FlexContains(a, 2 * Page, 3) && !gr2FlexContains(a, 2 * Page + 1, 3));
        assert(gr2FlexUnmap(a, 2 * Page) == 0);
        assert(!gr2FlexContains(a, 8, 1) && !gr2FlexContains(a, 8, 1));
        assert(gr2FlexMap(&b, Page, 1, 0) == 0);
        assert(gr2FlexContains(b, 8, 1) && !gr2FlexContains(b, 8, 3));
        assert(gr2FlexUnmap(b, Page) == 0);
    }
    atomic_store(&stop, 1);
    for (int i = 0; i < 4; ++i) pthread_join(threads[i], NULL);
    puts("ok");
}
