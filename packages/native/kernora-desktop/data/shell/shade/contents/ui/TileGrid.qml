/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtCore
import QtQuick
import QtQml.Models
import "m3"

Item {
    id: grid

    required property var tiles
    required property var names
    property var icons: ({})
    property var categories: []
    property bool editing: false
    property bool googlebook: false
    property string category: "Tiles"
    property var history: []
    property string selected: ""
    property bool placing: false
    readonly property bool canUndo: history.length > 0

    onEditingChanged: {
        if (!editing) {
            history = [];
        }
        selected = "";
        placing = false;
    }

    property var defaultLayout: [
        ["internet", 2], ["bluetooth", 2], ["sound", 2], ["dark", 2], ["dnd", 2], ["night", 2],
        ["quickshare", 2], ["mic", 1], ["airplane", 1], ["awake", 1], ["screenshot", 1]
    ]
    readonly property real gap: 8
    readonly property real cell: (width - gap * 3) / 4
    readonly property real tileHeight: M3.classic ? 100 : 64
    readonly property var shown: {
        const list = [];
        for (let i = 0; i < layout.count; ++i) {
            list.push(layout.get(i).tileId);
        }
        return list;
    }
    readonly property var groups: {
        const known = [];
        const result = [];
        for (const group of categories) {
            const ids = group.tiles.filter(id => grid.tiles[id] !== undefined);
            known.push(...ids);
            if (ids.length > 0) {
                result.push({ name: group.name, icon: group.icon, tiles: ids });
            }
        }
        const rest = Object.keys(grid.tiles).filter(id => !known.includes(id));
        if (rest.length > 0) {
            result.push({ name: "", icon: "", tiles: rest });
        }
        return result;
    }

    implicitHeight: flow.implicitHeight + (editing ? 16 + spare.implicitHeight : 0)

    Settings {
        id: store
        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/kernora-quicksettingsrc"
        category: grid.category
        property string layout: ""
    }

    ListModel {
        id: layout
    }

    function load(): void {
        const rows = [];
        const seen = [];
        for (const entry of String(store.layout).split(",")) {
            const [id, span] = entry.split(":");
            if (grid.tiles[id] !== undefined && !seen.includes(id)) {
                seen.push(id);
                rows.push([id, span === "1" ? 1 : 2]);
            }
        }
        layout.clear();
        for (const [id, span] of (rows.length > 0 ? rows : grid.defaultLayout)) {
            if (grid.tiles[id] !== undefined) {
                layout.append({ tileId: id, span: span });
            }
        }
    }

    function remember(): void {
        grid.history = grid.history.concat([String(store.layout)]);
    }

    function undo(): void {
        if (grid.history.length === 0) {
            return;
        }
        const previous = grid.history[grid.history.length - 1];
        grid.history = grid.history.slice(0, -1);
        store.layout = previous;
        store.sync();
        load();
    }

    function save(): void {
        const entries = [];
        for (let i = 0; i < visual.items.count; ++i) {
            const item = visual.items.get(i).model;
            entries.push(item.tileId + ":" + item.span);
        }
        const next = entries.join(",");
        if (next !== String(store.layout)) {
            remember();
        }
        store.layout = next;
        store.sync();
        load();
    }

    function reset(): void {
        if (String(store.layout).length > 0) {
            remember();
        }
        store.layout = "";
        store.sync();
        selected = "";
        placing = false;
        load();
    }

    function indexOf(id: string): int {
        for (let i = 0; i < visual.items.count; ++i) {
            if (visual.items.get(i).model.tileId === id) {
                return i;
            }
        }
        return -1;
    }

    function resize(id: string): void {
        for (let i = 0; i < layout.count; ++i) {
            if (layout.get(i).tileId === id) {
                layout.setProperty(i, "span", layout.get(i).span === 1 ? 2 : 1);
            }
        }
        save();
    }

    function place(id: string, target: int): void {
        const from = indexOf(id);
        if (from >= 0 && target >= 0 && from !== target) {
            visual.items.move(from, target);
            save();
        }
        placing = false;
    }

    function removeSelected(): void {
        const index = indexOf(selected);
        if (index < 0) {
            return;
        }
        visual.items.remove(index);
        save();
        const next = Math.min(index, layout.count - 1);
        selected = next >= 0 ? layout.get(next).tileId : "";
        placing = false;
    }

    function add(id: string): void {
        layout.append({ tileId: id, span: 1 });
        save();
        selected = id;
    }

    Component.onCompleted: load()

    function neighbour(slot: Item, step: int): Item {
        const other = tileRepeater.itemAt(slot.visualIndex + step);
        return other && Math.abs(other.y - slot.y) < 1 ? other : null;
    }

    DelegateModel {
        id: visual
        model: layout

        delegate: DropArea {
            id: slot

            required property int index
            required property string tileId
            required property int span
            readonly property int visualIndex: DelegateModel.itemsIndex
            readonly property bool chosen: grid.editing && grid.selected === tileId

            width: M3.classic || span === 1 ? grid.cell : grid.cell * 2 + grid.gap
            height: grid.tileHeight

            readonly property real bounce: bounceSpring.value
            readonly property Item before: grid.neighbour(slot, -1)
            readonly property Item after: grid.neighbour(slot, 1)
            readonly property real growBefore: before ? bounce - before.bounce : 0
            readonly property real growAfter: after ? bounce - after.bounce : 0
            readonly property bool pushing: !grid.editing && tile.item !== null && tile.item.bounceOnPress && tile.item.pressing

            Behavior on width {
                enabled: grid.editing && M3.motionScale > 0
                NumberAnimation { duration: M3.durationMedium2; easing.type: Easing.Bezier; easing.bezierCurve: M3.easingEmphasizedDecelerate }
            }

            MSpring {
                id: bounceSpring
                dampingRatio: 1
                response: 2 * Math.PI / Math.sqrt(1500)
            }
            onPushingChanged: {
                if (pushing) {
                    settle.stop();
                    bounceSpring.animateTo(8);
                } else {
                    settle.waited = 0;
                    settle.start();
                }
            }
            Timer {
                id: settle
                property int waited: 0
                interval: 16
                repeat: true
                onTriggered: {
                    waited += interval;
                    if (bounceSpring.value >= 6 || waited >= 1000) {
                        stop();
                        bounceSpring.animateTo(0);
                    }
                }
            }

            onEntered: drag => {
                const from = drag.source.visualIndex;
                if (from !== slot.visualIndex) {
                    visual.items.move(from, slot.visualIndex);
                }
            }

            Item {
                id: content

                readonly property int visualIndex: slot.visualIndex
                width: slot.width
                height: slot.height
                anchors.horizontalCenter: slot.horizontalCenter
                anchors.verticalCenter: slot.verticalCenter

                Drag.active: dragger.active
                Drag.source: content
                Drag.hotSpot.x: width / 2
                Drag.hotSpot.y: height / 2

                states: State {
                    when: dragger.active
                    ParentChange { target: content; parent: grid }
                    AnchorChanges {
                        target: content
                        anchors.horizontalCenter: undefined
                        anchors.verticalCenter: undefined
                    }
                    PropertyChanges { content.z: 10; content.scale: 1.05 }
                }

                Loader {
                    id: tile
                    x: -slot.growBefore
                    width: parent.width + slot.growBefore + slot.growAfter
                    height: parent.height
                    sourceComponent: grid.tiles[slot.tileId]
                    enabled: !grid.editing
                    onLoaded: {
                        item.compact = Qt.binding(() => slot.span === 1);
                        item.editLook = Qt.binding(() => grid.editing);
                        if (grid.googlebook) {
                            item.googlebook = true;
                        }
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -4
                    radius: height / 2
                    color: "transparent"
                    border.width: 2
                    border.color: M3.primary
                    visible: slot.chosen && !M3.classic
                }

                MouseArea {
                    anchors.fill: parent
                    visible: grid.editing
                    cursorShape: dragger.active ? Qt.ClosedHandCursor : Qt.PointingHandCursor
                    onClicked: {
                        if (grid.placing && grid.selected !== slot.tileId) {
                            grid.place(grid.selected, slot.visualIndex);
                        } else if (grid.selected === slot.tileId) {
                            grid.placing = !grid.placing;
                        } else {
                            grid.selected = slot.tileId;
                            grid.placing = false;
                        }
                    }
                }

                DragHandler {
                    id: dragger
                    enabled: grid.editing
                    onActiveChanged: {
                        if (active) {
                            grid.selected = slot.tileId;
                            grid.placing = false;
                        } else {
                            grid.save();
                        }
                    }
                }

                Rectangle {
                    id: handle
                    visible: slot.chosen && !M3.classic && !dragger.active
                    x: parent.width - width / 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: 8
                    height: 16
                    radius: 4
                    color: M3.primary

                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -12
                        cursorShape: Qt.SizeHorCursor
                        property real startX: 0
                        onPressed: mouse => startX = mouse.x
                        onReleased: mouse => {
                            const moved = mouse.x - startX;
                            if (Math.abs(moved) < 4 || (moved > grid.cell / 3 && slot.span === 1) || (moved < -grid.cell / 3 && slot.span === 2)) {
                                grid.resize(slot.tileId);
                            }
                        }
                    }
                }
            }
        }
    }

    Flow {
        id: flow
        width: parent.width
        spacing: grid.gap

        move: Transition {
            NumberAnimation {
                properties: "x,y"
                duration: Math.max(1, Math.round(450 * M3.motionScale))
                easing.type: Easing.OutBack
                easing.overshoot: 0.8
            }
        }

        Repeater {
            id: tileRepeater
            model: visual
        }
    }

    Rectangle {
        id: spare
        visible: grid.editing
        anchors.top: flow.bottom
        anchors.topMargin: 16
        width: parent.width
        implicitHeight: spareColumn.implicitHeight + 16
        radius: 28
        color: M3.dark ? M3.surfaceContainerLow : M3.surfaceContainerLowest

        Column {
            id: spareColumn
            y: 8
            width: parent.width

            Repeater {
                model: grid.groups
                delegate: Column {
                    id: section
                    required property var modelData
                    required property int index
                    width: spareColumn.width
                    topPadding: 16
                    bottomPadding: 12

                    Rectangle {
                        visible: section.index > 0
                        x: 0
                        y: 0
                        width: parent.width
                        height: 1
                        color: M3.outlineVariant
                    }

                    Row {
                        x: 16
                        spacing: 8
                        height: 32
                        visible: section.modelData.name.length > 0
                        MIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            size: 20
                            source: section.modelData.icon
                            color: M3.surfaceContent
                        }
                        MText {
                            anchors.verticalCenter: parent.verticalCenter
                            role: "titleMedium"
                            font.weight: Font.DemiBold
                            color: M3.surfaceContent
                            text: section.modelData.name
                        }
                    }

                    Grid {
                        x: 8
                        columns: 4
                        rowSpacing: 8
                        topPadding: 12
                        width: parent.width - 16

                        Repeater {
                            model: section.modelData.tiles
                            delegate: Item {
                                id: offer
                                required property string modelData
                                readonly property bool added: grid.shown.includes(modelData)
                                width: (spareColumn.width - 16) / 4
                                height: circle.height + 8 + label.implicitHeight + 4

                                Rectangle {
                                    id: circle
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: 56
                                    height: 56
                                    radius: 28
                                    color: M3.dark ? M3.surfaceContainerHigh : M3.surfaceContainer
                                    opacity: offer.added ? 0.38 : 1

                                    MIcon {
                                        anchors.centerIn: parent
                                        size: 24
                                        source: grid.icons[offer.modelData] || "configure"
                                        color: M3.surfaceContent
                                    }
                                    MStateLayer {
                                        radius: circle.radius
                                        color: M3.surfaceContent
                                        hovered: offerMouse.containsMouse && !offer.added
                                        pressed: offerMouse.pressed && !offer.added
                                        pressPoint: Qt.point(offerMouse.mouseX, offerMouse.mouseY)
                                    }
                                }
                                Rectangle {
                                    visible: !offer.added
                                    x: circle.x + circle.width - width / 2 - 4
                                    y: circle.y - height / 2 + 4
                                    width: 24
                                    height: 24
                                    radius: 12
                                    color: M3.primary
                                    MIcon {
                                        anchors.centerIn: parent
                                        size: 16
                                        source: "list-add"
                                        color: M3.primaryContent
                                    }
                                }
                                MText {
                                    id: label
                                    anchors.top: circle.bottom
                                    anchors.topMargin: 8
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                    role: "bodySmall"
                                    color: M3.surfaceContent
                                    opacity: offer.added ? 0.38 : 1
                                    text: grid.names[offer.modelData] || offer.modelData
                                }
                                MouseArea {
                                    id: offerMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: !offer.added
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: grid.add(offer.modelData)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
