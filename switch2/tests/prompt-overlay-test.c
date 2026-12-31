// SPDX-License-Identifier: GPL-2.0-or-later
// Writes an archive with its overlay as the game reads it: prompt-overlay-test GAME OVERLAYS NAME OUT
//   cc -Iswitch2/host switch2/tests/prompt-overlay-test.c switch2/host/gr2_app0.c switch2/host/gr2_archive.c -lpthread
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gr2_app0.h"

static const char *folder;
const char *gr2_prompt_folder(void) { return folder; }

int main(int argc, char **argv) {
    assert(argc == 5);
    folder = argv[2];
    char path[300];
    snprintf(path, sizeof(path), "/app0/arc/%s", argv[3]);
    gr2_app0_init(argv[1], NULL);
    struct gr2_kernel_stat by_path, by_file;
    const int32_t fd = gr2_kernel_open(path, 0, 0);
    assert(fd >= 0 && gr2_kernel_stat(path, &by_path) == 0 && gr2_kernel_fstat(fd, &by_file) == 0);
    assert(by_path.size == by_file.size && gr2_kernel_lseek(fd, 0, 2) == by_file.size && gr2_kernel_lseek(fd, 0, 0) == 0);
    FILE *out = fopen(argv[4], "wb");
    static char a[1000003], b[1000003];
    int64_t at = 0, got;
    while ((got = gr2_kernel_read(fd, a, sizeof(a))) > 0) {
        assert(gr2_kernel_pread(fd, b, sizeof(b), at) == got && !memcmp(a, b, (size_t)got));
        fwrite(a, 1, (size_t)got, out);
        at += got;
    }
    assert(got == 0 && at == by_file.size && gr2_kernel_pread(fd, b, 1, at) == 0 && !fclose(out));
    printf("%lld bytes\n", (long long)at);
    gr2_kernel_close(fd);
}
