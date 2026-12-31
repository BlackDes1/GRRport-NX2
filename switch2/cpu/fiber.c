// SPDX-License-Identifier: GPL-2.0-or-later
// Cooperative PS4 fibers. Each has an x86 guest stack and a distinct native host stack.
#include "cpu/guest_cpu.h"
#include <stdarg.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define FIBER_NULL ((int32_t)UINT32_C(0x80590001))
#define FIBER_ALIGN ((int32_t)UINT32_C(0x80590002))
#define FIBER_RANGE ((int32_t)UINT32_C(0x80590003))
#define FIBER_INVALID ((int32_t)UINT32_C(0x80590004))
#define FIBER_PERMISSION ((int32_t)UINT32_C(0x80590005))
#define FIBER_STATE ((int32_t)UINT32_C(0x80590006))

enum { Idle = 2, Running = 1, Failed = 3, HostStackSize = 1024 * 1024, EphemeralGuestStackSize = 256 * 1024 };
static const uint32_t magic_start = UINT32_C(0xdef1649c);
static const uint32_t magic_end = UINT32_C(0xb37592a0);
static const uint32_t option_magic = UINT32_C(0xbb40e64d);
static const uint64_t stack_magic = UINT64_C(0x7149f2ca7149f2ca);

typedef struct {
    GuestContext *cpu;
    void *host_stack, *sp;
    void *owned_guest_stack;
    size_t owned_guest_size;
    int ephemeral;
} Side;

typedef struct {
    uint32_t magic;
    _Atomic uint32_t state;
    uintptr_t entry;
    uint64_t initial;
    void *guest_stack;
    uint64_t guest_size;
    char name[32];
    void *context;
    uint32_t flags;
    void *context_start, *context_end;
    uint32_t tail_magic;
    Side *side;
} Fiber;

_Static_assert(offsetof(Fiber, side) == 112 && sizeof(Fiber) == 120, "PS4 fiber layout");

#if defined(__GNUC__) && !defined(__clang__)
#define FIBER_NOINLINE __attribute__((noinline, noclone))
#else
#define FIBER_NOINLINE __attribute__((noinline))
#endif

static _Thread_local Side thread_side;
static _Thread_local Side ephemeral_sides[2];
static _Thread_local unsigned ephemeral_next;
static _Thread_local Fiber *current, *previous;
static _Thread_local uint64_t incoming, outgoing;
static _Thread_local int returned_from_entry;
static int (*check_guest)(uintptr_t, size_t);

/* Registry of internally allocated contextless-fiber guest stacks so valid_guest() accepts them. */
enum { MaxEphemeralStacks = 64 };
static _Atomic uintptr_t ephemeral_stack_bases[MaxEphemeralStacks];
static _Atomic unsigned ephemeral_stack_count;

int gr2_fiber_stack_contains(uintptr_t address, size_t size) {
    if (!address || !size)
        return 0;
    const uintptr_t end = address + size;
    if (end < address)
        return 0;
    const unsigned count = atomic_load_explicit(&ephemeral_stack_count, memory_order_acquire);
    const unsigned limit = count < MaxEphemeralStacks ? count : MaxEphemeralStacks;
    for (unsigned i = 0; i < limit; ++i) {
        const uintptr_t base = atomic_load_explicit(&ephemeral_stack_bases[i], memory_order_acquire);
        if (base && address >= base && end <= base + EphemeralGuestStackSize)
            return 1;
    }
    return 0;
}

static void register_ephemeral_stack(void *base) {
    const unsigned idx = atomic_fetch_add_explicit(&ephemeral_stack_count, 1u, memory_order_acq_rel);
    if (idx < MaxEphemeralStacks)
        atomic_store_explicit(&ephemeral_stack_bases[idx], (uintptr_t)base, memory_order_release);
}

