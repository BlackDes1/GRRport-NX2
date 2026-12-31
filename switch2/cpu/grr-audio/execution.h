// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Replaces the GRR workspace's execution.h. gr_guest_range() lives in boot-probe.c:
 * protection bit 1 = readable, bit 2 = writable guest memory. */
#ifdef __cplusplus
extern "C" {
#endif
bool gr_guest_range(uint64_t address, size_t size, unsigned protection);
#ifdef __cplusplus
}
#endif
