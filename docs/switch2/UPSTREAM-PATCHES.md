# Upstream Patches Log (`https://github.com/junminlee2004/GRRport`)

GRRport-NX2 has its files from GRRport `9d50940a9` (2026-12-30), those that the Switch 2 port needs. These were changed,
on 2026-12-29 to 2026-12-31; the others are as they were.
Rule: Keep all Switch 2 code isolated in `switch2/`, `src/graphics/grrport/switch2/`, `src/core/recompiled/`, `third_party/`, and `docs/switch2/`. Only touch upstream files when strictly necessary, always behind `#ifdef GRR_HORIZON_NATIVE` or `#ifdef __SWITCH2__`.

| Upstream File | Guard / Mechanism | Reason |
|---|---|---|
| `src/graphics/grrport/grr/device.cpp` | `#ifdef GRR_HORIZON_NATIVE` | Use `vkGetInstanceProcAddr` + `VK_NN_vi_surface` + `gr2_horizon_window()` instead of SDL3 Vulkan loader/surface |
| `src/graphics/grrport/grr/renderer.cpp` | `#ifdef GRR_HORIZON_NATIVE` | Omit SDL3 headers/minimize loop, spawn render thread via `pthread_create` with 8 MiB stack for Mesa NVK, explicit `vk::Extent2D{}` for GCC 16 |
| `src/graphics/grrport/memory.cpp` | `#ifdef GRR_HORIZON_NATIVE` | Query installed RAM via `gr2_horizon_memory_bytes()` instead of `sysconf(_SC_PHYS_PAGES)`; make `VK_MEMORY_PROPERTY_HOST_CACHED_BIT` preferred (not required) on `Placement::Readback` for NVK unified memory types; use `16_MB` VMA `BlockSize` |
| `src/graphics/grrport/grr/screen.cpp` | `#ifndef GRR_HORIZON_NATIVE` | Omit Xbyak ultrawide `TargetCamera`/`TargetPixel` scaling stubs (Switch 2 is 16:9); explicit `vk::DescriptorImageInfo{}` for GCC 16 |
| `src/graphics/grrport/grr/screen.cpp` | `#ifndef GRR_HORIZON_NATIVE` | Omit the other ultrawide parts too: `OnDemoEffects`, which read the null `g_target_scale` and crashed the first cutscene with a gradation effect (Episode 3, after the crow), and `LimitLoads`, which patches game code |
| `src/graphics/grrport/grr/renderer.cpp` | `#ifdef GRR_HORIZON_NATIVE` | Make every scaling pipeline at the start, as the overlay's menu can turn FSR 1 on at any time |
| `src/graphics/grrport/grr/renderer.cpp` | `#ifdef GRR_HORIZON_NATIVE` | `Recreate` keeps the swapchain when only the scene's size changes, for the automatic resolution, and logs how long it took |
| `src/graphics/grrport/grr/renderer.cpp` | `#ifdef GRR_HORIZON_NATIVE` | Log each frame that comes more than 25 ms after the last |
| `src/graphics/grrport/grr/meshes.cpp` | GCC 16 compat | Explicit `vk::BufferCopy{}` in initializer list (line 857) |
| `src/graphics/grrport/grr/textures.cpp` | `#ifdef GRR_HORIZON_NATIVE` + GCC 16 compat | Explicit `vk::Extent2D{}` / `vk::DescriptorImageInfo{}` in initializer lists (lines 238, 1147); `MostMovieFrames = 4` to avoid OunceVK GPU-span churn |
| `src/graphics/grrport/grr/particles.cpp` | GCC 16 compat | Explicit `vk::DescriptorImageInfo{}` in initializer list (line 498) |
| `src/resources/prompt_mods/GRR/switch/` | Removed `deltas/0026.gpd` and its entry in `pack.json` | It painted an eighth of a picture of the game anew |
