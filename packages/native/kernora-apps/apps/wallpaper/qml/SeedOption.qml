/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Shapes
import org.kernora.m3
import org.kernora.ui

QQC2.AbstractButton {
    id: option

    property var colours: ["#808080", "#808080", "#808080", "#808080"]
    property var swatch: null
    property bool selected: false
    property bool editable: false
    property color ring: M3.primary
    property color badgeEdge: M3.surfaceBright
    property color badge: M3.dark ? M3.primaryContainer : M3.primary
    property string name
    property real growStart: 0
    property real growEnd: 0

    implicitWidth: 54
    implicitHeight: 54
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.RadioButton
    Accessible.name: name
    Accessible.checkable: true
    Accessible.checked: selected

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }

    background: Item {
        Item {
            id: shape
            x: -option.growStart
            width: option.width + option.growStart + option.growEnd
            height: option.height

            Rectangle {
                anchors.fill: parent
                visible: option.selected
                radius: 18
                color: "transparent"
                border.width: 3
                border.color: option.ring
                antialiasing: true
            }

            RoundedClip {
                id: pie
                anchors.fill: parent
                anchors.margins: 7
                radius: option.selected ? 12 : Math.min(width, height) / 2

                Item {
                    anchors.fill: parent
                    visible: !option.swatch

                    Rectangle {
                        width: Math.ceil(pie.width / 2)
                        height: pie.height / 2
                        color: option.colours[0]
                    }
                    Rectangle {
                        x: pie.width / 2
                        width: Math.ceil(pie.width / 2)
                        height: pie.height / 2
                        color: option.colours[1]
                    }
                    Rectangle {
                        y: pie.height / 2
                        width: Math.ceil(pie.width / 2)
                        height: pie.height / 2
                        color: option.colours[2]
                    }
                    Rectangle {
                        x: pie.width / 2
                        y: pie.height / 2
                        width: Math.ceil(pie.width / 2)
                        height: pie.height / 2
                        color: option.colours[3]
                    }
                }
                Canvas {
                    id: blend
                    anchors.fill: parent
                    visible: !!option.swatch

                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                    Connections {
                        target: option
                        function onSwatchChanged(): void {
                            blend.requestPaint();
                        }
                    }

                    function channels(value: color): var {
                        return [value.r, value.g, value.b];
                    }

                    function smooth(value: real): real {
                        const t = Math.max(0, Math.min(1, value));
                        return t * t * (3 - 2 * t);
                    }

                    onPaint: {
                        const context = getContext("2d");
                        const w = Math.round(width);
                        const h = Math.round(height);
                        if (!option.swatch || w <= 0 || h <= 0) {
                            context.clearRect(0, 0, width, height);
                            return;
                        }
                        const back = channels(Qt.tint(option.swatch.background, "transparent"));
                        const square = channels(Qt.tint(option.swatch.middle, "transparent"));
                        const circle = channels(Qt.tint(option.swatch.top, "transparent"));
                        const image = context.createImageData(w, h);
                        const blur = h * 0.5;
                        const boxX = w * 0.5;
                        const boxY = h * 0.5;
                        const radius = h * 0.42;
                        for (let py = 0; py < h; ++py) {
                            for (let px = 0; px < w; ++px) {
                                const x = px + 0.5;
                                const y = py + 0.5;
                                const dx = Math.abs(x) - boxX;
                                const dy = Math.abs(y) - boxY;
                                const box = Math.hypot(Math.max(dx, 0), Math.max(dy, 0)) + Math.min(Math.max(dx, dy), 0) - blur / 2;
                                let colour = back.slice();
                                if (box < 0) {
                                    const weight = smooth(Math.min(-box / blur, 1));
                                    colour = colour.map((value, i) => value + (square[i] - value) * weight);
                                }
                                const ring = Math.hypot(x - w * 0.58, y - h * 0.58) - radius - blur / 2;
                                if (ring < 0) {
                                    const weight = smooth(Math.min(-ring / blur, 1) * 0.9);
                                    colour = colour.map((value, i) => value + (circle[i] - value) * weight);
                                }
                                const at = (py * w + px) * 4;
                                image.data[at] = Math.round(colour[0] * 255);
                                image.data[at + 1] = Math.round(colour[1] * 255);
                                image.data[at + 2] = Math.round(colour[2] * 255);
                                image.data[at + 3] = 255;
                            }
                        }
                        context.drawImage(image, 0, 0, width, height);
                    }
                }
                Rectangle {
                    anchors.fill: parent
                    visible: option.visualFocus
                    color: M3.withAlpha(M3.surfaceContent, 0.1)
                }
            }

            Item {
                visible: option.editable
                x: shape.width - 33
                y: -15
                width: 48
                height: 48

                Rectangle {
                    anchors.centerIn: parent
                    width: 36
                    height: 36
                    radius: 18
                    color: option.badgeEdge
                }
                Rectangle {
                    anchors.centerIn: parent
                    width: 28
                    height: 28
                    radius: 14
                    color: option.badge
                }
                Shape {
                    anchors.fill: parent
                    preferredRendererType: Shape.CurveRenderer

                    ShapePath {
                        fillColor: "white"
                        strokeColor: "transparent"
                        PathSvg {
                            path: "M17,31V27.813L27.375,17.438C27.528,17.285 27.694,17.174 27.875,17.104C28.056,17.035 28.243,17 28.438,17C28.632,17 28.819,17.035 29,17.104C29.181,17.174 29.347,17.285 29.5,17.438L30.563,18.5C30.715,18.653 30.826,18.819 30.896,19C30.965,19.181 31,19.368 31,19.563C31,19.757 30.965,19.944 30.896,20.125C30.826,20.306 30.715,20.472 30.563,20.625L20.188,31H17ZM28.438,20.625L29.5,19.563L28.438,18.5L27.375,19.563L28.438,20.625Z"
                        }
                    }
                }
            }
        }
    }
    contentItem: Item {}
}
