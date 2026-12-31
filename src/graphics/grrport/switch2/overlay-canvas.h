// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "gr2_savedialog.h"

// The Switch build's overlay as filled rectangles: the performance display, its menu and the save
// data dialog. Nothing here needs Vulkan, so that switch2/tests/overlay-test.cpp can draw it too.
namespace GrrPort::Overlay {

struct Colour {
    float r, g, b;
    bool operator==(const Colour&) const = default;
};
struct Box {
    int x, y, w, h;
};
struct Layer {
    Colour colour;
    std::vector<Box> boxes;
};

constexpr Colour White{0.96f, 0.96f, 0.96f};
constexpr Colour Grey{0.62f, 0.64f, 0.68f};
constexpr Colour Panel{0.07f, 0.08f, 0.10f};
constexpr Colour Row{0.13f, 0.15f, 0.19f};
constexpr Colour Accent{0.85f, 0.45f, 0.10f};
constexpr Colour Bad{0.95f, 0.30f, 0.25f};
constexpr Colour Good{0.40f, 0.85f, 0.45f};

// ASCII 0x20 to 0x7e, 5 columns each, the top row in bit 0.
constexpr std::array<std::array<unsigned char, 5>, 95> Font{{
    {0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x5f, 0x00, 0x00}, {0x00, 0x07, 0x00, 0x07, 0x00},
    {0x14, 0x7f, 0x14, 0x7f, 0x14}, {0x24, 0x2a, 0x7f, 0x2a, 0x12}, {0x23, 0x13, 0x08, 0x64, 0x62},
    {0x36, 0x49, 0x56, 0x20, 0x50}, {0x00, 0x08, 0x07, 0x03, 0x00}, {0x00, 0x1c, 0x22, 0x41, 0x00},
    {0x00, 0x41, 0x22, 0x1c, 0x00}, {0x2a, 0x1c, 0x7f, 0x1c, 0x2a}, {0x08, 0x08, 0x3e, 0x08, 0x08},
    {0x00, 0x80, 0x70, 0x30, 0x00}, {0x08, 0x08, 0x08, 0x08, 0x08}, {0x00, 0x00, 0x60, 0x60, 0x00},
    {0x20, 0x10, 0x08, 0x04, 0x02}, {0x3e, 0x51, 0x49, 0x45, 0x3e}, {0x00, 0x42, 0x7f, 0x40, 0x00},
    {0x72, 0x49, 0x49, 0x49, 0x46}, {0x21, 0x41, 0x49, 0x4d, 0x33}, {0x18, 0x14, 0x12, 0x7f, 0x10},
    {0x27, 0x45, 0x45, 0x45, 0x39}, {0x3c, 0x4a, 0x49, 0x49, 0x31}, {0x41, 0x21, 0x11, 0x09, 0x07},
    {0x36, 0x49, 0x49, 0x49, 0x36}, {0x46, 0x49, 0x49, 0x29, 0x1e}, {0x00, 0x00, 0x14, 0x00, 0x00},
    {0x00, 0x40, 0x34, 0x00, 0x00}, {0x00, 0x08, 0x14, 0x22, 0x41}, {0x14, 0x14, 0x14, 0x14, 0x14},
    {0x00, 0x41, 0x22, 0x14, 0x08}, {0x02, 0x01, 0x59, 0x09, 0x06}, {0x3e, 0x41, 0x5d, 0x59, 0x4e},
    {0x7c, 0x12, 0x11, 0x12, 0x7c}, {0x7f, 0x49, 0x49, 0x49, 0x36}, {0x3e, 0x41, 0x41, 0x41, 0x22},
    {0x7f, 0x41, 0x41, 0x41, 0x3e}, {0x7f, 0x49, 0x49, 0x49, 0x41}, {0x7f, 0x09, 0x09, 0x09, 0x01},
    {0x3e, 0x41, 0x41, 0x51, 0x73}, {0x7f, 0x08, 0x08, 0x08, 0x7f}, {0x00, 0x41, 0x7f, 0x41, 0x00},
    {0x20, 0x40, 0x41, 0x3f, 0x01}, {0x7f, 0x08, 0x14, 0x22, 0x41}, {0x7f, 0x40, 0x40, 0x40, 0x40},
    {0x7f, 0x02, 0x1c, 0x02, 0x7f}, {0x7f, 0x04, 0x08, 0x10, 0x7f}, {0x3e, 0x41, 0x41, 0x41, 0x3e},
    {0x7f, 0x09, 0x09, 0x09, 0x06}, {0x3e, 0x41, 0x51, 0x21, 0x5e}, {0x7f, 0x09, 0x19, 0x29, 0x46},
    {0x26, 0x49, 0x49, 0x49, 0x32}, {0x03, 0x01, 0x7f, 0x01, 0x03}, {0x3f, 0x40, 0x40, 0x40, 0x3f},
    {0x1f, 0x20, 0x40, 0x20, 0x1f}, {0x3f, 0x40, 0x38, 0x40, 0x3f}, {0x63, 0x14, 0x08, 0x14, 0x63},
    {0x03, 0x04, 0x78, 0x04, 0x03}, {0x61, 0x59, 0x49, 0x4d, 0x43}, {0x00, 0x7f, 0x41, 0x41, 0x41},
    {0x02, 0x04, 0x08, 0x10, 0x20}, {0x00, 0x41, 0x41, 0x41, 0x7f}, {0x04, 0x02, 0x01, 0x02, 0x04},
    {0x40, 0x40, 0x40, 0x40, 0x40}, {0x00, 0x03, 0x07, 0x08, 0x00}, {0x20, 0x54, 0x54, 0x78, 0x40},
    {0x7f, 0x28, 0x44, 0x44, 0x38}, {0x38, 0x44, 0x44, 0x44, 0x28}, {0x38, 0x44, 0x44, 0x28, 0x7f},
    {0x38, 0x54, 0x54, 0x54, 0x18}, {0x00, 0x08, 0x7e, 0x09, 0x02}, {0x18, 0xa4, 0xa4, 0x9c, 0x78},
    {0x7f, 0x08, 0x04, 0x04, 0x78}, {0x00, 0x44, 0x7d, 0x40, 0x00}, {0x20, 0x40, 0x40, 0x3d, 0x00},
    {0x7f, 0x10, 0x28, 0x44, 0x00}, {0x00, 0x41, 0x7f, 0x40, 0x00}, {0x7c, 0x04, 0x78, 0x04, 0x78},
    {0x7c, 0x08, 0x04, 0x04, 0x78}, {0x38, 0x44, 0x44, 0x44, 0x38}, {0xfc, 0x18, 0x24, 0x24, 0x18},
    {0x18, 0x24, 0x24, 0x18, 0xfc}, {0x7c, 0x08, 0x04, 0x04, 0x08}, {0x48, 0x54, 0x54, 0x54, 0x24},
    {0x04, 0x04, 0x3f, 0x44, 0x24}, {0x3c, 0x40, 0x40, 0x20, 0x7c}, {0x1c, 0x20, 0x40, 0x20, 0x1c},
    {0x3c, 0x40, 0x30, 0x40, 0x3c}, {0x44, 0x28, 0x10, 0x28, 0x44}, {0x4c, 0x90, 0x90, 0x90, 0x7c},
    {0x44, 0x64, 0x54, 0x4c, 0x44}, {0x00, 0x08, 0x36, 0x41, 0x00}, {0x00, 0x00, 0x77, 0x00, 0x00},
    {0x00, 0x41, 0x36, 0x08, 0x00}, {0x02, 0x01, 0x02, 0x04, 0x02},
}};

// The text in the font's letters: accents of Latin-1 fall off, anything else becomes one '?'.
inline std::string Plain(std::string_view text) {
    // U+00C0 to U+00FF.
    constexpr std::string_view Bases{"AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPs"
                                     "aaaaaaaceeeeiiiidnooooo/ouuuuypy"};
    std::string out;
    for (size_t i = 0; i < text.size();) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        const size_t length = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
        if (length == 1) {
            out += c == '\n' || (c >= 0x20 && c < 0x7f) ? static_cast<char>(c) : ' ';
        } else if (c == 0xc3 && i + 1 < text.size()) {
            out += Bases[static_cast<unsigned char>(text[i + 1]) & 0x3f];
        } else {
            out += '?';
        }
        i += length;
    }
    return out;
}

