# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(Qt6 REQUIRED COMPONENTS Core DBus Gui)
find_package(KF6Config REQUIRED)
find_package(KF6CoreAddons REQUIRED)
find_package(KDecoration3 REQUIRED)

add_library(test-bar MODULE bar.cpp)
set_target_properties(test-bar PROPERTIES AUTOMOC ON PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/plugins/org.kde.kdecoration3)
target_link_libraries(test-bar PRIVATE KDecoration3::KDecoration KF6::CoreAddons Qt6::Core Qt6::DBus Qt6::Gui)
add_executable(test-window window.cpp)
target_link_libraries(test-window PRIVATE Qt6::Core Qt6::Gui)

add_executable(test-shooter shooter.cpp)
target_link_libraries(test-shooter PRIVATE Qt6::Core Qt6::DBus)

foreach(case bar crash corners order picture stranger)
  add_test(NAME desk-${case}
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/desk_test.py" ${case}
            $<TARGET_FILE:kengine> $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> $<TARGET_FILE:test-window> $<TARGET_FILE:test-shooter> ${CMAKE_CURRENT_BINARY_DIR}/plugins)
  set_tests_properties(desk-${case} PROPERTIES TIMEOUT 20 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1")
  set_tests_properties(desk-${case} PROPERTIES PROCESSORS 2)
endforeach()
set_tests_properties(desk-crash PROPERTIES PROCESSORS 6)

find_package(KF6GlobalAccel REQUIRED)
add_executable(test-desk-shortcuts shortcuts.cpp)
set_target_properties(test-desk-shortcuts PROPERTIES AUTOMOC ON)
target_include_directories(test-desk-shortcuts PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-shortcuts PRIVATE kengine_engine KF6::GlobalAccel Qt6::Core Qt6::DBus Qt6::Gui)
add_test(NAME desk-shortcuts COMMAND dbus-run-session -- $<TARGET_FILE:test-desk-shortcuts>
         $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> ${CMAKE_CURRENT_BINARY_DIR}/plugins)
add_executable(test-desk-packing packing.cpp ../../src/desk/packing.cpp)
target_include_directories(test-desk-packing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src/desk ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-packing PRIVATE Qt6::Core Qt6::Gui)
add_test(NAME desk-packing COMMAND $<TARGET_FILE:test-desk-packing>)
set_tests_properties(desk-packing PROPERTIES TIMEOUT 10 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_executable(test-desk-icons icons.cpp ../../src/bridge/pictures.cpp ../../src/desk/window_icon.cpp)
target_include_directories(test-desk-icons PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src/bridge ${CMAKE_CURRENT_SOURCE_DIR}/../../src/desk ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-icons PRIVATE kdp_wire KF6::ConfigCore Qt6::Core Qt6::Gui)
add_test(NAME desk-icons COMMAND $<TARGET_FILE:test-desk-icons>)
set_tests_properties(desk-icons PROPERTIES TIMEOUT 10 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1")
add_executable(test-desk-heap-layout heap_layout.cpp ../../src/desk/heap_layout.cpp)
target_include_directories(test-desk-heap-layout PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src/desk ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-heap-layout PRIVATE Qt6::Core)
add_test(NAME desk-heap-layout COMMAND $<TARGET_FILE:test-desk-heap-layout>)
set_tests_properties(desk-heap-layout PROPERTIES TIMEOUT 10 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
add_executable(test-desk-tiles tiles.cpp ../../src/desk/tiles.cpp ../../src/desk/tiles.h)
set_target_properties(test-desk-tiles PROPERTIES AUTOMOC ON)
target_include_directories(test-desk-tiles PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src/desk ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-tiles PRIVATE Qt6::Core)
add_test(NAME desk-tile-tree COMMAND $<TARGET_FILE:test-desk-tiles>)
set_tests_properties(desk-tile-tree PROPERTIES TIMEOUT 10 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")

find_package(KF6Config REQUIRED)
add_executable(test-desk-night nightlight.cpp)
set_target_properties(test-desk-night PROPERTIES AUTOMOC ON)
target_include_directories(test-desk-night PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-night PRIVATE kengine_engine KF6::ConfigCore KF6::GlobalAccel Qt6::Core Qt6::DBus Qt6::Gui)
add_test(NAME desk-night COMMAND dbus-run-session -- $<TARGET_FILE:test-desk-night>
         $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> ${CMAKE_CURRENT_BINARY_DIR}/plugins)
add_executable(test-desk-effects effects.cpp)
target_include_directories(test-desk-effects PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-effects PRIVATE kengine_engine KF6::ConfigCore Qt6::Core Qt6::DBus Qt6::Gui)
add_test(NAME desk-effects COMMAND dbus-run-session -- $<TARGET_FILE:test-desk-effects>
         $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> ${CMAKE_CURRENT_BINARY_DIR}/plugins)
set_tests_properties(desk-effects PROPERTIES TIMEOUT 40 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1" PROCESSORS 2)
add_executable(test-desk-outline outline.cpp)
target_include_directories(test-desk-outline PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-outline PRIVATE kengine_engine Qt6::Core Qt6::DBus Qt6::Gui)
add_test(NAME desk-outline COMMAND dbus-run-session -- $<TARGET_FILE:test-desk-outline>
         $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> ${CMAKE_CURRENT_BINARY_DIR}/plugins ${CMAKE_CURRENT_SOURCE_DIR}/outline.qml $<TARGET_FILE:test-window>)
set_tests_properties(desk-outline PROPERTIES TIMEOUT 25 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1" PROCESSORS 2)
set_tests_properties(desk-night PROPERTIES TIMEOUT 25 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1" PROCESSORS 2)
set_tests_properties(desk-shortcuts PROPERTIES TIMEOUT 25 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1" PROCESSORS 2)
add_executable(test-desk-scene scene.cpp)
target_include_directories(test-desk-scene PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-scene PRIVATE kengine_engine Qt6::Core Qt6::DBus Qt6::Gui)
foreach(case scene switcher windows tiles)
  add_test(NAME desk-${case} COMMAND dbus-run-session -- $<TARGET_FILE:test-desk-scene>
           $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> ${CMAKE_CURRENT_BINARY_DIR}/plugins ${CMAKE_CURRENT_SOURCE_DIR} $<TARGET_FILE:test-window> ${case})
  set_tests_properties(desk-${case} PROPERTIES TIMEOUT 40 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1" PROCESSORS 2)
endforeach()

add_executable(test-desk-keyboard-layouts keyboard_layouts.cpp)
target_include_directories(test-desk-keyboard-layouts PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-keyboard-layouts PRIVATE kengine_engine Qt6::Gui Qt6::DBus)
add_dependencies(test-desk-keyboard-layouts kdp-bridge kdp-desk test-bar)
add_test(NAME desk-keyboard-layouts COMMAND dbus-run-session -- $<TARGET_FILE:test-desk-keyboard-layouts>
         $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> ${CMAKE_CURRENT_BINARY_DIR}/plugins)
set_tests_properties(desk-keyboard-layouts PROPERTIES TIMEOUT 10 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")

add_executable(test-desk-input-settings input_settings.cpp)
set_target_properties(test-desk-input-settings PROPERTIES AUTOMOC ON)
target_include_directories(test-desk-input-settings PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-input-settings PRIVATE kengine_engine Qt6::Gui Qt6::DBus)
add_dependencies(test-desk-input-settings kdp-bridge kdp-desk test-bar)
add_test(NAME desk-input-settings COMMAND dbus-run-session -- $<TARGET_FILE:test-desk-input-settings>
         $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> ${CMAKE_CURRENT_BINARY_DIR}/plugins)
set_tests_properties(desk-input-settings PROPERTIES TIMEOUT 10 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")

add_executable(test-desk-scripting scripting.cpp)
set_target_properties(test-desk-scripting PROPERTIES AUTOMOC ON)
target_include_directories(test-desk-scripting PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support ${CMAKE_CURRENT_SOURCE_DIR}/../engine)
target_link_libraries(test-desk-scripting PRIVATE kengine_engine Qt6::Core Qt6::DBus Qt6::Gui)
target_compile_options(test-desk-scripting PRIVATE -Wno-missing-field-initializers)
add_test(NAME desk-scripting COMMAND dbus-run-session -- $<TARGET_FILE:test-desk-scripting>
         $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> ${CMAKE_CURRENT_BINARY_DIR}/plugins $<TARGET_FILE:test-window>)
set_tests_properties(desk-scripting PROPERTIES TIMEOUT 40 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1" PROCESSORS 2)

add_executable(test-desk-desktops desktops.cpp)
target_include_directories(test-desk-desktops PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-desktops PRIVATE kengine_engine Qt6::Core Qt6::DBus Qt6::Gui)
add_test(NAME desk-desktops COMMAND dbus-run-session -- $<TARGET_FILE:test-desk-desktops>
         $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> ${CMAKE_CURRENT_BINARY_DIR}/plugins)
set_tests_properties(desk-desktops PROPERTIES TIMEOUT 10 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")

add_executable(test-desk-session session.cpp)
set_target_properties(test-desk-session PROPERTIES AUTOMOC ON)
target_include_directories(test-desk-session PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-session PRIVATE kengine_engine Qt6::Core Qt6::DBus Qt6::Gui)
add_test(NAME desk-session COMMAND dbus-run-session -- $<TARGET_FILE:test-desk-session>
         $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> ${CMAKE_CURRENT_BINARY_DIR}/plugins $<TARGET_FILE:test-window>)
set_tests_properties(desk-session PROPERTIES TIMEOUT 45 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1")

add_executable(test-desk-keys window_keys.cpp)
target_include_directories(test-desk-keys PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-keys PRIVATE kengine_engine Qt6::Core Qt6::DBus Qt6::Gui)
add_test(NAME desk-keys COMMAND dbus-run-session -- $<TARGET_FILE:test-desk-keys>
         $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> ${CMAKE_CURRENT_BINARY_DIR}/plugins $<TARGET_FILE:test-window>)
set_tests_properties(desk-keys PROPERTIES TIMEOUT 40 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1" PROCESSORS 2)

add_executable(test-desk-menu window_menu.cpp)
target_include_directories(test-desk-menu PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-menu PRIVATE kengine_engine Qt6::Core Qt6::DBus Qt6::Gui)
add_test(NAME desk-menu COMMAND dbus-run-session -- $<TARGET_FILE:test-desk-menu>
         $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> ${CMAKE_CURRENT_BINARY_DIR}/plugins $<TARGET_FILE:test-window>)
set_tests_properties(desk-menu PROPERTIES TIMEOUT 40 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1" PROCESSORS 2)

add_executable(test-desk-rules rules.cpp)
target_include_directories(test-desk-rules PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-rules PRIVATE kengine_engine Qt6::Core Qt6::DBus Qt6::Gui)
add_test(NAME desk-rules COMMAND dbus-run-session -- $<TARGET_FILE:test-desk-rules>
         $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> ${CMAKE_CURRENT_BINARY_DIR}/plugins $<TARGET_FILE:test-window>)
set_tests_properties(desk-rules PROPERTIES TIMEOUT 40 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1" PROCESSORS 2)

add_executable(test-desk-services services.cpp)
target_include_directories(test-desk-services PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
target_link_libraries(test-desk-services PRIVATE kengine_engine Qt6::Core Qt6::DBus Qt6::Gui)
target_compile_options(test-desk-services PRIVATE -Wno-missing-field-initializers)
add_test(NAME desk-services COMMAND dbus-run-session -- $<TARGET_FILE:test-desk-services>
         $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> ${CMAKE_CURRENT_BINARY_DIR}/plugins $<TARGET_FILE:test-window>)
set_tests_properties(desk-services PROPERTIES TIMEOUT 40 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1" PROCESSORS 2)
