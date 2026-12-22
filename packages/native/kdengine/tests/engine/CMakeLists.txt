# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
foreach(name motion scene render)
  add_executable(test-${name} ${name}.cpp)
  target_include_directories(test-${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
  target_link_libraries(test-${name} PRIVATE kdengine_core)
  add_test(NAME engine-${name} COMMAND test-${name})
endforeach()
target_link_libraries(test-render PRIVATE kdengine_render)
add_subdirectory(drm)
