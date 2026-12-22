# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
add_library(kdp_client STATIC client.cpp)
target_link_libraries(kdp_client PUBLIC kdp_wire)
target_sources(kdp_client PUBLIC FILE_SET HEADERS FILES client.h)
