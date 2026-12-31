// SPDX-License-Identifier: GPL-2.0-or-later
#include "async-log.h"

#ifdef __SWITCH__
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include <unistd.h>

enum { RingBytes = 1 << 17, PieceBytes = 1 << 14 };
/* A log that grows past the most goes on at half of it: the start and the end tell the most. */
enum { MostBytes = 8 << 20 };

static struct Sink {
    int fd;
    size_t written, taken; /* bytes so far */
    size_t place;          /* in the file */
    char ring[RingBytes];
} sinks[2];
static Mutex ring_lock, file_lock;
static char piece[PieceBytes]; /* under file_lock */

/* Under file_lock. */
static void drain(struct Sink *sink) {
    for (;;) {
        mutexLock(&ring_lock);
        const size_t at = sink->taken % RingBytes;
        size_t size = sink->written - sink->taken;
        if (size > PieceBytes) size = PieceBytes;
        if (size > RingBytes - at) size = RingBytes - at;
        memcpy(piece, sink->ring + at, size);
        sink->taken += size;
        mutexUnlock(&ring_lock);
        if (!size) return;
        for (size_t done = 0; done < size;) {
            const ssize_t n = write(sink->fd, piece + done, size - done);
            if (n <= 0) return;
            done += (size_t)n;
            sink->place += (size_t)n;
        }
        if (sink->place > MostBytes) {
            static const char mark[] = "\n[Log] goes on from here, over older lines\n";
            sink->place = MostBytes / 2;
            lseek(sink->fd, (off_t)sink->place, SEEK_SET);
            (void)!write(sink->fd, mark, sizeof(mark) - 1);
        }
    }
}

static void drain_all(void) {
    for (size_t i = 0; i < 2; ++i) drain(&sinks[i]);
}

static _READ_WRITE_RETURN_TYPE put(struct Sink *sink, const char *data, size_t size) {
    for (size_t done = 0; done < size;) {
        mutexLock(&ring_lock);
        const size_t at = sink->written % RingBytes;
        size_t n = RingBytes - (sink->written - sink->taken);
        if (n > size - done) n = size - done;
        if (n > RingBytes - at) n = RingBytes - at;
        memcpy(sink->ring + at, data + done, n);
        sink->written += n;
        mutexUnlock(&ring_lock);
        done += n;
        if (!n) { /* full: this thread waits for the card, as before */
            mutexLock(&file_lock);
            drain(sink);
            mutexUnlock(&file_lock);
        }
    }
    return (_READ_WRITE_RETURN_TYPE)size;
}

static _READ_WRITE_RETURN_TYPE put_out(struct _reent *r, void *cookie, const char *data,
                                       _READ_WRITE_BUFSIZE_TYPE size) {
    (void)r; (void)cookie;
    return put(&sinks[0], data, (size_t)size);
}

static _READ_WRITE_RETURN_TYPE put_err(struct _reent *r, void *cookie, const char *data,
                                       _READ_WRITE_BUFSIZE_TYPE size) {
    (void)r; (void)cookie;
    return put(&sinks[1], data, (size_t)size);
}

static void writer(void *unused) {
    (void)unused;
    for (;;) {
        mutexLock(&file_lock);
        drain_all();
        mutexUnlock(&file_lock);
        svcSleepThread(100000000);
    }
}

void gr2_async_log_start(void) {
    static Thread thread;
    /* Behind every thread of the game. */
    if (R_FAILED(threadCreate(&thread, writer, NULL, NULL, 0x8000, 0x3b, -2)) &&
        R_FAILED(threadCreate(&thread, writer, NULL, NULL, 0x8000, 0x2c, -2)))
        return;
    if (R_FAILED(threadStart(&thread))) return;
    fflush(stdout);
    fflush(stderr);
    sinks[0].fd = fileno(stdout);
    sinks[1].fd = fileno(stderr);
    stdout->_write = put_out;
    stderr->_write = put_err;
}

void gr2_async_log_flush(void) {
    /* The thread that holds the lock may be the one that failed. */
    for (int i = 0; !mutexTryLock(&file_lock); ++i) {
        if (i == 500) return;
        svcSleepThread(1000000);
    }
    drain_all();
    mutexUnlock(&file_lock);
}
#else
void gr2_async_log_start(void) {}
void gr2_async_log_flush(void) {}
#endif
