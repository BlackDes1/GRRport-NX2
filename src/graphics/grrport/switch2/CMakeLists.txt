cmake_minimum_required(VERSION 3.20)
# SPDX-License-Identifier: GPL-2.0-or-later
project(GRRportSwitch2Graphics LANGUAGES C CXX)

get_filename_component(repo "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
set(GRR_SWITCH2_SHADER_INCLUDE "" CACHE PATH "Contains graphics/grrport/grr/shaders/*.h")

if(NOT DEFINED ENV{DEVKITPRO})
    message(FATAL_ERROR "Set DEVKITPRO to the Switch 2 SDK directory")
endif()
set(devkit "$ENV{DEVKITPRO}")

if(NOT EXISTS "${GRR_SWITCH2_SHADER_INCLUDE}/graphics/grrport/grr/shaders/grr_mesh_vert.h")
    message(FATAL_ERROR "Missing generated shader headers under ${GRR_SWITCH2_SHADER_INCLUDE}")
endif()

add_library(grr_switch2_renderer STATIC
    horizon-window.c
    horizon-log.cpp
    horizon-thread.cpp
    horizon-renderer.cpp
    horizon-stubs.cpp
    horizon-overlay.cpp
    horizon-settings.cpp
    grr-hooks-aot.cpp
    "${repo}/src/common/stb.cpp"
    "${repo}/src/common/io_file.cpp"
    "${repo}/src/graphics/amdgpu/pixel_format.cpp"
    "${repo}/src/graphics/amdgpu/tiling.cpp"
    "${repo}/src/graphics/renderer_vulkan/vk_common.cpp"
    "${repo}/src/graphics/renderer_vulkan/liverpool_to_vk.cpp"
    "${repo}/src/graphics/grrport/memory.cpp"
    "${repo}/src/graphics/grrport/swapchain.cpp"
    "${repo}/src/graphics/grrport/grr/device.cpp"
    "${repo}/src/graphics/grrport/grr/renderer.cpp"
    "${repo}/src/graphics/grrport/grr/scene_ring.cpp"
    "${repo}/src/graphics/grrport/grr/cull.cpp"
    "${repo}/src/graphics/grrport/grr/casters.cpp"
    "${repo}/src/graphics/grrport/grr/ssao.cpp"
    "${repo}/src/graphics/grrport/grr/dof.cpp"
    "${repo}/src/graphics/grrport/grr/exposure.cpp"
    "${repo}/src/graphics/grrport/grr/motion.cpp"
    "${repo}/src/graphics/grrport/grr/meshes.cpp"
    "${repo}/src/graphics/grrport/grr/textures.cpp"
    "${repo}/src/graphics/grrport/grr/screen.cpp"
    "${repo}/src/graphics/grrport/grr/particles.cpp"
    "${repo}/src/graphics/grrport/grr/upscale_passes.cpp"
    "${repo}/src/graphics/grrport/grr/frame_capture.cpp"
    "${repo}/src/graphics/grrport/grr/field_of_view.cpp"
    "${repo}/src/graphics/grrport/grr/sun_range.cpp"
    "${repo}/externals/fmt/src/format.cc"
    "${repo}/externals/xxhash/xxhash.c"
)

target_compile_features(grr_switch2_renderer PRIVATE cxx_std_23)
target_compile_definitions(grr_switch2_renderer PRIVATE
    __SWITCH__ __SWITCH2__
    GRR_HORIZON_NATIVE=1
    HAVE_GUEST_CPU=1
    VK_USE_PLATFORM_VI_NN=1
    VULKAN_HPP_ENABLE_DYNAMIC_LOADER_TOOL=0
)
target_compile_options(grr_switch2_renderer PRIVATE
    -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -O2
    -ffunction-sections -fdata-sections -Wno-missing-field-initializers
    "-ffile-prefix-map=${repo}/="
)
target_include_directories(grr_switch2_renderer PRIVATE
    "${repo}/switch2/cpu/compat"
    "${repo}/src"
    "${repo}/third_party/cpu-runtime/src"
    "${GRR_SWITCH2_SHADER_INCLUDE}"
    "${repo}/externals/vulkan-headers/include"
    "${repo}/externals/vma/include"
    "${repo}/externals/fmt/include"
    "${repo}/externals/stb"
    "${repo}/externals/magic_enum/include"
    "${repo}/externals/robin-map/include"
    "${repo}/externals/json/include"
    "${repo}/externals/xxhash"
    "${devkit}/libounce/include"
    "${devkit}/portlibs/switch2/include"
    "${devkit}/portlibs/switch/include/freetype2"
)
