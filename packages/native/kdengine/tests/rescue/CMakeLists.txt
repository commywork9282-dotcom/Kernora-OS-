# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME rescue COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test_rescue.py $<TARGET_FILE:kernora-rescue> Rescue)
add_test(NAME rescue-hang COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/test_rescue.py $<TARGET_FILE:kernora-rescue> Hang)
