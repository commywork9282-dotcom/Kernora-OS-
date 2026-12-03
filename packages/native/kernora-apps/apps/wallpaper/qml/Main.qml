/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Window
import org.kernora.m3
import org.kernora.ui

AppWindow {
    id: window

    width: Math.min(1040, Screen.desktopAvailableWidth - 48)
    height: Math.min(780, Screen.desktopAvailableHeight - 120)
    minimumWidth: 720
    minimumHeight: 560
    color: M3.surfaceContainer
    visible: true
    title: i18n("Wallpaper & style")

    function handleArguments(args: var): void {
        if ((args || []).some(argument => String(argument) === "--fullscreen")) {
            window.showMaximized();
        }
    }

    Component.onCompleted: handleArguments(startArguments)

    Picker {
        anchors.fill: parent
        focus: true
        onCloseRequested: window.close()
    }
}
