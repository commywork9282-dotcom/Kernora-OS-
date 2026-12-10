/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.notificationmanager as NotificationManager
import org.kernora.system
import org.kernora.bartint
import "m3"

Item {
    id: root

    property color ink: "#ffffff"
    property string screen: ""

    readonly property real dp: 1.2
    readonly property int cell: Math.round(22 * dp)
    readonly property int glyph: Math.round(15 * dp)
    readonly property int content: glyph - 2 * Math.ceil(glyph / 12)
    readonly property int pad: (cell - content) / 2
    readonly property real dotRadius: 2 * dp
    readonly property int maxIcons: 4

    readonly property int iconState: 0
    readonly property int dotState: 1
    readonly property int hiddenState: 2

    readonly property var fastOutSlowIn: [0.4, 0.0, 0.2, 1.0, 1.0, 1.0]
    readonly property var linearOutSlowIn: [0.0, 0.0, 0.2, 1.0, 1.0, 1.0]
    readonly property var fastOutLinearIn: [0.4, 0.0, 1.0, 1.0, 1.0, 1.0]

    property bool ready: false
    property real shown: 0
    property int visibleCount: 0
    property var dropping: []

    property color tint: ink
    Behavior on tint {
        ColorAnimation {
            duration: M3.durationMedium1
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingStandard
        }
    }

    readonly property string mode: ["all", "priority", "none"].indexOf(String(setting.value)) >= 0 ? String(setting.value) : "priority"
    onModeChanged: Qt.callLater(root.sync)

    implicitWidth: Math.ceil(shown)

    Accessible.role: Accessible.Button
    Accessible.name: i18np("%1 notification", "%1 notifications", visibleCount)
    Accessible.onPressAction: ShadeState.requestToggle(root.screen)

    ConfigEntry {
        id: setting
        file: "kernorarc"
        group: "StatusBar"
        key: "notificationIcons"
        defaultValue: "priority"
    }

    NotificationManager.Settings {
        id: settings
    }

    NotificationManager.Notifications {
        id: feed
        showExpired: true
        showDismissed: true
        showJobs: settings.jobsInNotifications && root.mode === "all"
        sortMode: NotificationManager.Notifications.SortByDate
        groupMode: NotificationManager.Notifications.GroupApplicationsFlat
        blacklistedDesktopEntries: root.mode === "all" ? settings.historyBlacklistedApplications
            : Array.from(settings.historyBlacklistedApplications).concat(Array.from(settings.popupBlacklistedApplications))
        blacklistedNotifyRcNames: root.mode === "all" ? settings.historyBlacklistedServices
            : Array.from(settings.historyBlacklistedServices).concat(Array.from(settings.popupBlacklistedServices))
        urgencies: root.mode === "all"
            ? NotificationManager.Notifications.CriticalUrgency | NotificationManager.Notifications.NormalUrgency | NotificationManager.Notifications.LowUrgency
            : NotificationManager.Notifications.CriticalUrgency | NotificationManager.Notifications.NormalUrgency
        onCountChanged: Qt.callLater(root.sync)
        onDataChanged: Qt.callLater(root.sync)
        onModelReset: Qt.callLater(root.sync)
        onRowsMoved: Qt.callLater(root.sync)
        onLayoutChanged: Qt.callLater(root.sync)
    }

    Timer {
        interval: 800
        running: true
        onTriggered: root.ready = true
    }

    NumberAnimation {
        id: resize
        target: root
        property: "shown"
        duration: 200
        easing.type: Easing.Bezier
        easing.bezierCurve: root.fastOutSlowIn
    }

    function sync(): void {
        const next = [];
        if (root.mode !== "none") {
            const rows = [];
            for (let i = 0; i < feed.count; ++i) {
                const index = feed.index(i, 0);
                const value = role => feed.data(index, role);
                const app = String(value(NotificationManager.Notifications.DesktopEntryRole)
                    || value(NotificationManager.Notifications.ApplicationNameRole) || "");
                const service = String(value(NotificationManager.Notifications.NotifyRcNameRole) || "");
                const entry = String(value(NotificationManager.Notifications.DesktopEntryRole) || "");
                const appIcon = String(value(NotificationManager.Notifications.ApplicationIconNameRole) || "");
                const iconName = String(value(NotificationManager.Notifications.IconNameRole) || "");
                const pixel = entry.length === 0 || PixelGlyphs.isSystem(service) ? PixelGlyphs.find(iconName, service, appIcon) : "";
                const updated = value(NotificationManager.Notifications.UpdatedRole);
                const created = value(NotificationManager.Notifications.CreatedRole);
                const time = updated instanceof Date && !isNaN(updated.getTime()) ? updated.getTime()
                    : created instanceof Date && !isNaN(created.getTime()) ? created.getTime() : 0;
                rows.push({
                    key: app ? "app:" + app : "id:" + value(NotificationManager.Notifications.IdRole),
                    icon: pixel || appIcon || iconName,
                    critical: value(NotificationManager.Notifications.UrgencyRole) === NotificationManager.Notifications.CriticalUrgency,
                    time: time,
                    order: i
                });
            }
            rows.sort((a, b) => (b.critical - a.critical) || (b.time - a.time) || (b.order - a.order));
            const seen = new Set();
            for (const row of rows) {
                if (seen.has(row.key)) {
                    continue;
                }
                seen.add(row.key);
                next.push({ key: row.key, icon: row.icon });
            }
        }

        const wanted = new Set(next.map(entry => entry.key));
        const animate = root.ready && root.visible;
        for (let row = entries.count - 1; row >= 0; --row) {
            const entry = entries.get(row);
            if (entry.leaving || wanted.has(entry.key)) {
                continue;
            }
            if (animate) {
                entries.setProperty(row, "leaving", true);
                repeater.itemAt(row).leave();
            } else {
                entries.remove(row);
            }
        }

        let addStart = -1;
        for (let i = 0; i < next.length; ++i) {
            let found = -1;
            for (let row = i; row < entries.count; ++row) {
                const entry = entries.get(row);
                if (!entry.leaving && entry.key === next[i].key) {
                    found = row;
                    break;
                }
            }
            if (found < 0) {
                entries.insert(i, { key: next[i].key, icon: next[i].icon, leaving: false });
                if (i < next.length - 1 && (addStart < 0 || i < addStart)) {
                    addStart = i;
                }
                continue;
            }
            if (found !== i) {
                entries.move(found, i, 1);
            }
            if (entries.get(i).icon !== next[i].icon) {
                entries.setProperty(i, "icon", next[i].icon);
            }
        }

        layout(animate, addStart);
    }

    function layout(animate: bool, addStart: int): void {
        const items = [];
        let leavingEnd = 0;
        for (let row = 0; row < entries.count; ++row) {
            const item = repeater.itemAt(row);
            if (!item) {
                continue;
            }
            if (item.leaving) {
                leavingEnd = Math.max(leavingEnd, item.x + root.cell);
                continue;
            }
            items.push(item);
        }

        let x = 0;
        let firstOverflow = -1;
        let overflowStart = 0;
        for (let i = 0; i < items.length; ++i) {
            items[i].targetX = x;
            items[i].targetState = root.iconState;
            if (firstOverflow < 0 && i >= root.maxIcons) {
                firstOverflow = i;
                overflowStart = x;
            }
            x += root.cell;
        }
        if (firstOverflow >= 0) {
            for (let i = firstOverflow; i < items.length; ++i) {
                items[i].targetX = overflowStart;
                items[i].targetState = i === firstOverflow ? root.dotState : root.hiddenState;
            }
        }

        for (let i = 0; i < items.length; ++i) {
            items[i].apply(animate, addStart >= 0 && i >= addStart);
        }

        root.visibleCount = items.length;
        const extent = items.length === 0 ? 0
            : firstOverflow >= 0 ? Math.round(overflowStart + Math.floor(root.cell / 2) + root.dotRadius) + root.pad
            : items.length * root.cell;
        const target = Math.max(extent, leavingEnd);
        resize.stop();
        if (animate && target !== root.shown) {
            resize.to = target;
            resize.start();
        } else {
            root.shown = target;
        }
    }

    function drop(key: string): void {
        root.dropping = root.dropping.concat([key]);
        Qt.callLater(root.flush);
    }

    function flush(): void {
        const keys = root.dropping;
        root.dropping = [];
        for (const key of keys) {
            for (let row = 0; row < entries.count; ++row) {
                const entry = entries.get(row);
                if (entry.leaving && entry.key === key) {
                    entries.remove(row);
                    break;
                }
            }
        }
        layout(root.ready && root.visible, -1);
    }

    Rectangle {
        id: pill
        anchors.verticalCenter: parent.verticalCenter
        width: root.shown
        height: Math.min(root.height, 28)
        radius: height / 2
        color: "transparent"
        visible: width > 0

        MStateLayer {
            radius: pill.radius
            color: root.ink
            hovered: mouse.containsMouse
            pressed: mouse.pressed
            pressPoint: Qt.point(mouse.mouseX, mouse.mouseY - pill.y)
        }
    }

    Repeater {
        id: repeater

        model: ListModel {
            id: entries
        }

        delegate: Item {
            id: slot

            required property string key
            required property string icon
            required property bool leaving

            property bool fresh: true
            property int shownState: root.hiddenState
            property real targetX: 0
            property int targetState: root.iconState
            property real appear: 0
            property real dot: 0

            width: root.cell
            height: root.height
            z: leaving ? -1 : 0

            function setVisibleState(state: int, animate: bool): void {
                if (state === shownState) {
                    return;
                }
                shownState = state;
                appearIn.stop();
                appearOut.stop();
                dotIn.stop();
                dotOut.stop();
                if (!animate) {
                    appear = state === root.iconState ? 1 : 0;
                    dot = state === root.dotState ? 1 : state === root.iconState ? 2 : 0;
                    return;
                }
                if (state === root.iconState && appear !== 1) {
                    appearIn.start();
                } else if (state !== root.iconState && appear !== 0) {
                    appearOut.start();
                }
                if (state === root.dotState) {
                    if (dot !== 1) {
                        dotIn.start();
                    }
                } else {
                    const to = state === root.iconState ? 2 : 0;
                    if (dot !== to) {
                        dotOut.to = to;
                        dotOut.start();
                    }
                }
            }

            function apply(animate: bool, inAddRange: bool): void {
                const quiet = (targetState === root.hiddenState && shownState === root.dotState)
                    || (targetState === root.dotState && shownState === root.hiddenState);
                const allowed = animate && !quiet;
                if (fresh) {
                    fresh = false;
                    slide.stop();
                    x = targetX;
                    if (allowed) {
                        opacity = 0;
                        fadeIn.restart();
                    }
                    setVisibleState(targetState, allowed);
                    return;
                }
                const move = allowed && (targetState !== shownState
                    || (inAddRange && (shownState !== root.hiddenState || targetState !== root.hiddenState)));
                setVisibleState(targetState, allowed);
                slide.stop();
                if (move && x !== targetX) {
                    slide.to = targetX;
                    slide.start();
                } else {
                    x = targetX;
                }
            }

            function leave(): void {
                slide.stop();
                if (shownState === root.hiddenState) {
                    root.drop(key);
                    return;
                }
                setVisibleState(root.hiddenState, true);
                settle();
            }

            function settle(): void {
                if (leaving && !appearIn.running && !appearOut.running && !dotIn.running && !dotOut.running) {
                    root.drop(key);
                }
            }

            NumberAnimation {
                id: slide
                target: slot
                property: "x"
                duration: 200
                easing.type: Easing.Bezier
                easing.bezierCurve: root.fastOutSlowIn
            }

            SequentialAnimation {
                id: fadeIn
                PauseAnimation {
                    duration: 50
                }
                NumberAnimation {
                    target: slot
                    property: "opacity"
                    to: 1
                    duration: 200
                    easing.type: Easing.Bezier
                    easing.bezierCurve: root.fastOutSlowIn
                }
            }

            NumberAnimation {
                id: appearIn
                target: slot
                property: "appear"
                to: 1
                duration: 100
                easing.type: Easing.Bezier
                easing.bezierCurve: root.linearOutSlowIn
            }

            NumberAnimation {
                id: appearOut
                target: slot
                property: "appear"
                to: 0
                duration: 100
                easing.type: Easing.Bezier
                easing.bezierCurve: root.fastOutLinearIn
                onFinished: slot.settle()
            }

            NumberAnimation {
                id: dotIn
                target: slot
                property: "dot"
                to: 1
                duration: 100
                easing.type: Easing.Bezier
                easing.bezierCurve: root.linearOutSlowIn
            }

            NumberAnimation {
                id: dotOut
                target: slot
                property: "dot"
                duration: 100
                easing.type: Easing.Bezier
                easing.bezierCurve: root.fastOutLinearIn
                onFinished: slot.settle()
            }

            AppGlyph {
                id: art

                property bool fallback: false
                readonly property bool pixel: slot.icon.startsWith(PixelGlyphs.base)
                readonly property bool own: !art.pixel && !art.fallback && slot.icon.length > 0

                x: (slot.width - width) / 2
                y: Math.round((slot.height - height) / 2)
                width: root.glyph
                height: root.glyph
                scale: slot.appear
                visible: slot.appear > 0 && art.own
                color: root.tint
                source: art.own ? slot.icon : ""
                onStatusChanged: {
                    const current = art.source;
                    if (!art.fallback && slot.icon && current === slot.icon && art.status === AppGlyph.Missing) {
                        art.fallback = true;
                    }
                }
                Connections {
                    target: slot
                    function onIconChanged() {
                        art.fallback = false;
                    }
                }
            }

            Kirigami.Icon {
                x: (slot.width - width) / 2
                y: Math.round((slot.height - height) / 2)
                width: root.glyph
                height: root.glyph
                scale: slot.appear
                visible: slot.appear > 0 && !art.own
                roundToIconSize: false
                isMask: true
                color: root.tint
                source: art.pixel ? slot.icon : PixelGlyphs.bell
            }

            Rectangle {
                readonly property real size: slot.dot <= 1
                    ? root.dotRadius * slot.dot
                    : root.dotRadius + (Math.floor(slot.width / 4) - root.dotRadius) * (slot.dot - 1)

                x: Math.floor(slot.width / 2) - size
                y: Math.floor(slot.height / 2) - size
                width: 2 * size
                height: 2 * size
                radius: size
                antialiasing: true
                color: root.tint
                opacity: slot.dot <= 1 ? 1 : 2 - slot.dot
                visible: slot.dot > 0 && slot.dot < 2
            }
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: ShadeState.requestToggle(root.screen)
    }

    Component.onCompleted: sync()
}
