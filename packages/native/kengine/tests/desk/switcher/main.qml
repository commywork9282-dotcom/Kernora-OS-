// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQml.Models
import org.kde.kwin as KWin

KWin.TabBoxSwitcher {
    id: tabBox

    Instantiator {
        active: tabBox.visible
        delegate: Window {
            flags: Qt.FramelessWindowHint | Qt.X11BypassWindowManagerHint
            x: tabBox.screenGeometry.x
            y: tabBox.screenGeometry.y + 10
            width: 150
            height: 50
            visible: true
            color: "#ffffff"

            Row {
                Repeater {
                    model: tabBox.model
                    delegate: Rectangle {
                        required property int index
                        required property string caption
                        required property string windowId

                        width: 50
                        height: 50
                        color: index !== tabBox.currentIndex ? "#808080" : caption === "Test" ? "#0000ff" : "#ff0000"

                        MouseArea {
                            anchors.fill: parent
                            onClicked: tabBox.model.activate(index)
                        }
                    }
                }
            }
        }
    }
}