FIBER_NOINLINE static Side *tls_thread_side(void) { __asm__ volatile("" ::: "memory"); return &thread_side; }
FIBER_NOINLINE static Side *tls_ephemeral_side(unsigned idx) { __asm__ volatile("" ::: "memory"); return &ephemeral_sides[idx & 1u]; }
FIBER_NOINLINE static unsigned *tls_ephemeral_next(void) { __asm__ volatile("" ::: "memory"); return &ephemeral_next; }
FIBER_NOINLINE static Fiber **tls_current(void) { __asm__ volatile("" ::: "memory"); return &current; }
FIBER_NOINLINE static Fiber **tls_previous(void) { __asm__ volatile("" ::: "memory"); return &previous; }
FIBER_NOINLINE static uint64_t *tls_incoming(void) { __asm__ volatile("" ::: "memory"); return &incoming; }
FIBER_NOINLINE static uint64_t *tls_outgoing(void) { __asm__ volatile("" ::: "memory"); return &outgoing; }
FIBER_NOINLINE static int *tls_returned(void) { __asm__ volatile("" ::: "memory"); return &returned_from_entry; }

static void fiber_probe(const char *fmt, ...) {
    (void)fmt;
}

int gr2_fiber_is_active(void) {
    return *tls_current() != NULL;
}

static void fiber_diag(const char *fmt, ...) {
    (void)fmt;
}

extern void gr2_fiber_swap(void **save_sp, void *load_sp);
extern void gr2_fiber_trampoline(void);

void gr2_fiber_configure(int (*check)(uintptr_t, size_t)) {
    check_guest = check;
}

static int valid(const void *pointer, size_t size) {
    return check_guest && check_guest((uintptr_t)pointer, size);
}

static int is_fiber(const Fiber *fiber) {
    return !((uintptr_t)fiber & 7u) && valid(fiber, sizeof(*fiber)) &&
           fiber->magic == magic_start && fiber->tail_magic == magic_end;
}

FIBER_NOINLINE static void idle_previous(void) {
    Fiber **prev = tls_previous();
    if (*prev) {
        atomic_store_explicit(&(*prev)->state, Idle, memory_order_release);
        *prev = NULL;
    }
}

static void swap(Side *from, Side *to) {
    fiber_probe("F:pre_ctx from=%p to=%p\n", (void *)from->cpu, (void *)to->cpu);
    guest_cpu_context_switch(from->cpu, to->cpu);
    fiber_diag("[Fiber] pre-asm from_sp=%p to_sp=%p\n", (void *)&from->sp, to->sp);
    fiber_probe("G:pre_asm from_sp=%p to_sp=%p\n", (void *)&from->sp, to->sp);
    gr2_fiber_swap(&from->sp, to->sp);
    __asm__ volatile("" ::: "memory");
    fiber_probe("N:post_asm\n");
    idle_previous();
}

static void fiber_start(Fiber *fiber) {
    fiber_probe("H:fiber_start fiber=%p\n", (void *)fiber);
    idle_previous();
    fiber_diag("[Fiber] start enter fiber=%p entry=%#llx init=%#llx in=%#llx flags=%#x guest=%p gsize=%#llx\n",
               (void *)fiber, (unsigned long long)fiber->entry, (unsigned long long)fiber->initial,
               (unsigned long long)*tls_incoming(), fiber->flags, fiber->guest_stack,
               (unsigned long long)fiber->guest_size);
    if (fiber->flags & 0x100)
        guest_cpu_set_fp_control(0x9fc0, 0x037f);
    const uint64_t arguments[] = {fiber->initial, *tls_incoming()};
    void *const gstack = fiber->guest_stack ? fiber->guest_stack : fiber->side->owned_guest_stack;
    const uint64_t gsize = fiber->guest_stack ? fiber->guest_size : (uint64_t)fiber->side->owned_guest_size;
    fiber_diag("[Fiber] start call fiber=%p entry=%#llx rsp_top=%#llx\n",
               (void *)fiber, (unsigned long long)fiber->entry,
               (unsigned long long)((uintptr_t)gstack + gsize));
    fiber_probe("I:pre_call entry=%#llx guest=%p gsize=%#llx\n",
                (unsigned long long)fiber->entry, gstack, (unsigned long long)gsize);
    guest_cpu_call_on_stack(fiber->entry, 2, arguments, gstack, gsize);
    fiber_probe("J:post_call\n");
    fiber_diag("[Fiber] start call returned fiber=%p\n", (void *)fiber);
    /* A PS4 fiber entry must yield explicitly. Record an unexpected return and unwind. */
    *tls_returned() = 1;
    atomic_store_explicit(&fiber->state, Failed, memory_order_release);
    *tls_current() = NULL;
    Side *const from_side = fiber->side;
    if (!fiber->guest_stack)
        fiber->side = NULL;
    swap(from_side, tls_thread_side());
    abort();
}

