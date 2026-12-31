// SPDX-License-Identifier: GPL-2.0-or-later
// GRRport's settings and its upscaler on the Switch. Of the upscalers only FSR 1 runs. Unsharpened, the
// renderer itself enlarges the picture in its last filter; sharpened, a pass here enlarges it and
// that filter sharpens it.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "graphics/grrport/grr/upscale_passes.h"
#include "graphics/grrport/grr/upscaler.h"
#include "graphics/grrport/switch2/auto-resolution.h"
#include "graphics/grrport/settings.h"
#include "graphics/grrport/switch2/horizon-settings.h"

namespace GrrPort {
namespace HorizonSettings {
namespace {

constexpr const char* Path = "sdmc:/switch/grrport/settings.txt";
constexpr int MostValues = 7;
struct Entry {
    const char* key;
    const char* name;
    int count;
    std::array<const char*, MostValues> values;
};
constexpr std::array<Entry, Options> Entries{{
    {"display", "Performance display", 3, {"Off", "Simple", "Detailed"}},
    {"preset", "Preset", 3, {"Original", "Balanced", "Performance", "Custom"}},
    {"scale", "Resolution", 7, {"1080p", "972p", "864p", "756p", "648p", "540p", "Automatic"}},
    {"shadows", "Shadows", 4, {"Original", "Medium", "Low", "Off"}},
    {"occlusion", "Ambient occlusion", 3, {"Original", "Medium", "Off"}},
    {"effects", "Effects", 2, {"Full size", "Half size"}},
    {"filtering", "Texture filtering", 5, {"16x", "8x", "4x", "2x", "Off"}},
    {"sharpening", "Sharpening below 1080p", 4, {"Off", "Light", "Medium", "Strong"}},
    {"symbols", "Button symbols (restart)", 2, {"Switch", "PlayStation"}},
}};
constexpr std::array<int, 6> Percent{100, 90, 80, 70, 60, 50};
constexpr int Automatic = 6; // of Scale
constexpr std::array<float, 4> Strength{0.0f, 0.4f, 0.7f, 1.0f};
// Scale to Filtering of the presets.
constexpr int Custom = 3;
constexpr std::array<std::array<int, 5>, 3> Presets{{{0, 0, 0, 0, 0}, {Automatic, 1, 1, 0, 1}, {3, 2, 1, 1, 2}}};

std::array<std::atomic<int>, Options> g_values{};
AutoResolution g_auto; // the render thread's alone

void FindPreset() {
    int found = Custom;
    for (int p = 0; p < static_cast<int>(Presets.size()); p++) {
        bool same = true;
        for (int i = 0; i < 5; i++) {
            same = same && g_values[Scale + i].load() == Presets[p][i];
        }
        found = same ? p : found;
    }
    g_values[Preset].store(found);
}

void LoadOnce() {
    static std::once_flag once;
    std::call_once(once, [] {
        g_values[Sharpening].store(2);
        g_values[Preset].store(1);
        for (int i = 0; i < 5; i++) {
            g_values[Scale + i].store(Presets[1][i]);
        }
        std::FILE* const file = std::fopen(Path, "r");
        if (file == nullptr) {
            return;
        }
        char key[32];
        int value;
        while (std::fscanf(file, "%31s %d", key, &value) == 2) {
            for (int i = 0; i < Options; i++) {
                if (i != Preset && std::strcmp(key, Entries[i].key) == 0 && value >= 0 &&
                    value < Entries[i].count) {
                    g_values[i].store(value);
                }
            }
        }
        std::fclose(file);
        FindPreset();
    });
}

} // namespace

const char* Name(Option option) {
    return Entries[option].name;
}

int Get(Option option) {
    LoadOnce();
    return g_values[option].load(std::memory_order_relaxed);
}

const char* Value(Option option) {
    return Entries[option].values[Get(option)];
}

void Measured(double gpu_ms) {
    if (Get(Scale) != Automatic) {
        return;
    }
    const int before = g_auto.Level();
    g_auto.Measured(gpu_ms);
    if (g_auto.Level() != before) {
        std::fprintf(stderr, "[Upscaler] automatic: %d%% to %d%%, gpu=%.2fms\n",
                     AutoResolution::Percent[before], AutoResolution::Percent[g_auto.Level()], gpu_ms);
    }
}

int ScalePercent() {
    const int scale = Get(Scale);
    return scale == Automatic ? AutoResolution::Percent[g_auto.Level()] : Percent[scale];
}

void Step(Option option, bool back) {
    const int count = Entries[option].count;
    const int value = Get(option);
    // From Custom, which nobody can choose, either way leads to a preset.
    const int next = value >= count ? (back ? count - 1 : 0) : (value + (back ? count - 1 : 1)) % count;
    if (option == Preset) {
        for (int i = 0; i < 5; i++) {
            g_values[Scale + i].store(Presets[next][i]);
        }
    }
    g_values[option].store(next);
    if (option >= Scale && option <= Filtering) {
        FindPreset();
    }
}

void Save() {
    std::FILE* const file = std::fopen(Path, "w");
    if (file == nullptr) {
        return;
    }
    for (int i = 0; i < Options; i++) {
        if (i != Preset) {
            std::fprintf(file, "%s %d\n", Entries[i].key, g_values[i].load());
        }
    }
    std::fclose(file);
}

} // namespace HorizonSettings

namespace Settings {
Values Get() {
    Values v{};
    v.display.width = 1920;
    v.display.height = 1080;
    v.display.fullscreen = true;
    v.display.vsync = VSync::DoubleBuffered;
    v.display.hdr = false;
    v.game.frame_rate = 60;
    v.game.render_size = "1080p";
    v.graphics = LiveGraphics();
    v.texture_streaming_mb = 1024;
    return v;
}

Graphics LiveGraphics() {
    namespace H = HorizonSettings;
    constexpr std::array ShadowValues{Quality::Original, Quality::Medium, Quality::Low, Quality::Off};
    constexpr std::array OcclusionValues{Quality::Original, Quality::Medium, Quality::Off};
    constexpr std::array<u32, 5> FilteringValues{16, 8, 4, 2, 0};
    Graphics g{};
    g.shadows = ShadowValues[H::Get(H::Shadows)];
    g.ambient_occlusion = OcclusionValues[H::Get(H::Occlusion)];
    g.half_resolution_particles = H::Get(H::Effects) != 0;
    g.anisotropic_filtering = FilteringValues[H::Get(H::Filtering)];
    return g;
}

VSync LiveVSync() {
    return VSync::DoubleBuffered;
}
void Save() {}
void Load() {}
} // namespace Settings

namespace Grr::Upscaler {
namespace {
// The render thread's alone. The menu's value counts from RenderExtent on, at a frame's start.
int g_percent = 100;
const Device* g_device = nullptr;
Memory* g_memory = nullptr;
bool g_sharpens = false; // its pipelines were made
vk::Extent2D g_output;
// The enlarged picture that the last filter sharpens, and one that takes both at another size than
// the window's. The renderer binds them whenever a scale is on.
Image g_upscaled;
Image g_picture;
// The scene, bound in their place without room for them.
vk::ImageView g_scene_view;

bool Made() {
    return g_sharpens && g_picture.image && g_upscaled.image;
}
} // namespace

void ExtendInstance(std::vector<const char*>&, u32, const vk::detail::DispatchLoaderDynamic&) {}
void ExtendDevice(vk::Instance, vk::PhysicalDevice, const vk::detail::DispatchLoaderDynamic&,
                  vk::DeviceCreateInfo&, vk::PhysicalDeviceFeatures2&,
                  vk::PhysicalDeviceVulkan11Features&, vk::PhysicalDeviceVulkan12Features&) {}
bool ComputeDerivatives() {
    return false;
}
void OnDeviceCreated(const Device&) {}
void Start(const Device& device, Memory& memory) {
    g_device = &device;
    g_memory = &memory;
    g_sharpens = UpscalePasses::Create(device, memory, Settings::Upscaler::Fsr1);
    std::fprintf(stderr, "[Upscaler] sharpening %s\n", g_sharpens ? "ready" : "not available");
}

bool Active() {
    return g_percent != 100;
}

bool Spatial() {
    return Active();
}

vk::Extent2D RenderExtent(vk::Extent2D output) {
    g_percent = HorizonSettings::ScalePercent();
    return {std::max(1u, output.width * g_percent / 100), std::max(1u, output.height * g_percent / 100)};
}

float LodBias() {
    return std::log2(static_cast<float>(g_percent) / 100.0f);
}

void Resize(vk::Extent2D render, vk::Extent2D output, const Inputs& inputs) {
    g_scene_view = inputs.colour_view;
    if (!g_sharpens) {
        return;
    }
    if (!Made() || output != g_output) {
        for (Image* image : {&g_picture, &g_upscaled}) {
            g_memory->Destroy(*image);
            *image = g_memory->CreateImage(vk::Format::eR16G16B16A16Sfloat, output,
                                           vk::ImageUsageFlagBits::eStorage |
                                               vk::ImageUsageFlagBits::eSampled,
                                           vk::ImageAspectFlagBits::eColor);
        }
        g_output = output;
    }
    if (Made()) {
        UpscalePasses::Resize(render, output, inputs, g_picture.view, g_upscaled.view);
    }
}

void BeginFrame(u64, u64, const View&) {}
Offset Jitter() {
    return {};
}
float Sharpening() {
    return Made() ? HorizonSettings::Strength[HorizonSettings::Get(HorizonSettings::Sharpening)] : 0.0f;
}

// As upscaler.cpp's, for FSR 1 alone.
void Record(vk::CommandBuffer cmd, float sharpening, bool leaves_last) {
    const bool sharpened = sharpening > 0.0f;
    if (!Made() || (leaves_last && !sharpened)) {
        return;
    }
    const auto& dl = g_device->dispatch;
    constexpr auto Compute = vk::PipelineStageFlagBits::eComputeShader;
    constexpr auto Fragment = vk::PipelineStageFlagBits::eFragmentShader;
    constexpr auto Read = vk::AccessFlagBits::eShaderRead;
    constexpr auto Write = vk::AccessFlagBits::eShaderWrite;
    constexpr auto General = vk::ImageLayout::eGeneral;
    const auto move = [](const Image& image, vk::ImageLayout from, vk::ImageLayout to,
                         vk::AccessFlags written, vk::AccessFlags used) {
        return vk::ImageMemoryBarrier{
            .srcAccessMask = written,
            .dstAccessMask = used,
            .oldLayout = from,
            .newLayout = to,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .image = image.image,
            .subresourceRange = {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1},
        };
    };
    const Image& target = sharpened ? g_upscaled : g_picture;
    const vk::MemoryBarrier scene{
        .srcAccessMask = vk::AccessFlagBits::eColorAttachmentWrite | Write,
        .dstAccessMask = Read,
    };
    const auto before = move(target, vk::ImageLayout::eUndefined, General, {}, Write);
    cmd.pipelineBarrier(vk::PipelineStageFlagBits::eColorAttachmentOutput | Fragment | Compute, Compute,
                        {}, 1, &scene, 0, nullptr, 1, &before, dl);
    UpscalePasses::RecordEasu(cmd, sharpened);
    if (sharpened && !leaves_last) {
        const std::array ready{
            move(g_upscaled, General, General, Write, Read),
            move(g_picture, vk::ImageLayout::eUndefined, General, {}, Write),
        };
        cmd.pipelineBarrier(Compute | Fragment, Compute, {}, 0, nullptr, 0, nullptr, 2, ready.data(), dl);
        UpscalePasses::RecordSharpen(cmd, sharpening);
    }
    const auto after = move(leaves_last ? target : g_picture, General,
                            vk::ImageLayout::eShaderReadOnlyOptimal, Write, Read);
    cmd.pipelineBarrier(Compute, Fragment, {}, 0, nullptr, 0, nullptr, 1, &after, dl);
}

vk::Image OutputImage() {
    return g_picture.image;
}
vk::ImageView OutputView() {
    return Made() ? g_picture.view : g_scene_view;
}
vk::ImageView UnsharpenedView() {
    return Made() ? g_upscaled.view : g_scene_view;
}
} // namespace Grr::Upscaler
} // namespace GrrPort

extern "C" bool gr2_pad_ab_swapped(void);

// gr2_app0.c asks as the game opens its archives.
extern "C" const char* gr2_prompt_folder(void) {
    namespace H = GrrPort::HorizonSettings;
    if (H::Get(H::Symbols) != 0) {
        return nullptr;
    }
    return gr2_pad_ab_swapped() ? "sdmc:/switch/grrport/prompts/swapped"
                                : "sdmc:/switch/grrport/prompts";
}
