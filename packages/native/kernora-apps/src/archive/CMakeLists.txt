# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-2.0-or-later

add_executable(kernora-files-archive main.cpp)
target_link_libraries(kernora-files-archive PRIVATE
    Qt6::Core Qt6::DBus
    KF6::CoreAddons KF6::I18n KF6::JobWidgets)
target_compile_definitions(kernora-files-archive PRIVATE TRANSLATION_DOMAIN="kernora-system")
install(TARGETS kernora-files-archive DESTINATION libexec)