static void init_side_frame(Side *side, Fiber *fiber) {
#if defined(__aarch64__)
    uintptr_t *frame = (uintptr_t *)((char *)side->host_stack + HostStackSize) - 22;
    memset(frame, 0, 22 * sizeof(*frame));
    frame[0] = (uintptr_t)fiber;
    frame[1] = (uintptr_t)fiber_start;
    frame[11] = (uintptr_t)gr2_fiber_trampoline;
    uint64_t fpcr = 0;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    frame[20] = (uintptr_t)fpcr;
    frame[21] = 0;
#else
    uintptr_t *frame = (uintptr_t *)((char *)side->host_stack + HostStackSize) - 8;
    memset(frame, 0, 8 * sizeof(*frame));
    frame[2] = (uintptr_t)fiber_start;
    frame[3] = (uintptr_t)fiber;
    frame[6] = (uintptr_t)gr2_fiber_trampoline;
#endif
    side->sp = frame;
}

static int prepare(Fiber *fiber) {
    if (!fiber->guest_stack && fiber->guest_size == 0) {
        /* Contextless PS4 fiber: always starts fresh on a thread-local ephemeral stack. */
        unsigned *const next = tls_ephemeral_next();
        Side *side = tls_ephemeral_side(*next);
        *next = (*next + 1u) & 1u;
        /* The last run on this side was left for good, inside its guest call: its CPU still has that
         * call's depth and frames, whose stack this run reuses. Start with a new one. */
        guest_cpu_context_destroy(side->cpu);
        side->cpu = guest_cpu_context_create();
        if (!side->host_stack)
            side->host_stack = aligned_alloc(16, HostStackSize);
        if (!side->owned_guest_stack) {
            side->owned_guest_stack = aligned_alloc(16, EphemeralGuestStackSize);
            if (side->owned_guest_stack) {
                side->owned_guest_size = EphemeralGuestStackSize;
                register_ephemeral_stack(side->owned_guest_stack);
            }
        }
        if (!side->cpu || !side->host_stack || !side->owned_guest_stack)
            return 0;
        side->ephemeral = 1;
        init_side_frame(side, fiber);
        fiber->side = side;
        return 1;
    }
    if (fiber->side)
        return 1;
    if (!fiber->guest_stack || !valid(fiber->guest_stack, fiber->guest_size))
        return 0;
    Side *side = calloc(1, sizeof(*side));
    if (!side)
        return 0;
    side->cpu = guest_cpu_context_create();
    side->host_stack = aligned_alloc(16, HostStackSize);
    if (!side->cpu || !side->host_stack) {
        guest_cpu_context_destroy(side->cpu);
        free(side->host_stack);
        free(side);
        return 0;
    }
    init_side_frame(side, fiber);
    fiber->side = side;
    return 1;
}

static int32_t attach_stack(Fiber *fiber, void *stack, uint64_t size) {
    if (!stack || size < 512 || (size & 15u) || ((uintptr_t)stack & 15u) ||
        !valid(stack, size))
        return FIBER_RANGE;
    if (fiber->side)
        return FIBER_STATE;
    fiber->guest_stack = fiber->context_start = stack;
    fiber->guest_size = size;
    fiber->context_end = (char *)stack + size;
    memcpy(stack, &stack_magic, sizeof(stack_magic));
    return 0;
}

static int32_t init_impl(Fiber *fiber, const char *name, uintptr_t entry, uint64_t initial,
                         void *stack, uint64_t size, const uint32_t *option, uint32_t flags,
                         uint32_t version) {
    if (!valid(fiber, sizeof(*fiber)) || !valid(name, 1) || !guest_cpu_is_guest(entry))
        return FIBER_NULL;
    if (((uintptr_t)fiber & 7u) || ((uintptr_t)option & 7u) || ((uintptr_t)stack & 15u))
        return FIBER_ALIGN;
    if ((stack == NULL) != (size == 0) || (option && (!valid(option, sizeof(*option)) || *option != option_magic)))
        return FIBER_INVALID;
    if (size && (size < 512 || (size & 15u) || !valid(stack, size)))
        return FIBER_RANGE;
    Fiber initial_state = {.magic = magic_start, .entry = entry, .initial = initial,
                           .flags = flags | (version >= UINT32_C(0x03500000) ? 0x100u : 0u),
                           .tail_magic = magic_end};
    for (size_t i = 0; i < sizeof(initial_state.name) - 1 && valid(name + i, 1) && name[i]; ++i)
        initial_state.name[i] = name[i];
    memcpy(fiber, &initial_state, sizeof(*fiber));
    if (stack)
        attach_stack(fiber, stack, size);
    atomic_store_explicit(&fiber->state, Idle, memory_order_release);
    return 0;
}

