# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client>=1.23)
pkg_get_variable(WAYLAND_SCANNER wayland-scanner wayland_scanner)
pkg_get_variable(WAYLAND_PROTOCOLS wayland-protocols pkgdatadir)
find_path(PLASMA_PROTOCOLS plasma-shell.xml PATHS /usr/share/plasma-wayland-protocols REQUIRED)

set(headers)
foreach(source
    ${WAYLAND_PROTOCOLS}/stable/xdg-shell/xdg-shell
    ${PROJECT_SOURCE_DIR}/protocol/wayland/wlr-layer-shell-unstable-v1
    ${PLASMA_PROTOCOLS}/org-kde-plasma-virtual-desktop
    ${PLASMA_PROTOCOLS}/plasma-shell
    ${PLASMA_PROTOCOLS}/plasma-window-management)
  get_filename_component(name "${source}" NAME)
  add_custom_command(
    OUTPUT ${name}-client.h
    COMMAND ${WAYLAND_SCANNER} client-header "${source}.xml" ${name}-client.h
    DEPENDS "${source}.xml"
    VERBATIM
  )
  list(APPEND headers ${name}-client.h)
endforeach()

add_executable(test-shell test.cpp ${headers})
target_include_directories(test-shell PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(test-shell PRIVATE kdp_bridge PkgConfig::WAYLAND_CLIENT)
add_dependencies(test-shell kdengine kdp-bridge)
add_test(NAME shell-programs COMMAND test-shell programs)
add_test(NAME shell-desktop COMMAND test-shell desktop $<TARGET_FILE:kdengine> $<TARGET_FILE:kdp-bridge>)
add_test(NAME shell-stranger COMMAND test-shell stranger $<TARGET_FILE:kdengine> $<TARGET_FILE:kdp-bridge>)
set_tests_properties(shell-programs shell-desktop shell-stranger PROPERTIES TIMEOUT 15 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
