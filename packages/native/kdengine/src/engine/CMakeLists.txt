# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(PkgConfig REQUIRED)
pkg_check_modules(EGL REQUIRED IMPORTED_TARGET egl glesv2)
pkg_check_modules(XKB REQUIRED IMPORTED_TARGET xkbcommon)
pkg_check_modules(DRM REQUIRED IMPORTED_TARGET libdrm)

add_library(kdengine_core STATIC loop.cpp motion.cpp scene.cpp)
target_include_directories(kdengine_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(kdengine_render STATIC render/gpu.cpp render/renderer.cpp)
target_link_libraries(kdengine_render PUBLIC kdengine_core PkgConfig::EGL)

add_library(kdengine_server STATIC server/client.cpp server/cursor.cpp server/desktop.cpp server/server.cpp server/shared_image.cpp)
target_link_libraries(kdengine_server PUBLIC kdengine_core kdp_wire PRIVATE PkgConfig::DRM)

add_library(kdengine_engine STATIC engine.cpp headless.cpp keyboard.cpp)
target_link_libraries(kdengine_engine PUBLIC kdengine_server kdengine_render PRIVATE PkgConfig::XKB)

add_executable(kdengine main.cpp)
target_link_libraries(kdengine PRIVATE kdengine_engine)
install(TARGETS kdengine DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/kernora)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/drm/CMakeLists.txt")
  add_subdirectory(drm)
  target_compile_definitions(kdengine PRIVATE KDENGINE_WITH_DRM)
  target_link_libraries(kdengine PRIVATE kdengine_drm)
endif()
