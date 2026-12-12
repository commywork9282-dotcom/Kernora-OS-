/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

T.Popup {
    id: root

    property var items: []

    function openAt(item: Item, x: real, y: real): void {
        const point = item.mapToItem(parent, x, y);
        root.x = Math.min(point.x, parent.width - implicitWidth - 8);
        root.y = Math.min(point.y, parent.height - implicitHeight - 8);
        open();
    }

    padding: 0
    topPadding: M3.classic ? 12 : 8
    bottomPadding: M3.classic ? 12 : 8
    readonly property real widestRow: {
        let widest = 0;
        for (const row of list.children) {
            widest = Math.max(widest, row.implicitWidth || 0);
        }
        return widest;
    }

    implicitWidth: M3.classic ? Math.max(200, widestRow) : Math.min(280, Math.max(196, widestRow))
    implicitHeight: list.implicitHeight + topPadding + bottomPadding
    modal: false
    focus: true
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutside

    background: Kirigami.ShadowedRectangle {
        radius: M3.classic ? M3.cornerMenu : 28
        color: M3.surfaceContainerHigh
        readonly property var shadowSpec: M3.elevationOf("menu")
        shadow.xOffset: 0
        shadow.yOffset: M3.classic ? shadowSpec.offset : 2
        shadow.size: M3.classic ? shadowSpec.blur : 8
        shadow.color: Qt.rgba(0, 0, 0, M3.classic ? shadowSpec.opacity : M3.dark ? 0.4 : 0.16)
    }

    enter: Transition {
        NumberAnimation {
            property: "scale"
            from: 0.8
            to: 1
            duration: M3.durationMedium1
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingEmphasizedDecelerate
        }
        NumberAnimation {
            property: "opacity"
            from: 0
            to: 1
            duration: M3.durationShort4
        }
    }
    exit: Transition {
        NumberAnimation {
            property: "opacity"
            to: 0
            duration: M3.durationShort3
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingEmphasizedAccelerate
        }
        NumberAnimation {
            property: "scale"
            to: M3.classic ? 1 : 0.8
            duration: M3.durationShort3
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingEmphasizedAccelerate
        }
    }
    transformOrigin: T.Popup.TopLeft

    contentItem: Column {
        id: list

        Repeater {
            model: root.items

            delegate: Item {
                id: row

                required property var modelData
                required property int index
                readonly property int count: root.items.length
                readonly property real topShape: index === 0 ? 28 - root.topPadding : 0
                readonly property real bottomShape: index === count - 1 ? 28 - root.bottomPadding : 0

                width: root.width
                implicitWidth: M3.classic ? 6 + 12 + 18 + 12 + label.implicitWidth + 24 + 6 : 8 + 24 + 8 + label.implicitWidth + 12
                height: M3.classic ? 36 : 48

                Rectangle {
                    id: pill
                    anchors.fill: parent
                    radius: 0
                    topLeftRadius: M3.classic ? 0 : row.topShape
                    topRightRadius: M3.classic ? 0 : row.topShape
                    bottomLeftRadius: M3.classic ? 0 : row.bottomShape
                    bottomRightRadius: M3.classic ? 0 : row.bottomShape
                    color: M3.classic && mouse.containsMouse ? M3.secondaryContainer : M3.withAlpha(M3.secondaryContainer, 0)

                    Behavior on color {
                        ColorAnimation {
                            duration: M3.durationShort3
                            easing.type: Easing.Bezier
                            easing.bezierCurve: M3.easingStandard
                        }
                    }

                    MStateLayer {
                        radius: pill.radius
                        topLeftRadius: pill.topLeftRadius
                        topRightRadius: pill.topRightRadius
                        bottomLeftRadius: pill.bottomLeftRadius
                        bottomRightRadius: pill.bottomRightRadius
                        color: M3.classic ? M3.secondaryContainerContent : M3.surfaceContent
                        hovered: !M3.classic && mouse.containsMouse
                        pressed: mouse.pressed
                        pressPoint: Qt.point(mouse.mouseX - pill.x, mouse.mouseY)
                    }
                }

                MIcon {
                    id: glyph
                    x: M3.classic ? 6 + 12 : 8
                    anchors.verticalCenter: parent.verticalCenter
                    size: M3.classic ? 18 : 24
                    source: row.modelData.icon
                    color: M3.classic && mouse.containsMouse ? M3.secondaryContainerContent : M3.surfaceVariantContent
                }
                MText {
                    id: label
                    anchors.left: glyph.right
                    anchors.leftMargin: M3.classic ? 12 : 8
                    anchors.verticalCenter: parent.verticalCenter
                    role: M3.classic ? "bodyMedium" : "bodyLarge"
                    text: row.modelData.text
                    color: M3.classic && mouse.containsMouse ? M3.secondaryContainerContent : M3.surfaceContent
                }

                MouseArea {
                    id: mouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        root.close();
                        row.modelData.action();
                    }
                }
            }
        }
    }
}
