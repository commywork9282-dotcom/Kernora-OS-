# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(Threads REQUIRED)
add_executable(kdp_wire_test wire_test.cpp)
target_link_libraries(kdp_wire_test PRIVATE kdp_client Threads::Threads)

foreach(case types size_small size_large size_unaligned payload_short payload_extra
             string_length string_zero string_utf8 padding nan infinity fd_missing fd_extra
             fd_framing fd_lifetime splits together backpressure byte_limit fd_limit fuzz client)
  add_test(NAME wire_${case} COMMAND kdp_wire_test ${case})
endforeach()
set_tests_properties(wire_fuzz PROPERTIES TIMEOUT 20)
add_test(NAME wire_generator COMMAND Python3::Interpreter
  "${CMAKE_CURRENT_SOURCE_DIR}/generator_test.py"
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/kdpgen.py"
  "${CMAKE_CURRENT_SOURCE_DIR}/../../protocol/kdp.idl")
