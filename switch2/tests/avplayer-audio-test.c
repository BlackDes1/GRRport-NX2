// SPDX-License-Identifier: GPL-2.0-or-later
/* Host test: plays a movie through the AvPlayer import as the game does, with one video and
 * one audio thread, and checks the sound against the clock. Needs FFmpeg 5.1 or later.
 *
 *   cc -std=gnu11 -DGR2_HAVE_FFMPEG=1 -Iswitch2/media -Iswitch2/host -Iswitch2/cpu \
 *      -Ithird_party/cpu-runtime/src switch2/tests/avplayer-audio-test.c switch2/media/gr2_movie.c \
 *      switch2/cpu/import-avplayer.c -lavformat -lavcodec -lswscale -lswresample -lavutil -lm -lpthread
 *   ./a.out <movie.mp4> [audio track] [seconds] [out.pcm]
 */
#include "gr2_app0.h"

#include <assert.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* The parts of the runtime that the two files under test call. */
int32_t gr2_kernel_open(const char *p, int32_t f, uint32_t m) { (void)f; (void)m; return open(p, O_RDONLY); }
int32_t gr2_kernel_close(int32_t fd) { return close(fd); }
int64_t gr2_kernel_read(int32_t fd, void *b, size_t n) { return read(fd, b, n); }
int64_t gr2_kernel_lseek(int32_t fd, int64_t p, int32_t o) { return lseek(fd, p, o); }
int32_t gr2_kernel_fstat(int32_t fd, struct gr2_kernel_stat *out) {
    struct stat st;
    if (fstat(fd, &st)) return -1;
    out->size = st.st_size;
    return 0;
}
void gr2_diag_wait_begin(const char *k, uint64_t o) { (void)k; (void)o; }
void gr2_diag_wait_end(void) {}

uintptr_t gr2_avplayer_import(const char *library, const char *nid);
void gr2_avplayer_configure(int (*check)(uintptr_t, size_t), void (*log_fn)(const char *));
#define CALL(ret, nid, types) ((ret(*) types)gr2_avplayer_import("libSceAvPlayer", nid))

static int valid(uintptr_t a, size_t n) { (void)a; (void)n; return 1; }
static void *player;
static double limit;
static int video_frames, audio_frames, silences, silent_since, gaps, channels;
static int64_t worst_early = -1000000, worst_late = -1000000;
static FILE *dump;

static double seconds(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static void nap(double s) {
    if (s > 0) nanosleep(&(struct timespec){(time_t)s, (long)((s - (double)(time_t)s) * 1e9)}, NULL);
}

static double started;

static void *audio_thread(void *unused) {
    (void)unused;
    /* The game's port: 1024 samples a call, with 3072 queued before a call waits. */
    const double grain = 1024.0 / 48000.0;
    double next = started;
    int64_t last = -1;
    while (CALL(uint8_t, "UbQoYawOsfY", (void *))(player) && seconds() - started < limit) {
        uint8_t info[0x28];
        if (CALL(uint8_t, "Wnp1OVcrZgk", (void *, void *))(player, info)) {
            int64_t ts;
            uint32_t bytes;
            uint16_t ch;
            void *pcm;
            memcpy(&pcm, info, 8);
            memcpy(&ts, info + 0x10, 8);
            memcpy(&ch, info + 0x18, 2);
            memcpy(&bytes, info + 0x20, 4);
            assert(ch == channels && bytes == ch * 1024u * 2u);
            /* The first frame may be cut short by the encoder's delay; the player pads it. */
            if (audio_frames > 1 && (ts - last < 20 || ts - last > 23)) ++gaps;
            last = ts;
            /* When this grain is heard, against when its picture is due. */
            const int64_t off = (int64_t)((next - started) * 1000.0) - ts;
            if (off > worst_late) worst_late = off;
            if (-off > worst_early) worst_early = -off;
            if (dump) fwrite(pcm, 1, bytes, dump);
            /* Silence after the track's end is right; only count it before another frame. */
            silences += silent_since;
            silent_since = 0;
            ++audio_frames;
        } else {
            ++silent_since;
        }
        next += grain;
        nap(next - 3072.0 / 48000.0 - seconds());
    }
    return NULL;
}

int main(int argc, char **argv) {
    assert(argc > 1);
    const int track = argc > 2 ? atoi(argv[2]) : 0;
    limit = argc > 3 ? atof(argv[3]) : 1e9;
    if (argc > 4) dump = fopen(argv[4], "wb");
    gr2_avplayer_configure(valid, NULL);
    static uint8_t init[0x78];
    player = CALL(void *, "aS66RI0gGgo", (const void *))(init);
    assert(player);
    assert(CALL(int32_t, "KMcEa+rHsIo", (void *, const char *))(player, argv[1]) == 0);
    const uint32_t count = CALL(uint32_t, "hdTyRzCXQeQ", (void *))(player);
    int seen = 0, kinds[2] = {0};
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t info[0x28];
        assert(CALL(int32_t, "d8FcbzfAdQw", (void *, uint32_t, void *))(player, i, info) == 0);
        uint32_t type;
        memcpy(&type, info, 4);
        assert(type < 2);
        ++kinds[type];
        if (type == 1 && seen++ == track) {
            uint16_t ch;
            uint32_t rate;
            memcpy(&ch, info + 8, 2);
            memcpy(&rate, info + 12, 4);
            assert(rate == 48000 && (ch == 2 || ch == 6));
            channels = ch;
            assert(CALL(int32_t, "ODJK2sn9w4A", (void *, uint32_t))(player, i) == 0);
        }
    }
    uint8_t beyond[0x28];
    assert(kinds[0] == 1 && CALL(int32_t, "d8FcbzfAdQw", (void *, uint32_t, void *))(player, count, beyond) != 0);
    assert(CALL(int32_t, "ET4Gr-Uu07s", (void *))(player) == 0);
    started = seconds();
    pthread_t thread;
    pthread_create(&thread, NULL, audio_thread, NULL);
    while (CALL(uint8_t, "UbQoYawOsfY", (void *))(player) && seconds() - started < limit) {
        uint8_t info[0x68];
        video_frames += CALL(uint8_t, "JdksQu8pNdQ", (void *, void *))(player, info);
        nap(1.0 / 120.0);
    }
    pthread_join(thread, NULL);
    CALL(int32_t, "ZC17w3vB5Lo", (void *))(player);
    CALL(int32_t, "NkJwDzKmIlw", (void *))(player);
    if (dump) fclose(dump);
    printf("%s: tracks=%d ch=%d video=%d audio=%d silent=%d tail=%d gaps=%d early=%lldms late=%lldms\n", argv[1],
           kinds[1], channels, video_frames, audio_frames, silences, silent_since, gaps, (long long)worst_early,
           (long long)worst_late);
    fflush(stdout);
    if (kinds[1]) assert(audio_frames > 10 && gaps == 0 && silences <= 4 && worst_late < 120 && worst_early < 120);
    return 0;
}
