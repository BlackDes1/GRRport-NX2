// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <span>

// The settings the menu changes (Minus + A), kept in sdmc:/switch/grrport/settings.txt.
namespace GrrPort::HorizonSettings {

enum Option : int { Display, Preset, Scale, Shadows, Occlusion, Effects, Filtering, Sharpening, Symbols, Options };

const char* Name(Option option);
/// The name of the option's value now. Any thread.
const char* Value(Option option);
int Get(Option option);
/// To the next value, or the one before it.
void Step(Option option, bool back);
void Save();
/// The GPU's time per frame in the last half second, for the automatic resolution, and the scene's
/// size in parts of the window's. The render thread alone.
void Measured(double gpu_ms);
int ScalePercent();

} // namespace GrrPort::HorizonSettings
