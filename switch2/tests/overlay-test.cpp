// SPDX-License-Identifier: GPL-2.0-or-later
// Draws the overlay into PPM pictures: overlay-test OUT_DIR
//   c++ -std=c++20 -Isrc/graphics/grrport/switch2 -Iswitch2/cpu/compat switch2/tests/overlay-test.cpp
#include <cassert>
#include <cstring>

#include "overlay-canvas.h"

using namespace GrrPort::Overlay;

static void Save(const Canvas& canvas, int width, int height, const std::string& path) {
    std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 3, 90);
    size_t boxes = 0;
    for (const Layer& layer : canvas.layers) {
        for (const Box& b : layer.boxes) {
            assert(b.x >= 0 && b.y >= 0 && b.w > 0 && b.h > 0 && b.x + b.w <= width && b.y + b.h <= height);
            boxes++;
            for (int y = b.y; y < b.y + b.h; y++) {
                for (int x = b.x; x < b.x + b.w; x++) {
                    unsigned char* const p = &pixels[(static_cast<size_t>(y) * width + x) * 3];
                    p[0] = static_cast<unsigned char>(layer.colour.r * 255);
                    p[1] = static_cast<unsigned char>(layer.colour.g * 255);
                    p[2] = static_cast<unsigned char>(layer.colour.b * 255);
                }
            }
        }
    }
    std::FILE* const file = std::fopen(path.c_str(), "wb");
    assert(file);
    std::fprintf(file, "P6 %d %d 255\n", width, height);
    std::fwrite(pixels.data(), 1, pixels.size(), file);
    std::fclose(file);
    std::printf("%s: %zu boxes in %zu layers\n", path.c_str(), boxes, canvas.layers.size());
}

int main(int argc, char** argv) {
    const std::string out = argc > 1 ? argv[1] : ".";
    assert(Plain("K\xc3\xa4" "se \xe9\x87\x8d!") == "Kase ?!");
    assert(Plain("\xc3") == "?");
    const Performance p{59.9, 43.2, 12.4, 3.1, 1998, 1007, 2133, 87, 1080, 61.0f, true};
    for (const auto& [width, height] : {std::array{1920, 1080}, std::array{1280, 720}}) {
        Canvas canvas{width, height};
        DrawPerformance(canvas, p, true);
        DrawMenu(canvas, {{"Performance display", "Detailed"}, {"Preset", "Performance"}, {"Resolution", "1080p"}, {"Shadows", "Original"}, {"Ambient occlusion", "Original"}, {"Effects", "Full size"}, {"Texture filtering", "16x"}, {"Sharpening below 1080p", "Medium"}, {"Button symbols (restart)", "PlayStation"}, {"Swap A and B (restart)", "Off"}}, 1);
        Save(canvas, width, height, out + "/menu" + std::to_string(height) + ".ppm");
    }
    Gr2SaveDialogSnap d{};
    d.open = 1;
    d.mode = 1;
    d.item_count = 9;
    d.selected = 8;
    d.allow_back = 1;
    std::strcpy(d.heading, "Save");
    for (int i = 0; i < 9; i++) {
        std::snprintf(d.items[i].title, sizeof(d.items[i].title), "GRAVITY RUSH Remastered %d", i + 1);
        std::strcpy(d.items[i].subtitle, "Episode 3: a very long subtitle that has to be cut somewhere at the end");
    }
    Canvas list{1920, 1080};
    DrawPerformance(list, p, false);
    DrawDialog(list, d);
    Save(list, 1920, 1080, out + "/list.ppm");
    d.mode = 2;
    d.button_mode = 2;
    d.selected = 1;
    std::strcpy(d.message, "Saved data already exists. Do you want to overwrite it with the current progress?\nThis cannot be undone.");
    Canvas question{1920, 1080};
    DrawDialog(question, d);
    Save(question, 1920, 1080, out + "/question.ppm");
    // No spaces to break at, and more lines than fit.
    std::memset(d.message, 'W', sizeof(d.message) - 1);
    Canvas full{1920, 1080};
    DrawDialog(full, d);
    Save(full, 1920, 1080, out + "/full.ppm");
}
