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
    property var symbols: ({})
    property var categories: []
    property bool editing: false
    property bool googlebook: false
    property string category: "Tiles"
    property string legacyCategory: ""
    property bool idle: false
    property var entries: []
    property var history: []
    property string selected: ""
    property bool placing: false
    property string dragged: ""
    property string adding: ""
    property point addPoint
    property point dragPoint
    property Item dragLayer: grid
    readonly property color liftBase: Qt.tint(googlebook ? M3.surfaceContainerHigh : M3.surfaceContainer, M3.withAlpha(M3.primary, 0.15))
    property real placedAt: 0
    readonly property bool canUndo: history.length > 0

    readonly property real boxHeight: flow.implicitHeight + inset * 2 + gap
    readonly property real boxStart: tileHeight + inset * 2 + gap

    signal resetRequested()
    signal scrollToTopRequested()

    onBoxHeightChanged: {
        if (editing && !idle) {
            boxSpring.animateTo(boxHeight);
        } else {
            boxSpring.jumpTo(boxHeight);
        }
    }
    onIdleChanged: {
        if (!idle && editing) {
            boxSpring.jumpTo(Math.min(boxHeight, boxStart));
            boxSpring.animateTo(boxHeight, 0);
            firstRows.jumpTo(0);
            firstRows.animateTo(1, 0);
        }
    }
    onEditingChanged: {
        if (!editing) {
            history = [];
        }
        selected = "";
        placing = false;
        dragged = "";
        autoSelect.restart();
    }
    onSelectedChanged: autoSelect.restart()
    onShownChanged: autoSelect.restart()
    onDraggedChanged: autoSelect.restart()

    property var defaultLayout: [
        ["internet", 2], ["bluetooth", 2], ["sound", 2], ["dark", 2], ["dnd", 2], ["night", 2],
        ["quickshare", 2], ["mic", 1], ["airplane", 1], ["awake", 1], ["screenshot", 1]
    ]
    property real gap: 8
    readonly property real inset: 10
    readonly property real editTop: 26
    readonly property real cell: (flow.width - gap * 3) / 4
    readonly property real wide: M3.scale >= 1.8 && !M3.classic ? cell * 4 + gap * 3 : cell * 2 + gap
    readonly property real tileHeight: M3.classic ? 100 : 72
    readonly property real offerHeight: M3.classic ? 56 : tileHeight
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
            if (!M3.classic) {
                ids.sort((a, b) => String(grid.names[a]).localeCompare(String(grid.names[b])));
            }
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

    implicitHeight: editing ? spareBox.y + spareBox.height : flow.implicitHeight

    Settings {
        id: store
        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/kernora-quicksettingsrc"
        category: grid.category
        property string layout: ""
    }

    Settings {
        id: legacy
        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/kernora-quicksettingsrc"
        category: grid.legacyCategory.length > 0 ? grid.legacyCategory : grid.category
        property string layout: ""
    }

    ListModel {
        id: layout
        onCountChanged: Qt.callLater(grid.publish)
        onDataChanged: Qt.callLater(grid.publish)
        onRowsMoved: Qt.callLater(grid.publish)
    }

    function publish(): void {
        const rows = [];
        for (let i = 0; i < layout.count; ++i) {
            const item = layout.get(i);
            rows.push({ id: item.tileId, span: item.span });
        }
        if (JSON.stringify(rows) !== JSON.stringify(grid.entries)) {
            grid.entries = rows;
        }
    }

    function parse(saved: string): var {
        const rows = [];
        const seen = [];
        for (const entry of saved.split(",")) {
            const [id, span] = entry.split(":");
            if (grid.tiles[id] !== undefined && !seen.includes(id)) {
                seen.push(id);
                rows.push([id, span === "1" ? 1 : 2]);
            }
        }
        return rows;
    }

    Timer {
        id: autoSelect
        interval: 100
        onTriggered: {
            if (!grid.editing || grid.dragged.length > 0 || layout.count === 0 || grid.indexOf(grid.selected) >= 0) {
                return;
            }
            grid.selected = layout.get(0).tileId;
        }
    }

    function load(): void {
        let rows = parse(String(store.layout));
        if (rows.length === 0 && grid.legacyCategory.length > 0) {
            rows = parse(String(legacy.layout));
            if (rows.length > 0) {
                rows = rows.concat(grid.defaultLayout.filter(([id]) => !rows.some(row => row[0] === id)));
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
        placing = false;
        load();
    }

    function save(): void {
        const entries = [];
        for (let i = 0; i < layout.count; ++i) {
            const item = layout.get(i);
            entries.push(item.tileId + ":" + item.span);
        }
        const next = entries.join(",");
        if (next !== String(store.layout)) {
            remember();
        }
        store.layout = next;
        store.sync();
    }

    function reset(): void {
        if (String(store.layout).length > 0) {
            remember();
        }
        store.layout = grid.legacyCategory.length > 0 ? grid.defaultLayout.map(([id, span]) => id + ":" + span).join(",") : "";
        store.sync();
        selected = "";
        placing = false;
        load();
    }

    function indexOf(id: string): int {
        for (let i = 0; i < layout.count; ++i) {
            if (layout.get(i).tileId === id) {
                return i;
            }
        }
        return -1;
    }

    function setSpan(id: string, span: int): void {
        const index = indexOf(id);
        if (index >= 0 && layout.get(index).span !== span) {
            layout.setProperty(index, "span", span);
        }
    }

    function resize(id: string): void {
        const index = indexOf(id);
        if (index >= 0) {
            layout.setProperty(index, "span", layout.get(index).span === 1 ? 2 : 1);
            save();
        }
    }

    function move(id: string, target: int): void {
        const from = indexOf(id);
        const to = Math.max(0, Math.min(layout.count - 1, target));
        if (from >= 0 && from !== to) {
            layout.move(from, to, 1);
        }
    }

    function hover(id: string, target: int): void {
        if (indexOf(id) < 0) {
            layout.insert(Math.max(0, Math.min(layout.count, target)), { tileId: id, span: 1 });
        } else {
            move(id, target);
        }
    }

    function startAdd(id: string, scenePoint: point): void {
        if (indexOf(id) >= 0) {
            return;
        }
        selected = id;
        placing = false;
        dragged = id;
        addPoint = scenePoint;
        dragPoint = scenePoint;
        adding = id;
        placeGhost();
        scrollToTopRequested();
    }

    function placeGhost(): void {
        if (adding.length === 0) {
            return;
        }
        const point = grid.mapFromItem(null, addPoint.x, addPoint.y);
        const onLayer = grid.dragLayer.mapFromItem(null, addPoint.x, addPoint.y);
        ghost.x = onLayer.x - ghost.width / 2;
        ghost.y = onLayer.y - ghost.height / 2;
        const inside = point.x >= currentBox.x && point.x <= currentBox.x + currentBox.width
            && point.y >= currentBox.y && point.y <= currentBox.y + currentBox.height;
        const index = indexOf(adding);
        if (!inside && index >= 0) {
            layout.remove(index);
        } else if (inside && index < 0) {
            layout.append({ tileId: adding, span: 1 });
        }
    }

    function finishAdd(): void {
        if (adding.length === 0) {
            return;
        }
        const id = adding;
        adding = "";
        dragged = "";
        if (indexOf(id) >= 0) {
            save();
            selected = id;
        }
    }

    function place(id: string, target: int): void {
        move(id, target);
        save();
        placing = false;
        placedAt = Date.now();
    }

    function placeBefore(id: string, before: int): void {
        place(id, before > indexOf(id) ? before - 1 : before);
    }

    function tap(id: string): void {
        if (placing && selected === id) {
            placing = false;
            placedAt = Date.now();
        } else if (placing) {
            place(selected, indexOf(id));
        } else {
            selected = id;
        }
    }

    function enterPlacement(id: string): void {
        selected = id;
        placing = true;
    }

    function removeSelected(): void {
        const index = indexOf(selected);
        if (index < 0) {
            return;
        }
        selected = index + 1 < layout.count ? layout.get(index + 1).tileId : index > 0 ? layout.get(index - 1).tileId : "";
        placing = false;
        layout.remove(index);
        save();
    }

    function removeTile(id: string): void {
        const index = indexOf(id);
        if (index >= 0) {
            layout.remove(index);
            save();
        }
    }

    function add(id: string): void {
        if (indexOf(id) >= 0) {
            return;
        }
        layout.append({ tileId: id, span: 1 });
        save();
        selected = id;
    }

    function slotBefore(x: real, y: real): int {
        for (let i = 0; i < tileRepeater.count; ++i) {
            const item = tileRepeater.itemAt(i);
            if (!item) {
                continue;
            }
            const above = y < item.y - grid.gap / 2;
            const sameRow = y >= item.y - grid.gap / 2 && y < item.y + item.height + grid.gap / 2;
            if (above || (sameRow && x < item.x + item.width / 2)) {
                return i;
            }
        }
        return layout.count;
    }

    Component.onCompleted: load()

    function neighbour(slot: Item, step: int): Item {
        const other = tileRepeater.itemAt(slot.visualIndex + step);
        return other && Math.abs(other.y - slot.y) < 1 ? other : null;
    }

    component Fade: NumberAnimation {
        duration: M3.durationMedium2
        easing.type: Easing.Bezier
        easing.bezierCurve: M3.easingStandard
    }

    Rectangle {
        id: currentBox
        visible: grid.editing
        y: grid.editTop
        width: parent.width
        height: boxSpring.value
        radius: 28
        color: M3.withAlpha(M3.primary, 0.15)
        border.width: 2
        border.color: M3.primary

        MouseArea {
            anchors.fill: parent
            enabled: grid.placing
            onClicked: mouse => grid.placeBefore(grid.selected, grid.slotBefore(mouse.x - flow.x, mouse.y - grid.inset))
        }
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
            readonly property bool greyed: grid.editing && grid.placing && !chosen
            readonly property real spanWidth: M3.classic || span === 1 ? grid.cell : grid.wide
            property real stretch: -1
            property bool outside: false
            property bool settled: false

            Timer {
                interval: 250
                running: true
                onTriggered: slot.settled = true
            }

            width: lifted && outside ? -grid.gap : spanWidth
            height: lifted && outside ? 0 : grid.tileHeight
            opacity: grid.editing && y < grid.boxStart - grid.inset ? firstRows.value : 1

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

            NumberAnimation {
                id: settleStretch
                target: slot
                property: "stretch"
                duration: Math.max(1, Math.round(M3.durationMedium2 * M3.motionScale))
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingEmphasizedDecelerate
                onStopped: slot.stretch = -1
            }

            onEntered: drag => {
                if (drag.source && drag.source.tileId !== undefined && drag.source.tileId !== slot.tileId) {
                    grid.hover(drag.source.tileId, slot.visualIndex);
                }
            }

            property bool lifted: false

            function checkOutside(): void {
                if (!lifted) {
                    return;
                }
                const point = content.mapToItem(currentBox, content.width / 2, content.height / 2);
                outside = point.x < 0 || point.y < 0 || point.x > currentBox.width || point.y > currentBox.height;
            }

            function follow(): void {
                const pointer = grid.dragLayer.mapFromItem(null, grid.dragPoint.x, grid.dragPoint.y);
                content.x = pointer.x - editMouse.grab.x;
                content.y = pointer.y - editMouse.grab.y;
            }

            Timer {
                interval: 16
                repeat: true
                running: slot.lifted
                onTriggered: slot.follow()
            }

            function finishLift(): void {
                if (!lifted) {
                    return;
                }
                const remove = outside;
                lifted = false;
                outside = false;
                grid.dragged = "";
                if (remove) {
                    Qt.callLater(grid.removeTile, tileId);
                } else {
                    grid.save();
                }
            }

            Rectangle {
                anchors.fill: parent
                radius: height / 2
                color: M3.withAlpha(M3.secondary, 0.3)
                visible: (slot.lifted && !slot.outside) || grid.adding === slot.tileId
            }

            Item {
                id: content

                readonly property string tileId: slot.tileId
                width: slot.stretch >= 0 ? slot.stretch : slot.lifted ? slot.spanWidth : slot.width
                height: grid.tileHeight
                anchors.left: slot.left
                anchors.verticalCenter: slot.verticalCenter
                opacity: grid.adding === slot.tileId ? 0 : slot.greyed ? 0.4 : 1
                activeFocusOnTab: grid.editing
                Accessible.role: Accessible.Button
                Accessible.name: grid.names[slot.tileId] || slot.tileId

                Behavior on opacity { Fade {} }

                Drag.active: slot.lifted
                Drag.source: content
                Drag.hotSpot.x: width / 2
                Drag.hotSpot.y: height / 2

                onXChanged: slot.checkOutside()
                onYChanged: slot.checkOutside()

                Keys.onReturnPressed: grid.tap(slot.tileId)
                Keys.onEnterPressed: grid.tap(slot.tileId)
                Keys.onPressed: event => {
                    if (!grid.editing) {
                        return;
                    }
                    if (event.key === Qt.Key_M) {
                        grid.enterPlacement(slot.tileId);
                        event.accepted = true;
                    } else if (event.key === Qt.Key_R) {
                        grid.resize(slot.tileId);
                        event.accepted = true;
                    }
                }

                states: State {
                    when: slot.lifted
                    ParentChange { target: content; parent: grid.dragLayer }
                    AnchorChanges {
                        target: content
                        anchors.left: undefined
                        anchors.verticalCenter: undefined
                    }
                    PropertyChanges { content.z: 10; content.scale: 1.05 }
                }

                Rectangle {
                    anchors.fill: parent
                    radius: height / 2
                    color: grid.liftBase
                    visible: slot.lifted
                }

                Loader {
                    id: tile
                    x: -slot.growBefore
                    width: parent.width + slot.growBefore + slot.growAfter
                    height: parent.height
                    active: !grid.idle
                    sourceComponent: grid.tiles[slot.tileId]
                    onLoaded: {
                        const fresh = item;
                        fresh.calm = true;
                        fresh.compact = Qt.binding(() => slot.span === 1);
                        fresh.editLook = Qt.binding(() => grid.editing);
                        Qt.callLater(() => {
                            if (tile.item === fresh) {
                                fresh.calm = false;
                            }
                        });
                    }
                }

                MStateLayer {
                    visible: grid.editing && !M3.classic
                    radius: height / 2
                    color: M3.surfaceContent
                    hovered: editMouse.containsMouse || slot.lifted
                    pressed: editMouse.pressed
                    pressPoint: Qt.point(editMouse.mouseX, editMouse.mouseY)
                }

                Rectangle {
                    anchors.fill: parent
                    radius: height / 2
                    color: "transparent"
                    border.width: 2
                    border.color: M3.primary
                    opacity: slot.chosen && slot.settled && !M3.classic ? 1 : 0
                    visible: opacity > 0
                    Behavior on opacity { Fade {} }
                }

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -4
                    radius: height / 2
                    color: "transparent"
                    border.width: 2
                    border.color: M3.secondary
                    visible: content.activeFocus && grid.editing
                }
            }

            MouseArea {
                id: editMouse

                property point grab

                anchors.fill: parent
                visible: grid.editing
                hoverEnabled: true
                preventStealing: slot.lifted
                pressAndHoldInterval: 400
                cursorShape: slot.lifted ? Qt.ClosedHandCursor : Qt.PointingHandCursor
                onClicked: grid.tap(slot.tileId)
                onDoubleClicked: {
                    if (!grid.placing && Date.now() - grid.placedAt > 500) {
                        grid.enterPlacement(slot.tileId);
                    }
                }
                onPressAndHold: mouse => {
                    grid.selected = slot.tileId;
                    grid.placing = false;
                    grid.dragged = slot.tileId;
                    const pointer = mapToItem(grid, mouse.x, mouse.y);
                    const corner = slot.mapToItem(grid, 0, 0);
                    grab = Qt.point(pointer.x - corner.x, pointer.y - corner.y);
                    grid.dragPoint = mapToItem(null, mouse.x, mouse.y);
                    slot.outside = false;
                    slot.lifted = true;
                }
                onPositionChanged: mouse => {
                    if (!slot.lifted) {
                        return;
                    }
                    grid.dragPoint = mapToItem(null, mouse.x, mouse.y);
                    slot.follow();
                }
                onReleased: slot.finishLift()
                onCanceled: slot.finishLift()
            }

            Rectangle {
                id: handle
                readonly property bool shown: slot.chosen && slot.settled && !grid.placing && !slot.lifted && !M3.classic
                x: content.width - 2 - width / 2
                y: (slot.height - height) / 2
                width: shown ? 8 : 0
                height: shown ? 16 : 0
                radius: Math.min(width, height) / 2
                color: M3.primary
                visible: width > 0.5

                Behavior on width { Fade {} }
                Behavior on height { Fade {} }

                MouseArea {
                    anchors.centerIn: parent
                    width: 48
                    height: 48
                    enabled: handle.shown
                    hoverEnabled: true
                    preventStealing: true
                    cursorShape: Qt.SizeHorCursor
                    Accessible.role: Accessible.Button
                    Accessible.name: i18n("Toggle tile size")
                    property real startX: 0
                    property real startWidth: 0
                    property bool moved: false
                    onPressed: mouse => {
                        settleStretch.stop();
                        startX = mapToItem(grid, mouse.x, mouse.y).x;
                        startWidth = slot.spanWidth;
                        moved = false;
                    }
                    onPositionChanged: mouse => {
                        if (!pressed) {
                            return;
                        }
                        const shift = mapToItem(grid, mouse.x, mouse.y).x - startX;
                        if (!moved && Math.abs(shift) < 6) {
                            return;
                        }
                        moved = true;
                        const small = grid.cell;
                        const large = grid.wide;
                        slot.stretch = Math.max(small, Math.min(large, startWidth + shift));
                        grid.setSpan(slot.tileId, slot.stretch > (small + large) / 2 ? 2 : 1);
                    }
                    onReleased: {
                        if (!moved) {
                            grid.resize(slot.tileId);
                            return;
                        }
                        grid.save();
                        settleStretch.to = slot.spanWidth;
                        settleStretch.restart();
                    }
                    onCanceled: slot.stretch = -1
                }
            }
        }
    }

    Timer {
        interval: 16
        repeat: true
        running: grid.adding.length > 0
        onTriggered: grid.placeGhost()
    }

    MSpring {
        id: boxSpring
        dampingRatio: 1
        response: 2 * Math.PI / Math.sqrt(1500)
    }

    MSpring {
        id: firstRows
        value: 1
        dampingRatio: 1
        response: 2 * Math.PI / Math.sqrt(400)
    }

    Item {
        width: grid.width
        height: clip ? currentBox.y + currentBox.height - 2 : grid.height
        clip: grid.editing && currentBox.height < grid.boxHeight - 0.5

        Flow {
            id: flow
            x: grid.editing ? grid.inset : 0
            y: grid.editing ? grid.editTop + grid.inset : 0
            width: parent.width - x * 2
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
    }

    Item {
        id: spareBox
        visible: grid.editing
        y: currentBox.y + currentBox.height + 10
        width: parent.width
        height: grid.placing || grid.adding.length > 0 ? 200 : spareColumn.implicitHeight

        Behavior on height {
            enabled: grid.editing && M3.motionScale > 0
            NumberAnimation { duration: M3.durationMedium4; easing.type: Easing.Bezier; easing.bezierCurve: M3.easingEmphasizedDecelerate }
        }

        Column {
            id: spareColumn
            width: parent.width
            spacing: 10
            opacity: grid.placing || grid.adding.length > 0 ? 0 : 1
            visible: opacity > 0 || grid.adding.length > 0

            Behavior on opacity { Fade {} }

            Column {
                width: parent.width
                spacing: 2

                Repeater {
                    model: grid.groups
                    delegate: Rectangle {
                        id: section

                        required property var modelData
                        required property int index
                        readonly property real offerWidth: (sectionColumn.width - grid.gap * 3) / 4
                        readonly property bool first: index === 0
                        readonly property bool last: !first && index === grid.groups.length - 1

                        width: spareColumn.width
                        height: sectionColumn.implicitHeight + 32
                        color: M3.withAlpha(M3.surface, 0.32)
                        topLeftRadius: first ? 28 : 0
                        topRightRadius: first ? 28 : 0
                        bottomLeftRadius: last ? 28 : 0
                        bottomRightRadius: last ? 28 : 0

                        Column {
                            id: sectionColumn
                            x: 16
                            y: 16
                            width: section.width - 32
                            spacing: 16

                            Item {
                                width: parent.width
                                height: header.height + 16
                                visible: section.modelData.name.length > 0

                                Row {
                                    id: header
                                    spacing: 8

                                    MIcon {
                                        anchors.verticalCenter: parent.verticalCenter
                                        size: 24
                                        source: section.modelData.icon
                                        color: M3.surfaceContent
                                    }
                                    MText {
                                        anchors.verticalCenter: parent.verticalCenter
                                        role: "titleMediumEmphasized"
                                        color: M3.surfaceContent
                                        text: section.modelData.name
                                    }
                                }
                            }

                            Grid {
                                columns: 4
                                columnSpacing: grid.gap
                                rowSpacing: 16

                                Repeater {
                                    model: section.modelData.tiles
                                    delegate: Item {
                                        id: offer

                                        required property string modelData
                                        readonly property bool added: grid.shown.includes(modelData)

                                        width: section.offerWidth
                                        height: offerTile.height + 8 + offerLabel.implicitHeight
                                        opacity: added ? 0.38 : 1

                                        Behavior on opacity { Fade {} }

                                        Rectangle {
                                            id: offerTile
                                            width: parent.width
                                            height: grid.offerHeight
                                            radius: height / 2
                                            color: M3.withAlpha(M3.surface, 0.5)

                                            MIcon {
                                                anchors.centerIn: parent
                                                size: M3.classic ? 24 : 32
                                                visible: !offerSymbol.available
                                                source: grid.icons[offer.modelData] || "configure"
                                                color: M3.surfaceContent
                                            }
                                            MAnimatedSymbol {
                                                id: offerSymbol
                                                anchors.centerIn: parent
                                                size: M3.classic ? 24 : 32
                                                symbol: grid.symbols[offer.modelData] || ""
                                                color: M3.surfaceContent
                                            }
                                            MStateLayer {
                                                radius: offerTile.radius
                                                color: M3.surfaceContent
                                                hovered: offerMouse.containsMouse && !offer.added
                                                pressed: offerMouse.pressed && !offer.added
                                                pressPoint: Qt.point(offerMouse.mouseX, offerMouse.mouseY)
                                            }
                                            MouseArea {
                                                id: offerMouse
                                                readonly property bool carrying: grid.adding === offer.modelData
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                enabled: !offer.added || carrying
                                                preventStealing: carrying
                                                pressAndHoldInterval: 400
                                                cursorShape: carrying ? Qt.ClosedHandCursor : Qt.PointingHandCursor
                                                Accessible.role: Accessible.Button
                                                Accessible.name: i18n("Add %1 to the last position", offerLabel.text)
                                                onClicked: grid.add(offer.modelData)
                                                onPressAndHold: mouse => grid.startAdd(offer.modelData, mapToItem(null, mouse.x, mouse.y))
                                                onPositionChanged: mouse => {
                                                    if (carrying) {
                                                        grid.addPoint = mapToItem(null, mouse.x, mouse.y);
                                                        grid.dragPoint = grid.addPoint;
                                                    }
                                                }
                                                onReleased: grid.finishAdd()
                                                onCanceled: grid.finishAdd()
                                            }
                                        }

                                        MText {
                                            id: offerLabel
                                            anchors.top: offerTile.bottom
                                            anchors.topMargin: M3.classic ? 8 : 7
                                            width: parent.width
                                            horizontalAlignment: Text.AlignHCenter
                                            wrapMode: Text.Wrap
                                            maximumLineCount: 2
                                            elide: Text.ElideRight
                                            role: "plainLabelMedium"
                                            color: M3.surfaceContent
                                            text: grid.names[offer.modelData] || offer.modelData
                                        }

                                        Rectangle {
                                            readonly property real arc: offerTile.height / 2
                                            x: offerTile.width - arc + arc * Math.cos(-0.8) - 4 - width / 2
                                            y: arc + arc * Math.sin(-0.8) + 4 - height / 2
                                            width: 24
                                            height: 24
                                            radius: 12
                                            color: M3.primary
                                            opacity: offer.added ? 0 : 1

                                            Behavior on opacity { Fade {} }

                                            MIcon {
                                                anchors.centerIn: parent
                                                size: 16
                                                source: "list-add"
                                                color: M3.primaryContent
                                            }
                                            MouseArea {
                                                anchors.centerIn: parent
                                                width: 48
                                                height: 48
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

            Item {
                width: parent.width
                height: resetButton.height + 32

                Rectangle {
                    id: resetButton
                    anchors.centerIn: parent
                    width: Math.max(58, resetLabel.implicitWidth + 24)
                    height: 40
                    radius: height / 2
                    color: M3.primary
                    Accessible.role: Accessible.Button
                    Accessible.name: resetLabel.text

                    MText {
                        id: resetLabel
                        anchors.centerIn: parent
                        role: "plainLabelLarge"
                        color: M3.primaryContent
                        text: i18n("Reset")
                    }
                    MStateLayer {
                        radius: resetButton.radius
                        color: M3.primaryContent
                        hovered: resetMouse.containsMouse
                        pressed: resetMouse.pressed
                        pressPoint: Qt.point(resetMouse.mouseX, resetMouse.mouseY)
                    }
                    MouseArea {
                        id: resetMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: grid.resetRequested()
                    }
                }
            }
        }
    }

    Rectangle {
        id: ghost

        readonly property string tileId: grid.adding

        parent: grid.dragLayer
        z: 20
        width: grid.cell
        height: grid.offerHeight
        radius: height / 2
        color: Qt.tint(grid.liftBase, M3.withAlpha(M3.surface, 0.5))
        visible: grid.adding.length > 0
        scale: 1.05

        Drag.active: grid.adding.length > 0
        Drag.source: ghost
        Drag.hotSpot.x: width / 2
        Drag.hotSpot.y: height / 2

        MIcon {
            anchors.centerIn: parent
            size: 24
            visible: !ghostSymbol.available
            source: grid.icons[grid.adding] || "configure"
            color: M3.surfaceContent
        }
        MAnimatedSymbol {
            id: ghostSymbol
            anchors.centerIn: parent
            size: 24
            symbol: grid.symbols[grid.adding] || ""
            color: M3.surfaceContent
        }
    }
}
