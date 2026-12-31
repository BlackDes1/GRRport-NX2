/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
#define AT_HWCAP 16
#define AT_HWCAP2 26
static inline unsigned long long getauxval(unsigned long long t) { (void)t; return 0; }
