/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the generator's programs need besides their own sources on a player's PC. */
#include <stdint.h>
/* The console's flight recorder, which macOS cannot leave out of a link. */
volatile int gr2_flight_active;
void gr2_flight_note_guest(uint64_t target, uint64_t next) { (void)target; (void)next; }
void gr2_flight_note_host(uint64_t host, uint64_t back, uint64_t rdi, uint64_t rsi) {
    (void)host; (void)back; (void)rdi; (void)rsi;
}
#ifdef _WIN32
#include <fcntl.h>
#include <stdlib.h>
/* Files as they are, without other line ends. */
__attribute__((constructor)) static void binary_files(void) { _fmode = _O_BINARY; }
#endif
#ifdef _WIN32
/* Calls the game's code, which the generator never does (hostcall.S has no Windows version). */
void guest_cpu_hostcall_regs(void) { abort(); }
#endif
