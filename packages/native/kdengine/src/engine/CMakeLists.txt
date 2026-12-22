# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(PkgConfig REQUIRED)
pkg_check_modules(EGL REQUIRED IMPORTED_TARGET egl glesv2)

add_library(kdengine_core STATIC loop.cpp motion.cpp scene.cpp)
target_include_directories(kdengine_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(kdengine_render STATIC render/gpu.cpp render/renderer.cpp)
target_link_libraries(kdengine_render PUBLIC kdengine_core PkgConfig::EGL)
add_subdirectory(drm)
