# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
add_test(NAME announce COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/announce_test.sh $<TARGET_FILE:kdp-announce>)
