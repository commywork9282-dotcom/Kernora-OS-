/*
    SPDX-FileCopyrightText: 2024 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick
import QtQuick.Templates as T

import org.kde.kirigami as Kirigami
import org.kernora.m3

T.SwipeDelegate {
    id: swipeDelegate

    property bool draggable
    signal dismissRequested

    function close() {
        swipe.open(T.SwipeDelegate.Left)
    }

    implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding
    padding: 0

    swipe.enabled: draggable && Kirigami.Settings.tabletMode
    swipe.onCompleted: dismissRequested()
    swipe.transition: Transition {
        NumberAnimation {
            duration: Math.round(200 * M3.motionScale)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.4, 0, 1, 1, 1, 1]
        }
    }
    opacity: 1 - Math.abs(swipe.position)
    swipe.right: Item {
        anchors.fill:parent
    }
    swipe.left: Item {
        anchors.fill:parent
    }
}
