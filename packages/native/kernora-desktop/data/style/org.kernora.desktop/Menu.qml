/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.desktop as Desktop
import "impl"

Desktop.Menu {
    id: control

    horizontalPadding: 0
    verticalPadding: M3.classic ? 12 : 8
    delegate: MenuItem {}
    transformOrigin: Item.TopLeft

    readonly property bool withIcons: !!control.contentItem && !!control.contentItem.hasIcons
    readonly property real cornerRadius: withIcons ? 28 : 4

    function edgeOf(item: Item, revision: int): int {
        let first = null;
        let last = null;
        for (let i = 0; i < control.count && revision >= 0; ++i) {
            const entry = control.itemAt(i);
            if (!entry || !entry.visible || entry.height <= 0 || entry instanceof T.MenuSeparator) {
                continue;
            }
            if (!first) {
                first = entry;
            }
            last = entry;
        }
        return (item === first ? 1 : 0) | (item === last ? 2 : 0);
    }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation {
                property: "scale"
                from: 0.8
                to: 1
                duration: M3.motionScale > 0 ? M3.durationMedium1 : 0
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingEmphasizedDecelerate
            }
            NumberAnimation {
                property: "opacity"
                from: 0
                to: 1
                duration: M3.motionScale > 0 ? M3.durationShort3 : 0
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingStandard
            }
        }
    }
    exit: Transition {
        ParallelAnimation {
            NumberAnimation {
                property: "scale"
                to: 0.8
                duration: M3.motionScale > 0 ? M3.durationShort3 : 0
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingEmphasizedAccelerate
            }
            NumberAnimation {
                property: "opacity"
                to: 0
                duration: M3.motionScale > 0 ? M3.durationShort3 : 0
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingEmphasizedAccelerate
            }
        }
    }

    background: Item {
        implicitWidth: 112

        Kirigami.ShadowedRectangle {
            visible: M3.classic
            anchors.fill: parent
            radius: M3.cornerMenu
            color: M3.surfaceContainerHigh
            shadow.yOffset: 3
            shadow.size: 14
            shadow.color: Qt.rgba(0, 0, 0, M3.dark ? 0.45 : 0.18)
        }

        Kirigami.ShadowedRectangle {
            visible: !M3.classic
            anchors.fill: parent
            radius: control.cornerRadius
            color: control.withIcons ? M3.surfaceContainerHigh : M3.surfaceContainer
            shadow.yOffset: 2
            shadow.size: 8
            shadow.color: Qt.rgba(0, 0, 0, M3.dark ? 0.4 : 0.16)
        }
    }
}
