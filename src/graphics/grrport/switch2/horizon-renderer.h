// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Installs GRRport's AOT frame/mesh/texture/screen/particle/fios/pictures hooks and starts
// GRRport's native Vulkan 1.2 render thread on Horizon (OunceVK).
bool grr_switch2_renderer_start(uintptr_t eboot_base, uintptr_t fios_base);

#ifdef __cplusplus
}
#endif