static int32_t fiber_init(Fiber *fiber, const char *name, uintptr_t entry, uint64_t initial,
                          void *stack, uint64_t size, const uint32_t *option, uint32_t version) {
    return init_impl(fiber, name, entry, initial, stack, size, option, 0, version);
}

static int32_t opt_init(uint32_t *option) {
    if (!valid(option, sizeof(*option)))
        return FIBER_NULL;
    if ((uintptr_t)option & 7u)
        return FIBER_ALIGN;
    *option = option_magic;
    return 0;
}

static int32_t fiber_finalize(Fiber *fiber) {
    if (!is_fiber(fiber))
        return FIBER_INVALID;
    uint32_t expected = Idle;
    if (!atomic_compare_exchange_strong(&fiber->state, &expected, Failed))
        return FIBER_STATE;
    if (fiber->side) {
        if (!fiber->side->ephemeral) {
            guest_cpu_context_destroy(fiber->side->cpu);
            free(fiber->side->host_stack);
            free(fiber->side);
        }
        fiber->side = NULL;
    }
    fiber->magic = fiber->tail_magic = 0;
    return 0;
}

static _Atomic unsigned fiber_err_logged;
static void fiber_log_err(const char *where, int32_t rc, const Fiber *f) {
    if (atomic_fetch_add_explicit(&fiber_err_logged, 1u, memory_order_relaxed) < 16u) {
        fprintf(stderr, "[Fiber] %s err=%#x fiber=%p name=%.32s gstack=%p gsize=%#llx\n",
                where, (unsigned)rc, (const void *)f, f ? f->name : "",
                f ? f->guest_stack : NULL, f ? (unsigned long long)f->guest_size : 0ULL);
        fflush(stderr);
    }
}

static int32_t fiber_use(Fiber *fiber, void *stack, uint64_t size, uint64_t argument,
                         uint64_t *out, int switch_from_fiber) {
    fiber_probe("C:fiber_use fiber=%p sw=%d\n", (void *)fiber, switch_from_fiber);
    fiber_diag("[Fiber] use fiber=%p stack=%p size=%#llx arg=%#llx out=%p switch=%d cur=%p\n",
               (void *)fiber, stack, (unsigned long long)size, (unsigned long long)argument,
               (void *)out, switch_from_fiber, (void *)*tls_current());
    if (!is_fiber(fiber) || (out && !valid(out, sizeof(*out)))) {
        fiber_log_err("use:invalid", FIBER_INVALID, fiber);
        return FIBER_INVALID;
    }
    if (switch_from_fiber != (*tls_current() != NULL)) {
        fiber_log_err("use:perm", FIBER_PERMISSION, fiber);
        return FIBER_PERMISSION;
    }
    uint32_t expected = Idle;
    if (!atomic_compare_exchange_strong(&fiber->state, &expected, Running)) {
        fiber_log_err("use:state", FIBER_STATE, fiber);
        return FIBER_STATE;
    }
    fiber_probe("D:after_cas\n");
    if ((stack || size) && attach_stack(fiber, stack, size) != 0)
        goto fail;
    if (!prepare(fiber))
        goto fail;
    fiber_probe("E:prepared host=%p sp=%p guest=%p gsize=%#llx\n",
                fiber->side->host_stack, fiber->side->sp,
                fiber->guest_stack, (unsigned long long)fiber->guest_size);
    Side *const ts = tls_thread_side();
    if (!ts->cpu)
        ts->cpu = guest_cpu_context_create();
    if (!ts->cpu)
        goto fail;
    Fiber *from = *tls_current();
    Side *const from_side = from ? from->side : ts;
    if (from && !from->guest_stack)
        from->side = NULL;
    *tls_previous() = from;
    *tls_current() = fiber;
    *tls_incoming() = argument;
    fiber_diag("[Fiber] pre-swap from=%p fiber=%p host=%p sp=%p guest=%p gsize=%#llx\n",
               (void *)from, (void *)fiber, fiber->side->host_stack, fiber->side->sp,
               fiber->guest_stack, (unsigned long long)fiber->guest_size);
    swap(from_side, fiber->side);
    fiber_diag("[Fiber] post-swap fiber=%p returned_from_entry=%d\n", (void *)fiber, *tls_returned());
    if (out)
        *out = switch_from_fiber ? *tls_incoming() : *tls_outgoing();
    if (!switch_from_fiber && *tls_returned()) {
        *tls_returned() = 0;
        return FIBER_STATE;
    }
    return 0;
fail:
    fiber_log_err("use:range", FIBER_RANGE, fiber);
    atomic_store_explicit(&fiber->state, Idle, memory_order_release);
    return FIBER_RANGE;
}

