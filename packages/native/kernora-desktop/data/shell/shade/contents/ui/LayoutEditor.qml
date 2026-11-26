/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import "m3"

Item {
    id: editor

    property var order: []
    property var views: ({})
    property real tileHeight: 64
    property real gap: 8
    property string dragged: ""
    property real grab: 0
    property Item dragLayer: editor
    property bool settling: false

    signal reordered(var order)

    implicitHeight: column.implicitHeight

    onOrderChanged: rebuild()
    onViewsChanged: rebuild()
    Component.onCompleted: rebuild()

    ListModel {
        id: parts
    }

    function current(): var {
        const list = [];
        for (let i = 0; i < parts.count; ++i) {
            list.push(parts.get(i).part);
        }
        return list;
    }

    function rebuild(): void {
        if (dragged.length > 0 || settling) {
            return;
        }
        const wanted = order.filter(part => views[part] !== undefined || part === "tiles" || part === "media");
        if (JSON.stringify(wanted) === JSON.stringify(current())) {
            return;
        }
        parts.clear();
        for (const part of wanted) {
            parts.append({ part: part });
        }
    }

    function viewFor(part: string): Component {
        if (views[part] !== undefined) {
            return views[part];
        }
        return part === "tiles" ? tilesPreview : part === "media" ? mediaPreview : null;
    }

    function entryFor(part: string): Item {
        for (let i = 0; i < repeater.count; ++i) {
            const entry = repeater.itemAt(i);
            if (entry && entry.part === part) {
                return entry;
            }
        }
        return null;
    }

    function restingY(index: int): real {
        let y = 0;
        for (let i = 0; i < index; ++i) {
            const entry = entryFor(parts.get(i).part);
            y += (entry ? entry.height : 0) + column.spacing;
        }
        return y;
    }

    function startDrag(part: string, pointerY: real): void {
        const entry = entryFor(part);
        if (!entry || dragged.length > 0) {
            return;
        }
        settle.stop();
        shadow.part = part;
        shadow.height = entry.height;
        shadow.x = editor.mapToItem(dragLayer, 0, 0).x;
        shadow.y = editor.mapToItem(dragLayer, 0, entry.y).y;
        grab = pointerY - entry.y;
        dragged = part;
    }

    function moveDrag(pointerY: real): void {
        if (dragged.length === 0) {
            return;
        }
        shadow.y = editor.mapToItem(dragLayer, 0, pointerY - grab).y;
        const middle = pointerY - grab + shadow.blockHeight / 2;
        let from = -1;
        let to = -1;
        for (let i = 0; i < parts.count; ++i) {
            const part = parts.get(i).part;
            if (part === dragged) {
                from = i;
            }
            const entry = entryFor(part);
            const top = restingY(i);
            if (entry && middle >= top && middle < top + entry.height + column.spacing) {
                to = i;
            }
        }
        if (from >= 0 && to >= 0 && from !== to) {
            parts.move(from, to, 1);
        }
    }

    function endDrag(): void {
        if (dragged.length === 0) {
            return;
        }
        let index = 0;
        for (let i = 0; i < parts.count; ++i) {
            if (parts.get(i).part === dragged) {
                index = i;
            }
        }
        settling = true;
        settle.to = editor.mapToItem(dragLayer, 0, restingY(index)).y;
        dragged = "";
        settle.restart();
        const shown = current();
        const full = [];
        let next = 0;
        for (const part of order) {
            full.push(shown.includes(part) ? shown[next++] : part);
        }
        reordered(full);
    }

    NumberAnimation {
        id: settle
        target: shadow
        property: "y"
        duration: Math.max(1, Math.round(M3.durationMedium2 * M3.motionScale))
        easing.type: Easing.Bezier
        easing.bezierCurve: M3.easingEmphasizedDecelerate
        onStopped: editor.settling = false
    }

    component Fade: NumberAnimation {
        duration: M3.durationMedium2
        easing.type: Easing.Bezier
        easing.bezierCurve: M3.easingStandard
    }

    component Handle: Rectangle {
        width: 40
        height: 16
        radius: 8
        color: M3.primary

        MIcon {
            anchors.centerIn: parent
            size: 16
            source: "drag-handle"
            color: M3.primaryContent
        }
    }

    component Block: Rectangle {
        id: block

        property Component view
        property real fill: 0.15
        property real borderAlpha: 1
        property real contentAlpha: 1

        width: parent ? parent.width : 0
        height: body.height + 16
        radius: 28
        color: M3.withAlpha(M3.primary, fill)
        border.width: 2
        border.color: M3.withAlpha(M3.primary, borderAlpha)

        Loader {
            id: body
            x: 8
            y: 8
            width: block.width - 16
            sourceComponent: block.view
            opacity: block.contentAlpha
        }
    }

    Column {
        id: column
        width: parent.width
        spacing: 8

        move: Transition {
            NumberAnimation {
                properties: "y"
                duration: Math.max(1, Math.round(450 * M3.motionScale))
                easing.type: Easing.OutBack
                easing.overshoot: 0.8
            }
        }

        Repeater {
            id: repeater
            model: parts

            delegate: Item {
                id: entry

                required property string part
                readonly property bool lifted: editor.dragged === part

                width: column.width
                height: block.height + 8

                Block {
                    id: block
                    view: editor.viewFor(entry.part)
                    borderAlpha: entry.lifted ? 0 : 1
                    contentAlpha: entry.lifted ? 0 : 1

                    Behavior on borderAlpha { Fade {} }
                    Behavior on contentAlpha { Fade {} }

                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        preventStealing: editor.dragged === entry.part
                        pressAndHoldInterval: 400
                        cursorShape: editor.dragged === entry.part ? Qt.ClosedHandCursor : Qt.ArrowCursor
                        onPressAndHold: mouse => editor.startDrag(entry.part, mapToItem(editor, mouse.x, mouse.y).y)
                        onPositionChanged: mouse => editor.moveDrag(mapToItem(editor, mouse.x, mouse.y).y)
                        onReleased: editor.endDrag()
                        onCanceled: editor.endDrag()
                    }
                }

                Handle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: block.height - height / 2
                    opacity: editor.dragged.length === 0 ? 1 : 0
                    Accessible.role: Accessible.Button
                    Accessible.name: i18n("Move")

                    Behavior on opacity { Fade {} }

                    MouseArea {
                        property real startY: 0

                        anchors.fill: parent
                        anchors.margins: -12
                        preventStealing: true
                        cursorShape: editor.dragged === entry.part ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                        onPressed: mouse => startY = mapToItem(editor, mouse.x, mouse.y).y
                        onPositionChanged: mouse => {
                            const pointer = mapToItem(editor, mouse.x, mouse.y).y;
                            if (editor.dragged.length === 0 && Math.abs(pointer - startY) >= 6) {
                                editor.startDrag(entry.part, startY);
                            }
                            editor.moveDrag(pointer);
                        }
                        onReleased: editor.endDrag()
                        onCanceled: editor.endDrag()
                    }
                }
            }
        }
    }

    Item {
        id: shadow

        property string part: ""
        readonly property real blockHeight: shadowBlock.height

        parent: editor.dragLayer
        z: 10
        width: editor.width
        opacity: editor.dragged.length > 0 ? 1 : 0
        visible: opacity > 0.01

        Behavior on opacity { Fade {} }

        Block {
            id: shadowBlock
            view: shadow.part.length > 0 ? editor.viewFor(shadow.part) : null
            fill: 0.5
        }
        Handle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: shadowBlock.height - height / 2
        }
    }

    Component {
        id: tilesPreview

        Column {
            id: preview
            spacing: editor.gap

            readonly property real wide: (width - editor.gap) / 2
            readonly property real narrow: (width - editor.gap * 3) / 4

            Repeater {
                model: [2, 2, 4, 4]

                delegate: Row {
                    id: previewRow
                    required property int modelData
                    spacing: editor.gap

                    Repeater {
                        model: previewRow.modelData

                        delegate: Rectangle {
                            width: previewRow.modelData === 2 ? preview.wide : preview.narrow
                            height: editor.tileHeight
                            radius: height / 2
                            color: M3.withAlpha(M3.secondary, 0.3)
                        }
                    }
                }
            }
        }
    }

    Component {
        id: mediaPreview

        Rectangle {
            height: 72
            radius: 24
            color: M3.primaryContainer

            MText {
                anchors.left: parent.left
                anchors.leftMargin: 16
                anchors.right: play.left
                anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                role: "titleMedium"
                color: M3.primaryContainerContent
                text: i18n("Media player")
            }

            Rectangle {
                id: play
                anchors.right: parent.right
                anchors.rightMargin: 32
                anchors.verticalCenter: parent.verticalCenter
                width: 72
                height: 48
                radius: 16
                color: M3.primary

                MIcon {
                    anchors.centerIn: parent
                    size: 24
                    source: "media-playback-start"
                    color: M3.primaryContent
                }
            }
        }
    }
}
