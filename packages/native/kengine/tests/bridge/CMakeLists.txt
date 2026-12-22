# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client>=1.23)
pkg_get_variable(WAYLAND_SCANNER wayland-scanner wayland_scanner)
pkg_get_variable(WAYLAND_PROTOCOLS wayland-protocols pkgdatadir)

find_path(PLASMA_PROTOCOLS plasma-shell.xml PATHS /usr/share/plasma-wayland-protocols REQUIRED)

set(client_headers)
foreach(protocol_path
    stable/linux-dmabuf/linux-dmabuf-v1
    stable/xdg-shell/xdg-shell
    stable/viewporter/viewporter
    staging/cursor-shape/cursor-shape-v1
    staging/ext-data-control/ext-data-control-v1
    staging/fractional-scale/fractional-scale-v1
    staging/xdg-dialog/xdg-dialog-v1
    staging/xdg-toplevel-icon/xdg-toplevel-icon-v1
    unstable/xdg-foreign/xdg-foreign-unstable-v2
    unstable/primary-selection/primary-selection-unstable-v1
    unstable/xdg-decoration/xdg-decoration-unstable-v1
    ${PROJECT_SOURCE_DIR}/protocol/wayland/wlr-data-control-unstable-v1
    ${PLASMA_PROTOCOLS}/blur
    ${PLASMA_PROTOCOLS}/shadow
    ${PLASMA_PROTOCOLS}/kde-output-order-v1)
  get_filename_component(name "${protocol_path}" NAME)
  if(IS_ABSOLUTE "${protocol_path}")
    set(source "${protocol_path}.xml")
  else()
    set(source "${WAYLAND_PROTOCOLS}/${protocol_path}.xml")
  endif()
  add_custom_command(
    OUTPUT ${name}-client.h
    COMMAND ${WAYLAND_SCANNER} client-header "${source}" ${name}-client.h
    DEPENDS "${source}"
    VERBATIM
  )
  list(APPEND client_headers ${name}-client.h)
endforeach()

add_executable(test-bridge test.cpp ${client_headers})
target_include_directories(test-bridge PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(test-bridge PRIVATE kdp_bridge kengine_engine PkgConfig::WAYLAND_CLIENT Threads::Threads)
add_dependencies(test-bridge kengine kdp-bridge)
add_test(NAME bridge-executable COMMAND test-bridge executable $<TARGET_FILE:kengine> $<TARGET_FILE:kdp-bridge>)
add_test(NAME bridge-surfaces COMMAND test-bridge surfaces)
add_test(NAME bridge-input COMMAND test-bridge input)
add_test(NAME bridge-errors COMMAND test-bridge errors)
add_test(NAME bridge-random COMMAND test-bridge random)
set_tests_properties(bridge-executable bridge-surfaces bridge-input bridge-errors PROPERTIES TIMEOUT 8)
add_test(NAME bridge-interruptions COMMAND test-bridge interruptions)
set_tests_properties(bridge-interruptions PROPERTIES TIMEOUT 8)
set_tests_properties(bridge-random PROPERTIES TIMEOUT 10)
set_tests_properties(bridge-executable bridge-surfaces bridge-input bridge-errors bridge-interruptions bridge-random
                     PROPERTIES ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_test(NAME bridge-cursor-shape COMMAND test-bridge cursor-shape)
set_tests_properties(bridge-cursor-shape PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_test(NAME bridge-shadow COMMAND test-bridge shadow)
set_tests_properties(bridge-shadow PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_test(NAME bridge-blur COMMAND test-bridge blur)
set_tests_properties(bridge-blur PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_test(NAME bridge-extensions COMMAND test-bridge extensions)
set_tests_properties(bridge-extensions PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
