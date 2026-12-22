# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
add_library(kdengine_core STATIC motion.cpp scene.cpp)
target_include_directories(kdengine_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
