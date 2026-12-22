# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
pkg_check_modules(SCREEN REQUIRED IMPORTED_TARGET libdrm gbm libudev libsystemd libinput)

add_library(kdengine_drm STATIC drm.cpp scanout.cpp session.cpp input.cpp choices.cpp)
target_link_libraries(kdengine_drm PUBLIC kdengine_render PRIVATE PkgConfig::SCREEN)
