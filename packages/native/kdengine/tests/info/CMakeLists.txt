# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME info-run
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/info_test.py" run
          "$<TARGET_FILE:kdengine>" "$<TARGET_FILE:kdp-info>")
add_test(NAME info-no-server
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/info_test.py" no-server
          "$<TARGET_FILE:kdp-info>")
add_test(NAME info-bad-option
  COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/info_test.py" bad-option
          "$<TARGET_FILE:kdp-info>")
