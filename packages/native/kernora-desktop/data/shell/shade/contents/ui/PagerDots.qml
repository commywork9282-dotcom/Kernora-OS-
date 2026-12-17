/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.kirigami as Kirigami
import "m3"

Row {
    id: dots

    property int pages: 1
    property int page: 0
    property real position: 0
    property bool arrows: !Kirigami.Settings.tabletMode

    readonly property int nearest: Math.max(0, Math.min(pages - 1, Math.round(position)))

    signal pageRequested(int page)

    spacing: 8
    height: 48
    visible: pages > 1

    component Arrow: Item {
        id: arrow
        property int step: 1
        property string text
        readonly property bool usable: dots.page + step >= 0 && dots.page + step < dots.pages

        function go(): void {
            if (usable) {
                dots.pageRequested(dots.page + step);
            }
        }

        width: 24
        height: 24
        anchors.verticalCenter: parent.verticalCenter
        visible: dots.arrows
        activeFocusOnTab: visible && usable
        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.onPressAction: go()
        Keys.onReturnPressed: go()
        Keys.onSpacePressed: go()

        PagerChevron {
            rotation: arrow.step < 0 ? 180 : 0
            color: M3.surfaceVariantContent
            opacity: arrow.usable ? 1 : 0.38
        }
        MStateLayer {
            radius: 0
            color: M3.surfaceContent
            hovered: pointer.containsMouse && arrow.usable
            pressed: pointer.pressed && arrow.usable
            focused: arrow.activeFocus
            pressPoint: Qt.point(pointer.mouseX, pointer.mouseY)
        }
        MouseArea {
            id: pointer
            anchors.fill: parent
            hoverEnabled: true
            enabled: arrow.usable
            cursorShape: Qt.PointingHandCursor
            onClicked: arrow.go()
        }
    }

    Arrow {
        step: -1
        text: i18nc("the previous page", "Previous")
    }
    Item {
        anchors.verticalCenter: parent.verticalCenter
        width: 12 + (dots.pages - 1) * 10
        height: 6

        Row {
            spacing: 4

            Repeater {
                model: dots.pages

                delegate: Rectangle {
                    required property int index
                    width: 6 + 6 * Math.max(0, 1 - Math.abs(index - dots.position))
                    height: 6
                    radius: 3
                    color: M3.withAlpha(M3.surfaceVariantContent, index === dots.nearest ? 1 : 0.5)
                    Behavior on color {
                        ColorAnimation {
                            duration: Math.round(180 * M3.motionScale)
                            easing.type: Easing.Bezier
                            easing.bezierCurve: [0.2, 0.1, 0.15, 1, 1, 1]
                        }
                    }
                }
            }
        }
        MouseArea {
            anchors.fill: parent
            anchors.margins: -12
            enabled: !dots.arrows
            onClicked: dots.pageRequested((dots.page + 1) % dots.pages)
        }
    }
    Arrow {
        text: i18nc("the next page", "Next")
    }
}
