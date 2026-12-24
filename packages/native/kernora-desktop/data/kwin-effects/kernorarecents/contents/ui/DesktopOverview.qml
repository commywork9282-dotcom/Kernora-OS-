/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import org.kde.kwin as KWinComponents
import org.kde.kirigami as Kirigami
import org.kernora.m3
import org.kernora.windows

Item {
    id: overview

    required property QtObject recents

    readonly property QtObject targetScreen: KWinComponents.SceneView.screen
    readonly property rect screenRect: targetScreen.geometry
    readonly property rect area: {
        const a = KWinComponents.Workspace.clientArea(KWinComponents.Workspace.MaximizeArea, targetScreen, KWinComponents.Workspace.currentDesktop);
        return Qt.rect(a.x - screenRect.x, 0, a.width, a.y - screenRect.y + a.height);
    }
    readonly property rect card: {
        const w = Math.round(area.width * 0.7);
        const h = Math.round(area.height * 0.7);
        return Qt.rect(area.x + Math.round((area.width - w) / 2), area.y + Math.round((area.height - h) / 2) - 23, w, h);
    }
    readonly property int gap: 24
    property real shown: 0
    property bool leaving: false
    property QtObject chosen: null
    property var slots: ({})
    property var rows: []
    property int revision: 0

    focus: true

    function frameOf(window): rect {
        const f = window.frameGeometry;
        return Qt.rect(f.x - screenRect.x, f.y - screenRect.y, f.width, f.height);
    }

    function present(): var {
        const list = [];
        for (let i = 0; i < thumbs.count; ++i) {
            const item = thumbs.itemAt(i);
            if (item && item.window && !item.window.deleted && !overview.recents.unlisted(item.window)) {
                list.push(item.window);
            }
        }
        return list;
    }

    function refit(): void {
        const ids = present().map(w => String(w.internalId));
        if (overview.rows.length === 0 || ids.some(id => !overview.slots[id])) {
            arrange();
            return;
        }
        const result = {};
        const kept = [];
        for (const row of overview.rows) {
            const left = row.filter(id => ids.includes(id));
            if (left.length === 0) {
                continue;
            }
            const rowWidth = left.reduce((sum, id) => sum + slots[id].width, 0) + gap * (left.length - 1);
            let x = card.x + gap + Math.round((card.width - 2 * gap - rowWidth) / 2);
            for (const id of left) {
                const r = slots[id];
                result[id] = Qt.rect(x, r.y, r.width, r.height);
                x += r.width + gap;
            }
            kept.push(left);
        }
        overview.slots = result;
        overview.rows = kept;
        ++overview.revision;
    }

    function arrange(): void {
        const list = present();
        list.sort((a, b) => (overview.recents.used[String(b.internalId)] || 0) - (overview.recents.used[String(a.internalId)] || 0)
                             || b.stackingOrder - a.stackingOrder);
        const result = {};
        const left = card.x + gap;
        const room = card.width - 2 * gap;
        const aspects = list.map(w => w.frameGeometry.width / Math.max(1, w.frameGeometry.height));
        const pack = (h, limit) => {
            const out = [];
            let row = [];
            let x = 0;
            for (let i = 0; i < aspects.length; ++i) {
                const w = Math.floor(aspects[i] * h);
                if (row.length > 0 && x + w > limit) {
                    out.push(row);
                    row = [];
                    x = 0;
                }
                row.push(i);
                x += w + gap;
            }
            if (row.length > 0) {
                out.push(row);
            }
            return out;
        };
        const fits = h => {
            if (aspects.some(a => Math.floor(a * h) > room)) {
                return false;
            }
            const n = pack(h, room).length;
            return n === 1 ? h <= card.height - 144 : n * (h + gap) <= card.height - 96;
        };
        let lines = [];
        if (list.length > 0) {
            let h = Math.floor(card.height - 144);
            while (h > 8 && !fits(h)) {
                --h;
            }
            const count = pack(h, room).length;
            let low = Math.floor(Math.max(...aspects) * h);
            let high = room;
            while (high - low > 0.5) {
                const mid = (low + high) / 2;
                if (pack(h, mid).length <= count) {
                    high = mid;
                } else {
                    low = mid;
                }
            }
            lines = pack(h, high);
            const block = lines.length * h + (lines.length - 1) * gap;
            const bottom = lines.length === 1 ? 72 : gap;
            let y = card.y + 72 + Math.round((card.height - 72 - bottom - block) / 2);
            for (const row of lines) {
                const widths = row.map(i => Math.floor(aspects[i] * h));
                const rowWidth = widths.reduce((sum, w) => sum + w, 0) + gap * (row.length - 1);
                let x = left + Math.round((room - rowWidth) / 2);
                for (let k = 0; k < row.length; ++k) {
                    result[String(list[row[k]].internalId)] = Qt.rect(x, y, widths[k], h);
                    x += widths[k] + gap;
                }
                y += h + gap;
            }
        }
        overview.slots = result;
        overview.rows = lines.map(row => row.map(i => String(list[i].internalId)));
        ++overview.revision;
    }

    function leave(window): void {
        if (leaving) {
            return;
        }
        leaving = true;
        chosen = window;
        if (window) {
            KWinComponents.Workspace.activeWindow = window;
        }
        enter.stop();
        ++overview.recents.exiting;
        exit.start();
    }

    function addDesktop(): void {
        const count = KWinComponents.Workspace.desktops.length;
        KWinComponents.Workspace.createDesktop(count, "");
        const desktops = KWinComponents.Workspace.desktops;
        if (desktops.length > count) {
            KWinComponents.Workspace.currentDesktop = desktops[desktops.length - 1];
        }
        leave(null);
    }

    Component.onCompleted: {
        arrange();
        enter.start();
        forceActiveFocus();
    }
    onCardChanged: Qt.callLater(arrange)

    NumberAnimation {
        id: enter
        target: overview
        property: "shown"
        to: 1
        duration: Math.max(1, Math.round(400 * M3.motionScale))
        easing.type: Easing.Bezier
        easing.bezierCurve: M3.easingEmphasizedDecelerate
    }

    SequentialAnimation {
        id: exit
        NumberAnimation {
            target: overview
            property: "shown"
            to: 0
            duration: Math.max(1, Math.round(300 * M3.motionScale))
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingEmphasizedAccelerate
        }
        ScriptAction { script: overview.recents.exited() }
    }

    Connections {
        target: overview.recents
        function onBackRequested() {
            overview.leave(null);
        }
    }

    Keys.onEscapePressed: leave(null)

    KWinComponents.WindowModel {
        id: stack
    }

    component DeskGlyph: Item {
        id: glyph

        property real unit: 1
        property real stroke: 1.5
        property bool adding: false
        property color tint

        width: 20 * unit
        height: 16 * unit

        Rectangle {
            width: parent.width
            height: glyph.stroke
            color: glyph.tint
        }
        Rectangle {
            width: glyph.stroke
            height: parent.height
            color: glyph.tint
        }
        Rectangle {
            x: parent.width - width
            width: glyph.stroke
            height: glyph.adding ? 9 * glyph.unit : parent.height
            color: glyph.tint
        }
        Rectangle {
            y: parent.height - height
            width: glyph.adding ? 12 * glyph.unit : parent.width
            height: glyph.stroke
            color: glyph.tint
        }
        Rectangle {
            x: 7 * glyph.unit
            y: 4 * glyph.unit
            width: 9 * glyph.unit
            height: 1
            color: glyph.tint
        }
        Rectangle {
            x: 15 * glyph.unit
            y: 4 * glyph.unit
            width: 1
            height: 5 * glyph.unit
            color: glyph.tint
        }
        Rectangle {
            x: 4 * glyph.unit
            y: 7 * glyph.unit
            width: 9 * glyph.unit
            height: 5 * glyph.unit
            color: glyph.tint
        }
        Rectangle {
            visible: glyph.adding
            x: 13 * glyph.unit
            y: 14 * glyph.unit - height / 2
            width: 8.5 * glyph.unit
            height: glyph.stroke
            color: glyph.tint
        }
        Rectangle {
            visible: glyph.adding
            x: 17.25 * glyph.unit - width / 2
            y: 9.75 * glyph.unit
            width: glyph.stroke
            height: 8.5 * glyph.unit
            color: glyph.tint
        }
    }

    KWinComponents.DesktopBackground {
        anchors.fill: parent
        activity: KWinComponents.Workspace.currentActivity
        desktop: KWinComponents.Workspace.currentDesktop
        outputName: overview.targetScreen.name
    }
    Rectangle {
        anchors.fill: parent
        color: M3.dark ? M3.accent2_800 : M3.accent2_200
        opacity: overview.shown
    }

    MouseArea {
        anchors.fill: parent
        onClicked: overview.leave(null)
    }

    Rectangle {
        id: desk
        x: overview.area.x + (overview.card.x - overview.area.x) * overview.shown
        y: overview.area.y + (overview.card.y - overview.area.y) * overview.shown
        width: overview.area.width + (overview.card.width - overview.area.width) * overview.shown
        height: overview.area.height + (overview.card.height - overview.area.height) * overview.shown
        radius: 28 * overview.shown
        color: M3.dark ? "#000000" : "#ffffff"
        opacity: 0.33 * overview.shown
    }

    Rectangle {
        id: deskChip
        x: overview.card.x + 12
        y: overview.card.y + 12
        width: Math.max(156, chipLabel.x + chipLabel.implicitWidth + 16)
        height: 36
        radius: 18
        color: M3.surfaceBright
        opacity: overview.shown

        Rectangle {
            x: 7
            anchors.verticalCenter: parent.verticalCenter
            width: 22
            height: 22
            radius: 11
            color: "#ffffff"

            DeskGlyph {
                anchors.centerIn: parent
                unit: 0.5
                stroke: 1
                tint: "#000000"
            }
        }

        MText {
            id: chipLabel
            x: 39
            anchors.verticalCenter: parent.verticalCenter
            role: "bodyMedium"
            text: i18nd("kernora-ui", "Desktop")
            color: M3.surfaceContent
        }
    }

    Rectangle {
        id: newDesk
        x: overview.card.x + overview.card.width + 44
        y: Math.round(overview.card.y + overview.card.height / 2 + 36 - height / 2)
        width: 56
        height: 56
        radius: 28
        color: M3.surfaceBright
        opacity: overview.shown
        visible: x + width <= overview.width

        DeskGlyph {
            anchors.centerIn: parent
            adding: true
            tint: M3.surfaceContent
        }

        MStateLayer {
            anchors.fill: parent
            radius: 28
            color: M3.surfaceContent
            hovered: newDeskMouse.containsMouse
            pressed: newDeskMouse.pressed
        }

        MouseArea {
            id: newDeskMouse
            anchors.fill: parent
            hoverEnabled: true
            onClicked: overview.addDesktop()
        }
    }

    Repeater {
        model: KWinComponents.WindowFilterModel {
            activity: KWinComponents.Workspace.currentActivity
            screenName: overview.targetScreen.name
            windowModel: stack
            windowType: KWinComponents.WindowFilterModel.Dock
        }
        delegate: KWinComponents.WindowThumbnail {
            required property QtObject window
            wId: window.internalId
            x: window.x - overview.screenRect.x
            y: window.y - overview.screenRect.y
            width: window.width
            height: window.height
            z: 1000
        }
    }

    Repeater {
        id: thumbs
        model: KWinComponents.WindowFilterModel {
            activity: KWinComponents.Workspace.currentActivity
            desktop: KWinComponents.Workspace.currentDesktop
            screenName: overview.targetScreen.name
            windowModel: stack
            minimizedWindows: true
            windowType: ~KWinComponents.WindowFilterModel.Dock
                & ~KWinComponents.WindowFilterModel.Desktop
                & ~KWinComponents.WindowFilterModel.Notification
                & ~KWinComponents.WindowFilterModel.CriticalNotification
        }
        onCountChanged: Qt.callLater(overview.refit)

        delegate: Item {
            id: thumb

            required property QtObject window
            readonly property rect slot: {
                void overview.revision;
                return overview.slots[String(window.internalId)] || Qt.rect(0, 0, 0, 0);
            }
            readonly property bool hidden: window.minimized
            readonly property rect home: hidden
                ? Qt.rect(slot.x + slot.width * 0.1, slot.y + slot.height * 0.1, slot.width * 0.8, slot.height * 0.8)
                : overview.frameOf(window)
            readonly property real t: overview.shown
            readonly property string appName: AppNames.name(window.resourceName, window.resourceClass, window.desktopFileName, window.caption)

            x: home.x + (slot.x - home.x) * t
            y: home.y + (slot.y - home.y) * t
            width: home.width + (slot.width - home.width) * t
            height: home.height + (slot.height - home.height) * t
            z: overview.chosen === window ? 999 : window.stackingOrder
            visible: slot.width > 0 && !window.desktopWindow
            opacity: hidden && overview.chosen !== window ? t : 1

            MouseArea {
                anchors.fill: parent
                onClicked: overview.leave(thumb.window)
            }

            Item {
                id: picture
                anchors.fill: parent
                layer.enabled: true
                layer.effect: MultiEffect {
                    maskEnabled: true
                    maskSource: shape
                    maskThresholdMin: 0.5
                    maskSpreadAtMin: 1.0
                }

                KWinComponents.WindowThumbnail {
                    anchors.fill: parent
                    wId: thumb.window.internalId
                }

                Rectangle {
                    width: parent.width
                    height: 32
                    color: M3.secondaryContainer
                    opacity: thumb.t

                    Kirigami.Icon {
                        x: 12
                        anchors.verticalCenter: parent.verticalCenter
                        width: 18
                        height: 18
                        source: thumb.window.icon
                    }

                    MText {
                        x: 38
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 38 - 44
                        role: "bodyMedium"
                        text: thumb.appName
                        color: M3.secondaryContainerContent
                        elide: Text.ElideRight
                    }

                    Item {
                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        width: 32
                        height: 32

                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: 16
                            height: 16
                            source: "window-close"
                            isMask: true
                            color: M3.secondaryContainerContent
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: thumb.window.closeWindow()
                        }
                    }
                }
            }

            Rectangle {
                id: shape
                width: picture.width
                height: picture.height
                radius: 12 * thumb.t
                visible: false
                layer.enabled: true
            }
        }
    }
}
