/*
    SPDX-FileCopyrightText: 2017-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.kirigami as Kirigami
import org.kernora.m3
import "FolderPreview.js" as FolderPreview

QtObject {
    id: create

    property Item layer: null
    property Item target: null
    property Item landing: null
    property Item placed: null
    property string shape: "circle"
    property real grow: 0
    property bool flown: false
    property bool refreshed: false
    property bool fresh: false
    property int total: 0
    property int slot: -1

    function motion(ms: real): int {
        return Math.max(1, Math.round(ms * M3.motionScale));
    }

    function iconRect(item: Item): rect {
        const icon = item.iconArea;
        const pw = icon.paintedWidth > 0 ? icon.paintedWidth : Math.min(icon.width, icon.height);
        const ph = icon.paintedHeight > 0 ? icon.paintedHeight : pw;
        const side = Math.min(pw, ph);
        return icon.mapToItem(create.layer, (icon.width - side) / 2, (icon.height - side) / 2, side, side);
    }

    function backgroundRect(item: Item): rect {
        const icon = item.iconArea;
        const area = FolderPreview.backgroundSide(Math.min(icon.width, icon.height));
        return icon.mapToItem(create.layer, Math.round((icon.width - area) / 2), Math.round((icon.height - area) / 2), area, area);
    }

    function place(item: Item): void {
        const r = create.backgroundRect(item);
        create.ring.x = r.x;
        create.ring.y = r.y;
        create.ring.width = r.width;
        create.ring.height = r.height;
        create.placed = item;
    }

    function animateGrow(to: real): void {
        create.growing.stop();
        create.growing.from = create.grow;
        create.growing.to = to;
        create.growing.duration = create.motion(100);
        create.growing.start();
    }

    function follow(item: Item): void {
        if (create.landing || !create.layer || item === create.target) {
            return;
        }
        create.target = item;
        if (item) {
            if (create.placed !== item) {
                create.growing.stop();
                create.grow = 0;
                create.place(item);
            }
            create.animateGrow(1);
        } else {
            create.animateGrow(0);
        }
    }

    function hover(rect: var, icon: var): void {
        if (create.landing) {
            return;
        }
        if (!rect || !create.layer) {
            create.dragged.visible = false;
            return;
        }
        const side = Math.min(rect.width, rect.height);
        create.dragged.source = icon;
        create.dragged.x = rect.x + (rect.width - side) / 2;
        create.dragged.y = rect.y + (rect.height - side) / 2;
        create.dragged.width = side;
        create.dragged.height = side;
        create.dragged.opacity = 1;
        create.dragged.visible = true;
    }

    function land(item: Item, icon: var, from: rect, fresh: bool, total: int): void {
        if (!item || !create.layer) {
            return;
        }
        if (create.placed !== item) {
            create.place(item);
        }
        create.target = null;
        create.fresh = fresh;
        create.total = total;
        create.slot = total - 1;
        create.landing = item;
        create.flown = false;
        create.refreshed = (item.groupApps || []).length >= total;
        const bg = create.backgroundRect(item);
        const side = Math.min(from.width, from.height);
        const dropped = FolderPreview.preview(total - 1, total, bg.width);

        create.dragged.source = icon;
        create.dragged.x = from.x + (from.width - side) / 2;
        create.dragged.y = from.y + (from.height - side) / 2;
        create.dragged.width = side;
        create.dragged.height = side;
        create.dragged.opacity = 1;
        draggedX.to = bg.x + dropped.x;
        draggedY.to = bg.y + dropped.y;
        draggedSize.to = dropped.size;
        draggedAlpha.to = total - 1 < 4 ? 1 : 0;
        create.dragged.visible = true;

        create.first.visible = fresh;
        if (fresh) {
            const r = create.iconRect(item);
            const first = FolderPreview.preview(0, total, bg.width);
            create.first.source = item.iconArea.source;
            create.first.x = r.x;
            create.first.y = r.y;
            create.first.width = r.width;
            create.first.height = r.height;
            firstX.to = bg.x + first.x;
            firstY.to = bg.y + first.y;
            firstSize.to = first.size;
        }
        const flight = create.motion(400);
        draggedX.duration = flight;
        draggedY.duration = flight;
        draggedSize.duration = flight;
        draggedAlpha.duration = flight;
        const shrink = create.motion(350);
        firstX.duration = shrink;
        firstY.duration = shrink;
        firstSize.duration = shrink;

        create.animateGrow(0);
        create.flights.restart();
        create.holdLimit.restart();
    }

    function settle(): void {
        if (create.landing && create.flown && create.refreshed) {
            create.release();
        }
    }

    function release(): void {
        create.holdLimit.stop();
        create.flights.stop();
        create.landing = null;
        create.placed = null;
        create.slot = -1;
        create.dragged.visible = false;
        create.first.visible = false;
        create.growing.stop();
        create.grow = 0;
    }

    function cancel(): void {
        if (!create.landing) {
            create.follow(null);
            create.hover(null, "");
        }
    }

    property NumberAnimation growing: NumberAnimation {
        target: create
        property: "grow"
        easing.type: Easing.InOutSine
    }

    property Rectangle ring: Rectangle {
        parent: create.layer
        z: -1
        visible: create.layer !== null && (create.grow > 0 || create.landing !== null)
        scale: 1 + 0.2 * create.grow
        radius: FolderPreview.radius(create.shape, width)
        color: FolderPreview.previewColor(M3)
        antialiasing: true
    }

    property Kirigami.Icon first: Kirigami.Icon {
        parent: create.layer
        z: 10000
        visible: false
        roundToIconSize: false
        animated: false
    }

    property Kirigami.Icon dragged: Kirigami.Icon {
        parent: create.layer
        z: 10001
        visible: false
        roundToIconSize: false
        animated: false
    }

    property Binding hideTarget: Binding {
        target: create.landing ? create.landing.iconArea : null
        property: "opacity"
        value: 0
        when: create.landing !== null && create.fresh
        restoreMode: Binding.RestoreBindingOrValue
    }

    property Binding markLanding: Binding {
        target: create.landing
        property: "groupLanding"
        value: true
        when: create.landing !== null
        restoreMode: Binding.RestoreBindingOrValue
    }

    property Binding hideSlot: Binding {
        target: create.landing
        property: "groupHidden"
        value: create.slot
        when: create.landing !== null && !create.fresh
        restoreMode: Binding.RestoreBindingOrValue
    }

    property Connections refresh: Connections {
        target: create.landing
        function onGroupAppsChanged(): void {
            if ((create.landing.groupApps || []).length >= create.total) {
                create.refreshed = true;
                create.settle();
            }
        }
    }

    property Timer holdLimit: Timer {
        interval: 2500
        onTriggered: create.release()
    }

    property ParallelAnimation flights: ParallelAnimation {
        NumberAnimation { id: draggedX; target: create.dragged; property: "x"; easing.type: Easing.OutQuart }
        NumberAnimation { id: draggedY; target: create.dragged; property: "y"; easing.type: Easing.OutQuart }
        NumberAnimation { id: draggedSize; target: create.dragged; properties: "width,height"; easing.type: Easing.OutQuart }
        NumberAnimation { id: draggedAlpha; target: create.dragged; property: "opacity"; easing.type: Easing.OutQuart }
        NumberAnimation { id: firstX; target: create.first; property: "x"; easing.type: Easing.InOutSine }
        NumberAnimation { id: firstY; target: create.first; property: "y"; easing.type: Easing.InOutSine }
        NumberAnimation { id: firstSize; target: create.first; properties: "width,height"; easing.type: Easing.InOutSine }

        onFinished: {
            create.flown = true;
            create.settle();
        }
    }
}
