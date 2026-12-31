// SPDX-FileCopyrightText: Copyright 2026 GRRport
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>

namespace GrrPort {

/// Picks the scene's size from the GPU's time per frame, measured every half second. A change makes
/// the scene's images again, which takes a moment, so it goes down at once but up only after a while.
class AutoResolution {
public:
    static constexpr std::array<int, 5> Percent{100, 90, 80, 70, 60};

    int Level() const {
        return level;
    }

    void Measured(double gpu_ms) {
        since_change++;
        // Nothing drawn, or still frames of the size before.
        if (gpu_ms <= 0.0 || since_change <= 1) {
            return;
        }
        if (gpu_ms > Late && level + 1 < static_cast<int>(Percent.size())) {
            // Up was too early: wait longer the next time.
            wait = went_up && since_change < Soon ? std::min(wait * 2, LongestWait) : wait;
            int next = level + 1;
            while (next + 1 < static_cast<int>(Percent.size()) && At(gpu_ms, next) > AimDown) {
                next++;
            }
            Change(next, false);
            return;
        }
        if (went_up && since_change == Soon) {
            wait = std::max(wait / 2, ShortestWait);
        }
        calm = level > 0 && At(gpu_ms, level - 1) < AimUp ? calm + 1 : 0;
        if (calm >= wait) {
            int next = level - 1;
            while (next > 0 && At(gpu_ms, next - 1) < AimUp) {
                next--;
            }
            Change(next, true);
        }
    }

private:
    // Milliseconds; a frame at 60 FPS has 16.7.
    static constexpr double Late = 16.0, AimDown = 15.0, AimUp = 13.5;
    // Half seconds.
    static constexpr int ShortestWait = 10, LongestWait = 80, Soon = 40;

    // The time at another size: about a quarter of it, as the shadows, does not depend on the size.
    double At(double gpu_ms, int other) const {
        const double ratio = static_cast<double>(Percent[other]) / Percent[level];
        return gpu_ms * (0.25 + 0.75 * ratio * ratio);
    }

    void Change(int next, bool up) {
        level = next;
        went_up = up;
        since_change = calm = 0;
    }

    int level = 2;
    int wait = ShortestWait;
    int calm = 0;
    int since_change = 0;
    bool went_up = false;
};

} // namespace GrrPort
