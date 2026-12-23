// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kwin as KWinComponents
import org.kde.kwin.private.effects
import org.kde.KWin.Effect.WindowView

Item {
    id: container

    readonly property QtObject effect: KWinComponents.SceneView.effect
    readonly property QtObject target: KWinComponents.SceneView.screen
    property bool organized: true

    function stop() {
        organized = false;
    }

    focus: true
    Component.onCompleted: forceActiveFocus()
    Keys.onEscapePressed: effect.deactivate(effect.animationDuration)
    Keys.onPressed: event => {
        if (event.text === "x") {
            effect.searchText = "no such window";
        }
    }

    Rectangle {
        anchors.fill: parent
        color: {
            if (!container.organized) {
                return "#ffffff";
            }
            switch (container.effect.mode) {
            case WindowView.ModeCurrentDesktop:
                return "#0000ff";
            case WindowView.ModeAllDesktops:
                return "#ffff00";
            case WindowView.ModeWindowGroup:
                return "#808080";
            default:
                return "#ff0000";
            }
        }

        TapHandler {
            onTapped: container.effect.deactivate(container.effect.animationDuration)
        }
    }

    Rectangle {
        x: 380
        width: 20
        height: 20
        color: Window.active ? "#00ff00" : "#ff0000"
    }

    ExpoLayout {
        id: heap

        anchors.fill: parent
        placementMode: width >= height ? ExpoLayout.Rows : ExpoLayout.Columns

        Repeater {
            model: KWinComponents.WindowFilterModel {
                desktop: container.effect.mode === WindowView.ModeCurrentDesktop ? KWinComponents.Workspace.currentDesktop : undefined
                screenName: container.target.name
                filter: container.effect.searchText
                minimizedWindows: !container.effect.ignoreMinimized
                windowModel: KWinComponents.WindowModel {}
                windowType: ~KWinComponents.WindowFilterModel.Dock & ~KWinComponents.WindowFilterModel.Desktop
            }
            delegate: ExpoCell {
                id: cell

                required property QtObject window

                layout: heap
                shouldLayout: !container.effect.selectedIds.length || container.effect.selectedIds.indexOf(window.internalId) !== -1
                naturalX: window.x - window.output.geometry.x
                naturalY: window.y - window.output.geometry.y
                naturalWidth: window.width
                naturalHeight: window.height
                persistentKey: window.internalId
                partialActivationFactor: container.organized && heap.ready ? 1 : 0
                contentItem: KWinComponents.WindowThumbnail {
                    parent: container
                    visible: cell.shouldLayout
                    wId: cell.window.internalId
                }
            }
        }
    }
}
