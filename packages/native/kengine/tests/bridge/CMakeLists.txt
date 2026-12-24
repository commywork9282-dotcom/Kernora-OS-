# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client>=1.23)
pkg_check_modules(BRIDGE_TEST_XCB REQUIRED IMPORTED_TARGET xcb)
pkg_check_modules(BRIDGE_TEST_PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
find_program(BRIDGE_TEST_PIPEWIRE_DAEMON pipewire REQUIRED)
pkg_get_variable(WAYLAND_SCANNER wayland-scanner wayland_scanner)
pkg_get_variable(WAYLAND_PROTOCOLS wayland-protocols pkgdatadir)

find_path(PLASMA_PROTOCOLS plasma-shell.xml PATHS /usr/share/plasma-wayland-protocols REQUIRED)

set(client_headers)
foreach(protocol_path
    stable/linux-dmabuf/linux-dmabuf-v1
    stable/presentation-time/presentation-time
    stable/tablet/tablet-v2
    stable/xdg-shell/xdg-shell
    stable/viewporter/viewporter
    staging/alpha-modifier/alpha-modifier-v1
    staging/content-type/content-type-v1
    staging/cursor-shape/cursor-shape-v1
    staging/ext-data-control/ext-data-control-v1
    staging/fractional-scale/fractional-scale-v1
    staging/security-context/security-context-v1
    staging/linux-drm-syncobj/linux-drm-syncobj-v1
    staging/tearing-control/tearing-control-v1
    staging/xdg-activation/xdg-activation-v1
    staging/xdg-system-bell/xdg-system-bell-v1
    staging/xdg-dialog/xdg-dialog-v1
    staging/xdg-toplevel-drag/xdg-toplevel-drag-v1
    staging/xdg-toplevel-icon/xdg-toplevel-icon-v1
    unstable/xdg-output/xdg-output-unstable-v1
    unstable/keyboard-shortcuts-inhibit/keyboard-shortcuts-inhibit-unstable-v1
    unstable/xdg-foreign/xdg-foreign-unstable-v2
    unstable/pointer-constraints/pointer-constraints-unstable-v1
    unstable/pointer-gestures/pointer-gestures-unstable-v1
    unstable/text-input/text-input-unstable-v1
    unstable/text-input/text-input-unstable-v3
    unstable/input-method/input-method-unstable-v1
    ${PLASMA_PROTOCOLS}/text-input-unstable-v2
    unstable/relative-pointer/relative-pointer-unstable-v1
    unstable/primary-selection/primary-selection-unstable-v1
    unstable/xdg-decoration/xdg-decoration-unstable-v1
    ${PROJECT_SOURCE_DIR}/protocol/wayland/wlr-data-control-unstable-v1
    ${PLASMA_PROTOCOLS}/blur
    ${PLASMA_PROTOCOLS}/contrast
    ${PLASMA_PROTOCOLS}/shadow
    ${PLASMA_PROTOCOLS}/server-decoration-palette
    ${PLASMA_PROTOCOLS}/kde-output-device-v2
    ${PLASMA_PROTOCOLS}/kde-output-management-v2
    ${PLASMA_PROTOCOLS}/kde-output-order-v1
    ${PLASMA_PROTOCOLS}/keystate
    ${PLASMA_PROTOCOLS}/idle
    ${PLASMA_PROTOCOLS}/plasma-window-management
    ${PLASMA_PROTOCOLS}/zkde-screencast-unstable-v1
    ${PLASMA_PROTOCOLS}/kde-screen-edge-v1
    ${PROJECT_SOURCE_DIR}/protocol/wayland/wlr-layer-shell-unstable-v1)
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
add_test(NAME bridge-screen-edges COMMAND test-bridge screen-edges)
set_tests_properties(bridge-screen-edges PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
target_include_directories(test-bridge PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(test-bridge PRIVATE kdp_bridge kengine_engine PkgConfig::WAYLAND_CLIENT PkgConfig::BRIDGE_TEST_XCB PkgConfig::BRIDGE_TEST_PIPEWIRE Threads::Threads)
add_dependencies(test-bridge kengine kdp-bridge)
add_test(NAME bridge-executable COMMAND test-bridge executable $<TARGET_FILE:kengine> $<TARGET_FILE:kdp-bridge>)
add_test(NAME bridge-surfaces COMMAND test-bridge surfaces)
add_test(NAME bridge-input COMMAND test-bridge input)
add_test(NAME bridge-errors COMMAND test-bridge errors)
add_test(NAME bridge-random COMMAND test-bridge random)
set_tests_properties(bridge-executable bridge-surfaces bridge-input bridge-errors PROPERTIES TIMEOUT 8)
add_test(NAME bridge-interruptions COMMAND test-bridge interruptions)
set_tests_properties(bridge-interruptions PROPERTIES TIMEOUT 8)
add_test(NAME bridge-killing COMMAND test-bridge killing)
set_tests_properties(bridge-killing PROPERTIES TIMEOUT 18 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
set_tests_properties(bridge-random PROPERTIES TIMEOUT 10)
set_tests_properties(bridge-executable bridge-surfaces bridge-input bridge-errors bridge-interruptions bridge-random
                     PROPERTIES ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_test(NAME bridge-key-states COMMAND test-bridge key-states)
add_test(NAME bridge-launches COMMAND test-bridge launches)
add_test(NAME bridge-task-icons COMMAND test-bridge task-icons)
add_test(NAME bridge-patience COMMAND test-bridge patience)
set_tests_properties(bridge-key-states bridge-launches bridge-task-icons bridge-patience PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_test(NAME bridge-content-type COMMAND test-bridge content-type)
add_test(NAME bridge-tearing COMMAND test-bridge tearing)
add_test(NAME bridge-palette COMMAND test-bridge palette)
add_test(NAME bridge-menu COMMAND test-bridge menu)
set_tests_properties(bridge-content-type bridge-tearing bridge-palette bridge-menu PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_test(NAME bridge-alpha COMMAND test-bridge alpha)
set_tests_properties(bridge-alpha PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_test(NAME bridge-sandbox COMMAND test-bridge sandbox)
set_tests_properties(bridge-sandbox PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_test(NAME bridge-cursor-shape COMMAND test-bridge cursor-shape)
set_tests_properties(bridge-cursor-shape PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_test(NAME bridge-shadow COMMAND test-bridge shadow)
set_tests_properties(bridge-shadow PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_test(NAME bridge-blur COMMAND test-bridge blur)
set_tests_properties(bridge-blur PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_test(NAME bridge-extensions COMMAND test-bridge extensions)
add_test(NAME bridge-screen-settings COMMAND test-bridge screen-settings)
add_test(NAME bridge-screen-turned COMMAND test-bridge screen-turned)
add_test(NAME bridge-two-screens COMMAND test-bridge two-screens)
set_tests_properties(bridge-extensions bridge-screen-settings bridge-screen-turned PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")

foreach(case cross same null escape source-gone target-gone touch icon modifiers toplevel toplevel-duplicate toplevel-attached toplevel-ongoing ask ask-invalid no-match finish finished-offer target-unmapped actions preferred source-mask source-repeat source-selection reused icon-role clipboard-finish clipboard-actions)
  add_test(NAME bridge-drag-${case} COMMAND test-bridge drag ${case})
  set_tests_properties(bridge-drag-${case} PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
endforeach()
add_test(NAME bridge-activation COMMAND test-bridge activation)
add_test(NAME bridge-bell COMMAND test-bridge bell)
add_test(NAME bridge-old-idle COMMAND test-bridge old-idle)
add_test(NAME bridge-sync COMMAND test-bridge sync)
add_test(NAME bridge-trusted-activation COMMAND test-bridge trusted-activation)
set_tests_properties(bridge-activation bridge-bell bridge-old-idle bridge-sync bridge-trusted-activation PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_test(NAME bridge-xdnd-to-x COMMAND test-bridge xdnd to-x)
add_test(NAME bridge-xdnd-from-x COMMAND test-bridge xdnd from-x)
add_test(NAME bridge-xdnd-inline COMMAND test-bridge xdnd from-x-inline)
add_test(NAME bridge-xdnd-no-status COMMAND test-bridge xdnd no-status)
add_test(NAME bridge-xdnd-no-finished COMMAND test-bridge xdnd no-finished)
add_test(NAME bridge-xdnd-internal COMMAND test-bridge xdnd x-to-x)
add_test(NAME bridge-x11-startup-activation COMMAND test-bridge xdnd x-activation)
set_tests_properties(bridge-xdnd-to-x bridge-xdnd-from-x bridge-xdnd-inline bridge-xdnd-no-status bridge-xdnd-no-finished bridge-xdnd-internal bridge-x11-startup-activation
                     PROPERTIES TIMEOUT 18 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")

add_test(NAME bridge-shortcut-inhibitor COMMAND test-bridge shortcut-inhibitor)
add_test(NAME bridge-unlocked-twice COMMAND test-bridge unlocked-twice)
set_tests_properties(bridge-shortcut-inhibitor bridge-unlocked-twice PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")

find_program(BRIDGE_TEST_DBUS dbus-run-session REQUIRED)
add_dependencies(test-bridge kdp-lock)
add_test(NAME bridge-screen-saver COMMAND ${BRIDGE_TEST_DBUS} -- $<TARGET_FILE:test-bridge> screen-saver $<TARGET_FILE:kdp-lock>)
add_test(NAME bridge-locked-before-greeter COMMAND ${BRIDGE_TEST_DBUS} -- $<TARGET_FILE:test-bridge> locked-before-greeter $<TARGET_FILE:kdp-lock>)
set_tests_properties(bridge-screen-saver bridge-locked-before-greeter PROPERTIES TIMEOUT 15 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_dependencies(test-bridge kdp-supervise)
add_test(NAME bridge-door COMMAND test-bridge door $<TARGET_FILE:kdp-supervise> $<TARGET_FILE:kdp-bridge>)
set_tests_properties(bridge-door PROPERTIES TIMEOUT 20 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
foreach(case returns gives_up cannot_start second_start_fails asked_to_end never_ready pipe_kept)
  string(REPLACE _ - name ${case})
  add_test(NAME bridge-engine-${name}
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/engine_returns.py" ${case}
            $<TARGET_FILE:kengine> $<TARGET_FILE:kdp-supervise> $<TARGET_FILE:kdp-bridge>)
  set_tests_properties(bridge-engine-${name} PROPERTIES TIMEOUT 60 PROCESSORS 2 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1")
endforeach()
add_test(NAME bridge-lock-supervision COMMAND test-bridge lock-supervision $<TARGET_FILE:kdp-supervise>)
set_tests_properties(bridge-lock-supervision PROPERTIES TIMEOUT 15 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")

add_test(NAME bridge-game-input COMMAND test-bridge game-input)
set_tests_properties(bridge-game-input PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")

add_test(NAME bridge-gestures COMMAND test-bridge gestures)
set_tests_properties(bridge-gestures PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")

add_test(NAME bridge-tablets COMMAND test-bridge tablets)
set_tests_properties(bridge-tablets PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")


foreach(case window screen rate gpu trouble)
  add_test(NAME bridge-screencast-${case} COMMAND test-bridge screencast ${case})
  set_tests_properties(bridge-screencast-${case} PROPERTIES TIMEOUT 15 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1;PIPEWIRE_DLCLOSE=false")
endforeach()

add_executable(test-input-method input_method.cpp ${client_headers})
target_include_directories(test-input-method PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(test-input-method PRIVATE kdp_bridge PkgConfig::WAYLAND_CLIENT)
foreach(version 1 2 3)
  add_test(NAME bridge-text-input-v${version} COMMAND test-bridge text-input ${version} $<TARGET_FILE:test-input-method>)
  set_tests_properties(bridge-text-input-v${version} PROPERTIES TIMEOUT 8 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
endforeach()
