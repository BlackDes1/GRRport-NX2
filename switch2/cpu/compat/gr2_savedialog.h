// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

/* What the save data dialog shows: import-savedata.c keeps it, horizon-overlay.cpp draws it. */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Gr2SaveDialogItemSnap {
    uint64_t size_bytes;
    int64_t mtime;
    char dir_name[32];
    char title[128];
    char subtitle[128];
    char detail[256];
    uint8_t is_new;
    uint8_t _pad[7];
} Gr2SaveDialogItemSnap;

typedef struct Gr2SaveDialogSnap {
    int32_t mode;
    int32_t disp_type;
    int32_t button_mode;
    int32_t selected;
    int32_t item_count;
    uint32_t progress;
    uint8_t open;
    uint8_t allow_back;
    uint8_t ab_swapped;
    uint8_t _pad[5];
    char heading[96];
    char message[512];
    Gr2SaveDialogItemSnap items[16];
} Gr2SaveDialogSnap;

bool gr2_savedialog_get_snapshot(Gr2SaveDialogSnap *out);

#ifdef __cplusplus
}
#endif
