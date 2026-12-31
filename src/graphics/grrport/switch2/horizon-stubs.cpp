// SPDX-License-Identifier: GPL-2.0-or-later
// Switch 2 (Horizon) implementations of the desktop/SDL/launcher helper interfaces used by
// GRRport's native Vulkan 1.2 renderer.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "common/types.h"
#include "core/debug_state.h"
#include "cpu/guest_cpu.h"
#include "graphics/grrport/crash_catcher.h"
#include "graphics/grrport/gpu_features.h"
#include "graphics/grrport/grr/buttons.h"
#include "graphics/grrport/grr/frame_generation.h"
#include "graphics/grrport/grr/game_work.h"
#include "graphics/grrport/grr/low_latency.h"
#include "graphics/grrport/grr/menu_mouse.h"
#include "graphics/grrport/grr/upscaler.h"
#include "graphics/grrport/hooks.h"
#include "graphics/grrport/imgui_relay.h"
#include "graphics/grrport/overlays.h"
#include "graphics/grrport/pipelines.h"
#include "graphics/grrport/screenshot.h"
#include "graphics/grrport/settings.h"
#include "graphics/grrport/splash.h"
#include "graphics/grrport/start_error.h"
#include "graphics/grrport/switch2/horizon-log.h"
#include "graphics/grrport/switch2/horizon-window.h"
#include "graphics/grrport/vblank.h"
#include "graphics/grrport/window.h"

