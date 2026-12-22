# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(PkgConfig REQUIRED)
pkg_check_modules(EGL REQUIRED IMPORTED_TARGET egl glesv2)
pkg_check_modules(XKB REQUIRED IMPORTED_TARGET xkbcommon)
pkg_check_modules(DRM REQUIRED IMPORTED_TARGET libdrm)

add_library(kdengine_core STATIC displays.cpp edid.cpp habits.cpp json.cpp loop.cpp motion.cpp region.cpp scene.cpp settings.cpp shot.cpp)
target_include_directories(kdengine_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(kdengine_core PUBLIC kdp_wire)

add_library(kdengine_render STATIC render/gpu.cpp render/dmabuf.cpp render/renderer.cpp)
target_link_libraries(kdengine_render PUBLIC kdengine_core PkgConfig::EGL PRIVATE PkgConfig::DRM)

add_library(kdengine_server STATIC server/client.cpp server/clipboard.cpp server/cursor.cpp server/xcursor.cpp server/desktop.cpp server/dock.cpp server/ornament.cpp server/popup.cpp server/server.cpp server/shared_image.cpp server/dmabuf_image.cpp)
target_link_libraries(kdengine_server PUBLIC kdengine_core kdp_wire PRIVATE PkgConfig::DRM)

add_library(kdengine_engine STATIC engine.cpp headless.cpp keyboard.cpp)
target_link_libraries(kdengine_engine PUBLIC kdengine_server kdengine_render PRIVATE PkgConfig::XKB)

add_subdirectory(drm)

add_executable(kdengine main.cpp)
target_link_libraries(kdengine PRIVATE kdengine_engine kdengine_drm)
install(TARGETS kdengine DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/kernora)
