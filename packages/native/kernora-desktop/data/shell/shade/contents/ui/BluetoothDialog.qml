/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import "m3"
import "sources" as Sources

DialogPage {
    id: page

    required property QtObject backend
    signal requestClose()

    readonly property Sources.BluetoothList list: Sources.BluetoothList {
        shared: page.backend.bluetooth ?? null
    }
    readonly property string changes: list.paired.map(device => device.address + list.rank(device) + list.busy(device)).join() + list.on
    property bool opened: false
    property bool switching: false
    property bool wanted: false
    property var looks: ({})
    property var fades: ({})
    property var moves: ({})
    property var arrivals: ({})
    property int frame: 0
    property int stirred: -1

    component DeviceRow: DialogRow {
        property var look
        width: parent.width
        active: look.active
        waiting: look.waiting
        iconSize: 36
        iconGap: 20
        iconInset: 6
        iconFill: page.list.iconBacks[look.hue]
        iconColor: Qt.tint(iconFill, page.list.iconInks[look.hue])
        supporting: content
        icon: look.icon
        title: look.title
        subtitle: look.subtitle
        actionIcon: "kernora-platform-settings"
        actionText: i18n("Bluetooth settings")
    }

    function openSettings(): void {
        backend.openSettings("bluetooth");
        requestClose();
    }

    function setPower(enable: bool): void {
        if (switching || enable === list.on) {
            return;
        }
        wanted = enable;
        switching = true;
        giveUp.restart();
        list.setPower(enable);
    }

    function status(device: var): string {
        if (list.busy(device)) {
            return list.pending[device.address] === "disconnect" ? i18n("Disconnecting…") : i18n("Connecting…");
        }
        if (!device.connected) {
            return i18nc("a known Bluetooth device", "Saved");
        }
        const charge = device.battery ? device.battery.percentage : -1;
        if (list.playing(device)) {
            return charge < 0 ? i18nc("a Bluetooth device that plays sound", "Active") : i18n("Active. %1% battery.", charge);
        }
        return charge < 0 ? i18n("Connected") : i18nc("charge of a connected Bluetooth device", "%1% battery", charge);
    }

    title: i18n("Bluetooth")
    subtitle: list.on ? i18n("Tap to connect or disconnect a device") : i18n("Bluetooth is off")
    subtitleColor: M3.surfaceContent
    progress: "busy"
    progressRunning: switching || settle.running
    bodyMargin: 16
    bodyMinimum: 145 - foot
    subtitleShift: 10.5
    footGap: 9

    onChangesChanged: {
        if (opened) {
            settle.restart();
        }
    }
    Component.onCompleted: opened = true

    Connections {
        target: page.Window.window
        function onFrameSwapped(): void {
            page.frame += 1;
        }
    }
    function prune(): void {
        const keep = list.on ? list.paired.slice(0, 3).map(device => device.address) : [];
        for (const address of Object.keys(looks)) {
            if (!keep.includes(address)) {
                delete looks[address];
                delete arrivals[address];
            }
        }
    }

    Connections {
        target: page.list
        function onOnChanged(): void {
            page.switching = false;
            page.prune();
        }
        function onPairedChanged(): void {
            page.prune();
        }
    }
    Timer {
        id: settle
        interval: 1500
    }
    Timer {
        id: giveUp
        interval: 8000
        onTriggered: page.switching = false
    }

    DialogRow {
        width: parent.width
        implicitHeight: 68
        titleRole: "brandBodyLarge"
        title: i18n("Use Bluetooth")
        clickable: false

        DialogSwitch {
            anchors.right: parent.right
            anchors.rightMargin: 24
            anchors.verticalCenter: parent.verticalCenter
            width: 55.6
            text: i18n("Use Bluetooth")
            checked: page.switching ? page.wanted : page.list.on
            enabled: !page.switching
            onToggled: {
                page.setPower(checked);
                checked = Qt.binding(() => page.switching ? page.wanted : page.list.on);
            }
        }
    }

    Column {
        width: parent.width
        visible: page.list.on

        Repeater {
            model: page.list.on ? page.list.paired.slice(0, 3) : []

            delegate: Item {
                id: slot
                required property var modelData
                required property int index
                readonly property var look: ({
                    title: modelData.name,
                    subtitle: page.status(modelData),
                    active: page.list.playing(modelData),
                    waiting: page.list.busy(modelData),
                    icon: page.list.icon(modelData),
                    hue: page.list.hue(modelData)
                })
                property real phase: 1
                property real travel: 1
                property real shift: 0
                property real arrival: 1
                readonly property real eased: (1 - Math.cos(Math.PI * phase)) / 2
                width: parent.width
                height: 76
                opacity: (1 - Math.cos(Math.PI * arrival)) / 2
                transform: Translate {
                    y: slot.shift * (1 + Math.cos(Math.PI * slot.travel)) / 2
                }

                function observe(): void {
                    const address = modelData.address;
                    const before = page.looks[address];
                    const now = Date.now();
                    const seen = before !== undefined && before.frame !== page.frame;
                    page.looks[address] = {
                        look: look,
                        index: index,
                        frame: page.frame
                    };
                    if (seen && JSON.stringify(before.look) !== JSON.stringify(look)) {
                        page.fades[address] = {
                            from: before.look,
                            start: now
                        };
                        page.stirred = page.frame;
                    }
                    if (seen && before.index !== index) {
                        page.moves[address] = {
                            offset: (before.index - index) * height,
                            start: now
                        };
                        page.stirred = page.frame;
                    }
                    if (before === undefined && page.frame > 0) {
                        page.arrivals[address] = {
                            start: now,
                            frame: page.frame
                        };
                        arrival = 0;
                        Qt.callLater(slot.arrive);
                    }
                    resume(now);
                }

                function resume(now: double): void {
                    const fading = page.fades[modelData.address];
                    if (fading !== undefined && now - fading.start < 250) {
                        crossfade(fading.from, (now - fading.start) / 250);
                    }
                    const moving = page.moves[modelData.address];
                    if (moving !== undefined && now - moving.start < 250) {
                        slide.stop();
                        shift = moving.offset;
                        travel = (now - moving.start) / 250;
                        slide.from = travel;
                        slide.duration = (1 - travel) * 250;
                        slide.start();
                    }
                }

                function arrive(): void {
                    const coming = page.arrivals[modelData.address];
                    if (coming === undefined) {
                        arrival = 1;
                        return;
                    }
                    if (coming.frame === page.stirred) {
                        coming.start += 250;
                        coming.frame = -1;
                    }
                    const at = Math.max(0, Date.now() - coming.start);
                    if (at >= 120) {
                        arrival = 1;
                        return;
                    }
                    appear.stop();
                    arrival = at / 120;
                    wait.duration = Math.max(0, coming.start - Date.now());
                    grow.from = arrival;
                    grow.duration = (1 - arrival) * 120;
                    appear.start();
                }

                function crossfade(from: var, at: real): void {
                    fade.stop();
                    ghost.look = from;
                    phase = at;
                    fade.from = at;
                    fade.duration = (1 - at) * 250;
                    fade.start();
                }

                onLookChanged: observe()
                onIndexChanged: observe()
                Component.onCompleted: {
                    observe();
                    if (page.arrivals[modelData.address] !== undefined && arrival === 1) {
                        arrive();
                    }
                }

                NumberAnimation {
                    id: slide
                    target: slot
                    property: "travel"
                    to: 1
                }
                SequentialAnimation {
                    id: appear
                    PauseAnimation {
                        id: wait
                    }
                    NumberAnimation {
                        id: grow
                        target: slot
                        property: "arrival"
                        to: 1
                    }
                }
                NumberAnimation {
                    id: fade
                    target: slot
                    property: "phase"
                    to: 1
                }

                Item {
                    id: ghost
                    property var look: slot.look
                    anchors.fill: parent
                    opacity: 1 - slot.eased
                    visible: slot.phase < 1

                    DeviceRow {
                        look: ghost.look
                        inert: true
                    }
                }
                Item {
                    id: live
                    anchors.fill: parent
                    opacity: slot.eased

                    DeviceRow {
                        look: slot.look
                        onClicked: page.list.press(slot.modelData)
                        onActionClicked: page.openSettings()
                    }
                }
            }
        }
        DialogRow {
            width: parent.width
            implicitHeight: 64
            visible: page.list.paired.length > 3
            startPadding: 26
            iconGap: 26
            icon: "kernora-platform-more"
            title: i18nc("all Bluetooth devices", "See all")
            onClicked: page.openSettings()
        }
        DialogRow {
            width: parent.width
            implicitHeight: 64
            startPadding: 26
            iconGap: 26
            icon: "kernora-platform-add"
            title: i18n("Pair new device")
            onClicked: page.openSettings()

            Rectangle {
                z: -1
                x: -page.bodyMargin
                width: parent.width + 2 * page.bodyMargin
                height: parent.height
                color: MShade.ripple
                opacity: parent.activeFocus ? 0.12 : 0
                Behavior on opacity {
                    NumberAnimation { duration: Math.round(80 * M3.motionScale) }
                }
            }
        }
    }

    Column {
        width: parent.width
        visible: !page.list.on

        DialogRow {
            width: parent.width
            implicitHeight: 68
            titleRole: "brandBodyLarge"
            title: i18n("Automatically turn on tomorrow")
            clickable: false

            DialogSwitch {
                anchors.right: parent.right
                anchors.rightMargin: 24
                anchors.verticalCenter: parent.verticalCenter
                width: 55.6
                text: i18n("Automatically turn on tomorrow")
                checked: page.backend.btAutoOn
                onToggled: {
                    page.backend.setBluetoothAutoOn(checked);
                    checked = Qt.binding(() => page.backend.btAutoOn);
                }
            }
        }
        Item {
            width: 1
            height: 20
        }
        MIcon {
            x: 20
            size: 24
            source: "kernora-platform-info"
            color: M3.outline
        }
        Item {
            width: 1
            height: 20
        }
        MText {
            x: 20
            width: parent.width - 44
            role: "brandBodyMedium"
            wrapMode: Text.Wrap
            maximumLineCount: 4
            text: page.backend.btAutoOn ? i18n("Bluetooth will turn on tomorrow morning") : i18n("Features like Quick Share use Bluetooth")
        }
    }
}
