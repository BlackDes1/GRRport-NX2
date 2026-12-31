// SPDX-License-Identifier: GPL-2.0-or-later
// Implements GrrPort::Hooks::{ObserveEntry, ObserveReturn, Replace, Return} directly on top of
// guest-cpu AArch64 AOT entry hooks, so upstream frame_capture.cpp / meshes.cpp / textures.cpp /
// screen.cpp / particles.cpp run completely unmodified on Nintendo Switch 2.

#include <array>
#include <cstdio>
#include <cstring>
#include <iterator>

#include <arm_neon.h>

#include "cpu/guest_cpu.h"
#include "graphics/grrport/hooks.h"

namespace GrrPort::Hooks {

namespace {

// GuestHookCpu::r layout: 0=rax, 1=rcx, 2=rdx, 3=rbx, 4=rsp, 5=rbp, 6=rsi, 7=rdi, 8=r8..15=r15
constexpr size_t MaxChains = 128;
constexpr size_t MaxPerAddress = 4;

struct EntryItem {
    EntryObserver fn;
    u32 id;
};

struct ReturnItem {
    ReturnObserver fn;
    u32 id;
};

struct HookChain {
    u64 target_va = 0;
    u64 orig_addr = 0;
    const void* replace_target = nullptr;
    bool calls_original = false; // the replacement may
    std::array<EntryItem, MaxPerAddress> entries{};
    size_t entry_count = 0;
    std::array<ReturnItem, MaxPerAddress> returns{};
    size_t return_count = 0;
    bool logged = false;
};

std::array<HookChain, MaxChains> g_chains{};
size_t g_chain_count = 0;

// The replaced call this thread is in, for CallOriginal.
struct Replaced {
    GuestHookCpu* cpu = nullptr;
    void (*original)(GuestHookCpu*) = nullptr;
};
thread_local Replaced g_replaced;

// What Replace gives as the original: each argument of the host's call arrives in the register
// that stands for the guest's. For functions that return nothing or an integer.
u64 CallOriginal(u64 rdi, u64 rsi, u64 rdx, u64 rcx, u64 r8, u64 r9, float32x4_t xmm0,
                 float32x4_t xmm1, float32x4_t xmm2, float32x4_t xmm3, float32x4_t xmm4,
                 float32x4_t xmm5, float32x4_t xmm6, float32x4_t xmm7) {
    const Replaced call = g_replaced;
    GuestHookCpu* const cpu = call.cpu;
    cpu->r[7] = rdi;
    cpu->r[6] = rsi;
    cpu->r[2] = rdx;
    cpu->r[1] = rcx;
    cpu->r[8] = r8;
    cpu->r[9] = r9;
    const float32x4_t vectors[]{xmm0, xmm1, xmm2, xmm3, xmm4, xmm5, xmm6, xmm7};
    for (size_t i = 0; i < std::size(vectors); ++i) {
        std::memcpy(cpu->v[i], &vectors[i], sizeof(vectors[i]));
    }
    // The function pops its return address; guest_cpu_hook_call_host pops it again.
    const u64 slot = cpu->r[4];
    call.original(cpu);
    cpu->r[4] = slot;
    return cpu->r[0];
}

void OnChainThunk(GuestHookCpu* cpu, void* data, void (*original)(GuestHookCpu*)) {
    auto* chain = static_cast<HookChain*>(data);
    if (!chain->logged &&
        (chain->orig_addr == 0x428de0 || chain->orig_addr == 0x467a20 ||
         chain->orig_addr == 0x5f9180 || chain->calls_original)) {
        chain->logged = true;
        std::fprintf(stderr, "[GrrHooks] FIRST HIT %#llx (entries=%zu returns=%zu)\n",
                     static_cast<unsigned long long>(chain->orig_addr), chain->entry_count,
                     chain->return_count);
    }
    Arguments saved_args{};
    if (chain->return_count > 0) {
        saved_args.r9 = cpu->r[9];
        saved_args.r8 = cpu->r[8];
        saved_args.rcx = cpu->r[1];
        saved_args.rdx = cpu->r[2];
        saved_args.rsi = cpu->r[6];
        saved_args.rdi = cpu->r[7];
    }

    if (chain->entry_count > 0) {
        Registers regs{};
        std::memcpy(&regs.xmm0, cpu->v[0], sizeof(regs.xmm0));
        regs.r11 = cpu->r[11];
        regs.r10 = cpu->r[10];
        regs.rax = cpu->r[0];
        regs.r9 = cpu->r[9];
        regs.r8 = cpu->r[8];
        regs.rcx = cpu->r[1];
        regs.rdx = cpu->r[2];
        regs.rsi = cpu->r[6];
        regs.rdi = cpu->r[7];
        u64 ret = 0;
        if (cpu->r[4] != 0) {
            std::memcpy(&ret, reinterpret_cast<const void*>(static_cast<uintptr_t>(cpu->r[4])), 8);
        }
        regs.ret = ret;
        for (size_t i = 0; i < chain->entry_count; ++i) {
            chain->entries[i].fn(chain->entries[i].id, &regs, cpu->r[5]);
        }
    }

    // What observes a function sees its calls whether or not it is replaced.
    if (chain->replace_target != nullptr && chain->calls_original) {
        const Replaced outer = g_replaced;
        g_replaced = {cpu, original};
        guest_cpu_hook_call_host(cpu, chain->replace_target);
        g_replaced = outer;
    } else if (chain->replace_target != nullptr) {
        guest_cpu_hook_call_host(cpu, chain->replace_target);
    } else {
        original(cpu);
    }

    for (size_t i = 0; i < chain->return_count; ++i) {
        chain->returns[i].fn(chain->returns[i].id, &saved_args, cpu->r[0]);
    }
}

bool VerifyPrologue(VAddr module_base, const Entry& entry) {
    const auto* code =
        reinterpret_cast<const u8*>(static_cast<uintptr_t>(module_base + entry.address - CodeBase));
    return std::memcmp(code, entry.bytes.data(), entry.size) == 0;
}

HookChain* GetOrCreateChain(VAddr module_base, const Entry& entry, bool* was_existing) {
    const u64 target = module_base + entry.address - CodeBase;
    for (size_t i = 0; i < g_chain_count; ++i) {
        if (g_chains[i].target_va == target) {
            if (was_existing) *was_existing = true;
            return &g_chains[i];
        }
    }
    if (g_chain_count >= MaxChains) {
        return nullptr;
    }
    HookChain* chain = &g_chains[g_chain_count++];
    *chain = HookChain{};
    chain->target_va = target;
    chain->orig_addr = entry.address;
    if (!guest_cpu_recomp_hook_entry(target, OnChainThunk, chain, 0)) {
        --g_chain_count;
        return nullptr;
    }
    if (was_existing) *was_existing = false;
    return chain;
}

} // namespace

Result ObserveEntry(VAddr module_base, const Entry& entry, Xbyak::CodeGenerator&, size_t,
                    EntryObserver observer, u32 id) {
    if (!VerifyPrologue(module_base, entry)) {
        std::fprintf(stderr, "[GrrHooks] ObserveEntry mismatch at %#llx\n",
                     static_cast<unsigned long long>(entry.address));
        return Result::Mismatch;
    }
    bool existing = false;
    HookChain* chain = GetOrCreateChain(module_base, entry, &existing);
    if (!chain || chain->entry_count >= MaxPerAddress) {
        std::fprintf(stderr, "[GrrHooks] ObserveEntry AOT hook failed at %#llx\n",
                     static_cast<unsigned long long>(entry.address));
        return Result::NoRoom;
    }
    chain->entries[chain->entry_count++] = EntryItem{observer, id};
    return existing ? Result::Chained : Result::Hooked;
}

Result ObserveReturn(VAddr module_base, const Entry& entry, Xbyak::CodeGenerator&, size_t,
                     ReturnObserver observer, u32 id) {
    if (!VerifyPrologue(module_base, entry)) {
        std::fprintf(stderr, "[GrrHooks] ObserveReturn mismatch at %#llx\n",
                     static_cast<unsigned long long>(entry.address));
        return Result::Mismatch;
    }
    bool existing = false;
    HookChain* chain = GetOrCreateChain(module_base, entry, &existing);
    if (!chain || chain->return_count >= MaxPerAddress) {
        std::fprintf(stderr, "[GrrHooks] ObserveReturn AOT hook failed at %#llx\n",
                     static_cast<unsigned long long>(entry.address));
        return Result::NoRoom;
    }
    chain->returns[chain->return_count++] = ReturnItem{observer, id};
    return existing ? Result::Chained : Result::Hooked;
}

Result Replace(VAddr module_base, const Entry& entry, Xbyak::CodeGenerator&, size_t,
               const void* target, const void** original) {
    if (original) {
        *original = nullptr;
    }
    if (!VerifyPrologue(module_base, entry)) {
        return Result::Mismatch;
    }
    bool existing = false;
    HookChain* chain = GetOrCreateChain(module_base, entry, &existing);
    if (!chain) {
        return Result::NoRoom;
    }
    chain->replace_target = target;
    if (original) {
        chain->calls_original = true;
        *original = reinterpret_cast<const void*>(&CallOriginal);
    }
    return existing ? Result::Chained : Result::Hooked;
}

Result Return(VAddr module_base, const Entry& entry) {
    if (!VerifyPrologue(module_base, entry)) {
        return Result::Mismatch;
    }
    const u64 addr = module_base + entry.address - CodeBase;
    if (!guest_cpu_recomp_return_void(addr)) {
        return Result::Mismatch;
    }
    return Result::Hooked;
}

bool SameAddress(const void* a, const void* b) { return a == b; }

} // namespace GrrPort::Hooks
