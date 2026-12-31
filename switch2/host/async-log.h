// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

/* From here on what is written to stdout and stderr goes to their files from a thread of its own:
 * a write to the SD card can take many milliseconds, and any thread of the game may print. */
void gr2_async_log_start(void);
/* Writes what waits. Before the process ends, or a report that must not be lost. */
void gr2_async_log_flush(void);