class Canvas {
public:
    // Coordinates are those of a 1920x1080 screen.
    Canvas(int width, int height) : width_{width}, height_{height} {}

    void Fill(Colour colour, int x, int y, int w, int h) {
        const int left = std::clamp(x * width_ / 1920, 0, width_);
        const int top = std::clamp(y * height_ / 1080, 0, height_);
        const int right = std::clamp((x + w) * width_ / 1920, 0, width_);
        const int bottom = std::clamp((y + h) * height_ / 1080, 0, height_);
        if (right <= left || bottom <= top) {
            return;
        }
        if (layers.empty() || !(layers.back().colour == colour)) {
            layers.push_back({colour, {}});
        }
        layers.back().boxes.push_back({left, top, right - left, bottom - top});
    }

    // A letter takes 6 by 8 dots of size pixels. Returns the end of the line.
    int Text(Colour colour, int x, int y, int size, std::string_view text) {
        for (const char c : text) {
            const auto& columns = Font[c >= 0x20 && c < 0x7f ? c - 0x20 : '?' - 0x20];
            for (int column = 0; column < 5; column++) {
                for (int row = 0; row < 8;) {
                    int end = row;
                    while (end < 8 && (columns[column] >> end & 1) != 0) {
                        end++;
                    }
                    if (end > row) {
                        Fill(colour, x + column * size, y + row * size, size, (end - row) * size);
                    }
                    row = end + 1;
                }
            }
            x += 6 * size;
        }
        return x;
    }