namespace GrrPort {

namespace Window {
SDL_Window* Open() { return reinterpret_cast<SDL_Window*>(gr2_horizon_window()); }
SDL_Window* Show() { return reinterpret_cast<SDL_Window*>(gr2_horizon_window()); }
Size PixelSize() {
    Size s{1920, 1080};
    gr2_horizon_size(&s.width, &s.height);
    return s;
}
Size DesktopSize(const Settings::Display&) { return PixelSize(); }
u32 Id() { return 1; }
void ToggleFullscreen() {}
bool IsFullscreen() { return true; }
void FreeCursor(bool) {}
bool IsCursorFree() { return false; }
void Fail(std::string_view english) {
    const std::string line = "[GRR-Window] FAIL: " + std::string{english} + "\n";
    gr2_horizon_log_write(stderr, line.data(), line.size());
}
} // namespace Window

namespace StartError {
bool Run(const std::function<bool()>& start, const char* const& step) {
    try {
        const bool ok = start();
        if (!ok) {
            const std::string line = std::string{"[GRR-StartError] start failed at step: "} +
                                     (step ? step : "(null)") + "\n";
            gr2_horizon_log_write(stderr, line.data(), line.size());
        }
        return ok;
    } catch (const std::exception& e) {
        const std::string line = std::string{"[GRR-StartError] exception at step "} +
                                 (step ? step : "(null)") + ": " + e.what() + "\n";
        gr2_horizon_log_write(stderr, line.data(), line.size());
        return false;
    } catch (...) {
        const std::string line = std::string{"[GRR-StartError] unknown exception at step "} +
                                 (step ? step : "(null)") + "\n";
        gr2_horizon_log_write(stderr, line.data(), line.size());
        return false;
    }
}
} // namespace StartError

SplashText::~SplashText() = default;
Splash::Colours::Colours(const Swapchain&) : hdr(false), blue_first(false) {}
u32 Splash::Colours::Word(const u8*, bool) const { return 0; }
Splash::Splash(const Device& device, Memory& mem, Swapchain& sc)
    : d(device), memory(mem), swapchain(sc), colours(sc) {}
Splash::~Splash() = default;
void Splash::Step() {}

namespace CrashCatcher {
std::string_view Name(Part) { return "horizon"; }
void Extend(const Device&, const std::vector<vk::ExtensionProperties>&,
            std::vector<const char*>&, vk::PhysicalDeviceFeatures2&) {}
void Create(const Device&, Memory&) {}
void Mark(const Device&, vk::CommandBuffer, Part) {}
void Report(const Device&) {}
} // namespace CrashCatcher

namespace ImGuiRelay {
void Capture(ImDrawData&) {}
void KeepPixels(const ImGui::Texture*, const void*, u32, u32) {}
void Forget(const ImGui::Texture*) {}
const SDL_Event* ForImGui(const SDL_Event* e, SDL_Event&) { return e; }
bool WarpBack() { return false; }
bool Resize(vk::RenderPass, float) { return true; }
void Update(vk::CommandBuffer, u64, u64) {}
} // namespace ImGuiRelay

void LogOverlays() {}
void KeepOverlayOffOtherAdapters(u32, u32) {}

namespace Screenshot {
void Request() {}
bool Wanted() { return false; }
bool Take() { return false; }
void Save(std::vector<u8>, u32, u32) {}
} // namespace Screenshot

namespace Pipelines {
static constexpr const char* kCachePath = "sdmc:/switch/grrport/userdata/grr-pipelines.bin";

void LoadCache(Device& d, const vk::DeviceCreateInfo&) {
    std::vector<u8> bytes;
    if (std::ifstream in(kCachePath, std::ios::binary | std::ios::ate); in) {
        const auto sz = in.tellg();
        if (sz > 0 && sz < 64 * 1024 * 1024) {
            bytes.resize(static_cast<size_t>(sz));
            in.seekg(0);
            in.read(reinterpret_cast<char*>(bytes.data()), sz);
        }
    }
    const vk::PipelineCacheCreateInfo ci{
        .initialDataSize = bytes.size(),
        .pInitialData = bytes.empty() ? nullptr : bytes.data(),
    };
    if (auto [res, cache] = d.device.createPipelineCache(ci, nullptr, d.dispatch);
        res == vk::Result::eSuccess) {
        d.pipeline_cache = cache;
    }
}

void SaveCache(const Device& d) {
    if (!d.pipeline_cache) return;
    auto [res, data] = d.device.getPipelineCacheData(d.pipeline_cache, d.dispatch);
    if (res != vk::Result::eSuccess || data.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories("sdmc:/switch/grrport/userdata", ec);
    if (std::ofstream out(kCachePath, std::ios::binary); out) {
        out.write(reinterpret_cast<const char*>(data.data()),
                  static_cast<std::streamsize>(data.size()));
    }
}

void Later(std::function<void()> build) {
    if (build) build();
}
void Wait() {}
bool Done() { return true; }
} // namespace Pipelines

namespace Vblank {
void SetRefreshRate(double) {}
void SetSynced(bool) {}
void SetTwoPresents(bool) {}
std::chrono::nanoseconds Period(u32 frame_rate) {
    const u32 hz = frame_rate ? frame_rate : 60u;
    return std::chrono::nanoseconds{1'000'000'000ull / hz};
}
} // namespace Vblank

namespace Grr {

namespace MenuMouse {
std::vector<Screen::Point> Cursor() { return {}; }
} // namespace MenuMouse

namespace Buttons {
void Learn(std::string_view, std::span<const u8>) {}
void Built(u64, u64) {}
void Freed(u64) {}
void Find(u64, std::vector<Mark>&) {}
void Want() {}
bool Wanted() { return false; }
void InComic(bool) {}
void Show(std::span<const Mark>, std::span<const Corner>) {}
void EndLayer() {}
bool WantsPanels() { return false; }
void ShowPanel(const std::array<float, 4>&) {}
Touched At(std::array<float, 2>) { return {}; }
} // namespace Buttons

namespace GameWork {
namespace {
VAddr g_game_work_base = 0;
// From grr/game_work.cpp, whose comments have more: the 3D frame's passes and the device wrapper's
// draws only write PS4 GPU commands, which nothing reads here. What the CPU reads of the frame stays:
// the exposure, and the particles' draws, which sort them and which the capture observes.
constexpr Hooks::Entry DrawFrame{0x428de0, 6, Hooks::FramePrologue};
constexpr Hooks::Entry Draw{0x413d30, 6, Hooks::FramePrologue};
constexpr Hooks::Entry DrawIndexed{0x4142c0, 6, Hooks::FramePrologue};
constexpr u64 Exposure = 0x6732b0;
constexpr u64 RendererExposure = 0xab70;
constexpr u64 Particles = 0x6a6570;
constexpr u64 Distortion = 0x6a6830;
constexpr u64 ParticleSystem = 0x4930;
constexpr u64 DistortionBefore = 0x80;
constexpr u64 DistortionAfter = 0xa0;
constexpr u32 Drawn = 0x10000000;
constexpr u64 SceneCopied = 0xfd70;
constexpr u64 MotionBlur = 0x22a33f2;
constexpr std::array<u64, 5> CopyCounts{0x4bd8, 0x4bdc, 0x4be0, 0x4be4, 0x4c18};
constexpr std::array<u64, 2> CopySpans{0x49b8, 0x49d8};
constexpr Hooks::Entry EndDevice{0x4120e0, 6, Hooks::FramePrologue};
constexpr u64 DeviceFrame = 0x58;
constexpr u64 DeviceLabel = 0x78;
constexpr u64 DeviceThread = 0x1c0;
constexpr u64 OpenDevice = 0x22a72d8;

u64 Image(u64 address) {
    return g_game_work_base + address - Hooks::CodeBase;
}

template <typename T>
T& At(u64 address) {
    return *reinterpret_cast<T*>(static_cast<uintptr_t>(address));
}

template <typename... Args>
void Call(u64 address, Args... args) {
    const std::array<uint64_t, sizeof...(Args)> values{args...};
    guest_cpu_call(static_cast<uintptr_t>(Image(address)), static_cast<int>(values.size()), values.data());
}

void PS4_SYSV_ABI OnDrawFrame(u32* result, u64 renderer, u64 packet) {
    u32 ignored = 0;
    Call(Exposure, reinterpret_cast<u64>(&ignored), renderer + RendererExposure, packet);
    const u64 system = packet + ParticleSystem;
    Call(Particles, system, packet);
    const bool copies =
        At<u8>(Image(MotionBlur)) != 0 ||
        std::ranges::any_of(CopyCounts, [&](u64 at) { return At<u32>(packet + at) != 0; }) ||
        std::ranges::any_of(
            CopySpans, [&](u64 at) { return At<u64>(packet + at) != At<u64>(packet + at + 8); });
    u8& copied = At<u8>(renderer + SceneCopied);
    if (copies) {
        if (copied != 0) {
            Call(Distortion, system, packet, system + DistortionBefore);
        }
        Call(Distortion, system, packet, system + DistortionAfter);
    }
    copied = copies ? 1 : 0;
    *result = Drawn;
}

void PS4_SYSV_ABI OnDraw() {}

void PS4_SYSV_ABI OnEndDevice(u64 device) {
    if (device != 0) {
        const u64 label_addr = *reinterpret_cast<const u64*>(static_cast<uintptr_t>(device + DeviceLabel));
        if (label_addr != 0) {
            *reinterpret_cast<u32*>(static_cast<uintptr_t>(label_addr)) =
                *reinterpret_cast<const u32*>(static_cast<uintptr_t>(device + DeviceFrame));
        }
        *reinterpret_cast<u64*>(static_cast<uintptr_t>(device + DeviceThread)) = 0;
    }
    if (g_game_work_base != 0) {
        *reinterpret_cast<u64*>(static_cast<uintptr_t>(g_game_work_base + OpenDevice - Hooks::CodeBase)) = 0;
    }
}
} // namespace

void Install(VAddr module_base, Xbyak::CodeGenerator& c, size_t capacity) {
    g_game_work_base = module_base;
    const auto replace = [&](const Hooks::Entry& entry, auto* target) {
        const auto res = Hooks::Replace(module_base, entry, c, capacity,
                                        reinterpret_cast<const void*>(target));
        char line[80];
        const int size = std::snprintf(line, sizeof(line), "[GRR-GameWork] hook at %#llx result=%d\n",
                                       static_cast<unsigned long long>(entry.address), static_cast<int>(res));
        gr2_horizon_log_write(stderr, line, static_cast<size_t>(size));
    };
    replace(EndDevice, &OnEndDevice);
    replace(DrawFrame, &OnDrawFrame);
    replace(Draw, &OnDraw);
    replace(DrawIndexed, &OnDraw);
}
void SetDetail(u32, u32) {}
} // namespace GameWork

namespace LowLatency {
void ExtendDevice(const Device&, std::vector<const char*>&, vk::PhysicalDeviceFeatures2&,
                  vk::PhysicalDeviceVulkan12Features&) {}
void Start(const Device&) {}
bool On() { return false; }
bool TakesTurns() { return false; }
void BeforeTake() {}
void AfterTake() {}
void OnFlipVblank() {}
void BeforeInput() {}
void BeforeWait(u32) {}
void AfterWait(u32) {}
void Publishes(u64, bool) {}
Frame FrameOf(u64) { return {}; }
bool ReflexSwapchain() { return false; }
void SwapchainMade(vk::SwapchainKHR) {}
void SwapchainGone() {}
u64 PresentId(const Frame&) { return 0; }
void Submitted(const Frame&) {}
void BeforePresent(const Frame&) {}
void AfterPresent(const Frame&) {}
std::string Report() { return "off"; }
} // namespace LowLatency

namespace FrameGeneration {
void Start(const Device&, Memory&) {}
bool Active() { return false; }
void Resize(vk::Extent2D, vk::Extent2D, bool, vk::Image, vk::ImageView, vk::Image, vk::ImageView) {}
bool Made() { return false; }
bool MakePictures(const Swapchain&, u32) { return true; }
vk::ImageView PictureView(u32) { return {}; }
void ReleasePicture(vk::CommandBuffer, u32) {}
void Reset() {}
void CopyHudless(vk::CommandBuffer, vk::Image) {}
bool Record(vk::CommandBuffer, u64, u64, vk::Image, const Upscaler::View&) { return false; }
vk::ImageView GeneratedView() { return {}; }
void HandPresents(Swapchain&, vk::Fence, std::optional<u32>, u32, const LowLatency::Frame&) {}
void WaitPresents(vk::Fence) {}
void Report() {}
} // namespace FrameGeneration

} // namespace Grr

const char* AntiLagLayer(const vk::detail::DispatchLoaderDynamic&) { return nullptr; }

} // namespace GrrPort

namespace Language {
std::string Text(std::string_view key) { return std::string{key}; }
} // namespace Language

namespace Libraries::AvPlayer {
void ReadFrame(u64, const std::function<void()>& read) {
    if (read) read();
}
} // namespace Libraries::AvPlayer

static DebugStateType::DebugStateImpl g_debug_state;
DebugStateType::DebugStateImpl& DebugState = g_debug_state;
