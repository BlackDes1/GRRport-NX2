// SPDX-License-Identifier: GPL-2.0-or-later
#include "graphics/grrport/switch2/horizon-renderer.h"

#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "common/types.h"
#include "cpu/guest_cpu.h"
#include "graphics/grrport/grr/field_of_view.h"
#include "graphics/grrport/grr/frame_capture.h"
#include "graphics/grrport/grr/renderer.h"
#include "graphics/grrport/grr/sun_range.h"
#include "graphics/grrport/hooks.h"
#include "graphics/grrport/switch2/horizon-log.h"

namespace Xbyak {
class CodeGenerator {};
} // namespace Xbyak

namespace {

void LogLine(const char* s) {
    gr2_horizon_log_write(stderr, s, std::char_traits<char>::length(s));
}

// --- Upstream GRRport InstallFios (libSceFios2.prx op-pool expansion & retry) ---
constexpr u64 FiosOps = 0x4000;
constexpr u64 FiosOpBytes = 504;
constexpr u64 FiosStartAddress = 0x1090;
constexpr u64 FiosTakeOpAddress = 0x1de80;
constexpr u64 FiosRunsAddress = 0x597c1;
const volatile u8* g_fios_runs = nullptr;

extern "C" int32_t gr2FlexMap(void** address, uint64_t length, uint32_t protection, uint32_t flags);

void OnFiosStartThunk(GuestHookCpu* cpu, void*, void (*original)(GuestHookCpu*)) {
    static void* ops_ptr = nullptr;
    constexpr u64 exact_ops_bytes = (FiosOps * FiosOpBytes / 8 + FiosOps / 64) * sizeof(u64);
    if (!ops_ptr) {
        const u64 map_size = (exact_ops_bytes + 0xffffull) & ~0xffffull;
        void* mapped = nullptr;
        if (gr2FlexMap(&mapped, map_size, 3u, 0u) == 0 && mapped != nullptr) {
            std::memset(mapped, 0, static_cast<size_t>(exact_ops_bytes));
            ops_ptr = mapped;
        }
    }
    const u64 params_addr = cpu->r[7]; // rdi
    if (params_addr != 0 && ops_ptr != nullptr) {
        const u64 ops_bytes = exact_ops_bytes;
        std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(params_addr + 0x30)),
                    &ops_ptr, sizeof(ops_ptr));
        std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(params_addr + 0x38)),
                    &ops_bytes, sizeof(ops_bytes));
    }
    original(cpu);
}

void OnFiosTakeOpThunk(GuestHookCpu* cpu, void*, void (*original)(GuestHookCpu*)) {
    const u64 saved_rdi = cpu->r[7];
    const u64 saved_rsi = cpu->r[6];
    const u64 saved_rsp = cpu->r[4];
    u64 saved_ret = 0;
    if (saved_rsp != 0) {
        std::memcpy(&saved_ret, reinterpret_cast<const void*>(static_cast<uintptr_t>(saved_rsp)), 8);
    }
    for (;;) {
        original(cpu);
        if (cpu->r[0] != 0 || !g_fios_runs || *g_fios_runs == 0) {
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
        cpu->r[7] = saved_rdi;
        cpu->r[6] = saved_rsi;
        cpu->r[4] = saved_rsp;
        if (saved_rsp != 0) {
            std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(saved_rsp)), &saved_ret, 8);
        }
    }
}

void InstallFios(uintptr_t fios_base) {
    if (!fios_base) return;
    g_fios_runs = reinterpret_cast<const volatile u8*>(fios_base + FiosRunsAddress);
    const int h1 = guest_cpu_recomp_hook_entry(fios_base + FiosStartAddress, OnFiosStartThunk,
                                               nullptr, 0);
    const int h2 = guest_cpu_recomp_hook_entry(fios_base + FiosTakeOpAddress, OnFiosTakeOpThunk,
                                               nullptr, 0);
    char buf[128];
    const int n = std::snprintf(buf, sizeof(buf),
                                "[GRR-Stability] InstallFios base=%#llx start=%d take_op=%d\n",
                                static_cast<unsigned long long>(fios_base), h1, h2);
    if (n > 0) gr2_horizon_log_write(stderr, buf, static_cast<size_t>(n));
}

