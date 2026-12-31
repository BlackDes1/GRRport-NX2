// SPDX-License-Identifier: GPL-2.0-or-later
// The overlay over the finished picture: the performance display (Minus + Plus), its menu
// (Minus + A) and the save data dialog. gr2_pad.c calls the gr2_ functions with the buttons.

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <deque>
#include <mutex>

#include "common/types.h"
#include "graphics/grrport/frame_stats.h"
#include "graphics/grrport/imgui_relay.h"
#include "graphics/grrport/switch2/horizon-settings.h"
#include "graphics/grrport/switch2/overlay-canvas.h"

#include "../../../../switch2/cpu/wifi-debug.h"

extern "C" {
bool gr2_pad_ab_swapped(void);
void gr2_pad_set_ab_swapped(bool swapped);
}

namespace GrrPort {
namespace {

namespace H = HorizonSettings;
// The menu's lines: the settings, then the swap of A and B, which gr2_pad.c keeps.
constexpr int ItemSwap = H::Options;
constexpr int Items = H::Options + 1;
// Values of H::Display.
enum : int { Off, Simple, Detailed };
std::atomic<bool> g_menu{false};
std::atomic<int> g_selected{0};
// The buttons at the last sample: all of them when the menu opens, so that one still held then does
// nothing.
std::atomic<u64> g_held{0};

std::mutex g_stats_mutex;
FrameStats::Values g_stats;
// The FPS of the last 10 seconds, by half seconds.
std::deque<double> g_history;

} // namespace

namespace FrameStats {
void Publish(const Values& v) {
    H::Measured(v.gpu_ms);
    static u64 count = 0; // the render thread's alone
    static double most_gpu = 0.0; // since the last line in the log
    most_gpu = std::max(most_gpu, v.gpu_ms);
    double low;
    {
        std::scoped_lock lock{g_stats_mutex};
        g_stats = v;
        g_history.push_back(v.fps);
        if (g_history.size() > 20) {
            g_history.pop_front();
        }
        low = *std::ranges::min_element(g_history);
    }
    if (++count <= 5 || count % 20 == 0) {
        std::fprintf(stderr, "[GRR-Perf] fps=%.1f low=%.1f gpu=%.2fms most=%.2fms scale=%d%% render=%.2fms cap=%.2fms\n",
                     v.fps, low, v.gpu_ms, most_gpu, H::ScalePercent(), v.render_ms, v.capture_ms);
        most_gpu = 0.0;
    }
}
void Draw() {}
} // namespace FrameStats

namespace ImGuiRelay {
namespace {
const Device* g_device = nullptr;
}

bool Start(const Device& device, Memory&, vk::RenderPass, float) {
    g_device = &device;
    return true;
}

void Record(vk::CommandBuffer cmd, vk::Extent2D extent) {
    const int display = H::Get(H::Display);
    const bool menu = g_menu.load(std::memory_order_relaxed);
    static Gr2SaveDialogSnap dialog; // the render thread's alone
    const bool asks = gr2_savedialog_get_snapshot(&dialog);
    if (display == Off && !menu && !asks) {
        return;
    }
    Overlay::Canvas canvas{static_cast<int>(extent.width), static_cast<int>(extent.height)};
    if (display != Off) {
        Gr2PowerTelemetry power{};
        gr2_wifi_get_telemetry_ex(&power);
        std::scoped_lock lock{g_stats_mutex};
        Overlay::DrawPerformance(
            canvas,
            {
                .fps = g_stats.fps,
                .low = g_history.empty() ? 0.0 : *std::ranges::min_element(g_history),
                .gpu_ms = g_stats.gpu_ms,
                .render_ms = g_stats.render_ms,
                .cpu_mhz = power.cpu_cur_mhz,
                .gpu_mhz = power.gpu_cur_mhz,
                .memory_mhz = power.emc_cur_mhz,
                .battery = power.battery_pct,
                .lines = extent.height * H::ScalePercent() / 100,
                .degrees = power.soc_temp_c,
                .docked = power.power_state == GR2_POWER_DOCKED,
            },
            display == Detailed);
    }
    if (asks) {
        Overlay::DrawDialog(canvas, dialog);
    } else if (menu) {
        std::vector<Overlay::MenuItem> items;
        for (int i = 0; i < H::Options; i++) {
            const auto option = static_cast<H::Option>(i);
            items.push_back({H::Name(option), H::Value(option)});
        }
        items.push_back({"Swap A and B (restart)", gr2_pad_ab_swapped() ? "On" : "Off"});
        Overlay::DrawMenu(canvas, items, g_selected.load(std::memory_order_relaxed));
    }
    // Filled rectangles alone, so clears do: no pipeline, no font texture.
    std::vector<vk::ClearRect> rects;
    for (const Overlay::Layer& layer : canvas.layers) {
        rects.clear();
        for (const Overlay::Box& b : layer.boxes) {
            rects.push_back({
                .rect = {{b.x, b.y}, {static_cast<u32>(b.w), static_cast<u32>(b.h)}},
                .baseArrayLayer = 0,
                .layerCount = 1,
            });
        }
        const vk::ClearAttachment clear{
            .aspectMask = vk::ImageAspectFlagBits::eColor,
            .colorAttachment = 0,
            .clearValue = vk::ClearValue{vk::ClearColorValue{std::array<float, 4>{
                layer.colour.r, layer.colour.g, layer.colour.b, 1.0f}}},
        };
        cmd.clearAttachments(clear, rects, g_device->dispatch);
    }
}
} // namespace ImGuiRelay
} // namespace GrrPort

extern "C" {

void gr2_horizon_hud_toggle(void) {
    using namespace GrrPort;
    H::Step(H::Display, false);
    H::Save();
}

void gr2_settings_menu_toggle(void) {
    using namespace GrrPort;
    g_held.store(~u64{0});
    const bool open = !g_menu.load();
    g_menu.store(open);
    if (!open) {
        H::Save();
    }
}

bool gr2_settings_menu_is_open(void) {
    return GrrPort::g_menu.load();
}

void gr2_settings_menu_feed_pad(uint64_t held, int32_t lx, int32_t ly, bool) {
    using namespace GrrPort;
    // HidNpadButton_Left, _Up, _Right and _Down.
    constexpr u64 Left = 1u << 12, Up = 1u << 13, Right = 1u << 14, Down = 1u << 15;
    constexpr int Tilt = 16000;
    held |= (lx < -Tilt ? Left : 0) | (lx > Tilt ? Right : 0) | (ly > Tilt ? Up : 0) |
            (ly < -Tilt ? Down : 0);
    const u64 pressed = held & ~g_held.exchange(held);
    const int selected = g_selected.load();
    if (pressed & (Up | Down)) {
        g_selected.store((selected + (pressed & Up ? Items - 1 : 1)) % Items);
    } else if (pressed & (Left | Right)) {
        if (selected == ItemSwap) {
            gr2_pad_set_ab_swapped(!gr2_pad_ab_swapped());
        } else {
            H::Step(static_cast<H::Option>(selected), (pressed & Left) != 0);
        }
    }
}

} // extern "C"
