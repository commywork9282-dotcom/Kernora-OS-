# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(kdp_generator "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/kdpgen.py")
set(kdp_idl "${CMAKE_CURRENT_SOURCE_DIR}/../../protocol/kdp.idl")
set(kdp_header "${CMAKE_CURRENT_BINARY_DIR}/kdp-protocol.h")
set(kdp_source "${CMAKE_CURRENT_BINARY_DIR}/kdp-protocol.cpp")

add_custom_command(
  OUTPUT "${kdp_header}" "${kdp_source}"
  COMMAND Python3::Interpreter "${kdp_generator}" "${kdp_idl}"
          --header "${kdp_header}" --source "${kdp_source}"
  DEPENDS "${kdp_generator}" "${kdp_idl}"
  VERBATIM
)

add_library(kdp_wire STATIC files.cpp wire.cpp "${kdp_source}")
target_sources(kdp_wire PUBLIC FILE_SET HEADERS
  BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}"
  FILES files.h wire.h "${kdp_header}"
)
