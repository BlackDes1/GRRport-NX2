/* SPDX-License-Identifier: GPL-2.0-or-later */
/* newlib's jmp_buf for AArch64, which the engine's side is compiled with (boot-probe.c checks its size). */
#pragma once
typedef long long jmp_buf[22];
int setjmp(jmp_buf) __attribute__((returns_twice));
void longjmp(jmp_buf, int) __attribute__((noreturn));