    std::vector<Layer> layers;

private:
    int width_, height_;
};

inline std::string Shorten(std::string text, size_t letters) {
    if (text.size() > letters) {
        text.resize(letters - 3);
        text += "...";
    }
    return text;
}

struct Performance {
    double fps, low, gpu_ms, render_ms;
    unsigned cpu_mhz, gpu_mhz, memory_mhz, battery, lines;
    float degrees;
    bool docked;
};

inline void DrawPerformance(Canvas& canvas, const Performance& p, bool detailed) {
    constexpr int Size = 4, Line = 40, X = 24, Y = 20;
    canvas.Fill(Panel, X - 12, Y - 10, detailed ? 752 : 460, Line * (detailed ? 4 : 1) + 12);
    const auto line = [&](int row, Colour colour, const char* format, auto... values) {
        char text[64];
        std::snprintf(text, sizeof(text), format, values...);
        canvas.Text(colour, X, Y + row * Line, Size, text);
    };
    line(0, p.fps >= 58.0 ? Good : p.fps >= 50.0 ? White : Bad, "FPS %4.1f  LOW %4.1f", p.fps, p.low);
    if (detailed) {
        line(1, White, "GPU %4.1f ms  Render %4.1f ms", p.gpu_ms, p.render_ms);
        line(2, White, "MHz CPU %u GPU %u RAM %u", p.cpu_mhz, p.gpu_mhz, p.memory_mhz);
        line(3, Grey, "%.0f C  %s  %u%%  %up", p.degrees, p.docked ? "Docked" : "Handheld", p.battery, p.lines);
    }
}

struct MenuItem {
    const char* name;
    const char* value;
};

inline void DrawMenu(Canvas& canvas, const std::vector<MenuItem>& items, int selected) {
    const int height = 210 + static_cast<int>(items.size()) * 62;
    constexpr int X = 460, Width = 1000;
    const int y = std::max((1080 - height) / 2, 190); // below the performance display
    canvas.Fill(Panel, X, y, Width, height);
    canvas.Fill(Accent, X, y, Width, 6);
    canvas.Text(White, X + 40, y + 36, 5, "GRRport settings");
    for (int i = 0; i < static_cast<int>(items.size()); i++) {
        const int top = y + 110 + i * 62;
        if (i == selected) {
            canvas.Fill(Row, X + 24, top, Width - 48, 58);
            canvas.Fill(Accent, X + 24, top, 6, 58);
        }
        canvas.Text(White, X + 50, top + 13, 4, items[i].name);
        canvas.Text(i == selected ? Accent : Grey, X + 680, top + 13, 4, items[i].value);
    }
    canvas.Text(Grey, X + 40, y + height - 56, 3, "Up/Down: choose  Left/Right: change  Minus+A: close");
}

