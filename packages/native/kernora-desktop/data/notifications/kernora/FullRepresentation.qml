/*
    SPDX-FileCopyrightText: 2018-2019 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import QtQml.Models

import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.components as PlasmaComponents3
import org.kde.plasma.extras as PlasmaExtras
import org.kde.kirigami as Kirigami

import org.kde.coreaddons as KCoreAddons
import org.kde.config as KConfig
import org.kde.kcmutils as KCMUtils

import org.kde.notificationmanager as NotificationManager
import org.kde.plasma.private.notifications as Notifications

import org.kernora.m3
import org.kernora.ui

import "global"
import "delegates" as Delegates
import "components" as Components

PlasmaExtras.Representation {
    id: fullRep

    property bool inShade: false
    property real stackFraction: 1
    readonly property bool shown: inShade ? root.shadeShown : root.expanded
    readonly property bool glassy: inShade && !M3.classic
    readonly property color cardColor: glassy ? MShade.tile : M3.surfaceContainerHigh
    readonly property real stackLength: 10 + list.topMargin + list.contentHeight + list.bottomMargin
    readonly property real scrolled: inShade ? list.contentY - list.originY + list.topMargin : 0
    readonly property real scrollRoom: Math.max(0, list.topMargin + list.contentHeight + list.bottomMargin - list.height)
    readonly property real cutoff: height - 16
    property bool shelved: false
    readonly property real floorAt: inShade ? 16 - scrolled + (cutoff - 16 + scrolled) * stackFraction - (shelved ? 50 : 0) : 1e9
    readonly property real floorBend: 48 * Math.max(0.02, 2 * stackFraction - 1)
    readonly property bool footerFits: 5 + list.originY + list.contentHeight + list.heightLag + 62 - list.contentY <= cutoff + 1
    readonly property bool bar: Plasmoid.location === PlasmaCore.Types.TopEdge
    property bool held: false
    readonly property bool stretching: stretch.active
    readonly property int fittedHeight: (header ? header.implicitHeight : 0)
        + (list.count > 0 || root.silentRows > 0 ? list.contentHeight + list.heightLag + 8 : (emptyLoader.item ? emptyLoader.item.implicitHeight : 136) + 8)
        + (footer ? footer.implicitHeight : 0)
    readonly property int dndMorningHour: 6
    readonly property int dndEveningHour: 20
    readonly property var appletInterface: root

    Layout.minimumWidth: 360
    Layout.minimumHeight: bar ? Math.min(fittedHeight, 560) : 320
    Layout.preferredWidth: 408
    Layout.preferredHeight: bar ? Math.min(fittedHeight, 560) : 560
    Layout.maximumWidth: Kirigami.Units.gridUnit * 80
    Layout.maximumHeight: bar ? Math.min(fittedHeight, 560) : Kirigami.Units.gridUnit * 40

    Layout.fillHeight: Plasmoid.formFactor === PlasmaCore.Types.Vertical

    collapseMarginsHint: true

    signal stretchSettled()

    function beginStretch(x: real, y: real): bool {
        return stretch.begin(x, y);
    }

    function stretchTo(raw: real): real {
        return stretch.moveTo(raw);
    }

    function endStretch(speed: real): bool {
        return stretch.release(speed);
    }

    QtObject {
        id: stretch

        property Item card: null
        property var rows: []
        property real range: 0
        property real span: 0
        property real grown: 0
        property bool opens: false
        readonly property bool active: card !== null || rows.length > 0

        readonly property MSpring spring: MSpring {
            dampingRatio: 1
            response: 2 * Math.PI / Math.sqrt(1500)
            onValueChanged: {
                if (running) {
                    stretch.apply(value * stretch.range);
                }
            }
            onSettled: stretch.finish()
        }

        function cardAt(x: real, y: real): Item {
            const spot = list.contentItem.mapFromItem(fullRep, x, y);
            const row = list.itemAt(spot.x, spot.y);
            if (row) {
                return row;
            }
            const footer = list.footerItem;
            if (!footer || !footer.visible) {
                return null;
            }
            for (const child of footer.children) {
                if (child.magnet === silentMagnet && child.contains(child.mapFromItem(fullRep, x, y))) {
                    return child;
                }
            }
            return null;
        }

        function begin(x: real, y: real): bool {
            if (active) {
                spring.stop();
                finish();
            }
            const row = fullRep.clearing || fullRep.opening ? null : cardAt(x, y);
            if (!row || row.swiping || row.leaving === true || row.pinned === true) {
                return false;
            }
            if (row.groupRow === true ? !row.groupOpen && !row.gutsShown : row.groupFolded === true) {
                return beginGroup(row);
            }
            const face = row.magnet === silentMagnet ? row.contentItem : row.card;
            if (row.groupRow === true || !face || face.pullable !== true) {
                return false;
            }
            face.beginPull("line");
            card = face;
            range = face.pullRange;
            span = range;
            apply(0);
            return true;
        }

        function beginGroup(row: Item): bool {
            let first = row.position;
            while (first > 0 && !shadeModel.items.get(first).model.isGroup) {
                --first;
            }
            const members = [];
            for (let p = first; p <= list.groupEnd(first); ++p) {
                const item = list.itemAtIndex(p);
                if (item && item.leaving) {
                    return false;
                }
                if (item) {
                    members.push(item);
                }
            }
            if (members.length < 2 || !members[0].groupRow) {
                return false;
            }
            span = 0;
            range = 0;
            members.forEach((item, i) => item.joinPull(i === members.length - 1));
            for (const item of members) {
                if (item.overflow) {
                    item.pullStart = range;
                    range += item.pullRoom;
                } else {
                    span += item.pullRoom;
                    range += item.pullRoom;
                }
            }
            rows = members;
            apply(0);
            return true;
        }

        function apply(to: real): void {
            grown = to;
            if (card) {
                card.pull = to / Math.max(1, range);
            }
        }

        function moveTo(raw: real): real {
            const kept = Math.max(0, Math.min(range, raw));
            apply(kept);
            return raw - kept;
        }

        function cancel(): void {
            if (rows.length > 0) {
                spring.stop();
                opens = false;
                finish();
            }
        }

        function release(speed: real): bool {
            if (!active) {
                return true;
            }
            opens = speed > 125 || speed >= -125 && (grown > 56 || grown > range / 2);
            const to = opens ? range : 0;
            if (Math.abs(grown - to) < 0.01) {
                finish();
                return true;
            }
            spring.jumpTo(grown / Math.max(1, range));
            spring.animateTo(opens ? 1 : 0, speed / Math.max(1, range));
            return false;
        }

        function finish(): void {
            apply(opens ? range : 0);
            if (card) {
                const face = card;
                card = null;
                face.endPull(opens);
            } else if (rows.length > 0) {
                const members = rows;
                rows = [];
                if (opens && members[0] && members[0].groupRow === true) {
                    list.setGroupExpanded(members[0].index, true);
                }
                members.forEach(item => {
                    if (item && item.leavePull) {
                        item.leavePull();
                    }
                });
            }
            fullRep.stretchSettled();
        }
    }

    function scrollBy(step: real): real {
        const from = list.contentY;
        const start = list.originY - list.topMargin;
        list.sliding = true;
        list.contentY = Math.max(start, Math.min(start + scrollRoom, from + step));
        list.sliding = false;
        return list.contentY - from;
    }

    function bendAt(edge: real): real {
        return Math.max(0, Math.min(1, (edge - floorAt - 2 + floorBend) / floorBend));
    }

    QtObject {
        id: shelf

        property real amount: 1
        property bool due: true
        readonly property real alpha: {
            let low = 0;
            let high = 1;
            for (let step = 0; step < 16; ++step) {
                const t = (low + high) / 2;
                if (1.8 * t * (1 - t) + t * t * t < amount) {
                    low = t;
                } else {
                    high = t;
                }
            }
            return Math.pow((low + high) / 2, 3);
        }

        function entryOf(m: var): var {
            return {
                notificationId: String(m.notificationId),
                iconName: String(m.iconName || ""),
                notifyRcName: String(m.notifyRcName || ""),
                applicationIconSource: String(m.applicationIconName || ""),
                applicationName: String(m.applicationName || ""),
                desktopEntry: String(m.desktopEntry || ""),
                originName: String(m.originName || "")
            };
        }

        function sync(found: var): void {
            const ids = found.map(entry => entry.notificationId);
            for (let i = shelfEntries.count - 1; i >= 0; --i) {
                if (!ids.includes(shelfEntries.get(i).notificationId)) {
                    shelfEntries.remove(i);
                }
            }
            for (let i = 0; i < ids.length; ++i) {
                let from = i;
                while (from < shelfEntries.count && shelfEntries.get(from).notificationId !== ids[i]) {
                    ++from;
                }
                if (from >= shelfEntries.count) {
                    shelfEntries.insert(i, found[i]);
                } else if (from !== i) {
                    shelfEntries.move(from, i, 1);
                }
            }
        }

        function survey(): void {
            due = false;
            const line = fullRep.cutoff - 50;
            const found = [];
            let first = true;
            let below = 1e9;
            let share = 1;
            const visit = (top, model) => {
                if (first || top >= line) {
                    if (first && top < line) {
                        return false;
                    }
                    first = false;
                    found.push(entryOf(model));
                    below = top;
                    return true;
                }
                const room = Math.max(1, Math.min(48, below - top - 24));
                const amount = 1 - Math.max(0, Math.min(1, (line - top - 24) / room));
                if (amount > 0) {
                    share = amount;
                    found.push(entryOf(model));
                }
                return false;
            };
            let going = true;
            const cards = [];
            if (list.footerItem && list.footerItem.visible) {
                for (const child of list.footerItem.children) {
                    if (child.magnet === silentMagnet && child.position >= 0) {
                        cards[child.position] = child;
                    }
                }
            }
            for (let i = cards.length - 1; i >= 0 && going; --i) {
                if (cards[i]) {
                    going = visit(5 + list.footerItem.y + cards[i].y - list.contentY, cards[i].model);
                }
            }
            let met = false;
            for (let p = list.count - 1; p >= 0 && going; --p) {
                const row = shadeModel.items.get(p).model;
                if (list.grouped(row) || row.isGroup && row.index === list.prunedGroupRow) {
                    continue;
                }
                const item = list.itemAtIndex(p);
                met = met || item !== null;
                going = visit(item ? 5 + item.y - list.contentY : met ? -1e9 : 1e8, row);
            }
            found.reverse();
            sync(found);
            amount = share;
            fullRep.shelved = found.length > 0;
        }
    }

    ListModel {
        id: shelfEntries
    }

    Connections {
        target: fullRep.inShade && fullRep.shown ? fullRep.Window.window : null
        enabled: shelf.due
        function onAfterAnimating() {
            shelf.survey();
        }
    }

    onCutoffChanged: shelf.due = true

    Keys.onDownPressed: list.forceActiveFocus(Qt.TabFocusReason);

    Item {
        id: gutsWatcher
        parent: fullRep
        anchors.fill: parent
        z: 1000

        PointHandler {
            acceptedButtons: Qt.AllButtons
            onActiveChanged: {
                const guts = Globals.activeGuts;
                if (!active || !guts) {
                    return;
                }
                const inside = guts.Window.window === gutsWatcher.Window.window
                    && guts.contains(guts.mapFromItem(gutsWatcher, point.position.x, point.position.y));
                if (!inside) {
                    guts.hide(null);
                }
            }
        }
    }

    Connections {
        target: fullRep
        function onShownChanged() {
            fullRep.opening = true;
            if (fullRep.shown) {
                Globals.headsUp.shadeLocator = fullRep.locate;
                list.positionViewAtBeginning();
                list.currentIndex = -1;
                openingTimer.restart();
                Qt.callLater(list.toStart);
            } else if (list.promotedId !== null) {
                regroupAfterClose.restart();
            }
        }
    }

    Timer {
        id: regroupAfterClose
        interval: 500
        onTriggered: {
            if (!fullRep.shown) {
                list.promotedId = null;
                fullRep.orderNewestFirst(shadeModel, historyModel);
            }
        }
    }

    property bool opening: true

    Timer {
        id: openingTimer
        interval: 300
        onTriggered: fullRep.opening = false
    }

    Component.onCompleted: Globals.headsUp.shadeLocator = fullRep.locate

    function locate() {
        const win = fullRep.Window.window;
        if (!fullRep.shown || !win || !win.visible) {
            return null;
        }
        const kids = list.contentItem.children;
        for (let i = 0; i < kids.length; ++i) {
            const item = kids[i];
            if (item && item.handoff === true) {
                const spot = item.mapToGlobal(0, 0);
                const back = item.background;
                return { x: spot.x, y: spot.y, radius: back ? back.bottomLeftRadius : M3.cornerCard, top: back ? back.topLeftRadius : M3.cornerCard };
            }
        }
        return null;
    }

    header: Item {
        implicitHeight: fullRep.bar ? 0 : 64

        RowLayout {
            visible: !fullRep.bar
            anchors {
                fill: parent
                leftMargin: 24
                rightMargin: 12
                topMargin: 8
            }
            spacing: 4

            MText {
                Layout.fillWidth: true
                role: "headlineSmall"
                text: Plasmoid.title
            }

            MIconButton {
                id: dndButton
                enabled: NotificationManager.Server.valid
                variant: Globals.inhibited ? "tonal" : "standard"
                icon: "notifications-disabled"
                text: i18n("Do not disturb")
                Accessible.role: Accessible.CheckBox
                Accessible.checkable: true
                Accessible.checked: Globals.inhibited
                KeyNavigation.down: list
                onClicked: {
                    if (Globals.inhibited) {
                        Globals.revokeInhibitions();
                    } else {
                        dndMenu.date = new Date();
                        dndMenu.open(0, dndButton.height);
                    }
                }

                PlasmaExtras.ModelContextMenu {
                    id: dndMenu
                    property date date
                    visualParent: dndButton

                    onClicked: {
                        notificationSettings.notificationsInhibitedUntil = model.date;
                        notificationSettings.save();
                    }

                    model: {
                        var model = [];

                        var d = dndMenu.date;
                        d.setHours(d.getHours() + 1);
                        d.setSeconds(0);
                        model.push({date: d, text: i18n("For 1 hour")});

                        d = dndMenu.date;
                        d.setHours(d.getHours() + 4);
                        d.setSeconds(0);
                        model.push({date: d, text: i18n("For 4 hours")});

                        if (dndMenu.date.getHours() < dndEveningHour) {
                            d = dndMenu.date;
                            d.setHours(dndEveningHour);
                            d.setMinutes(0);
                            d.setSeconds(0);
                            model.push({date: d, text: i18n("Until this evening")});
                        }

                        if (dndMenu.date.getHours() > dndMorningHour) {
                            d = dndMenu.date;
                            d.setDate(d.getDate() + 1);
                            d.setHours(dndMorningHour);
                            d.setMinutes(0);
                            d.setSeconds(0);
                            model.push({date: d, text: i18n("Until tomorrow morning")});
                        }

                        if (dndMenu.date.getDay() >= 5) {
                            d = dndMenu.date;
                            d.setHours(dndMorningHour);
                            d.setDate(d.getDate() + (7 - d.getDay() + 1));
                            d.setMinutes(0);
                            d.setSeconds(0);
                            model.push({date: d, text: i18n("Until Monday")});
                        }

                        d = dndMenu.date;
                        d.setFullYear(d.getFullYear() + 1);
                        model.push({date: d, text: i18n("Until manually disabled")});

                        return model;
                    }
                }
            }

            MIconButton {
                icon: "configure"
                text: i18nd("plasma_applet_org.kde.plasma.notifications", "Configure")
                visible: KConfig.KAuthorized.authorizeControlModule("kcm_notifications")
                onClicked: KCMUtils.KCMLauncher.openSystemSettings("kcm_notifications")
            }
        }
    }

    readonly property string historyPath: "M480,840Q342,840 239.5,748.5Q137,657 122,520L204,520Q218,624 296.5,692Q375,760 480,760Q597,760 678.5,678.5Q760,597 760,480Q760,363 678.5,281.5Q597,200 480,200Q411,200 351,232Q291,264 250,320L360,320L360,400L120,400L120,160L200,160L200,254Q251,190 324.5,155Q398,120 480,120Q555,120 620.5,148.5Q686,177 734.5,225.5Q783,274 811.5,339.5Q840,405 840,480Q840,555 811.5,620.5Q783,686 734.5,734.5Q686,783 620.5,811.5Q555,840 480,840ZM592,648L440,496L440,280L520,280L520,464L648,592L592,648Z"
    readonly property string settingsPath: "M480,864q-30,0 -51,-21t-21,-51h144q0,30 -21,51t-51,21ZM192,744v-72h48v-240q0,-88 55.5,-155T439,196q-5,17 -7,34t-2,34q0,59 23.5,109.5T517,461q40,37 92,56t111,14v141h48v72L192,744ZM664,456 L652,400q-14,-5 -26.5,-11.5T602,372l-55,17 -32,-55 41,-40q-3,-14 -3,-29t3,-29l-41,-39 32,-56 54,16q11,-11 24,-18t27,-11l13,-56h64l13,56q14,5 27.5,11.5T793,157l54,-15 32,55 -40,38q3,14 2.5,29.5T838,294l41,39 -32,55 -55,-16q-11,10 -23.5,16.5T742,400l-14,56h-64ZM697,336q30,0 51,-21t21,-51q0,-30 -21,-51t-51,-21q-30,0 -51,21t-21,51q0,30 21,51t51,21Z"
    readonly property string trophyPath: "M280,840L280,760L440,760L440,636Q391,625 352.5,594.5Q314,564 296,518Q221,509 170.5,452.5Q120,396 120,320L120,280Q120,247 143.5,223.5Q167,200 200,200L280,200L280,120L680,120L680,200L760,200Q793,200 816.5,223.5Q840,247 840,280L840,320Q840,396 789.5,452.5Q739,509 664,518Q646,564 607.5,594.5Q569,625 520,636L520,760L680,760L680,840L280,840ZM280,432L280,280L200,280L200,320Q200,358 222,388.5Q244,419 280,432ZM680,432Q716,419 738,388.5Q760,358 760,320L760,280L680,280L680,432Z"

    function openNotificationSettings(): void {
        KCMUtils.KCMLauncher.openSystemSettings("kcm_notifications");
        root.closeShade();
    }

    function openNotificationHistory(): void {
        openNotificationSettings();
    }

    readonly property string silentClearPath: "M24.6667 16.2733L23.7267 15.3333L20 19.06L16.2734 15.3333L15.3334 16.2733L19.06 20L15.3334 23.7267L16.2734 24.6667L20 20.94L23.7267 24.6667L24.6667 23.7267L20.94 20L24.6667 16.2733Z"
    property bool ordering: false
    property int fgsRows: 0

    function category(source, row): string {
        return String(source.data(source.index(row, 0), NotificationManager.Notifications.CategoryRole) || "");
    }

    function people(source, row): int {
        const entry = String(source.data(source.index(row, 0), NotificationManager.Notifications.DesktopEntryRole) || "");
        if (!entry.startsWith("waydroid.")) {
            return 0;
        }
        const kind = category(source, row);
        return kind === "x-kernora.android.priority" ? 2 : kind === "im.received" ? 1 : 0;
    }

    function blockKey(source, row): string {
        const index = source.index(row, 0);
        if (source.data(index, NotificationManager.Notifications.IsGroupRole)) {
            return "g" + (source.data(index, NotificationManager.Notifications.DesktopEntryRole) || source.data(index, NotificationManager.Notifications.ApplicationNameRole) || "")
                + "|" + (source.data(index, NotificationManager.Notifications.OriginNameRole) || "");
        }
        return "n" + source.data(index, NotificationManager.Notifications.IdRole);
    }

    function stamp(source, row): real {
        const index = source.index(row, 0);
        const updated = category(source, row).startsWith("x-kernora.timer.") ? null : source.data(index, NotificationManager.Notifications.UpdatedRole);
        const created = source.data(index, NotificationManager.Notifications.CreatedRole);
        return Math.max(updated ? new Date(updated).getTime() || 0 : 0, created ? new Date(created).getTime() || 0 : 0);
    }

    function silentTargets(lead) {
        const cards = [];
        for (const card of lead.parent ? lead.parent.children : []) {
            if (card.magnet === silentMagnet && card.position >= 0) {
                cards[card.position] = card;
            }
        }
        const center = lead.position;
        if (center < 0 || cards[center] !== lead) {
            return null;
        }
        const unit = (card, listener) => ({
            items: [card],
            closer: card,
            dismissible: card.clearable,
            listener: listener
        });
        const targets = [null, null, null, unit(lead, true), null, null, null];
        for (let d = 1; d <= 3; ++d) {
            const above = cards[center - d];
            if (above) {
                targets[3 - d] = unit(above, 3 - d > 0);
            }
            const below = cards[center + d];
            if (below) {
                targets[3 + d] = unit(below, 3 + d < 6);
            }
        }
        return targets;
    }

    function orderNewestFirst(view, source): void {
        const items = view.items;
        if (ordering || items.count !== source.count) {
            return;
        }
        ordering = true;
        const main = view === shadeModel;
        let hunId = main && Globals.headsUp.handoffId !== null && !Globals.headsUp.handoffSettled ? Globals.headsUp.handoffId : null;
        if (main && hunId === null && (fullRep.shown || regroupAfterClose.running) && list.promotedId !== null) {
            hunId = list.promotedId;
        }
        let promotedGroup = -1;
        let pruned = -1;
        const held = fullRep.shown ? view.heldOrder : null;
        const known = item => held !== null && held[item.key] !== undefined;
        const newer = (a, b) => b.stamp - a.stamp || b.row - a.row;
        const stable = (a, b) => (known(a) ? 1 : 0) - (known(b) ? 1 : 0) || (known(a) ? held[a.key] - held[b.key] : newer(a, b));
        const blocks = [];
        let row = 0;
        while (row < source.count) {
            const block = {
                row: row,
                key: blockKey(source, row),
                stamp: stamp(source, row),
                critical: source.data(source.index(row, 0), NotificationManager.Notifications.UrgencyRole) === NotificationManager.Notifications.CriticalUrgency,
                colorized: !source.data(source.index(row, 0), NotificationManager.Notifications.IsGroupRole) && category(source, row) === "x-kernora.timer.expired",
                people: source.data(source.index(row, 0), NotificationManager.Notifications.IsGroupRole) ? 0 : people(source, row),
                children: []
            };
            ++row;
            let promoted = false;
            while (row < source.count && source.data(source.index(row, 0), NotificationManager.Notifications.IsInGroupRole)) {
                const child = { row: row, key: blockKey(source, row), stamp: stamp(source, row) };
                if (hunId !== null && source.data(source.index(row, 0), NotificationManager.Notifications.IdRole) === hunId) {
                    blocks.push({ row: row, key: child.key, stamp: child.stamp, critical: false, colorized: false, promoted: true, children: [] });
                    promoted = true;
                    ++row;
                    continue;
                }
                child.people = people(source, row);
                block.children.push(child);
                block.stamp = Math.max(block.stamp, child.stamp);
                block.critical = block.critical || source.data(source.index(row, 0), NotificationManager.Notifications.UrgencyRole) === NotificationManager.Notifications.CriticalUrgency;
                ++row;
            }
            block.children.sort(stable);
            if (block.children.length > 0) {
                block.people = Math.min(...block.children.map(child => child.people));
            }
            if (promoted) {
                promotedGroup = block.row;
                if ((source.data(source.index(block.row, 0), NotificationManager.Notifications.GroupChildrenCountRole) || 0) < 3) {
                    pruned = block.row;
                }
            }
            block.open = Boolean(source.data(source.index(block.row, 0), NotificationManager.Notifications.IsGroupExpandedRole));
            blocks.push(block);
        }
        blocks.sort((a, b) => (b.colorized ? 1 : 0) - (a.colorized ? 1 : 0) || (b.promoted ? 1 : 0) - (a.promoted ? 1 : 0) || (b.critical ? 1 : 0) - (a.critical ? 1 : 0) || (b.people || 0) - (a.people || 0) || stable(a, b));
        const rows = [];
        const order = {};
        for (const block of blocks) {
            rows.push(block.row);
            order[block.key] = rows.length;
            for (const child of block.children) {
                rows.push(child.row);
                order[child.key] = rows.length;
            }
        }
        view.heldOrder = fullRep.shown ? order : null;
        for (let position = 0; position < rows.length; ++position) {
            let current = position;
            while (current < items.count && items.get(current).model.index !== rows[position]) {
                ++current;
            }
            if (current < items.count && current !== position) {
                items.move(current, position, 1);
            }
        }
        if (main) {
            if (list.promotedId !== hunId || list.prunedGroupRow !== pruned) {
                list.regroupMotion = true;
                regroupTimer.restart();
            }
            list.promotedId = hunId;
            list.promotedGroupRow = promotedGroup;
            list.prunedGroupRow = pruned;
            const overflow = {};
            blocks.forEach((block, i) => {
                if (!block.open) {
                    block.children.slice(i === 0 ? 5 : 2).forEach(child => overflow[source.data(source.index(child.row, 0), NotificationManager.Notifications.IdRole)] = true);
                }
            });
            list.overflowRows = overflow;
            fgsRows = blocks.filter(block => block.colorized).length;
        }
        ordering = false;
        shelf.due = true;
    }

    property bool clearing: false
    property bool clearingSilentOnly: false
    property bool closeAfterClear: false
    property bool silentHeaderFading: false

    function cardsToClear(silentOnly) {
        const cards = [];
        if (!silentOnly) {
            for (let position = 0; position < list.count; ++position) {
                const item = list.itemAtIndex(position);
                if (item && item.visible && item.clearable && !item.ongoing) {
                    cards.push(item);
                }
            }
        }
        const footer = list.footerItem;
        if (footer && footer.visible) {
            const silent = [];
            for (const child of footer.children) {
                if (typeof child.clearAway === "function" && child.clearable) {
                    silent.push(child);
                }
            }
            silent.sort((a, b) => a.y - b.y);
            cards.push(...silent);
        }
        return cards.filter(card => {
            const point = card.mapToItem(list, 0, 0);
            return point.y < list.height && point.y + card.height > 0;
        });
    }

    function clearAll(silentOnly: bool): void {
        if (clearing) {
            return;
        }
        clearing = true;
        clearingSilentOnly = silentOnly;
        closeAfterClear = !silentOnly || !root.clearableIn(historyModel, root.historyRows);
        silentHeaderFading = true;
        const cards = [];
        for (const card of cardsToClear(silentOnly)) {
            if (card.groupFolded === true && cards.length > 0) {
                cards[cards.length - 1].push(card);
            } else {
                cards.push([card]);
            }
        }
        let step = 60;
        let delay = 0;
        for (let i = cards.length - 1; i >= 0; --i) {
            cards[i].forEach(card => card.clearAway(Math.round(delay * M3.motionScale)));
            if (i > 0) {
                step = Math.max(30, step - 5);
                delay += step;
            }
        }
        clearFinish.interval = Math.max(1, Math.round((cards.length > 0 ? delay + 200 : 0) * M3.motionScale));
        clearFinish.restart();
    }

    function finishClear(): void {
        const leftovers = cardsToClear(clearingSilentOnly);
        if (clearingSilentOnly) {
            root.closeClearable(silentModel);
        } else {
            root.clearAllNotifications();
        }
        clearing = false;
        silentHeaderFading = false;
        if (closeAfterClear) {
            root.closeShade();
        }
        Qt.callLater(() => {
            for (const card of leftovers) {
                if (card) {
                    card.resetClear();
                }
            }
        });
    }

    Timer {
        id: clearFinish
        onTriggered: fullRep.finishClear()
    }

    footer: Item {
        id: pageFooter
        implicitHeight: fullRep.inShade ? 0 : 8 + footerButtons.implicitHeight + 4

        Item {
            id: footerButtons
            parent: fullRep.inShade ? list.contentItem : pageFooter
            x: fullRep.inShade ? 0 : 4
            y: fullRep.inShade ? list.originY + (list.contentHeight + list.heightLag) * fullRep.stackFraction + 14 : 8
            width: (parent ? parent.width : 0) - x * 2
            height: implicitHeight
            visible: !fullRep.inShade || (list.count > 0 || root.silentRows > 0) && opacity > 0
            opacity: !fullRep.inShade || fullRep.footerFits ? 1 : 0
            implicitHeight: 48

            Behavior on opacity {
                enabled: fullRep.shown && !fullRep.opening && fullRep.stackFraction >= 1
                NumberAnimation {
                    duration: Math.round(260 * M3.motionScale)
                    easing.type: Easing.Bezier
                    easing.bezierCurve: fullRep.footerFits ? [0.4, 0, 1, 1, 1, 1] : [0, 0, 0.8, 1, 1, 1]
                }
            }

            Components.FooterButton {
                id: historyButton
                fill: fullRep.inShade ? MShade.tile : M3.surfaceContainerHigh
                anchors.left: parent.left
                path: fullRep.historyPath
                description: i18nd("kernora-notifications", "Notification history")
                onClicked: fullRep.openNotificationHistory()
            }

            Components.FooterButton {
                id: clearAllButton
                fill: fullRep.inShade ? MShade.tile : M3.surfaceContainerHigh
                readonly property bool shown: root.hasClearable
                anchors {
                    left: historyButton.right
                    right: settingsButton.left
                    leftMargin: 8
                    rightMargin: 8
                }
                text: i18nd("kernora-notifications", "Clear all")
                description: i18nd("kernora-notifications", "Clear all notifications.")
                opacity: shown ? 1 : 0
                visible: opacity > 0
                enabled: shown
                Behavior on opacity {
                    NumberAnimation {
                        duration: Math.round(360 * M3.motionScale)
                        easing.type: Easing.Bezier
                        easing.bezierCurve: clearAllButton.shown ? [0.4, 0, 1, 1, 1, 1] : [0, 0, 0.8, 1, 1, 1]
                    }
                }
                onClicked: fullRep.clearAll(false)
            }

            Components.FooterButton {
                id: settingsButton
                fill: fullRep.inShade ? MShade.tile : M3.surfaceContainerHigh
                anchors.right: parent.right
                path: fullRep.settingsPath
                description: i18nd("kernora-notifications", "Notification settings")
                visible: KConfig.KAuthorized.authorizeControlModule("kcm_notifications")
                onClicked: fullRep.openNotificationSettings()
            }
        }
    }

    PlasmaComponents3.ScrollView {
        id: scrollView
        anchors {
            fill: parent
            leftMargin: fullRep.inShade ? 0 : 4
            rightMargin: fullRep.inShade ? 0 : 4
            topMargin: fullRep.inShade ? 5 : 0
            bottomMargin: fullRep.inShade ? 5 : 0
        }
        leftPadding: fullRep.inShade ? 16 : 0
        rightPadding: fullRep.inShade ? 16 : 0
        background: null
        focus: true
        T.ScrollBar.vertical.policy: T.ScrollBar.AlwaysOff

        contentItem: ListView {
            id: list
            width: scrollView.availableWidth
            onClipChanged: {
                if (fullRep.inShade && clip) {
                    clip = false;
                }
            }
            focus: true
            currentIndex: -1
            interactive: !fullRep.inShade
            cacheBuffer: fullRep.inShade && !fullRep.opening ? 2400 : 320
            property bool sliding: false

            topMargin: fullRep.inShade ? 11 : 4
            bottomMargin: fullRep.inShade ? 73 : 4
            displayMarginEnd: Math.ceil(Math.max(0, -heightLag))
            spacing: M3.slabGap

            readonly property int allRows: count + root.silentRows
            property real rowsChangedAt: 0
            property real lastContentY: 0

            onAllRowsChanged: {
                rowsChangedAt = Date.now();
                stretch.cancel();
                shelf.due = true;
            }
            onContentYChanged: {
                const delta = contentY - lastContentY;
                lastContentY = contentY;
                shelf.due = true;
                if (!sliding && delta < -0.5 && atYEnd && !dragging && !flicking && !fullRep.opening && Date.now() - rowsChangedAt < 800) {
                    contentShift.from = contentLift.y + delta;
                    contentShift.restart();
                }
            }
            readonly property real heightLag: heightMove.value
            property Item dissolveCard: null
            property Item dissolveTail: null
            property real dissolveAt: 0
            property real dissolveTop: 0
            property real dissolveSpan: 0
            property real dissolveTopRadius: 0
            property real dissolveProgress: 0
            property bool growDirty: false
            function clampGrowth(): void {
                const rows = [];
                for (const c of contentItem.children) {
                    if (c.stackIndex !== undefined && c.settledHeight !== undefined && c.visible && c.pinned !== true) {
                        rows.push(c);
                    }
                }
                rows.sort((a, b) => a.stackIndex - b.stackIndex);
                let excess = 0;
                let rising = false;
                for (const c of rows) {
                    excess += c.height - c.settledHeight;
                    rising = rising || c.rising;
                    if (c.joinBelow && !c.leaving) {
                        c.growClip = c.rising && c.morphRising ? Math.max(0, Math.min(c.height, c.height - c.settledHeight)) : 0;
                        continue;
                    }
                    c.growClip = rising && !c.leaving ? Math.max(0, Math.min(c.height, excess)) : 0;
                    excess = 0;
                    rising = false;
                }
            }
            Connections {
                target: list.Window.window
                enabled: list.growDirty
                function onAfterAnimating() {
                    list.growDirty = false;
                    list.clampGrowth();
                }
            }
            function kickOverlaps(): void {
                if (!overlapFrame.running) {
                    overlapFrame.start();
                }
            }
            function avoidOverlaps(): void {
                const rows = [];
                for (const c of contentItem.children) {
                    if (c.stackIndex !== undefined && c.visible && c.pinned !== true) {
                        rows.push(c);
                    }
                }
                rows.sort((a, b) => a.stackIndex - b.stackIndex || Number(b.stackTransient) - Number(a.stackTransient));
                let minClip = -1e9;
                let lastTransient = null;
                let transientClip = -1e9;
                let moving = false;
                for (const c of rows) {
                    const top = c.visualTop;
                    c.overlapTop = Math.round(Math.max(minClip - top, 0));
                    if (lastTransient !== null) {
                        lastTransient.overlapBottom = Math.round(Math.max(transientClip - top, 0));
                    }
                    if (c.stackTransient) {
                        lastTransient = c;
                        transientClip = Math.max(minClip, top + c.stackHeight + spacing);
                    } else {
                        minClip = Math.max(minClip, top + c.stackHeight + spacing);
                        lastTransient = null;
                        c.overlapBottom = 0;
                    }
                    if (c.stackMoving) {
                        moving = true;
                    }
                }
                if (lastTransient !== null) {
                    lastTransient.overlapBottom = 0;
                }
                let boxClip = 1e9;
                for (const c of rows) {
                    if (c.isGhost === true) {
                        boxClip = c.visualTop + c.stackHeight - c.overlapBottom;
                    }
                }
                for (const c of contentItem.children) {
                    if (c.pinned === true) {
                        c.overlapTop = 0;
                        c.overlapBottom = Math.round(Math.max(0, c.visualTop + c.stackHeight - boxClip));
                    }
                }
                if (!moving) {
                    overlapFrame.stop();
                }
            }
            FrameAnimation {
                id: overlapFrame
            }
            Connections {
                target: list.Window.window
                enabled: overlapFrame.running
                function onAfterAnimating() {
                    list.avoidOverlaps();
                }
            }
            function toStart(): void {
                if (fullRep.inShade && !moving) {
                    contentY = originY - topMargin;
                }
            }
            property real lastContentHeight: 0
            onContentHeightChanged: {
                const delta = contentHeight - lastContentHeight;
                lastContentHeight = contentHeight;
                shelf.due = true;
                if (fullRep.opening) {
                    toStart();
                }
                if (Math.abs(delta) > 0.5 && !fullRep.opening && Date.now() - rowsChangedAt < 120) {
                    heightMove.shift(-delta);
                }
            }
            Component.onCompleted: contentItem.transform = [contentLift]

            PhysicsMove {
                id: heightMove
            }

            Translate {
                id: contentLift
            }

            NumberAnimation {
                id: dissolveAnim
                target: list
                property: "dissolveProgress"
                from: 0
                to: 1
                duration: Math.round(464 * M3.motionScale)
                easing.type: Easing.BezierSpline
                easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
            }

            Component {
                id: headerGhost
                Rectangle {
                    id: ghost
                    property real full: 0
                    property real topRadius: 0
                    property real bottomRadius: 0
                    property int count: 0
                    property bool open: false
                    property alias applicationName: ghostInterface.applicationName
                    property alias applicationIconSource: ghostInterface.applicationIconSource
                    property alias iconName: ghostInterface.iconName
                    property alias desktopEntry: ghostInterface.desktopEntry
                    property alias notifyRcName: ghostInterface.notifyRcName
                    property alias originName: ghostInterface.originName
                    property alias notificationId: ghostInterface.notificationId
                    property alias time: ghostInterface.time
                    readonly property real shift: list.dissolveSpan * list.dissolveProgress
                    property int stackIndex: 0
                    readonly property bool isGhost: true
                    readonly property bool stackTransient: true
                    readonly property bool stackMoving: true
                    property real baseY: 0
                    readonly property real visualTop: baseY
                    readonly property real stackHeight: Math.max(0, list.dissolveSpan - shift)
                    property real overlapTop: 0
                    property real overlapBottom: 0
                    Component.onCompleted: {
                        baseY = y;
                        y = Qt.binding(() => ghost.baseY + ghost.overlapTop);
                        list.kickOverlaps();
                    }
                    z: 0.5
                    height: Math.max(0, Math.min(full - shift, stackHeight - overlapBottom) - overlapTop)
                    visible: stackHeight > 0
                    clip: true
                    color: fullRep.cardColor
                    topLeftRadius: topRadius
                    topRightRadius: topRadius
                    bottomLeftRadius: bottomRadius
                    bottomRightRadius: bottomRadius

                    Item {
                        id: ghostContent
                        x: 16
                        y: 16 - ghost.shift - ghost.overlapTop
                        width: ghost.width - 32
                        height: 40

                        Components.AppBadge {
                            modelInterface: ghostInterface
                        }

                        Components.TopLine {
                            x: 56
                            y: 20 - height / 2
                            width: parent.width - 56 - ghostExpand.width - 18
                            header: true
                            modelInterface: ghostInterface
                        }

                        Components.ExpandButton {
                            id: ghostExpand
                            anchors.right: parent.right
                            y: 20 - height / 2
                            number: ghost.count
                            expanded: ghost.open
                        }

                        Components.ModelInterface {
                            id: ghostInterface
                            inHistory: true
                            groupHeader: true
                        }
                    }

                    SequentialAnimation {
                        running: true
                        NumberAnimation {
                            target: ghostContent
                            property: "opacity"
                            to: 0
                            duration: Math.round(209 * M3.motionScale)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                        }
                        PauseAnimation {
                            duration: Math.round(255 * M3.motionScale)
                        }
                        ScriptAction {
                            script: ghost.destroy()
                        }
                    }
                }
            }

            Components.CardSpring {
                id: contentShift
                target: contentLift
                property: "y"
                to: 0
            }

            KeyNavigation.up: dndButton

            Keys.onDeletePressed: {
                var idx = historyModel.index(shadeModel.rowAt(currentIndex), 0);
                if (historyModel.data(idx, NotificationManager.Notifications.ClosableRole)) {
                    historyModel.close(idx);
                }
            }
            Keys.onEnterPressed: event => { Keys.returnPressed(event) }
            Keys.onReturnPressed: {
                var idx = historyModel.index(shadeModel.rowAt(currentIndex), 0);
                if (historyModel.data(idx, NotificationManager.Notifications.HasDefaultActionRole)) {
                    historyModel.invokeDefaultAction(idx);
                    return;
                }

                var urls = historyModel.data(idx, NotificationManager.Notifications.UrlsRole);
                if (urls && urls.length === 1) {
                    Qt.openUrlExternally(urls[0]);
                    return;
                }

            }
            Keys.onLeftPressed: setGroupExpanded(shadeModel.rowAt(currentIndex), LayoutMirroring.enabled)
            Keys.onRightPressed: setGroupExpanded(shadeModel.rowAt(currentIndex), !LayoutMirroring.enabled)

            Keys.onPressed: event => {
                switch (event.key) {
                case Qt.Key_Home:
                    currentIndex = 0;
                    break;
                case Qt.Key_End:
                    currentIndex = count - 1;
                    break;
                }
            }

            property int gutsGroupRow: -1
            property real gutsGroupChildren: 0
            property real gutsGroupGaps: 0
            property real gutsGroupFold: 1
            Behavior on gutsGroupFold {
                Components.CardSpring {}
            }

            function foldGroup(position, row) {
                let sum = 0;
                const last = groupEnd(position);
                let shown = 0;
                for (let k = position + 1; k <= last; ++k) {
                    if (overflowAt(k)) {
                        continue;
                    }
                    const item = itemAtIndex(k);
                    sum += item ? item.implicitHeight : 0;
                    ++shown;
                }
                gutsGroupChildren = sum;
                gutsGroupGaps = shown * spacing;
                gutsGroupRow = row;
                gutsGroupFold = 0;
            }

            property var promotedId: null
            property int promotedGroupRow: -1
            property int prunedGroupRow: -1
            property bool regroupMotion: false
            property var overflowRows: ({})
            Timer {
                id: regroupTimer
                interval: 100
                onTriggered: list.regroupMotion = false
            }

            function grouped(m) {
                if (!m || !m.isInGroup || (promotedId !== null && m.notificationId === promotedId)) {
                    return false;
                }
                return prunedGroupRow < 0 || historyModel.groupIndex(historyModel.index(m.index, 0)).row !== prunedGroupRow;
            }

            function overflowAt(position) {
                if (position < 0 || position >= shadeModel.items.count || overflowRows[shadeModel.items.get(position).model.notificationId] !== true) {
                    return false;
                }
                const item = itemAtIndex(position);
                return !item || item.unfold <= 0;
            }

            function inGroupAt(position) {
                return position >= 0 && position < shadeModel.items.count && grouped(shadeModel.items.get(position).model) && !overflowAt(position);
            }

            function blockOf(row: Item): var {
                let first = row;
                let last = row;
                for (let p = row.position - 1; p >= 0; --p) {
                    const item = itemAtIndex(p);
                    if (!item || !item.joinBelow) {
                        break;
                    }
                    first = item;
                }
                for (let p = row.position + 1; last.joinBelow; ++p) {
                    const item = itemAtIndex(p);
                    if (!item) {
                        break;
                    }
                    last = item;
                }
                return { top: first.y, height: last.y + last.height - last.gap - first.y, radius: last.baseBottom };
            }

            function mouldOf(row: Item): var {
                let last = row;
                for (let p = row.position + 1; last.joinBelow && !last.cut; ++p) {
                    const item = itemAtIndex(p);
                    if (!item) {
                        break;
                    }
                    last = item;
                }
                return {
                    below: last === row ? 0 : Math.max(0, last.y + Math.min(last.clipBottom, last.height - last.gap) - row.y - row.height),
                    corner: last.cut ? last.floorCorner : last.wantBottom
                };
            }

            function tailAfter(position) {
                if (position < 0) {
                    return false;
                }
                for (let p = position + 1; p < shadeModel.items.count; ++p) {
                    if (!overflowAt(p)) {
                        return false;
                    }
                }
                return true;
            }

            function groupEnd(position) {
                let last = position;
                while (last + 1 < shadeModel.items.count && grouped(shadeModel.items.get(last + 1).model)) {
                    ++last;
                }
                return last;
            }

            MagneticSwipe {
                id: silentMagnet
                findTargets: lead => fullRep.silentTargets(lead)
                onDismissed: closer => {
                    if (closer) {
                        silentModel.close(silentModel.index(closer.index, 0));
                    }
                }
            }

            MagneticSwipe {
                id: shadeMagnet
                findTargets: lead => list.magnetTargets(lead)
                onDismissed: closer => {
                    if (closer) {
                        historyModel.close(historyModel.index(closer.index, 0));
                    }
                }
            }

            function magnetUnit(from, to) {
                const items = [];
                for (let p = from; p <= to; ++p) {
                    const item = itemAtIndex(p);
                    if (item) {
                        items.push(item);
                    }
                }
                const head = shadeModel.items.get(from).model;
                return {
                    items: items,
                    closer: itemAtIndex(from),
                    dismissible: Boolean(head.isGroup || head.closable),
                    listener: true
                };
            }

            function magnetTargets(lead) {
                const count = shadeModel.items.count;
                const pos = lead.position;
                if (pos < 0 || pos >= count) {
                    return null;
                }
                const data = p => shadeModel.items.get(p).model;
                let header = -1;
                if (grouped(data(pos))) {
                    header = pos;
                    while (header > 0 && grouped(data(header))) {
                        --header;
                    }
                    if (!data(header).isGroup) {
                        header = -1;
                    }
                }
                const container = [];
                let center = -1;
                let headerUnit = null;
                if (header >= 0 && data(header).isGroupExpanded) {
                    headerUnit = magnetUnit(header, header);
                    headerUnit.listener = false;
                    for (let p = header + 1; p <= groupEnd(header); ++p) {
                        if (p === pos) {
                            center = container.length;
                        }
                        container.push(magnetUnit(p, p));
                    }
                } else {
                    let p = 0;
                    while (p < count) {
                        const end = data(p).isGroup ? groupEnd(p) : p;
                        if (pos >= p && pos <= end) {
                            center = container.length;
                        }
                        container.push(magnetUnit(p, end));
                        p = end + 1;
                    }
                }
                if (center < 0) {
                    return null;
                }
                const targets = [null, null, null, container[center], null, null, null];
                for (let d = 1; d <= 3; ++d) {
                    const above = container[center - d];
                    if (above) {
                        above.listener = 3 - d > 0;
                        targets[3 - d] = above;
                    }
                    const below = container[center + d];
                    if (below) {
                        below.listener = 3 + d < 6;
                        targets[3 + d] = below;
                    }
                }
                if (headerUnit) {
                    for (let i = 3; i >= 0; --i) {
                        if (targets[i] === null) {
                            targets[i] = headerUnit;
                            break;
                        }
                    }
                }
                return targets;
            }

            function flyGroup(position) {
                shadeMagnet.fly(magnetUnit(position, groupEnd(position)), width, 200, true);
            }

            property bool groupMotion: false
            Timer {
                id: groupMotionTimer
                interval: 250
                onTriggered: list.groupMotion = false
            }

            function setGroupExpanded(row, expanded) {
                groupMotion = true;
                groupMotionTimer.restart();
                var rowIdx = historyModel.index(row, 0);
                var persistentRowIdx = historyModel.makePersistentModelIndex(rowIdx);
                var persistentGroupIdx = historyModel.makePersistentModelIndex(historyModel.groupIndex(rowIdx));

                historyModel.setData(rowIdx, expanded, NotificationManager.Notifications.IsGroupExpandedRole);
                fullRep.orderNewestFirst(shadeModel, historyModel);

                if (!persistentRowIdx || !persistentRowIdx.valid) {
                    if (persistentGroupIdx && persistentGroupIdx.valid) {
                        list.positionViewAtIndex(shadeModel.positionOf(persistentGroupIdx.row), ListView.Contain);
                        if (list.currentIndex > -1) {
                            list.currentIndex = shadeModel.positionOf(persistentGroupIdx.row);
                        }
                    }
                }
            }

            highlightMoveDuration: 0
            highlightResizeDuration: 0
            highlight: Rectangle {
                z: 2
                color: "transparent"
                radius: 8
                border.width: 2
                border.color: M3.primary
                visible: list.activeFocus
            }

            section {
                property: "desktopEntry"
                criteria: ViewSection.FullString
            }

            footer: Column {
                id: silentSection

                readonly property real shift: sectionTranslate.y
                property real oldY: -1
                property int oldListCount: -1

                width: ListView.view.width
                visible: fullRep.bar && root.silentRows > 0
                height: visible ? implicitHeight : 0
                topPadding: list.count > 0 ? 19.5 : 0
                spacing: 2

                onYChanged: {
                    if (oldY >= 0 && oldListCount !== list.count && !fullRep.opening) {
                        sectionShift.from = oldY - y;
                        sectionShift.restart();
                    }
                    oldY = y;
                    oldListCount = list.count;
                }

                transform: Translate {
                    id: sectionTranslate
                }

                Components.CardSpring {
                    id: sectionShift
                    target: sectionTranslate
                    property: "y"
                    to: 0
                }

                Item {
                    id: silentHeader

                    readonly property bool clearable: {
                        silentModel.activeJobsCount;
                        for (let row = 0; row < root.silentRows; ++row) {
                            if (silentModel.data(silentModel.index(row, 0), NotificationManager.Notifications.ClosableRole)) {
                                return true;
                            }
                        }
                        return false;
                    }

                    width: parent.width
                    height: 45
                    transform: Translate {
                        y: (silentSection.y + silentHeader.y - list.originY) * (fullRep.stackFraction - 1)
                    }
                    opacity: fullRep.silentHeaderFading ? 0 : 1
                    visible: room > 0
                    readonly property real room: fullRep.floorAt - 5 - silentSection.y - y - sectionTranslate.y + list.contentY - (silentSection.y + y - list.originY) * (fullRep.stackFraction - 1)

                    Behavior on opacity {
                        NumberAnimation {
                            duration: Math.round(260 * M3.motionScale)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: fullRep.silentHeaderFading ? [0, 0, 0.8, 1, 1, 1] : [0.4, 0, 1, 1, 1, 1]
                        }
                    }

                    TapHandler {
                        onTapped: fullRep.openNotificationSettings()
                    }

                    Item {
                        width: parent.width
                        height: Math.max(0, Math.min(parent.height, silentHeader.room))
                        clip: silentHeader.room < parent.height

                        Item {
                            width: parent.width
                            height: silentHeader.height

                            MText {
                                anchors {
                                    left: parent.left
                                    leftMargin: 16
                                    right: silentClear.visible ? silentClear.left : parent.right
                                    rightMargin: silentClear.visible ? 0 : 16
                                    verticalCenter: parent.verticalCenter
                                }
                                role: "bodyMedium"
                                color: M3.surfaceContent
                                text: i18nd("kernora-notifications", "Silent")
                            }

                            T.AbstractButton {
                                id: silentClear

                                anchors {
                                    right: parent.right
                                    rightMargin: 4
                                    verticalCenter: parent.verticalCenter
                                }
                                width: 48
                                height: 48
                                visible: silentHeader.clearable
                                focusPolicy: Qt.TabFocus
                                Accessible.name: i18nd("kernora-notifications", "Clear all silent notifications")
                                background: null
                                contentItem: Item {
                                    Components.AospGlyph {
                                        anchors.centerIn: parent
                                        size: 40
                                        viewport: 40
                                        color: M3.surfaceVariantContent
                                        path: fullRep.silentClearPath
                                    }
                                }
                                onClicked: fullRep.clearAll(true)
                            }
                        }
                    }
                }

                Repeater {
                    model: DelegateModel {
                        id: silentShade

                        property var heldOrder: null

                        model: fullRep.bar && fullRep.shown ? silentModel : null

                        readonly property Connections heldReset: Connections {
                            target: fullRep
                            function onShownChanged() {
                                if (!fullRep.shown) {
                                    silentShade.heldOrder = null;
                                }
                            }
                        }

                        readonly property Connections orderWatcher: Connections {
                            target: silentShade.items
                            function onChanged() {
                                fullRep.orderNewestFirst(silentShade, silentModel);
                            }
                        }

                        delegate: silentCardComponent
                    }
                }
            }

            Component {
                id: silentCardComponent

                    DraggableDelegate {
                        id: silentCard

                        required property int index
                        required property var model
                        readonly property int position: DelegateModel.itemsIndex
                        readonly property bool clearable: Boolean(model.closable)
                        readonly property real sectionY: parent ? parent.y : 0
                        readonly property real sectionShift: parent && parent.shift !== undefined ? parent.shift : 0
                        property real clearProgress: 0

                        function clearAway(delay: int): void {
                            silentClearAnim.delay = delay;
                            silentClearAnim.restart();
                        }

                        function resetClear(): void {
                            silentClearAnim.stop();
                            clearProgress = 0;
                        }

                        SequentialAnimation {
                            id: silentClearAnim
                            property int delay: 0
                            PauseAnimation {
                                duration: silentClearAnim.delay
                            }
                            NumberAnimation {
                                target: silentCard
                                property: "clearProgress"
                                to: 1
                                duration: Math.round(200 * M3.motionScale)
                                easing.type: Easing.BezierSpline
                                easing.bezierCurve: [0.4, 0, 1, 1, 1, 1]
                            }
                        }

                        property real oldY: -1
                        property int oldRows: -1

                        onYChanged: {
                            if (oldY >= 0 && oldRows !== root.silentRows && !fullRep.opening) {
                                silentShift.from = oldY - y;
                                silentShift.restart();
                            }
                            oldY = y;
                            oldRows = root.silentRows;
                        }

                        transform: [
                            Translate {
                                id: silentLift
                            },
                            Translate {
                                y: (silentCard.sectionY + silentCard.y - list.originY) * (fullRep.stackFraction - 1)
                            },
                            Translate {
                                x: silentCard.clearProgress * (silentCard.width + 4) + silentCard.swipeX
                            }
                        ]

                        Components.CardSpring {
                            id: silentShift
                            target: silentLift
                            property: "y"
                            to: 0
                        }

                        width: list.width
                        leftPadding: 16
                        rightPadding: 16
                        topPadding: 16
                        bottomPadding: 16
                        readonly property real viewTop: 5 + sectionY + y + silentLift.y + sectionShift - list.contentY
                                                        + (sectionY + y - list.originY) * (fullRep.stackFraction - 1)
                        readonly property real cutRoom: fullRep.inShade ? fullRep.floorAt - viewTop : 1e9
                        readonly property bool cut: cutRoom < height * fullRep.stackFraction
                        readonly property bool nearFloor: fullRep.inShade && viewTop + height > fullRep.floorAt - 50
                        bottomInset: Math.max(height * (1 - fullRep.stackFraction), Math.min(height, height - cutRoom))
                        clip: silentDelegate.gutsShown || silentDelegate.morphing
                        magnet: silentMagnet
                        draggable: !silentDelegate.gutsShown && !fullRep.clearing && !fullRep.held
                                   && (silentCard.model.type !== NotificationManager.Notifications.JobType || silentCard.clearable)
                        onDismissRequested: silentModel.close(silentModel.index(silentCard.index, 0))

                        background: Components.CardPlate {
                            visible: silentCard.cutRoom > 0
                            color: fullRep.cardColor
                            topRadius: Math.max(silentCard.position === 0 ? M3.cornerCard : M3.cornerCardInner, silentCard.swipeTop * M3.cornerCard,
                                                silentCard.nearFloor ? fullRep.bendAt(silentCard.viewTop) * M3.cornerCard : 0)
                            bottomRadius: Math.max(silentCard.position === root.silentRows - 1 ? M3.cornerCard : M3.cornerCardInner, silentCard.swipeBottom * M3.cornerCard,
                                                   silentCard.nearFloor ? fullRep.bendAt(silentCard.viewTop + silentCard.height) * M3.cornerCard : 0)
                        }

                        HoverHandler {
                            id: silentHover
                        }

                        TapHandler {
                            enabled: !fullRep.held
                            dragThreshold: 8
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            longPressThreshold: 0.4
                            onLongPressed: {
                                const pos = silentDelegate.mapFromItem(silentCard, point.position.x, point.position.y);
                                silentDelegate.openMenu(pos.x, pos.y);
                            }
                            onTapped: (eventPoint, button) => {
                                if (button === Qt.RightButton) {
                                    const pos = silentDelegate.mapFromItem(silentCard, eventPoint.position.x, eventPoint.position.y);
                                    silentDelegate.openMenu(pos.x, pos.y);
                                } else if (silentDelegate.modelInterface.jobOpenUrl !== "") {
                                    silentDelegate.modelInterface.openUrl(silentDelegate.modelInterface.jobOpenUrl);
                                } else if (silentCard.model.hasDefaultAction) {
                                    silentModel.invokeDefaultAction(silentModel.index(silentCard.index, 0));
                                }
                            }
                        }

                        contentItem: Item {
                            implicitWidth: silentDelegate.implicitWidth
                            implicitHeight: silentDelegate.implicitHeight

                            Item {
                                x: -silentCard.leftPadding
                                y: -silentCard.topPadding
                                width: silentCard.width
                                height: Math.max(0, silentCard.height - silentCard.bottomInset)
                                clip: silentCard.bottomInset > 0

                                Delegates.DelegateHistory {
                                    id: silentDelegate
                                    x: silentCard.leftPadding
                                    y: silentCard.topPadding
                                    width: silentCard.availableWidth
                                    height: silentCard.availableHeight
                                    gutsTopRadius: silentCard.position === 0 ? M3.cornerCard : M3.cornerCardInner
                                    gutsBottomRadius: silentCard.position === root.silentRows - 1 ? M3.cornerCard : M3.cornerCardInner
                                    opacity: silentCard.swipeFade * (1 - Math.min(1, silentCard.clearProgress * (silentCard.width + 4) / Math.max(1, silentCard.width) / 0.6))
                                    modelInterface: Components.ModelInterface {
                                        notificationType: silentCard.model.type
                                        notificationId: silentCard.model.notificationId
                                        inHistory: true
                                        revealButtons: silentHover.hovered
                                        applicationName: silentCard.model.applicationName
                                        applicationIconSource: silentCard.model.applicationIconName
                                        desktopEntry: silentCard.model.desktopEntry || ""
                                        notifyRcName: silentCard.model.notifyRcName || ""
                                        originName: silentCard.model.originName || ""
                                        time: silentCard.model.updated || silentCard.model.created
                                        configurable: silentCard.model.configurable
                                        closable: silentCard.model.closable
                                        summary: silentCard.model.summary
                                        body: silentCard.model.body || ""
                                        icon: silentCard.model.image || silentCard.model.iconName
                                        iconName: silentCard.model.iconName || ""
                                        category: silentCard.model.category || ""
                                        urls: silentCard.model.urls || []
                                        configureActionLabel: silentCard.model.configureActionLabel || ""
                                        actionNames: silentCard.model.actionNames || []
                                        actionLabels: silentCard.model.actionLabels || []
                                        jobState: silentCard.model.jobState || 0
                                        percentage: silentCard.model.percentage || 0
                                        jobError: silentCard.model.jobError || 0
                                        suspendable: !!silentCard.model.suspendable
                                        killable: !!silentCard.model.killable
                                        jobDetails: silentCard.model.jobDetails || null

                                        onBodyClicked: {
                                            if (jobOpenUrl !== "") {
                                                openUrl(jobOpenUrl);
                                            } else if (silentCard.model.hasDefaultAction) {
                                                silentModel.invokeDefaultAction(silentModel.index(silentCard.index, 0));
                                            }
                                        }
                                        onCloseClicked: silentModel.close(silentModel.index(silentCard.index, 0))
                                        onConfigureClicked: Globals.configureApp(silentCard.model.desktopEntry || "", silentCard.model.notifyRcName || "")
                                        onActionInvoked: actionName => silentModel.invokeAction(silentModel.index(silentCard.index, 0), actionName)
                                        onOpenUrl: url => {
                                            Qt.openUrlExternally(url);
                                            if (notificationType === NotificationManager.Notifications.JobType) {
                                                silentModel.close(silentModel.index(silentCard.index, 0));
                                            }
                                        }
                                        onFileActionInvoked: action => {
                                            if (action.objectName === "movetotrash" || action.objectName === "deletefile") {
                                                silentModel.close(silentModel.index(silentCard.index, 0));
                                            }
                                        }
                                        onSuspendJobClicked: silentModel.suspendJob(silentModel.index(silentCard.index, 0))
                                        onResumeJobClicked: silentModel.resumeJob(silentModel.index(silentCard.index, 0))
                                        onKillJobClicked: silentModel.killJob(silentModel.index(silentCard.index, 0))
                                    }
                                }
                            }
                        }

                        Components.DismissButton {
                            x: parent.width - width
                            shown: silentHover.hovered && !fullRep.clearing && !silentDelegate.gutsShown && !silentCard.swiping
                            visible: opacity > 0 && Boolean(silentCard.model.closable)
                            onClicked: silentCard.close()
                        }
                    }
            }

            model: DelegateModel {
                id: shadeModel

                property var heldOrder: null

                model: fullRep.shown ? historyModel : null

                readonly property Connections heldReset: Connections {
                    target: fullRep
                    function onShownChanged() {
                        if (!fullRep.shown) {
                            shadeModel.heldOrder = null;
                        }
                    }
                }

                function rowAt(position) {
                    return position >= 0 && position < items.count ? items.get(position).model.index : -1;
                }

                function positionOf(row) {
                    for (let i = 0; i < items.count; ++i) {
                        if (items.get(i).model.index === row) {
                            return i;
                        }
                    }
                    return -1;
                }

                readonly property Connections orderWatcher: Connections {
                    target: shadeModel.items
                    function onChanged() {
                        fullRep.orderNewestFirst(shadeModel, historyModel);
                    }
                }

                readonly property Connections handoffWatcher: Connections {
                    target: Globals.headsUp
                    function onHandoffIdChanged() {
                        fullRep.orderNewestFirst(shadeModel, historyModel);
                    }
                    function onHandoffSettledChanged() {
                        fullRep.orderNewestFirst(shadeModel, historyModel);
                    }
                }

                delegate: DraggableDelegate {
                    id: delegate
                    width: ListView.view.width
                    opacity: 0
                    magnet: shadeMagnet

                    required property int index
                    required property var model
                    readonly property int position: DelegateModel.itemsIndex
                    readonly property bool colorized: !model.isGroup && String(model.category || "") === "x-kernora.timer.expired"
                    readonly property bool handoff: !model.isGroup && Globals.headsUp.handoffId !== null
                                                    && model.notificationId === Globals.headsUp.handoffId
                    readonly property bool headsUpLayout: handoff && !Globals.headsUp.handoffSettled && !(position === 0 && Globals.headsUp.handoffLanded)
                    readonly property bool folded: {
                        list.count;
                        return groupChild && list.gutsGroupRow >= 0
                            && historyModel.groupIndex(historyModel.index(index, 0)).row === list.gutsGroupRow;
                    }
                    readonly property real fold: folded ? Math.max(0, list.gutsGroupFold) : 1
                    readonly property bool groupChild: list.grouped(model)
                    readonly property bool hiddenHeader: Boolean(model.isGroup) && index === list.prunedGroupRow
                    readonly property bool groupFolded: groupChild && !model.isGroupExpanded && !headsUpLayout
                    readonly property bool overflow: list.overflowRows[model.notificationId] === true
                    readonly property Item card: delegateLoader.item
                    property bool joined: false
                    property bool pullLate: false
                    property bool pullLast: false
                    property real pullStart: 0
                    property real pullRoom: 0
                    property real bottomFrom: 0
                    property real bottomTo: 0
                    readonly property bool moulded: groupChild && !groupRow && !leaving && !pinned && (joined || seamRest.running)
                    readonly property var mould: moulded ? list.mouldOf(delegate) : null
                    readonly property real plateBottom: Math.min(cutRoom, mould && mould.below > 0 || groupRow && joinBelow && growClip > 0 && !leaving && !squashed && reveal >= 1 ? drawShift + height
                                                      : leaving ? clipBottom : Math.min(clipBottom, drawShift + height - gap))
                    readonly property real pullFold: pullLate ? 1 : stretch.span > 0 ? Math.max(0, Math.min(1, stretch.grown / stretch.span)) : 0

                    function joinPull(last: bool): void {
                        pullLate = overflow;
                        pullLast = last;
                        bottomFrom = bottomTarget;
                        bottomTo = groupRow || !last ? 15 : 16;
                        if (groupRow) {
                            pullRoom = 34 + bottomTo - bottomFrom;
                        } else {
                            card.beginPull("single");
                            const open = 16 + card.heightFor(card.pullTo) + bottomTo;
                            pullRoom = pullLate ? open + list.spacing : open - 20 - bottomFrom;
                        }
                        joined = true;
                    }

                    function leavePull(): void {
                        joined = false;
                        if (!groupRow && card) {
                            card.endPull(true);
                        }
                    }

                    Binding {
                        target: delegate.card
                        property: "pull"
                        value: delegate.pullFold
                        when: delegate.joined && !delegate.groupRow
                        restoreMode: Binding.RestoreNone
                    }
                    property real unfold: joined && pullLate ? Math.max(0, Math.min(1, (stretch.grown - pullStart) / Math.max(1, pullRoom))) : overflow ? 0 : 1
                    Behavior on unfold {
                        enabled: fullRep.shown && !fullRep.opening && !delegate.joined
                        Components.CardSpring {}
                    }
                    property real unfoldFade: joined && pullLate ? unfold : overflow ? 0 : 1
                    Behavior on unfoldFade {
                        enabled: fullRep.shown && !fullRep.opening && !delegate.joined
                        NumberAnimation {
                            duration: Math.round(360 * M3.motionScale)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                        }
                    }
                    readonly property bool joinBelow: {
                        list.count;
                        list.overflowRows;
                        return list.inGroupAt(position + 1);
                    }
                    property bool seamHidden: groupFolded
                    onGroupFoldedChanged: {
                        seamHidden = true;
                        seamRest.restart();
                    }
                    Timer {
                        id: seamRest
                        interval: fullRep.shown && !fullRep.opening ? Math.round((M3.classic ? 360 : 520) * M3.motionScale) : 0
                        onTriggered: delegate.seamHidden = delegate.groupFolded
                    }
                    readonly property real joinCover: groupChild && !leaving ? (seamHidden ? list.spacing + (fullRep.glassy ? 0 : 1) : list.spacing - 1) : 0
                    z: pinned ? 0.5 : leaving ? 0.25 : (model.isGroup ? (gutsShown ? 2 : 1.5) : groupChild && cardMorphing ? 1.2 : 1)
                    readonly property bool cardMorphing: !M3.classic && delegateLoader.item !== null
                        && (delegateLoader.item.morphing === true || delegateLoader.item.gliding === true)
                    readonly property bool lastInList: {
                        list.count;
                        list.overflowRows;
                        return list.tailAfter(position) || Boolean(model.isGroup && gutsShown && list.groupEnd(position) === list.count - 1);
                    }
                    readonly property bool sectionFirst: position === 0 || (position > 0 && position === fullRep.fgsRows)
                    readonly property bool sectionLast: lastInList || (position >= 0 && position === fullRep.fgsRows - 1)
                    readonly property real sectionGap: !leaving && !lastInList && position >= 0 && position === fullRep.fgsRows - 1 ? 16 : 0
                    property real gap: sectionGap
                    Behavior on gap {
                        enabled: fullRep.shown && !fullRep.opening
                        NumberAnimation {
                            duration: Math.round(200 * M3.motionScale)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                        }
                    }
                    property real grow: 1
                    property bool rollUp: false
                    property bool leaving: false
                    property real leave: 1
                    height: leaving || hiddenHeader ? -list.spacing : (implicitHeight * fold * grow + gap + list.spacing) * Math.max(0, unfold) - list.spacing
                    readonly property real contentTarget: delegateLoader.item && delegateLoader.item.targetHeight !== undefined ? delegateLoader.item.targetHeight : delegateLoader.implicitHeight
                    readonly property real settledHeight: leaving || hiddenHeader ? -list.spacing
                        : ((contentTarget + topPadding + bottomTarget) * fold * (groupAnim.running ? groupAnim.to : grow) + sectionGap + list.spacing) * (overflow ? 0 : 1) - list.spacing
                    property bool rising: false
                    property bool morphRising: false
                    property real growClip: 0
                    onContentTargetChanged: {
                        morphRising = !M3.classic && !shownAsGroup && contentTarget > delegateLoader.implicitHeight + 0.5;
                    }
                    onSettledHeightChanged: {
                        rising = !M3.classic && settledHeight > height + 0.5;
                        if (rising) {
                            riseIdle.restart();
                        }
                        list.growDirty = true;
                    }
                    onHeightChanged: {
                        if (Math.abs(height - settledHeight) < 0.001) {
                            rising = false;
                            morphRising = false;
                        } else if (rising) {
                            riseIdle.restart();
                        }
                        list.growDirty = true;
                    }
                    onRisingChanged: list.growDirty = true
                    Timer {
                        id: riseIdle
                        interval: 120
                        onTriggered: {
                            delegate.rising = false;
                            delegate.morphRising = false;
                        }
                    }
                    visible: (!handoff || Globals.headsUp.handoffLanded) && fold > 0 && unfold > 0 && !hiddenHeader

                    HoverHandler {
                        id: cardHover
                    }

                    readonly property bool gutsShown: delegateLoader.item !== null && delegateLoader.item.gutsShown === true

                    function openGuts(position) {
                        if (groupFolded) {
                            const head = list.itemAtIndex(shadeModel.positionOf(historyModel.groupIndex(historyModel.index(index, 0)).row));
                            if (head && head.openGuts) {
                                head.openGuts(head.mapFromItem(delegate, position.x, position.y));
                            }
                            return;
                        }
                        const card = delegateLoader.item;
                        if (card && card.openMenu) {
                            const pos = card.mapFromItem(delegate, position.x, position.y);
                            card.openMenu(pos.x, pos.y);
                        }
                    }

                    TapHandler {
                        enabled: !fullRep.held
                        dragThreshold: 8
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        longPressThreshold: 0.4
                        onLongPressed: delegate.openGuts(point.position)
                        onTapped: (eventPoint, button) => {
                            if (button === Qt.RightButton) {
                                delegate.openGuts(eventPoint.position);
                            } else if (model.isGroup) {
                                list.setGroupExpanded(delegate.index, !model.isGroupExpanded);
                            } else if (delegate.groupFolded) {
                                list.setGroupExpanded(historyModel.groupIndex(historyModel.index(delegate.index, 0)).row, true);
                            } else if (delegateLoader.modelInterface.jobOpenUrl !== "") {
                                delegateLoader.modelInterface.openUrl(delegateLoader.modelInterface.jobOpenUrl);
                            } else if (model.hasDefaultAction) {
                                historyModel.invokeDefaultAction(historyModel.index(delegate.index, 0));
                                delegateLoader.expire();
                            }
                        }
                    }

                    Components.DismissButton {
                        x: delegate.width - width
                        shown: cardHover.hovered && !fullRep.clearing && !delegate.gutsShown && !delegate.swiping
                        visible: opacity > 0 && !delegate.groupFolded && Boolean(delegate.model.isGroup || delegate.model.closable)
                        onClicked: {
                            if (delegate.model.isGroup) {
                                list.flyGroup(delegate.position);
                            } else {
                                delegate.close();
                            }
                        }
                    }

                    property real oldY: -1
                    property int oldListCount: -1
                    property bool unrolling: false
                    property bool pinned: false
                    property int stackIndex: -1
                    readonly property bool stackTransient: ListView.delayRemove
                    readonly property bool stackMoving: yMove.running || appearAnim.running || ListView.delayRemove
                    readonly property real visualTop: y + transl.y
                    readonly property real appearShift: leaving || pinned ? 0 : -(1 - reveal) * height
                    readonly property real flatTop: 5 + visualTop - list.contentY
                    readonly property bool nearFloor: fullRep.inShade && flatTop + height > fullRep.floorAt - 50
                    readonly property var block: (fullRep.stackFraction < 1 || nearFloor) && !pinned && !leaving && position >= 0 ? list.blockOf(delegate) : null
                    readonly property real viewTop: flatTop + (block ? (block.top - list.originY) * (fullRep.stackFraction - 1) : 0)
                    readonly property real cutRoom: nearFloor || fullRep.stackFraction < 1 ? fullRep.floorAt - viewTop : 1e9
                    readonly property bool cut: cutRoom < height - gap
                    readonly property real blockTop: block ? viewTop - (y - block.top) : viewTop
                    readonly property real blockEnd: block ? blockTop + block.height * fullRep.stackFraction : viewTop + height
                    readonly property real floorSqueeze: block ? Math.min(1, Math.max(0, Math.min(blockEnd, fullRep.floorAt) - blockTop)
                                                                          / Math.max(1, Math.max(innerRadius, fullRep.bendAt(blockTop) * outerRadius) + fullRep.bendAt(blockEnd) * outerRadius)) : 1
                    readonly property real floorCorner: nearFloor ? fullRep.bendAt(blockEnd) * outerRadius * floorSqueeze : 0
                    readonly property real floorBelow: nearFloor && block && joinBelow && !cut ? Math.min(blockEnd, fullRep.floorAt) - viewTop - height + gap : 0
                    readonly property bool floorShaped: (groupChild || joinBelow) && nearFloor && (cut || floorBelow > 0 && floorBelow < floorCorner)
                    readonly property real blockRoom: block ? block.height * fullRep.stackFraction - (y - block.top) : height
                    readonly property bool squashed: block !== null && blockRoom < height - gap
                    readonly property real stackHeight: pinned ? height : stackTransient ? implicitHeight * fold : height * reveal + appearShift
                    property real overlapTop: 0
                    property real overlapBottom: 0
                    readonly property real drawShift: leaving ? -(1 - leave) * stackHeight : appearShift
                    readonly property real drawTop: drawShift + overlapTop
                    readonly property real clipBottom: leaving ? drawShift + Math.min(leave * stackHeight, stackHeight - overlapBottom)
                                                               : Math.min(Math.max(0, cutRoom), drawShift + Math.min(height * reveal, height - overlapBottom - (growClip > 0 ? growClip + gap : 0), squashed ? Math.max(0, blockRoom) : height))
                    readonly property bool overlapClipped: overlapTop > 0 || overlapBottom > 0 || growClip > 0 || leaving || reveal < 1 || unfold < 1 || squashed || cut
                    property real pinY: 0
                    property Item pinAfter: null
                    readonly property real pinShifted: pinY - list.dissolveSpan * list.dissolveProgress
                    readonly property real pinTop: Math.max(list.dissolveTop, pinShifted)
                    readonly property bool boxClipped: pinned && pinShifted < list.dissolveTop
                    Binding {
                        target: delegate
                        property: "y"
                        value: delegate.pinAfter ? delegate.pinAfter.y + delegate.pinAfter.height - delegate.height : 0
                        when: delegate.pinned && delegate.pinAfter !== null
                        restoreMode: Binding.RestoreNone
                    }
                    Binding {
                        target: transl
                        property: "y"
                        value: delegate.pinTop - delegate.y
                        when: delegate.pinned
                        restoreMode: Binding.RestoreNone
                    }
                    Binding {
                        target: delegate
                        property: "grow"
                        value: Math.max(0, Math.min(1, (delegate.pinShifted + delegate.implicitHeight - delegate.pinTop) / Math.max(1, delegate.implicitHeight)))
                        when: delegate.pinned
                        restoreMode: Binding.RestoreNone
                    }
                    property int convertFrom: -1
                    property var convertShot: null
                    onYChanged: {
                        if (unrolling || pinned) {
                            oldY = y;
                            oldListCount = list.count;
                            return;
                        }
                        if (oldListCount === list.count && !list.regroupMotion) {
                            oldY = y;
                            return;
                        }
                        yMove.shift(Math.max(0, oldY) - y);
                        oldY = y;
                        oldListCount = list.count;
                    }
                    onPositionChanged: {
                        if (position >= 0) {
                            stackIndex = position;
                        }
                        if (convertFrom < 0 || position === convertFrom || convertShot === null) {
                            return;
                        }
                        headerGhost.createObject(list.contentItem, Object.assign({ stackIndex: convertFrom }, convertShot));
                        list.dissolveTop = convertShot.y;
                        list.dissolveSpan = convertShot.full;
                        list.dissolveTopRadius = convertShot.topRadius;
                        list.dissolveProgress = 0;
                        dissolveAnim.restart();
                        list.dissolveCard = delegate;
                        list.dissolveTail = delegate;
                        list.dissolveAt = Date.now();
                        convertFrom = -1;
                        convertShot = null;
                        swapAnim.stop();
                        shownAsGroup = groupRow;
                        yMove.snap();
                        appearAnim.restart();
                        unrolling = true;
                    }
                    readonly property bool clearable: Boolean(model.isGroup || model.closable)
                    readonly property bool ongoing: !model.isGroup && String(model.category || "").startsWith("x-kernora.timer.")
                    property real clearProgress: 0
                    property real contentAppear: 1

                    function clearAway(delay: int): void {
                        clearAnim.delay = delay;
                        clearAnim.restart();
                    }

                    function resetClear(): void {
                        clearAnim.stop();
                        clearProgress = 0;
                    }

                    SequentialAnimation {
                        id: clearAnim
                        property int delay: 0
                        PauseAnimation {
                            duration: clearAnim.delay
                        }
                        NumberAnimation {
                            target: delegate
                            property: "clearProgress"
                            to: 1
                            duration: Math.round(200 * M3.motionScale)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: [0.4, 0, 1, 1, 1, 1]
                        }
                    }

                    transform: [
                        Translate {
                            id: transl
                            y: yMove.value
                        },
                        Translate {
                            y: delegate.block ? (delegate.block.top - list.originY) * (fullRep.stackFraction - 1) : 0
                        },
                        Translate {
                            x: delegate.clearProgress * (delegate.width + 4) + delegate.swipeX
                        }
                    ]
                    PhysicsMove {
                        id: yMove
                        onRunningChanged: if (running) list.kickOverlaps()
                    }

                    ListView.onAdd: {
                        if (fullRep.opening) {
                            return;
                        }
                        if (list.groupMotion && model.isInGroup) {
                            groupAnim.from = 0;
                            groupAnim.to = 1;
                            groupAnim.restart();
                        } else {
                            appearAnim.restart();
                        }
                    }
                    ListView.onRemove: {
                        if (list.groupMotion && grow > 0) {
                            ListView.delayRemove = true;
                            groupAnim.from = grow;
                            groupAnim.to = 0;
                            groupAnim.restart();
                        } else if (fullRep.shown && !fullRep.opening && !fullRep.clearing && clearProgress === 0
                                   && !swiping && swipeFade > 0.99 && opacity > 0 && grow > 0) {
                            ListView.delayRemove = true;
                            appearAnim.stop();
                            list.kickOverlaps();
                            if (list.dissolveTail !== null && list.dissolveCard !== delegate && Date.now() - list.dissolveAt < 250) {
                                pinY = y + transl.y;
                                yMove.stop();
                                pinAfter = list.dissolveTail;
                                list.dissolveTail = delegate;
                                list.dissolveSpan = Math.max(list.dissolveSpan, pinY + height - list.dissolveTop);
                                rollUp = true;
                                pinned = true;
                                pinFade.restart();
                            } else {
                                leaving = true;
                                disappearAnim.restart();
                            }
                        }
                    }
                    readonly property bool groupRow: Boolean(model.isGroup)
                    property bool shownAsGroup: groupRow
                    property int groupCount: 0
                    property bool groupOpen: false
                    Binding {
                        target: delegate
                        property: "groupCount"
                        value: (delegate.model.groupChildrenCount || 0) - (delegate.index === list.promotedGroupRow ? 1 : 0)
                        when: delegate.groupRow
                        restoreMode: Binding.RestoreNone
                    }
                    Binding {
                        target: delegate
                        property: "groupOpen"
                        value: Boolean(delegate.model.isGroupExpanded)
                        when: delegate.groupRow
                        restoreMode: Binding.RestoreNone
                    }
                    onGroupRowChanged: {
                        if (!groupRow && fullRep.shown && !fullRep.opening && !fullRep.clearing && opacity > 0 && M3.motionScale > 0) {
                            convertFrom = position;
                            convertShot = {
                                x: x,
                                y: y + transl.y,
                                width: width,
                                full: height,
                                topRadius: background.topLeftRadius,
                                bottomRadius: background.bottomLeftRadius,
                                count: groupCount,
                                open: groupOpen,
                                applicationName: model.applicationName || "",
                                applicationIconSource: model.applicationIconName,
                                iconName: model.iconName || "",
                                desktopEntry: model.desktopEntry || "",
                                notifyRcName: model.notifyRcName || "",
                                originName: model.originName || "",
                                notificationId: model.notificationId,
                                time: model.updated || model.created
                            };
                            Qt.callLater(() => {
                                delegate.convertFrom = -1;
                                delegate.convertShot = null;
                            });
                        }
                        if (fullRep.shown && !fullRep.opening && !fullRep.clearing && opacity > 0) {
                            appearAnim.stop();
                            swapAnim.restart();
                        } else {
                            swapAnim.stop();
                            shownAsGroup = groupRow;
                            contentAppear = 1;
                        }
                    }

                    SequentialAnimation {
                        id: swapAnim
                        NumberAnimation {
                            target: delegate
                            property: "contentAppear"
                            to: 0
                            duration: Math.round(209 * M3.motionScale)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                        }
                        ScriptAction {
                            script: delegate.shownAsGroup = delegate.groupRow
                        }
                        PauseAnimation {
                            duration: Math.round(46 * M3.motionScale)
                        }
                        NumberAnimation {
                            target: delegate
                            property: "contentAppear"
                            to: 1
                            duration: Math.round(209 * M3.motionScale)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                        }
                    }

                    SequentialAnimation {
                        id: pinFade
                        NumberAnimation {
                            target: delegate
                            property: "contentAppear"
                            to: 0
                            duration: Math.round(209 * M3.motionScale)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                        }
                        PauseAnimation {
                            duration: Math.round(255 * M3.motionScale)
                        }
                        ScriptAction {
                            script: delegate.ListView.delayRemove = false
                        }
                    }

                    SequentialAnimation {
                        id: disappearAnim
                        ParallelAnimation {
                            NumberAnimation {
                                target: delegate
                                property: "leave"
                                from: 1
                                to: 0
                                duration: Math.round(464 * M3.motionScale)
                                easing.type: Easing.BezierSpline
                                easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                            }
                            NumberAnimation {
                                target: delegate
                                property: "contentAppear"
                                to: 0
                                duration: Math.round(139 * M3.motionScale)
                                easing.type: Easing.BezierSpline
                                easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                            }
                        }
                        ScriptAction {
                            script: delegate.ListView.delayRemove = false
                        }
                    }
                    Component.onCompleted: {
                        if (list.groupMotion && model.isInGroup && !fullRep.opening) {
                            grow = 0;
                            contentAppear = 0;
                        }
                        Qt.callLater(() => {
                            if (!appearAnim.running) {
                                opacity = 1;
                            }
                        });
                        oldListCount = list.count;
                        shownAsGroup = groupRow;
                        stackIndex = position;
                        baseTop = wantTop;
                        baseBottom = wantBottom;
                    }

                    SequentialAnimation {
                        id: groupAnim
                        property real from: 0
                        property real to: 1
                        PropertyAction { target: delegate; property: "opacity"; value: 1 }
                        ParallelAnimation {
                            Components.CardSpring {
                                target: delegate
                                property: "grow"
                                from: groupAnim.from
                                to: groupAnim.to
                            }
                            NumberAnimation {
                                target: delegate
                                property: "contentAppear"
                                from: groupAnim.from
                                to: groupAnim.to
                                duration: Math.round(360 * M3.motionScale)
                                easing.type: Easing.BezierSpline
                                easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                            }
                        }
                        ScriptAction {
                            script: {
                                if (groupAnim.to === 0) {
                                    delegate.ListView.delayRemove = false;
                                }
                            }
                        }
                    }

                    property real reveal: 1
                    clip: fold < 1 || grow < 1 || (!model.isGroup && (gutsShown || (!cardMorphing || !groupChild) && delegateLoader.item !== null && delegateLoader.item.morphing === true))

                    ParallelAnimation {
                        id: appearAnim
                        onStarted: list.kickOverlaps()
                        onStopped: delegate.unrolling = false
                        PropertyAction { target: delegate; property: "opacity"; value: 1 }
                        NumberAnimation {
                            target: delegate
                            property: "reveal"
                            from: 0
                            to: 1
                            duration: Math.round(464 * M3.motionScale)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                        }
                        SequentialAnimation {
                            PropertyAction { target: delegate; property: "contentAppear"; value: 0 }
                            PauseAnimation { duration: Math.round(255 * M3.motionScale) }
                            NumberAnimation {
                                target: delegate
                                property: "contentAppear"
                                from: 0
                                to: 1
                                duration: Math.round(209 * M3.motionScale)
                                easing.type: Easing.BezierSpline
                                easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                            }
                        }
                    }

                    draggable: !gutsShown && !fullRep.clearing && !fullRep.held

                    readonly property real outerRadius: M3.cornerCard
                    readonly property real innerRadius: M3.cornerCardInner
                    readonly property real wantTop: sectionFirst ? outerRadius : groupChild ? 0 : innerRadius
                    readonly property real wantBottom: sectionLast ? outerRadius : joinBelow ? 0 : innerRadius
                    property real baseTop: wantTop
                    property real baseBottom: wantBottom
                    onWantTopChanged: if (position >= 0) baseTop = wantTop
                    onWantBottomChanged: if (position >= 0) baseBottom = wantBottom
                    Behavior on baseTop {
                        enabled: fullRep.shown && !fullRep.opening
                        NumberAnimation {
                            duration: Math.round(200 * M3.motionScale)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                        }
                    }
                    Behavior on baseBottom {
                        enabled: fullRep.shown && !fullRep.opening
                        NumberAnimation {
                            duration: Math.round(200 * M3.motionScale)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                        }
                    }
                    property real topShown: topPadding
                    topPadding: joined && !groupRow ? 16 * pullFold : groupFolded ? 0 : 16
                    implicitHeight: contentItem.implicitHeight + (M3.classic ? topPadding : topShown) + bottomPadding
                    Behavior on topShown {
                        enabled: fullRep.shown && !fullRep.opening && !delegate.joined
                        Components.CardSpring {}
                    }
                    readonly property real bottomTarget: groupFolded ? (joinBelow ? 5 : 14) : joinBelow && !M3.classic ? 15 : 16
                    bottomPadding: joined ? bottomFrom + (bottomTo - bottomFrom) * pullFold + (pullLast ? Math.max(0, stretch.grown - stretch.range) : 0) : bottomTarget
                    Behavior on topPadding {
                        enabled: M3.classic && fullRep.shown && !fullRep.opening && !delegate.joined
                        NumberAnimation {
                            duration: Math.round(360 * M3.motionScale)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                        }
                    }
                    Behavior on bottomPadding {
                        enabled: fullRep.shown && !fullRep.opening && !delegate.joined
                        Components.CardSpring {}
                    }
                    leftPadding: 16
                    rightPadding: 16
                    background: Components.CardPlate {
                        visible: (!delegate.squashed || delegate.blockRoom > 0) && delegate.cutRoom > 0
                        y: delegate.drawTop - delegate.joinCover
                        height: Math.max(0, delegate.plateBottom - delegate.drawTop + delegate.joinCover)
                        color: delegate.moulded ? fullRep.cardColor : delegate.colorized
                               ? (fullRep.glassy ? M3.withAlpha(delegateLoader.modelInterface.colorizedFill, delegate.headsUpLayout ? 1 : 0.9)
                                                 : M3.layer(delegateLoader.modelInterface.colorizedFill, Qt.rgba(1, 1, 1, 1), M3.dark || !M3.classic ? 0 : 0.06))
                               : fullRep.glassy && delegate.headsUpLayout ? M3.surfaceContainer : fullRep.cardColor
                        loose: delegate.moulded || delegate.floorShaped
                        below: delegate.moulded ? (delegate.mould ? Math.min(delegate.mould.below, delegate.mould.corner) : 0)
                             : delegate.floorShaped ? Math.min(delegate.floorBelow, delegate.floorCorner) : 0
                        topRadius: Math.max(delegate.boxClipped ? list.dissolveTopRadius : delegate.baseTop, delegate.swipeTop * delegate.outerRadius,
                                            delegate.nearFloor && !delegate.groupChild ? fullRep.bendAt(delegate.blockTop) * delegate.outerRadius : 0)
                        bottomRadius: delegate.moulded ? (delegate.mould ? delegate.mould.corner : 0)
                                    : Math.max(delegate.squashed ? delegate.block.radius : delegate.baseBottom, delegate.swipeBottom * delegate.outerRadius,
                                               delegate.floorShaped || !delegate.joinBelow ? delegate.floorCorner : 0)
                    }

                    onDismissRequested: historyModel.close(historyModel.index(index, 0));

                    contentItem: Item {
                        implicitWidth: delegateLoader.implicitWidth
                        implicitHeight: delegateLoader.implicitHeight

                        Item {
                            id: overlapClip
                            x: -delegate.leftPadding
                            y: delegate.overlapClipped ? delegate.drawTop - delegate.topPadding : -delegate.topPadding
                            width: delegate.width
                            height: delegate.overlapClipped ? Math.max(0, delegate.clipBottom - delegate.drawTop)
                                                            : delegate.height + (delegate.mould && !delegate.joined ? delegate.mould.below : 0)
                            clip: delegate.overlapClipped || delegate.moulded

                            Loader {
                                id: delegateLoader
                                x: delegate.leftPadding
                                y: -overlapClip.y
                                width: delegate.availableWidth
                                height: delegate.leaving ? implicitHeight : Math.max(0, delegate.availableHeight)

                                opacity: delegate.contentAppear * delegate.unfoldFade * delegate.swipeFade * (1 - Math.min(1, delegate.clearProgress * (delegate.width + 4) / Math.max(1, delegate.width) / 0.6))

                                transform: Translate {
                                    y: -(delegate.rollUp ? delegate.implicitHeight * delegate.fold - delegate.height : 0) + delegate.drawShift
                                }

                                sourceComponent: {
                                    if (delegate.shownAsGroup) {
                                        return groupDelegate;
                                    } else if (model.isInGroup) {
                                        return notificationGroupedDelegate;
                                    } else {
                                        return notificationDelegate;
                                    }
                                }

                                readonly property Components.ModelInterface modelInterface: Components.ModelInterface {
                                    notificationType: model.type
                                    notificationId: model.notificationId

                                    inGroup: model.isInGroup
                                    inHistory: true
                                    revealButtons: !fullRep.bar || cardHover.hovered

                                    applicationName: model.applicationName
                                    applicationIconSource: model.applicationIconName
                                    desktopEntry: model.desktopEntry || ""
                                    notifyRcName: model.notifyRcName || ""
                                    originName: model.originName || ""

                                    time: model.updated || model.created
                                    alertTime: Globals.inhibited ? null : (model.updated || model.created)

                                    configurable: !inGroup && model.configurable

                                    dismissable: model.type === NotificationManager.Notifications.JobType
                                        && model.jobState !== NotificationManager.Notifications.JobStateStopped
                                        && model.dismissed
                                        && notificationSettings.permanentJobPopups
                                    dismissed: model.dismissed || false
                                    closable: model.closable

                                    summary: model.summary
                                    body: model.body || ""
                                    icon: model.image || model.iconName
                                    iconName: model.iconName || ""
                                    category: model.category || ""

                                    urls: model.urls || []

                                    jobState: model.jobState || 0
                                    percentage: model.percentage || 0
                                    jobError: model.jobError || 0
                                    suspendable: !!model.suspendable
                                    killable: !!model.killable
                                    jobDetails: model.jobDetails || null

                                    configureActionLabel: model.configureActionLabel || ""

                                    actionNames: model.actionNames || []
                                    actionLabels: model.actionLabels || []
                                    hasDefaultAction: model.hasDefaultAction || false

                                    hasReplyAction: model.hasReplyAction || false
                                    replyActionLabel: model.replyActionLabel || ""
                                    replyPlaceholderText: model.replyPlaceholderText || ""
                                    replySubmitButtonText: model.replySubmitButtonText || ""
                                    replySubmitButtonIconName: model.replySubmitButtonIconName || ""

                                    onReplied: text => {
                                        const behavior = model.resident ? NotificationManager.Notifications.None : NotificationManager.Notifications.Close;
                                        historyModel.reply(historyModel.index(index, 0), text, behavior);
                                    }

                                    onCloseClicked: delegate.close()

                                    onBodyClicked: {
                                        if (model.hasDefaultAction) {
                                            historyModel.invokeDefaultAction(historyModel.index(index, 0));
                                            delegateLoader.expire();
                                        }
                                    }

                                    onDismissClicked: {
                                        model.dismissed = false;
                                        root.closePlasmoid();
                                    }
                                    onConfigureClicked: Globals.configureApp(model.desktopEntry || "", model.notifyRcName || "")

                                    onActionInvoked: {
                                        if (actionName === "default") {
                                            historyModel.invokeDefaultAction(historyModel.index(index, 0));
                                        } else {
                                            historyModel.invokeAction(historyModel.index(index, 0), actionName);
                                        }

                                        delegateLoader.expire();
                                    }
                                    onOpenUrl: {
                                        Qt.openUrlExternally(url);
                                        delegateLoader.expire();
                                    }
                                    onFileActionInvoked: {
                                        if (action.objectName === "movetotrash" || action.objectName === "deletefile") {
                                            delegate.close();
                                        } else {
                                            delegateLoader.expire();
                                        }
                                    }

                                    onSuspendJobClicked: historyModel.suspendJob(historyModel.index(index, 0))
                                    onResumeJobClicked: historyModel.resumeJob(historyModel.index(index, 0))
                                    onKillJobClicked: historyModel.killJob(historyModel.index(index, 0))
                                }

                                function expire() {
                                    if (model.resident) {
                                        model.expired = true;
                                    } else {
                                        historyModel.expire(historyModel.index(index, 0));
                                    }
                                }

                                Component {
                                    id: groupDelegate
                                    Item {
                                        id: groupHeader

                                        readonly property bool gutsOpen: groupGuts.open
                                        readonly property bool gutsShown: groupGuts.shown
                                        readonly property bool morphing: Math.abs(implicitHeight - targetHeight) > 0.5
                                        readonly property real targetHeight: groupGuts.open ? groupGuts.implicitHeight - 32 : delegate.groupOpen ? 40 : 6
                                        property bool morphReady: false

                                        implicitHeight: delegate.joined ? 6 + 34 * delegate.pullFold : targetHeight

                                        onGutsOpenChanged: {
                                            if (gutsOpen) {
                                                list.foldGroup(delegate.position, delegate.index);
                                            } else if (list.gutsGroupRow === delegate.index) {
                                                list.gutsGroupFold = 1;
                                            }
                                        }
                                        onGutsShownChanged: {
                                            if (!gutsShown && list.gutsGroupRow === delegate.index) {
                                                list.gutsGroupRow = -1;
                                            }
                                        }
                                        Component.onDestruction: {
                                            if (list.gutsGroupRow === delegate.index) {
                                                list.gutsGroupRow = -1;
                                            }
                                        }

                                        Behavior on implicitHeight {
                                            enabled: groupHeader.morphReady && !delegate.joined
                                            Components.CardSpring {}
                                        }

                                        Timer {
                                            interval: 64
                                            running: true
                                            onTriggered: groupHeader.morphReady = true
                                        }

                                        Components.AppBadge {
                                            id: groupBadge
                                            modelInterface: groupHeaderInterface
                                        }

                                        Components.TopLine {
                                            x: 56
                                            readonly property real foldedY: M3.classic ? 2 : 0
                                            y: delegate.joined ? foldedY + (20 - height / 2 - foldedY) * delegate.pullFold : delegate.groupOpen ? 20 - height / 2 : foldedY
                                            Behavior on y {
                                                enabled: groupHeader.morphReady && !delegate.joined
                                                Components.CardSpring {}
                                            }
                                            width: parent.width - 56 - (groupExpand.visible ? groupExpand.width + 18 : 0)
                                            header: true
                                            modelInterface: groupHeaderInterface
                                        }

                                        Components.ExpandButton {
                                            id: groupExpand
                                            anchors.right: parent.right
                                            y: delegate.joined ? (20 - height / 2) * delegate.pullFold : delegate.groupOpen ? 20 - height / 2 : 0
                                            Behavior on y {
                                                enabled: groupHeader.morphReady && !delegate.joined
                                                Components.CardSpring {}
                                            }
                                            number: delegate.groupCount
                                            expanded: delegate.groupOpen
                                            onClicked: list.setGroupExpanded(delegate.index, !model.isGroupExpanded)
                                        }

                                        function openMenu(x, y) {
                                            groupGuts.show(x + 16, y + 16);
                                            return true;
                                        }

                                        Components.ModelInterface {
                                            id: groupHeaderInterface
                                            inHistory: true
                                            notificationId: model.notificationId
                                            groupHeader: true
                                            applicationName: model.applicationName
                                            applicationIconSource: model.applicationIconName
                                            desktopEntry: model.desktopEntry || ""
                                            notifyRcName: model.notifyRcName || ""
                                            originName: model.originName || ""
                                            iconName: model.iconName || ""
                                            time: model.updated || model.created
                                            alertTime: Globals.inhibited ? null : (model.updated || model.created)
                                            configurable: model.configurable
                                            closable: true

                                            onCloseClicked: historyModel.close(historyModel.index(delegate.index, 0))
                                            onConfigureClicked: Globals.configureApp(model.desktopEntry || "", model.notifyRcName || "")
                                        }

                                        Item {
                                            x: -16
                                            y: -16
                                            z: 10
                                            width: groupHeader.width + 32
                                            height: delegate.height + (list.gutsGroupRow === delegate.index ? list.gutsGroupGaps + list.gutsGroupChildren * list.gutsGroupFold : 0)
                                            clip: groupGuts.shown

                                            Components.NotificationGuts {
                                                id: groupGuts
                                                width: parent.width
                                                cover: parent.height
                                                topRadius: delegate.sectionFirst ? delegate.outerRadius : delegate.innerRadius
                                                bottomRadius: delegate.sectionLast ? delegate.outerRadius : delegate.innerRadius
                                                modelInterface: groupHeaderInterface
                                            }
                                        }
                                    }
                                }
                                Component {
                                    id: notificationDelegate
                                    Delegates.DelegateHistory {
                                        modelInterface: delegateLoader.modelInterface
                                        gutsTopRadius: delegate.sectionFirst ? delegate.outerRadius : delegate.innerRadius
                                        gutsBottomRadius: delegate.lastInList || delegate.position === fullRep.fgsRows - 1 ? delegate.outerRadius : delegate.innerRadius
                                        headsUp: delegate.headsUpLayout
                                        expanded: delegate.position === 0 && !delegate.headsUpLayout
                                        cramped: delegate.block !== null && delegate.blockRoom <= baseHeight + 32
                                    }
                                }
                                Component {
                                    id: notificationGroupedDelegate
                                    Delegates.DelegateHistoryGrouped {
                                        modelInterface: delegateLoader.modelInterface
                                        gutsTopRadius: delegate.groupChild ? 0 : delegate.sectionFirst ? delegate.outerRadius : delegate.innerRadius
                                        gutsBottomRadius: delegate.lastInList ? delegate.outerRadius : delegate.groupChild ? 0 : delegate.innerRadius
                                        headsUp: delegate.headsUpLayout
                                        expanded: !delegate.groupChild && delegate.position === 0 && !delegate.headsUpLayout
                                        cramped: delegate.block !== null && delegate.blockRoom <= baseHeight + 32
                                        showIcon: delegate.headsUpLayout || !delegate.groupChild
                                        single: delegate.groupFolded
                                        contentTop: delegate.topPadding
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Loader {
                id: emptyLoader
                x: 0
                y: fullRep.inShade ? Math.max(0, (scrollView.height - height) / 2) : 0
                width: list.width

                active: list.count === 0 && !(fullRep.bar && root.silentRows > 0)
                visible: active
                asynchronous: true

                sourceComponent: NotificationManager.Server.valid ? noUnreadMessage : notAvailableMessage
            }

            Component {
                id: noUnreadMessage

                Item {
                    implicitHeight: emptyColumn.implicitHeight + 64

                    Accessible.role: Accessible.Button
                    Accessible.name: emptyText.text
                    Accessible.onPressAction: fullRep.openNotificationHistory()

                    Column {
                        id: emptyColumn
                        anchors {
                            left: parent.left
                            right: parent.right
                            verticalCenter: parent.verticalCenter
                            leftMargin: 16
                            rightMargin: 16
                        }
                        spacing: 16

                        Components.AospGlyph {
                            anchors.horizontalCenter: parent.horizontalCenter
                            size: 32
                            path: fullRep.trophyPath
                            color: M3.surfaceContent
                        }

                        MText {
                            id: emptyText
                            width: parent.width
                            role: "titleMediumEmphasized"
                            horizontalAlignment: Text.AlignHCenter
                            text: i18nd("kernora-notifications", "You're all caught up")
                            color: M3.surfaceContent
                            wrapMode: Text.Wrap
                            elide: Text.ElideNone
                        }
                    }

                    TapHandler {
                        onTapped: fullRep.openNotificationHistory()
                    }
                }
            }

            Component {
                id: notAvailableMessage

                EmptyState {
                    readonly property NotificationManager.ServerInfo currentOwner: NotificationManager.Server.currentOwner

                    anchors.centerIn: parent
                    width: parent.width

                    icon: "notifications-disabled"
                    title: i18n("Notification service not available")
                    text: currentOwner && currentOwner.vendor && currentOwner.name
                                ? i18nc("Vendor and product name", "Notifications are currently provided by '%1 %2'", currentOwner.vendor, currentOwner.name)
                                : ""
                }
            }
        }
    }

    MouseArea {
        id: shelfPlate

        readonly property int fitting: Math.floor((width - 26) / 22)
        readonly property bool overflowing: shelfEntries.count > fitting

        x: 16
        y: fullRep.floorAt + 2
        width: fullRep.width - 32
        height: Math.max(48, fullRep.height - y)
        visible: fullRep.inShade && fullRep.shelved
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton

        Rectangle {
            width: parent.width
            height: 48
            radius: 24
            color: fullRep.cardColor

            Repeater {
                model: shelfEntries

                Components.ShelfIcon {
                    required property int index
                    required property var model
                    x: 16.5 + (index > 0 ? 22 * (index - 1 + shelf.amount) : 0)
                    y: 16.5
                    width: 15
                    height: 15
                    visible: index < shelfPlate.fitting
                    entry: model
                    opacity: index > 0 ? 1 : shelf.alpha
                }
            }

            Rectangle {
                visible: shelfPlate.overflowing
                x: 13 + 22 * (shelfPlate.fitting - 1 + shelf.amount)
                y: 22
                width: 4
                height: 4
                radius: 2
                color: M3.surfaceContent
            }
        }
    }
}