static int32_t fiber_run(Fiber *fiber, uint64_t argument, uint64_t *out) {
    fiber_probe("B:fiber_run fiber=%p arg=%#llx out=%p\n",
                (void *)fiber, (unsigned long long)argument, (void *)out);
    return fiber_use(fiber, NULL, 0, argument, out, 0);
}

uintptr_t gr2_fiber_run_address(void) {
    return (uintptr_t)fiber_run;
}

static int32_t fiber_switch(Fiber *fiber, uint64_t argument, uint64_t *out) {
    return fiber_use(fiber, NULL, 0, argument, out, 1);
}

static int32_t fiber_attach_run(Fiber *fiber, void *stack, uint64_t size, uint64_t argument, uint64_t *out) {
    return fiber_use(fiber, stack, size, argument, out, 0);
}

static int32_t fiber_attach_switch(Fiber *fiber, void *stack, uint64_t size, uint64_t argument, uint64_t *out) {
    return fiber_use(fiber, stack, size, argument, out, 1);
}

static int32_t fiber_yield(uint64_t result, uint64_t *out) {
    fiber_probe("M:fiber_yield res=%#llx out=%p\n", (unsigned long long)result, (void *)out);
    Fiber *from = *tls_current();
    fiber_diag("[Fiber] yield from=%p result=%#llx out=%p\n",
               (void *)from, (unsigned long long)result, (void *)out);
    if (!from) {
        fiber_log_err("yield:perm", FIBER_PERMISSION, NULL);
        return FIBER_PERMISSION;
    }
    if ((out && !valid(out, sizeof(*out))) ||
        (from->guest_stack && *(const uint64_t *)from->guest_stack != stack_magic)) {
        fiber_log_err("yield:invalid", FIBER_INVALID, from);
        return FIBER_INVALID;
    }
    *tls_outgoing() = result;
    *tls_previous() = from;
    *tls_current() = NULL;
    Side *const from_side = from->side;
    if (!from->guest_stack)
        from->side = NULL;
    swap(from_side, tls_thread_side());
    fiber_diag("[Fiber] yield resumed from=%p in=%#llx\n", (void *)from, (unsigned long long)*tls_incoming());
    if (out)
        *out = *tls_incoming();
    return 0;
}

static int32_t fiber_self(Fiber **out) {
    if (!valid(out, sizeof(*out)))
        return FIBER_NULL;
    *out = *tls_current();
    return 0;
}

uintptr_t gr2_fiber_import(const char *module, const char *nid) {
    if (strcmp(module, "libSceFiber") != 0)
        return 0;
    static const struct { const char *nid; uintptr_t address; } functions[] = {
        {"hVYD7Ou2pCQ", (uintptr_t)fiber_init},
        {"7+OJIpko9RY", (uintptr_t)init_impl},
        {"asjUJJ+aa8s", (uintptr_t)opt_init},
        {"JeNX5F-NzQU", (uintptr_t)fiber_finalize},
        {"a0LLrZWac0M", (uintptr_t)fiber_run},
        {"PFT2S-tJ7Uk", (uintptr_t)fiber_switch},
        {"p+zLIOg27zU", (uintptr_t)fiber_self},
        {"B0ZX2hx9DMw", (uintptr_t)fiber_yield},
        {"avfGJ94g36Q", (uintptr_t)fiber_attach_run},
        {"ZqhZFuzKT6U", (uintptr_t)fiber_attach_switch},
    };
    for (size_t i = 0; i < sizeof(functions) / sizeof(*functions); ++i)
        if (strcmp(functions[i].nid, nid) == 0)
            return functions[i].address;
    return 0;
}
