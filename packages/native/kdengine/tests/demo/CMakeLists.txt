# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME demo-run
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/demo_test.py" run
          "$<TARGET_FILE:kdengine>" "$<TARGET_FILE:kdp-demo>")
add_test(NAME demo-no-server
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/demo_test.py" no-server
          "$<TARGET_FILE:kdp-demo>")
add_test(NAME demo-server-killed
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/demo_test.py" killed
          "$<TARGET_FILE:kdengine>" "$<TARGET_FILE:kdp-demo>")
