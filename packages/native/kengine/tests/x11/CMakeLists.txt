# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
pkg_check_modules(TEST_XCB REQUIRED IMPORTED_TARGET xcb xcb-randr)
add_executable(test-x11 test.cpp)
target_link_libraries(test-x11 PRIVATE kdp_bridge kengine_engine PkgConfig::TEST_XCB Threads::Threads)
add_test(NAME x11 COMMAND test-x11)
set_tests_properties(x11 PROPERTIES TIMEOUT 45 ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1")
