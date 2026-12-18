/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import org.kde.kcmutils as KCMUtils
import org.kde.plasma.private.volume
import org.kernora.bartint
import org.kernora.m3

Item {
    id: root

    property int timeout: 3000
    property var osdValue
    property int osdMaxValue: 100
    property string osdAdditionalText: ""
    property string icon
    property bool showingProgress: false

    signal dismissed()

    property bool active: false
    property bool requested: false
    property real progressValue: 0

    onRequestedChanged: {
        if (requested) {
            show();
        }
    }
    onOsdValueChanged: {
        if (!requested) {
            return;
        }
        progressValue = Number(osdValue) || 0;
        if (active) {
            poke();
        } else {
            show();
        }
    }

    readonly property var sink: PreferredDevice.sink
    readonly property bool sinkReady: !!sink && sink.name !== "auto_null"
    readonly property bool volumeKind: icon.startsWith("audio-volume") && sinkReady
    readonly property bool panelShown: showingProgress || volumeKind
    property int maxPercent: 100
    readonly property real sinkPercent: sinkReady ? 100 * sink.volume / PulseAudio.NormalVolume : 0
    readonly property bool muted: sinkReady && sink.muted

    readonly property real fraction: volumeKind
        ? (muted ? 0 : Math.max(0, Math.min(1, sinkPercent / Math.max(1, maxPercent))))
        : showingProgress ? Math.max(0, Math.min(1, progressValue / Math.max(1, osdMaxValue))) : 0
    readonly property bool overdriven: volumeKind ? !muted && sinkPercent > 100 : showingProgress && progressValue > 100
    readonly property string sliderIcon: !volumeKind ? icon
        : M3.classic ? AudioIcon.forVolume(Math.round(sinkPercent), muted, "")
        : fraction < 0.005 ? "kernora-platform-media-muted" : "kernora-platform-media"

    readonly property bool busy: slider.dragging || (M3.classic && (hover.hovered || drawerOpen))

    function show(): void {
        progressValue = Number(osdValue) || 0;
        if (showingProgress && icon.startsWith("audio-volume")) {
            maxPercent = Math.max(100, osdMaxValue);
        }
        if (presence.value <= 0 && !presence.running) {
            levelSpring.jumpTo(fraction);
            drawerOpen = false;
            drawer = 0;
        } else {
            levelSpring.animateTo(fraction);
        }
        active = true;
        presence.animateTo(1);
        dismissTimer.restart();
    }

    function dismiss(): void {
        dismissTimer.stop();
        active = false;
        presence.animateTo(0);
    }

    function vanish(): void {
        dismissTimer.stop();
        active = false;
        presence.jumpTo(0);
        dismissed();
    }

    function poke(): void {
        if (active) {
            dismissTimer.restart();
        }
    }

    Timer {
        id: dismissTimer
        interval: root.timeout
        onTriggered: {
            if (root.busy) {
                restart();
            } else {
                root.dismiss();
            }
        }
    }

    onFractionChanged: {
        if (!active) {
            return;
        }
        if (slider.dragging) {
            levelSpring.jumpTo(fraction);
        } else {
            levelSpring.animateTo(fraction);
        }
        poke();
    }

    function setLevel(level: real): void {
        if (!sinkReady) {
            return;
        }
        const percent = Math.max(0, Math.min(1, level)) * maxPercent;
        const volume = Math.round(percent / 100 * PulseAudio.NormalVolume);
        if (sink.muted && volume > 0) {
            sink.muted = false;
        }
        sink.volume = volume;
        poke();
    }

    property QtObject bell: null

    Instantiator {
        model: M3.classic ? null : streams
        delegate: QtObject {
            required property var model
            readonly property string name: model.Name
            readonly property bool muted: model.Muted === true

            function silence(quiet: bool): void {
                model.Muted = quiet;
            }
        }
        onObjectAdded: (index, object) => {
            if (object.name === "sink-input-by-media-role:event") {
                root.bell = object;
            }
        }
        onObjectRemoved: (index, object) => {
            if (root.bell === object) {
                root.bell = null;
            }
        }
    }
    StreamRestoreModel {
        id: streams
    }

    property real pull: overscroll.value

    function bend(offset: real): real {
        const reach = 56;
        const x = Math.min(1, Math.abs(offset) / reach);
        let low = 0;
        let high = 1;
        for (let i = 0; i < 20; ++i) {
            const t = (low + high) / 2;
            if (3 * (1 - t) * (1 - t) * t * 0.15 + 3 * (1 - t) * t * t * 0.2 + t * t * t < x) {
                low = t;
            } else {
                high = t;
            }
        }
        const t = (low + high) / 2;
        return Math.sign(offset) * reach * (3 * (1 - t) * t * t + t * t * t);
    }

    MSpring {
        id: overscroll
        dampingRatio: 0.6
        response: 2 * Math.PI / Math.sqrt(800)
    }

    property bool drawerOpen: false
    property real drawer: 0
    Behavior on drawer {
        NumberAnimation {
            duration: Math.max(1, Math.round(400 * M3.motionScale))
            easing.type: Easing.Bezier
            easing.bezierCurve: [0.05, 0.7, 0.1, 1.0, 1.0, 1.0]
        }
    }
    onDrawerOpenChanged: {
        drawer = drawerOpen ? 1 : 0;
        poke();
    }

    readonly property var modes: M3.classic ? [
        { icon: "audio-volume-muted", muted: true, name: i18nd("kernora-ui", "Mute") },
        { icon: "audio-volume-high", muted: false, name: i18nd("kernora-ui", "Sound on") }
    ] : [
        { icon: "kernora-platform-silent", muted: true, name: i18nd("kernora-ui", "Silent notifications") },
        { icon: "kernora-platform-ring", muted: false, name: i18nd("kernora-ui", "Notification sounds on") }
    ]
    readonly property int selectedMode: (M3.classic ? muted : bell !== null && bell.muted) ? 0 : 1
    readonly property bool ringerShown: volumeKind && (M3.classic || bell !== null)

    function pickMode(index: int): void {
        if (index === selectedMode || !sinkReady) {
            drawerOpen = !drawerOpen;
            return;
        }
        if (!M3.classic) {
            bell.silence(modes[index].muted);
            drawerOpen = false;
            return;
        }
        sink.muted = modes[index].muted;
        if (!sink.muted && sink.volume <= 0) {
            sink.volume = Math.round(PulseAudio.NormalVolume * 0.2);
        }
        drawerOpen = false;
    }

    readonly property int margin: 18
    readonly property int edge: M3.classic ? 12 : 8
    readonly property int headroom: M3.classic || !volumeKind ? 0 : 56
    readonly property int button: 48
    readonly property int pad: 6
    readonly property int spacing: 4
    readonly property int trackHeight: 254
    readonly property int drawerSpace: ringerShown ? button * (modes.length - 1) : 0
    readonly property int sliderTop: ringerShown ? pad + button + spacing : 10
    readonly property int panelHeight: volumeKind
        ? sliderTop + trackHeight + spacing + button + pad
        : 10 + trackHeight + 10

    readonly property real wantedX: panelShown
        ? Screen.virtualX + Screen.width - width + margin - edge
        : Screen.virtualX + Math.round((Screen.width - width) / 2)
    readonly property real wantedY: panelShown
        ? Screen.virtualY + Math.round(Screen.height / 2 - panelHeight / 2) - margin - drawerSpace - headroom
        : Screen.virtualY + Math.round(Screen.height * 2 / 3 - height / 2)

    implicitWidth: (panelShown ? 60 : message.implicitWidth + 32) + margin * 2
    implicitHeight: (panelShown ? panelHeight + drawerSpace + headroom * 2 : 56) + margin * 2
    width: implicitWidth
    height: implicitHeight

    property bool blurred: false
    readonly property rect plate: Qt.rect(panel.x, panel.y + back.y, back.width, back.height)
    readonly property color surface: M3.classic ? M3.surfaceContainerHigh
        : blurred ? MShade.plate : M3.dark ? M3.accent1_800 : M3.accent1_200

    MSpring {
        id: levelSpring
        response: M3.springSpatialFastResponse
        dampingRatio: M3.springSpatialFastDamping
    }

    MSpring {
        id: presence
        dampingRatio: 0.9
        response: 2 * Math.PI / Math.sqrt(700)
        onSettled: {
            if (target <= 0) {
                root.dismissed();
            }
        }
    }

    readonly property real offset: panelShown ? (1 - presence.value) * (M3.classic ? 60 + edge : 176) : 0
    readonly property real shownOpacity: panelShown ? (presence.value > 0.001 ? 1 : 0) : Math.max(0, Math.min(1, presence.value))

    Item {
        id: panel
        visible: root.panelShown
        x: root.margin + root.offset
        y: root.margin + root.headroom + root.pull
        width: 60
        height: root.panelHeight + root.drawerSpace
        opacity: root.shownOpacity

        HoverHandler {
            id: hover
            onHoveredChanged: root.poke()
            onPointChanged: root.poke()
        }

        MultiEffect {
            source: back
            anchors.fill: back
            visible: M3.classic
            shadowEnabled: true
            shadowColor: "#000000"
            shadowOpacity: 0.3
            shadowBlur: 0.8
            shadowVerticalOffset: 4
            blurMax: 32
        }

        Rectangle {
            id: back
            readonly property real extra: root.drawerSpace * root.drawer
            x: 0
            y: root.drawerSpace - extra
            width: parent.width
            height: root.panelHeight + extra
            color: root.surface
            topLeftRadius: 30 - 18 * root.drawer
            topRightRadius: 30 - 18 * root.drawer
            bottomLeftRadius: 30
            bottomRightRadius: 30
        }

        Item {
            id: ringer
            visible: root.ringerShown
            x: root.pad
            y: root.drawerSpace + root.pad
            width: root.button
            height: root.button

            Repeater {
                model: root.modes
                delegate: Item {
                    id: mode
                    required property var modelData
                    required property int index
                    readonly property bool selected: index === root.selectedMode
                    readonly property real openY: (index - (root.modes.length - 1)) * root.button
                    x: 0
                    y: openY * root.drawer
                    width: root.button
                    height: root.button
                    visible: selected || root.drawer > 0.01
                    opacity: selected ? 1 : root.drawer
                    z: selected ? 1 : 0

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 4
                        radius: mode.selected ? 20 : 12
                        color: mode.selected ? M3.primary : M3.surfaceContainerHighest
                        Behavior on radius { NumberAnimation { duration: M3.durationShort4 } }
                        Behavior on color { ColorAnimation { duration: M3.durationShort4 } }

                        MStateLayer {
                            radius: parent.radius
                            color: mode.selected ? M3.primaryContent : M3.surfaceContent
                            hovered: modeMouse.containsMouse
                            pressed: modeMouse.pressed
                            pressPoint: Qt.point(modeMouse.mouseX - 4, modeMouse.mouseY - 4)
                        }
                        MIcon {
                            anchors.centerIn: parent
                            size: M3.classic ? 20 : 24
                            source: mode.modelData.icon
                            color: mode.selected ? M3.primaryContent : M3.surfaceContent
                        }
                    }
                    MouseArea {
                        id: modeMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        Accessible.role: Accessible.Button
                        Accessible.name: mode.modelData.name
                        onClicked: root.pickMode(mode.index)
                    }
                }
            }
        }

        Item {
            id: slider
            readonly property bool dragging: sliderMouse.pressed
            x: 4
            y: root.drawerSpace + root.sliderTop
            width: 52
            height: root.trackHeight

            Item {
                id: track
                x: 6
                width: 40
                height: parent.height

                readonly property real level: Math.max(0, Math.min(1, levelSpring.value))
                readonly property color fill: root.overdriven ? M3.error : M3.primary
                readonly property color ink: root.overdriven ? M3.errorContent : M3.surfaceContainerHighest
                readonly property real gap: 6
                readonly property real slot: 4
                readonly property real inset: M3.classic ? 0 : slot / 2
                readonly property real thumb: !M3.classic && slider.dragging ? 2 : slot
                readonly property real thumbY: (1 - level) * (height - slot) + (slot - thumb) / 2
                readonly property real activeY: thumbY + thumb + gap
                readonly property real activeHeight: Math.max(0, height - inset - activeY)
                readonly property real inactiveHeight: Math.max(0, thumbY - gap - inset)
                readonly property bool iconOnTop: inactiveHeight > width

                Rectangle {
                    y: track.inset
                    width: parent.width
                    height: track.inactiveHeight
                    visible: height > 0.5
                    color: M3.surfaceContainerHighest
                    topLeftRadius: Math.min(12, height / 2)
                    topRightRadius: Math.min(12, height / 2)
                    bottomLeftRadius: Math.min(2, height / 2)
                    bottomRightRadius: Math.min(2, height / 2)
                }
                Rectangle {
                    y: track.activeY
                    width: parent.width
                    height: track.activeHeight
                    visible: height > 0.5
                    color: track.fill
                    topLeftRadius: Math.min(2, height / 2)
                    topRightRadius: Math.min(2, height / 2)
                    bottomLeftRadius: Math.min(12, height / 2)
                    bottomRightRadius: Math.min(12, height / 2)
                    Behavior on color { ColorAnimation { duration: M3.durationShort4 } }
                }
                Rectangle {
                    x: -6
                    y: track.thumbY
                    width: parent.width + 12
                    height: track.thumb
                    radius: height / 2
                    color: track.fill
                }
                Item {
                    width: parent.width
                    height: parent.width
                    y: track.iconOnTop ? track.inset : track.activeY
                    visible: track.iconOnTop || track.activeHeight > width
                    MIcon {
                        anchors.centerIn: parent
                        size: 20
                        source: root.sliderIcon
                        color: !track.iconOnTop ? track.ink : M3.classic ? M3.secondaryContainerContent : track.fill
                    }
                }
            }

            MouseArea {
                id: sliderMouse
                anchors.fill: parent
                enabled: root.volumeKind
                cursorShape: Qt.PointingHandCursor
                Accessible.role: Accessible.Slider
                Accessible.name: i18nd("kernora-ui", "Volume")
                property int bound: 0
                property real start: -1
                function apply(mouseY: real): void {
                    const level = 1 - (mouseY - track.slot / 2) / (height - track.slot);
                    root.setLevel(level);
                    if (M3.classic) {
                        return;
                    }
                    const now = level >= 1 ? -1 : level <= 0 ? 1 : 0;
                    if (now !== bound) {
                        bound = now;
                        start = mouseY;
                        if (now === 0) {
                            overscroll.animateTo(0);
                        }
                    } else if (bound !== 0) {
                        const offset = (mouseY - start) / 3;
                        overscroll.jumpTo(Math.sign(offset) === bound ? root.bend(offset) : 0);
                    }
                }
                function release(): void {
                    bound = 0;
                    overscroll.animateTo(0);
                }
                onPressed: mouse => apply(mouse.y)
                onPositionChanged: mouse => apply(mouse.y)
                onReleased: release()
                onCanceled: release()
                onWheel: wheel => {
                    const step = wheel.angleDelta.y > 0 ? 0.05 : wheel.angleDelta.y < 0 ? -0.05 : 0;
                    root.setLevel(root.fraction + step * 100 / root.maxPercent);
                }
            }
        }

        Item {
            id: settings
            visible: root.volumeKind
            x: root.pad
            y: root.drawerSpace + root.sliderTop + root.trackHeight + root.spacing
            width: root.button
            height: root.button

            Item {
                anchors.centerIn: parent
                width: 40
                height: 40
                MStateLayer {
                    radius: 20
                    color: M3.primary
                    hovered: settingsMouse.containsMouse
                    pressed: settingsMouse.pressed
                    pressPoint: Qt.point(settingsMouse.mouseX - 4, settingsMouse.mouseY - 4)
                }
            }
            MIcon {
                anchors.centerIn: parent
                size: 24
                source: "preferences-desktop"
                color: M3.primary
            }
            MouseArea {
                id: settingsMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                Accessible.role: Accessible.Button
                Accessible.name: i18nd("kernora-ui", "Sound settings")
                onClicked: {
                    if (!M3.classic && ShadeState.requestVolume(Screen.name)) {
                        root.vanish();
                        return;
                    }
                    KCMUtils.KCMLauncher.openSystemSettings("sound");
                    root.dismiss();
                }
            }
        }
    }

    MultiEffect {
        source: pill
        x: pill.x
        y: pill.y
        width: pill.width
        height: pill.height
        visible: pill.visible
        opacity: pill.opacity
        shadowEnabled: true
        shadowColor: "#000000"
        shadowOpacity: 0.3
        shadowBlur: 0.8
        shadowVerticalOffset: 4
        blurMax: 32
    }

    Rectangle {
        id: pill
        visible: !root.panelShown
        x: root.margin
        y: root.margin
        width: message.implicitWidth + 32
        height: 56
        radius: height / 2
        opacity: root.shownOpacity
        color: M3.surfaceContainerHigh

        RowLayout {
            id: message
            anchors.centerIn: parent
            spacing: 12
            Rectangle {
                implicitWidth: 40
                implicitHeight: 40
                radius: 20
                color: M3.secondaryContainer
                visible: root.icon.length > 0
                MIcon {
                    anchors.centerIn: parent
                    size: 22
                    source: root.icon
                    color: M3.secondaryContainerContent
                }
            }
            Text {
                Layout.rightMargin: 8
                Layout.maximumWidth: Screen.desktopAvailableWidth / 2
                text: (root.showingProgress ? "" : root.osdValue) ?? ""
                color: M3.surfaceContent
                font: M3.titleMedium
                elide: Text.ElideRight
                renderType: Text.QtRendering
            }
        }
    }
}
