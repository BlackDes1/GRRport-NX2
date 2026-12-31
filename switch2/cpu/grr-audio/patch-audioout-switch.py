#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Add the Horizon (audout) output device to PS4Recomp's ps4_audioout.c.

Public PS4Recomp has only CoreAudio and a headless device. This adds a __SWITCH__
branch that starts switch2/media/audioout-switch.c and the two callbacks it needs.
"""

import sys
from pathlib import Path


def replace_exact(text: str, old: str, new: str, label: str) -> str:
    count = text.count(old)
    if count != 1:
        raise RuntimeError(f"Expected 1 occurrence for {label}, found {count}")
    return text.replace(old, new, 1)


INCLUDE = '#include "ps4_audioout_internal.h"\n'
APPLE = "#ifdef __APPLE__\n  AudioComponentDescription desc;"

START = """#ifdef __SWITCH__
  {
    const uint32_t rc = gr_switch_audio_start();
    if (rc != 0) {
      logbuf_add(b, "[AudioOut] Horizon audout start failed: 0x%08x; host output disabled\\n", rc);
      return;
    }
    g_host_running = true;
    g_last_render_us = get_time_micros();
    logbuf_add(b, "[AudioOut] host output started (Horizon audout, int16 stereo 48 kHz, 256-frame period)\\n");
    return;
  }
#endif
"""

TAIL = """
#ifdef __SWITCH__
// Called by audioout-switch.c's mixer thread once per 256-frame period.
void gr_audioout_mix(float *stereo, uint32_t frames) {
  pthread_mutex_lock(&g_audio_lock);
  audio_mix(stereo, frames);
  g_render_calls++;
  g_render_frames += frames;
  g_last_render_us = get_time_micros();
  g_dev_end_us = g_last_render_us + (uint64_t)frames * 1000000ULL / AUDIO_RATE;
  dump_write(stereo, frames, g_last_render_us);
  pthread_cond_broadcast(&g_audio_cond);
  pthread_mutex_unlock(&g_audio_lock);
}

void gr_audioout_device_lost(void) {
  pthread_mutex_lock(&g_audio_lock);
  g_host_running = false;
  pthread_cond_broadcast(&g_audio_cond);
  pthread_mutex_unlock(&g_audio_lock);
}
#endif
"""


def main() -> None:
    if len(sys.argv) != 3:
        raise SystemExit(f"Usage: {sys.argv[0]} <ps4_audioout.c> <output.c>")
    text = Path(sys.argv[1]).read_text(encoding="utf-8").replace("\r\n", "\n")
    text = replace_exact(text, INCLUDE, INCLUDE + '#ifdef __SWITCH__\n#include "audioout-switch.h"\n#endif\n', "include")
    text = replace_exact(text, APPLE, START + APPLE, "host start")
    Path(sys.argv[2]).write_text(text.rstrip("\n") + "\n" + TAIL, encoding="utf-8")


if __name__ == "__main__":
    main()
