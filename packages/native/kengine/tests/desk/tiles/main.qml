// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kwin as KWinComponents

Rectangle {
    id: page

    required property QtObject effect
    required property QtObject targetScreen
    readonly property QtObject manager: KWinComponents.Workspace.tilingForScreen(targetScreen.name)
    property bool leaving: false

    focus: true
    color: manager === KWinComponents.Workspace.tilingForScreen(targetScreen) ? leaving ? "#808080" : "#0000ff" : "#ff0000"
    Component.onCompleted: forceActiveFocus()
    Keys.onEscapePressed: {
        leaving = true;
        effect.deactivate(effect.animationDuration);
    }
    Keys.onPressed: event => {
        const tiles = manager.rootTile.tiles;
        if (event.key === Qt.Key_S) {
            tiles[1].split(KWinComponents.Tile.Horizontal);
        } else if (event.key === Qt.Key_P) {
            manager.rootTile.padding = 20;
        } else if (event.key === Qt.Key_G) {
            tiles[0].resizeByPixels(40, Qt.RightEdge);
        } else if (event.key === Qt.Key_R) {
            tiles[2].remove();
        }
    }

    Rectangle {
        x: 350
        y: 250
        z: 1
        width: 40
        height: 40
        color: drag.active ? "#ff00ff" : "#00ff00"

        DragHandler {
            id: drag

            dragThreshold: 0
            target: null
        }
        Rectangle {
            width: 10
            height: 10
            color: usual.active ? "#ff00ff" : "#000000"
        }
        Rectangle {
            x: 30
            width: 10
            height: 10
            color: hover.hovered ? "#00ffff" : "#000000"
        }
        HoverHandler {
            id: hover
        }
        DragHandler {
            id: usual

            grabPermissions: PointerHandler.CanTakeOverFromAnything
            target: null
        }
    }

    Repeater {
        model: page.manager.model
        delegate: Rectangle {
            required property QtObject tile

            x: tile.absoluteGeometryInScreen.x + 10
            y: tile.absoluteGeometryInScreen.y + 10
            width: tile.absoluteGeometryInScreen.width - 20
            height: tile.absoluteGeometryInScreen.height - 20
            color: tile.windows.length > 0 ? "#ffff00" : "#ffffff"
        }
    }
}
