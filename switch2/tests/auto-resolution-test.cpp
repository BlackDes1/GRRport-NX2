// SPDX-License-Identifier: GPL-2.0-or-later
// g++ -std=c++20 -Isrc switch2/tests/auto-resolution-test.cpp -o /tmp/t && /tmp/t
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include "graphics/grrport/switch2/auto-resolution.h"

using GrrPort::AutoResolution;

// The changes in that many half seconds of a scene that takes full_ms at 1080p.
static int Run(AutoResolution& a, double full_ms, int halves) {
    int changes = 0;
    for (int i = 0; i < halves; i++) {
        const double r = AutoResolution::Percent[a.Level()] / 100.0;
        const int before = a.Level();
        a.Measured(full_ms * (0.25 + 0.75 * r * r));
        changes += a.Level() != before;
    }
    return changes;
}

int main() {
    AutoResolution a;
    assert(Run(a, 11.0, 40) == 1 && a.Level() == 0); // a light scene goes to 1080p
    assert(Run(a, 11.0, 1000) == 0);
    assert(Run(a, 25.0, 4) >= 1 && a.Level() >= 3); // a heavy one goes down within two seconds
    assert(Run(a, 25.0, 1000) == 0);
    for (double ms = 5.0; ms < 60.0; ms += 0.1) { // no scene makes it swing
        AutoResolution b;
        Run(b, ms, 200);
        assert(Run(b, ms, 1000) == 0);
    }
    const int level = a.Level();
    for (int i = 0; i < 100; i++) { // nothing measured changes nothing
        a.Measured(0.0);
    }
    assert(a.Level() == level);
    // Light and heavy by turns every 8 seconds: fewer changes as time passes.
    AutoResolution c;
    int first = 0, last = 0;
    for (int i = 0; i < 20; i++) {
        const int n = Run(c, 11.0, 16) + Run(c, 25.0, 16);
        first += i < 5 ? n : 0;
        last += i >= 15 ? n : 0;
    }
    std::printf("changes %d, later %d\n", first, last);
    assert(last < first);
    std::puts("ok");
}
