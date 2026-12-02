# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-2.0-or-later

add_executable(kernora-uninstall main.cpp ../store/flatpakbackend.cpp ../store/flatpakbackend.h)
target_link_libraries(kernora-uninstall PRIVATE
    Qt6::Core Qt6::Gui
    KF6::CoreAddons KF6::I18n KF6::Notifications
    PK::packagekitqt6
    PkgConfig::FLATPAK)
target_compile_definitions(kernora-uninstall PRIVATE TRANSLATION_DOMAIN="kernora-store")
install(TARGETS kernora-uninstall DESTINATION libexec)
