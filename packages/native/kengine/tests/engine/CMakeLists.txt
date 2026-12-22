# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
foreach(name displays easing edid habits lights motion night ornament region scene render desktop server settings theatre)
  add_executable(test-${name} ${name}.cpp)
  target_include_directories(test-${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../support)
  target_link_libraries(test-${name} PRIVATE kengine_core)
  target_compile_options(test-${name} PRIVATE -Wno-missing-field-initializers)
  add_test(NAME engine-${name} COMMAND test-${name})
endforeach()
target_link_libraries(test-render PRIVATE kengine_render)
target_link_libraries(test-desktop PRIVATE kengine_server)
target_link_libraries(test-ornament PRIVATE kengine_server)
target_link_libraries(test-server PRIVATE kengine_engine)
add_subdirectory(drm)