inline void DrawDialog(Canvas& canvas, const Gr2SaveDialogSnap& dialog) {
    constexpr int X = 360, Width = 1200, Letters = (Width - 80) / 24;
    // As in import-savedata.c.
    enum { ModeClosing = 0, ModeList = 1, ModeProgress = 5, ButtonsYesNo = 2, ButtonsOkCancel = 3 };
    const bool list = dialog.mode == ModeList && dialog.item_count > 0;
    const int height = list ? 820 : 420;
    const int y = (1080 - height) / 2;
    canvas.Fill(Panel, X, y, Width, height);
    canvas.Fill(Accent, X, y, Width, 6);
    canvas.Text(White, X + 40, y + 36, 5, Shorten(Plain(dialog.heading), 36));
    if (dialog.mode == ModeClosing) {
        return;
    }
    const char* const confirm = dialog.ab_swapped != 0 ? "A" : "B";
    const char* const cancel = dialog.ab_swapped != 0 ? "B" : "A";
    if (list) {
        constexpr int Shown = 5;
        const int count = std::min(dialog.item_count, 16);
        const int first = std::clamp(dialog.selected - Shown / 2, 0, std::max(0, count - Shown));
        for (int i = first; i < std::min(count, first + Shown); i++) {
            const Gr2SaveDialogItemSnap& item = dialog.items[i];
            const int top = y + 110 + (i - first) * 122;
            canvas.Fill(Row, X + 24, top, Width - 48, 112);
            if (i == dialog.selected) {
                canvas.Fill(Accent, X + 24, top, 8, 112);
            }
            const Colour colour = i == dialog.selected ? White : Grey;
            canvas.Text(colour, X + 56, top + 18, 4, Shorten(Plain(item.title), Letters - 2));
            canvas.Text(Grey, X + 56, top + 64, 3, Shorten(Plain(item.subtitle), 60));
        }
        char place[32];
        std::snprintf(place, sizeof(place), "%d / %d", dialog.selected + 1, count);
        canvas.Text(Grey, X + Width - 200, y + 44, 3, place);
    } else {
        // The message, broken at spaces.
        std::string text = Plain(dialog.message);
        int line = 0;
        for (size_t start = 0; start < text.size() && line < 5; line++) {
            size_t end = std::min(text.find('\n', start), text.size());
            if (end - start > Letters) {
                const size_t space = text.rfind(' ', start + Letters);
                end = space != std::string::npos && space > start ? space : start + Letters;
            }
            canvas.Text(White, X + 40, y + 110 + line * 40, 4,
                        std::string_view{text}.substr(start, end - start));
            start = end < text.size() && (text[end] == ' ' || text[end] == '\n') ? end + 1 : end;
        }
        if (dialog.mode == ModeProgress) {
            canvas.Fill(Row, X + 40, y + 330, Width - 80, 24);
            canvas.Fill(Accent, X + 40, y + 330,
                        (Width - 80) * static_cast<int>(std::min(dialog.progress, 100u)) / 100, 24);
        }
        if (dialog.button_mode == ButtonsYesNo || dialog.button_mode == ButtonsOkCancel) {
            const bool yes_no = dialog.button_mode == ButtonsYesNo;
            const std::array<const char*, 2> names{yes_no ? "No" : "OK", yes_no ? "Yes" : "Cancel"};
            for (int i = 0; i < 2; i++) {
                const int left = X + 300 + i * 320;
                canvas.Fill(i == dialog.selected ? Accent : Row, left, y + 290, 280, 60);
                canvas.Text(White, left + 30, y + 304, 4, names[i]);
            }
        }
    }
    if (list || dialog.button_mode != 0) {
        std::string hint = std::string{confirm} + ": confirm";
        if (dialog.allow_back != 0) {
            hint += std::string{"   "} + cancel + ": back";
        }
        canvas.Text(Grey, X + 40, y + height - 48, 3, hint);
    }
}

} // namespace GrrPort::Overlay
