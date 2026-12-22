# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(PkgConfig REQUIRED)
pkg_check_modules(DRM_TEST REQUIRED IMPORTED_TARGET libdrm)

add_executable(test-drm choices.cpp)
target_include_directories(test-drm PRIVATE ../../support)
target_link_libraries(test-drm PRIVATE kdengine_drm PkgConfig::DRM_TEST)
add_test(NAME engine-drm COMMAND test-drm)
