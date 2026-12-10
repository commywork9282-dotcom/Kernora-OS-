/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kernora.m3
import org.kernora.ui as UI

Item {
    readonly property string label: dots.label(task.appId, model.display)

    z: 1

    UI.NotificationDots {
        id: dots
    }

    MNotificationDot {
        width: icon.width
        height: icon.height
        iconSize: Math.min(icon.paintedWidth, icon.paintedHeight)
        shape: dots.shape
        dotted: dots.has(task.appId)
    }
}
