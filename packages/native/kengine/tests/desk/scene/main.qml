// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kwin as KWinComponents

KWinComponents.SceneEffect {
    id: effect

    delegate: Rectangle {
        id: scene

        readonly property QtObject target: KWinComponents.SceneView.screen
        property int steps: 0

        focus: true
        color: target.geometry.width === width && target.geometry.height === height ? "#0000ff" : "#ff0000"
        Component.onCompleted: forceActiveFocus()
        Keys.onRightPressed: steps += 1
        Keys.onEscapePressed: effect.visible = false
        Keys.onReturnPressed: {
            const other = KWinComponents.Workspace.stackingOrder.find(window => window.normalWindow && !window.active);
            KWinComponents.Workspace.activeWindow = other;
            effect.visible = KWinComponents.Workspace.activeWindow !== other;
        }

        Rectangle {
            x: 350
            width: 50
            height: 50
            color: ["#000000", "#ffffff", "#ffff00"][scene.steps] ?? "#ff0000"
        }

        Row {
            Repeater {
                model: KWinComponents.WindowFilterModel {
                    desktop: KWinComponents.Workspace.currentDesktop
                    screenName: scene.target.name
                    windowModel: KWinComponents.WindowModel {}
                    windowType: ~KWinComponents.WindowFilterModel.Dock & ~KWinComponents.WindowFilterModel.Desktop
                }
                delegate: KWinComponents.WindowThumbnail {
                    required property QtObject window

                    width: 100
                    height: 50
                    client: window
                }
            }
        }
    }

    KWinComponents.ShortcutHandler {
        name: "Test Scene"
        text: "Test Scene"
        sequence: "Meta+W"
        onActivated: effect.visible = !effect.visible
    }
}
