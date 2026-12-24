# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(PkgConfig REQUIRED)
pkg_check_modules(EGL REQUIRED IMPORTED_TARGET egl glesv2)
pkg_check_modules(XKB REQUIRED IMPORTED_TARGET xkbcommon)
pkg_check_modules(DRM REQUIRED IMPORTED_TARGET libdrm)
pkg_check_modules(PCRE2 REQUIRED IMPORTED_TARGET libpcre2-8)

add_library(kengine_core STATIC buffer.cpp cover.cpp damage.cpp displays.cpp edid.cpp effects/act.cpp effects/easing.cpp effects/frames.cpp effects/magnifier.cpp effects/taste.cpp effects/ripple.cpp effects/shaker.cpp effects/theatre.cpp habits.cpp json.cpp lights.cpp loop.cpp motion.cpp night.cpp pace.cpp region.cpp scene.cpp settings.cpp shot.cpp turn.cpp vision.cpp xcursor.cpp)
target_include_directories(kengine_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(kengine_core PUBLIC kdp_wire)

add_library(kengine_render STATIC render/alone.cpp render/gpu.cpp render/dmabuf.cpp render/renderer.cpp render/shares.cpp)
target_link_libraries(kengine_render PUBLIC kengine_core PkgConfig::EGL PRIVATE PkgConfig::DRM)

add_library(kengine_server STATIC server/art.cpp server/clicks.cpp server/client.cpp server/clipboard.cpp server/covers.cpp server/cursor.cpp server/desktop.cpp server/dock.cpp server/manners.cpp server/ornament.cpp server/panels.cpp server/popup.cpp server/pulling.cpp server/rules.cpp server/server.cpp server/shared_image.cpp server/dmabuf_image.cpp server/submissions.cpp server/screen_edges.cpp server/window_rules.cpp server/x11_focus.cpp)
target_link_libraries(kengine_server PUBLIC kengine_core kdp_wire PRIVATE PkgConfig::DRM PkgConfig::PCRE2)

add_library(kengine_engine STATIC cursor_press.cpp engine.cpp headless.cpp keyboard.cpp projector.cpp input_helpers.cpp)
target_link_libraries(kengine_engine PUBLIC kengine_server kengine_render PRIVATE PkgConfig::XKB PkgConfig::DRM)

add_subdirectory(drm)

add_executable(kengine main.cpp)
target_link_libraries(kengine PRIVATE kengine_engine kengine_drm)
install(TARGETS kengine DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/kernora)
