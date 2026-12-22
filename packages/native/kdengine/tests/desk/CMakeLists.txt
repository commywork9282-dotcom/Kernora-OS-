# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(Qt6 REQUIRED COMPONENTS Core DBus Gui)
find_package(KF6CoreAddons REQUIRED)
find_package(KDecoration3 REQUIRED)

add_library(test-bar MODULE bar.cpp)
set_target_properties(test-bar PROPERTIES AUTOMOC ON PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/plugins/org.kde.kdecoration3)
target_link_libraries(test-bar PRIVATE KDecoration3::KDecoration KF6::CoreAddons Qt6::Core Qt6::Gui)
add_executable(test-window window.cpp)
target_link_libraries(test-window PRIVATE Qt6::Core Qt6::Gui)

add_executable(test-shooter shooter.cpp)
target_link_libraries(test-shooter PRIVATE Qt6::Core Qt6::DBus)

foreach(case bar crash corners order picture stranger)
  add_test(NAME desk-${case}
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/desk_test.py" ${case}
            $<TARGET_FILE:kdengine> $<TARGET_FILE:kdp-bridge> $<TARGET_FILE:kdp-desk> $<TARGET_FILE:test-window> $<TARGET_FILE:test-shooter> ${CMAKE_CURRENT_BINARY_DIR}/plugins)
  set_tests_properties(desk-${case} PROPERTIES TIMEOUT 20 ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0;UBSAN_OPTIONS=halt_on_error=1")
  set_tests_properties(desk-${case} PROPERTIES PROCESSORS 2)
endforeach()
set_tests_properties(desk-crash PROPERTIES PROCESSORS 6)
