# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
pkg_check_modules(SCREEN REQUIRED IMPORTED_TARGET libdrm gbm libudev libsystemd libinput)

add_library(kengine_drm STATIC drm.cpp scanout.cpp canvas.cpp plain.cpp session.cpp input.cpp choices.cpp)
target_link_libraries(kengine_drm PUBLIC kengine_render PRIVATE PkgConfig::SCREEN)