// --- Upstream GRRport InstallPictures (mutex around AddPicture/WalkPictures/DropPictures) ---
constexpr u64 AddPictureAddr = 0x40d1c0;
constexpr u64 WalkPicturesAddr = 0x40d360;
constexpr u64 DropPicturesAddr = 0x40d320;
constexpr u64 PicturesAddress = 0x22a3470;

struct Pictures {
    u64 allocator;
    u32** begin;
    u32** end;
};

std::mutex g_pictures_mutex;
const Pictures* g_pictures = nullptr;

void OnLockedOriginalThunk(GuestHookCpu* cpu, void*, void (*original)(GuestHookCpu*)) {
    std::scoped_lock lock{g_pictures_mutex};
    original(cpu);
}

void PS4_SYSV_ABI OnDropPictures() {
    std::scoped_lock lock{g_pictures_mutex};
    if (!g_pictures || !g_pictures->begin || !g_pictures->end) return;
    for (u32** picture = g_pictures->begin; picture != g_pictures->end; ++picture) {
        if (*picture && (*picture)[0] != 0) {
            (*picture)[1] |= 2;
        }
    }
}

void OnDropPicturesThunk(GuestHookCpu* cpu, void*, void (*)(GuestHookCpu*)) {
    guest_cpu_hook_call_host(cpu, reinterpret_cast<const void*>(&OnDropPictures));
}

void InstallPictures(uintptr_t eboot_base) {
    g_pictures =
        reinterpret_cast<const Pictures*>(eboot_base + PicturesAddress - GrrPort::Hooks::CodeBase);
    const int h1 = guest_cpu_recomp_hook_entry(
        eboot_base + AddPictureAddr - GrrPort::Hooks::CodeBase, OnLockedOriginalThunk, nullptr, 0);
    const int h2 = guest_cpu_recomp_hook_entry(
        eboot_base + WalkPicturesAddr - GrrPort::Hooks::CodeBase, OnLockedOriginalThunk, nullptr, 0);
    const int h3 = guest_cpu_recomp_hook_entry(
        eboot_base + DropPicturesAddr - GrrPort::Hooks::CodeBase, OnDropPicturesThunk, nullptr, 0);
    char buf[128];
    const int n = std::snprintf(buf, sizeof(buf),
                                "[GRR-Stability] InstallPictures add=%d walk=%d drop=%d\n", h1, h2,
                                h3);
    if (n > 0) gr2_horizon_log_write(stderr, buf, static_cast<size_t>(n));
}

} // namespace

extern "C" bool grr_switch2_renderer_start(uintptr_t eboot_base, uintptr_t fios_base) {
    Xbyak::CodeGenerator dummy{};
    char buf[160];
    const int n = std::snprintf(buf, sizeof(buf),
                                "[GRR-Renderer] Installing AOT capture hooks at eboot=%#llx\n",
                                static_cast<unsigned long long>(eboot_base));
    if (n > 0) gr2_horizon_log_write(stderr, buf, static_cast<size_t>(n));
    InstallFios(fios_base);
    InstallPictures(eboot_base);
    if (!GrrPort::Grr::FrameCapture::Install(eboot_base, dummy, 0)) {
        LogLine("[GRR-Renderer] FrameCapture::Install FAILED\n");
        return false;
    }
    GrrPort::Grr::FieldOfView::Install(eboot_base, dummy, 0);
    GrrPort::Grr::SunRange::Install(eboot_base, dummy, 0);
    LogLine("[GRR-Renderer] Waiting for Vulkan 1.2 pipelines...\n");
    GrrPort::Grr::Renderer::WaitUntilReady();
    LogLine("[GRR-Renderer] Vulkan 1.2 renderer ready!\n");
    return true;
}
