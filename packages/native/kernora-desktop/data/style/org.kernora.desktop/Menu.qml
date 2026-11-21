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
    verticalPadding: M3.classic ? 12 : 4
    delegate: MenuItem {}
    transformOrigin: Item.TopLeft

    function visibleNeighbour(index: int, step: int): var {
        for (let i = index + step; i >= 0 && i < control.count; i += step) {
            const item = control.itemAt(i);
            if (item && item.visible && item.height > 0) {
                return item;
            }
        }
        return null;
    }

    function placeOf(item: Item, revision: int): int {
        for (let i = 0; i < control.count; ++i) {
            if (control.itemAt(i) !== item) {
                continue;
            }
            const before = visibleNeighbour(i, -1);
            const after = visibleNeighbour(i, 1);
            const first = !before || before instanceof T.MenuSeparator;
            const last = !after || after instanceof T.MenuSeparator;
            return first && last ? 0 : first ? 1 : last ? 3 : 2;
        }
        return 0;
    }

    readonly property var groups: {
        const revision = control.count + (control.contentItem ? control.contentItem.contentHeight : 0);
        const out = [];
        let y = 0;
        let start = -1;
        for (let i = 0; i < control.count && revision >= 0; ++i) {
            const item = control.itemAt(i);
            if (!item || !item.visible || item.height <= 0) {
                continue;
            }
            if (item instanceof T.MenuSeparator) {
                if (start >= 0) {
                    out.push({ y: start, height: y - start });
                }
                start = -1;
                y += item.height;
                continue;
            }
            if (start < 0) {
                start = y;
            }
            y += item.height;
        }
        if (start >= 0) {
            out.push({ y: start, height: y - start });
        }
        return out;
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

        Repeater {
            model: M3.classic ? [] : control.groups

            delegate: Kirigami.ShadowedRectangle {
                id: group
                required property var modelData
                required property int index
                readonly property int groupCount: control.groups.length
                readonly property real topCorner: groupCount === 1 || index === 0 ? 16 : 8
                readonly property real bottomCorner: groupCount === 1 || index === groupCount - 1 ? 16 : 8

                x: 0
                y: control.topPadding - (control.contentItem ? control.contentItem.contentY : 0) + modelData.y - 4
                width: parent.width
                height: modelData.height + 8
                color: M3.surfaceContainerLow
                corners.topLeftRadius: topCorner
                corners.topRightRadius: topCorner
                corners.bottomLeftRadius: bottomCorner
                corners.bottomRightRadius: bottomCorner
                shadow.yOffset: 2
                shadow.size: 8
                shadow.color: Qt.rgba(0, 0, 0, M3.dark ? 0.4 : 0.16)
            }
        }
    }
}
