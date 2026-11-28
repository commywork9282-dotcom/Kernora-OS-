/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import org.kde.pipewire.monitor as Monitor
import org.kde.plasma.private.volume as PA
import org.kernora.bartint
import "m3"

Item {
    id: root

    required property QtObject controller
    required property QtObject backend

    readonly property alias mediaPill: nowPlaying

    signal mediaRequested()

    readonly property bool active: controller.opening
    readonly property bool vertical: Plasmoid.formFactor === PlasmaCore.Types.Vertical
    readonly property bool bar: Plasmoid.location === PlasmaCore.Types.TopEdge && !vertical
    readonly property bool clear: bar && !(Plasmoid.containmentDisplayHints & PlasmaCore.Types.ContainmentPrefersOpaqueBackground)
    readonly property bool showMedia: bar && backend.mediaActive && backend.mediaTrack.length > 0
    readonly property bool micInUse: bar && recording.count > 0
    readonly property bool cameraInUse: bar && cameras.runningCount > 0
    readonly property bool showPrivacy: micInUse || cameraInUse
    readonly property real mediaSpace: (showMedia ? nowPlaying.width + 6 : 0) + (showPrivacy ? privacy.width + 6 : 0)
    readonly property bool wiredConnected: backend.network ? backend.network.wiredConnected : false
    readonly property string barNetworkIcon: {
        if (wiredConnected) {
            return "kernora-bar-ethernet";
        }
        return "kernora-bar-wifi-off";
    }
    readonly property int barWifiLevel: {
        const name = backend.networkIcon;
        if (wiredConnected || !name.startsWith("network-wireless") || name.includes("offline")
                || name.includes("disabled") || name.includes("disconnected") || name.includes("available")) {
            return -1;
        }
        if (name.includes("acquiring") || name.includes("none")) {
            return 0;
        }
        const match = name.match(/^network-wireless-(?:connected-|signal-)?(\d+)/);
        if (match) {
            const strength = Number(match[1]);
            return strength >= 100 ? 4 : strength >= 80 ? 3 : strength >= 60 ? 2 : strength >= 40 ? 1 : 0;
        }
        return name.includes("weak") ? 1 : name.includes("ok") ? 2 : name.includes("good") ? 3 : 4;
    }
    readonly property bool barWifiError: backend.networkIcon.includes("-limited")
    readonly property bool twelveHour: !backend.timeFormat.includes("H")
    readonly property string hourText: {
        const hour = backend.now.getHours();
        return twelveHour ? String(hour % 12 || 12) : String(hour).padStart(2, "0");
    }

    Layout.minimumWidth: vertical ? 0 : implicitWidth
    Layout.preferredWidth: vertical ? -1 : implicitWidth
    Layout.maximumWidth: vertical ? Number.POSITIVE_INFINITY : implicitWidth
    Layout.minimumHeight: vertical ? implicitHeight : 0
    Layout.preferredHeight: vertical ? implicitHeight : -1
    Layout.maximumHeight: vertical ? implicitHeight : Number.POSITIVE_INFINITY
    Layout.fillHeight: !vertical
    Layout.fillWidth: vertical
    implicitWidth: vertical ? 40 : bar ? mediaSpace + barContent.implicitWidth + 20 : content.implicitWidth + 32
    implicitHeight: vertical ? column.implicitHeight + 28 : 40

    Accessible.role: Accessible.Button
    Accessible.name: i18n("Quick Settings")
    Accessible.description: backend.timeText

    Rectangle {
        id: pill
        x: root.vertical ? Math.round((parent.width - width) / 2) : root.mediaSpace
        y: root.vertical ? 0 : Math.round((parent.height - height) / 2)
        width: root.vertical ? Math.min(parent.width, 40) : parent.width - root.mediaSpace
        height: root.vertical ? parent.height : Math.min(parent.height, root.bar ? 28 : 40)
        radius: Math.min(width, height) / 2
        color: root.bar ? (root.active ? M3.primary : "transparent") : root.active ? M3.secondaryContainer : M3.surfaceContainerHighest

        Behavior on color {
            ColorAnimation {
                duration: M3.durationMedium2
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingEmphasized
            }
        }

        readonly property color ink: root.bar
            ? (root.active ? M3.primaryContent : root.clear ? BarTint.ink(Screen.name, "right") : M3.surfaceContent)
            : root.active ? M3.secondaryContainerContent : M3.surfaceContent

        RowLayout {
            id: content
            anchors.centerIn: parent
            spacing: 8
            visible: !root.vertical && !root.bar

            MIcon {
                size: 20
                source: root.backend.networkIcon
                color: pill.ink
            }
            MIcon {
                size: 20
                source: root.backend.volumeIcon
                color: pill.ink
            }
            UnifiedBattery {
                visible: root.backend.hasBattery
                level: root.backend.batteryPercent
                charging: root.backend.pluggedIn
                powerSave: root.backend.powerSaver
                defend: root.backend.batteryDefend
                darkTheme: pill.ink.hslLightness > 0.5
                iconScale: 4 / 3
            }
            MText {
                Layout.leftMargin: 4
                role: "labelLarge"
                text: root.backend.timeText
                color: pill.ink
            }
        }

        RowLayout {
            id: barContent
            anchors.centerIn: parent
            spacing: 6
            visible: root.bar

            MIcon {
                size: 18
                visible: root.backend.dndOn
                source: "kernora-bar-dnd"
                color: pill.ink
            }
            MIcon {
                size: 18
                visible: root.backend.soundMuted && root.backend.soundAvailable
                source: "kernora-bar-volume-off"
                color: pill.ink
            }
            MIcon {
                size: 18
                visible: root.barWifiLevel < 0
                source: root.barNetworkIcon
                color: pill.ink
            }
            WifiSignal {
                visible: root.barWifiLevel >= 0
                level: Math.max(0, root.barWifiLevel)
                error: root.barWifiError
                color: pill.ink
                iconScale: 1.2
            }
            UnifiedBattery {
                Layout.leftMargin: 2
                visible: root.backend.hasBattery
                level: root.backend.batteryPercent
                charging: root.backend.pluggedIn
                powerSave: root.backend.powerSaver
                defend: root.backend.batteryDefend
                darkTheme: pill.ink.hslLightness > 0.5
                iconScale: 1.2
            }

            transform: Translate {
                id: iconsShift
            }
        }

        Item {
            id: plugChip

            property int level: 0
            property real chipWidth: minWidth
            property real contentAlpha: 0
            readonly property real dp: 1.2
            readonly property int minWidth: Math.round(10 * dp)
            readonly property int fullWidth: Math.min(Math.round(76 * dp),
                Math.max(Math.round(56 * dp), plugBattery.implicitWidth + 2 * Math.round(10 * dp)))

            function ms(value: real): int {
                return Math.max(1, Math.round(value * M3.motionScale));
            }

            visible: root.bar && opacity > 0
            opacity: 0
            x: barContent.x + barContent.width - width
            y: 0
            width: chipWidth
            height: pill.height

            Rectangle {
                anchors.fill: parent
                radius: height / 2
                color: "#162100"
            }

            Item {
                id: plugContent
                width: plugChip.width
                height: plugChip.height
                visible: false
                layer.enabled: plugChip.visible

                UnifiedBattery {
                    id: plugBattery
                    x: Math.round((plugChip.fullWidth - implicitWidth) / 2)
                    y: Math.round((parent.height - implicitHeight) / 2)
                    level: plugChip.level
                    charging: true
                    darkTheme: true
                    iconScale: plugChip.dp
                }
            }

            Rectangle {
                id: plugMask
                width: plugChip.width
                height: plugChip.height
                radius: height / 2
                antialiasing: true
                visible: false
                layer.enabled: plugChip.visible
                layer.smooth: true
            }

            MultiEffect {
                anchors.fill: parent
                source: plugChip.visible ? plugContent : null
                maskEnabled: true
                maskSource: plugChip.visible ? plugMask : null
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
                opacity: plugChip.contentAlpha
            }
        }

        ColumnLayout {
            id: column
            anchors.centerIn: parent
            spacing: 6
            visible: root.vertical

            MIcon {
                Layout.alignment: Qt.AlignHCenter
                size: 20
                source: root.backend.networkIcon
                color: pill.ink
            }
            MIcon {
                Layout.alignment: Qt.AlignHCenter
                size: 20
                source: root.backend.volumeIcon
                color: pill.ink
            }
            UnifiedBattery {
                Layout.alignment: Qt.AlignHCenter
                visible: root.backend.hasBattery
                level: root.backend.batteryPercent
                charging: root.backend.pluggedIn
                powerSave: root.backend.powerSaver
                defend: root.backend.batteryDefend
                darkTheme: pill.ink.hslLightness > 0.5
                iconScale: 1.2
            }
            ColumnLayout {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 2
                spacing: -4
                MText {
                    Layout.alignment: Qt.AlignHCenter
                    role: "labelLarge"
                    text: root.hourText
                    color: pill.ink
                }
                MText {
                    Layout.alignment: Qt.AlignHCenter
                    role: "labelLarge"
                    text: Qt.formatTime(root.backend.now, "mm")
                    color: pill.ink
                }
            }
        }

        MStateLayer {
            radius: pill.radius
            color: pill.ink
            hovered: mouse.containsMouse && mouse.mouseX >= root.mediaSpace
            pressed: mouse.pressed && !root.controller.dragging && mouse.mouseX >= root.mediaSpace
            pressPoint: Qt.point(mouse.mouseX - pill.x, mouse.mouseY - pill.y)
        }
    }

    Rectangle {
        id: nowPlaying
        visible: root.showMedia
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(220, mediaRow.implicitWidth + 20)
        height: 28
        radius: 14
        color: root.clear ? Qt.rgba(0.07, 0.07, 0.08, 0.9) : M3.surfaceContainerHighest
        border.width: root.clear ? 1 : 0
        border.color: Qt.rgba(1, 1, 1, 0.18)

        readonly property color ink: root.clear ? "#ffffff" : M3.surfaceContent

        MStateLayer {
            radius: nowPlaying.radius
            color: nowPlaying.ink
            hovered: mouse.containsMouse && mouse.mouseX < nowPlaying.width
            pressed: mouse.pressed && mouse.mouseX < nowPlaying.width
        }

        RowLayout {
            id: mediaRow
            anchors.left: parent.left
            anchors.leftMargin: 6
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8

            Rectangle {
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
                radius: 10
                color: playToggle.containsMouse ? M3.primary : "transparent"

                Kirigami.Icon {
                    anchors.fill: parent
                    visible: !playToggle.containsMouse
                    source: root.backend.mediaIconName || "audio-x-generic"
                }
                MIcon {
                    anchors.centerIn: parent
                    visible: playToggle.containsMouse
                    size: 16
                    source: root.backend.mediaPlaying ? "media-playback-pause" : "media-playback-start"
                    color: M3.primaryContent
                }
            }
            MText {
                Layout.fillWidth: true
                Layout.maximumWidth: 160
                role: "labelLarge"
                color: nowPlaying.ink
                elide: Text.ElideRight
                text: root.backend.mediaTrack
            }
        }
    }

    property bool plugEventsReady: false

    function resetPlugEvent(): void {
        plugEvent.stop();
        plugChip.opacity = 0;
        plugChip.contentAlpha = 0;
        plugChip.chipWidth = plugChip.minWidth;
        iconsShift.x = 0;
        barContent.opacity = 1;
    }

    onActiveChanged: {
        if (active) {
            resetPlugEvent();
        }
    }

    Timer {
        interval: 5000
        running: true
        onTriggered: root.plugEventsReady = true
    }

    Connections {
        target: root.backend
        function onPluggedInChanged(): void {
            if (root.backend.pluggedIn) {
                plugDebounce.restart();
            } else {
                plugDebounce.stop();
            }
        }
    }

    Timer {
        id: plugDebounce
        interval: 100
        onTriggered: {
            if (!root.bar || !root.plugEventsReady || root.active || plugEvent.running
                    || !root.backend.hasBattery || !root.backend.pluggedIn) {
                return;
            }
            plugChip.level = root.backend.batteryPercent;
            plugEvent.start();
        }
    }

    SequentialAnimation {
        id: plugEvent

        ParallelAnimation {
            SequentialAnimation {
                PauseAnimation { duration: plugChip.ms(117) }
                NumberAnimation { target: plugChip; property: "opacity"; from: 0; to: 1; duration: plugChip.ms(83) }
            }
            SequentialAnimation {
                PauseAnimation { duration: plugChip.ms(167) }
                NumberAnimation { target: plugChip; property: "contentAlpha"; from: 0; to: 1; duration: plugChip.ms(167) }
            }
            SequentialAnimation {
                PauseAnimation { duration: plugChip.ms(117) }
                NumberAnimation {
                    target: plugChip
                    property: "chipWidth"
                    from: plugChip.minWidth
                    to: plugChip.fullWidth
                    duration: plugChip.ms(383)
                    easing.type: Easing.Bezier
                    easing.bezierCurve: [0, 0, 0, 1, 1, 1]
                }
            }
            NumberAnimation {
                target: iconsShift
                property: "x"
                from: 0
                to: -Math.round(15 * plugChip.dp)
                duration: plugChip.ms(383)
                easing.type: Easing.Bezier
                easing.bezierCurve: [0.33, 0, 0, 1, 1, 1]
            }
            NumberAnimation { target: barContent; property: "opacity"; from: 1; to: 0; duration: plugChip.ms(133) }
        }
        PauseAnimation { duration: 3000 }
        ScriptAction { script: iconsShift.x = Math.round(7 * plugChip.dp) }
        ParallelAnimation {
            NumberAnimation { target: plugChip; property: "contentAlpha"; from: 1; to: 0; duration: plugChip.ms(83) }
            SequentialAnimation {
                PauseAnimation { duration: plugChip.ms(100) }
                NumberAnimation { target: plugChip; property: "opacity"; from: 1; to: 0; duration: plugChip.ms(100) }
            }
            NumberAnimation {
                target: plugChip
                property: "chipWidth"
                from: plugChip.fullWidth
                to: plugChip.minWidth
                duration: plugChip.ms(383)
                easing.type: Easing.Bezier
                easing.bezierCurve: [0.33, 0, 0, 1, 1, 1]
            }
            SequentialAnimation {
                PauseAnimation { duration: plugChip.ms(117) }
                NumberAnimation {
                    target: iconsShift
                    property: "x"
                    from: Math.round(7 * plugChip.dp)
                    to: 0
                    duration: plugChip.ms(383)
                    easing.type: Easing.Bezier
                    easing.bezierCurve: [0, 0, 0, 1, 1, 1]
                }
            }
            SequentialAnimation {
                PauseAnimation { duration: plugChip.ms(183) }
                NumberAnimation { target: barContent; property: "opacity"; from: 0; to: 1; duration: plugChip.ms(83) }
            }
        }
    }

    PA.PulseObjectFilterModel {
        id: recording
        filters: [{ role: "VirtualStream", value: false }]
        sourceModel: PA.SourceOutputModel {}
    }

    Monitor.MediaMonitor {
        id: cameras
        role: Monitor.MediaRole.Camera
    }

    onMicInUseChanged: privacy.reveal()
    onCameraInUseChanged: privacy.reveal()

    Rectangle {
        id: privacy

        property bool open: true

        function reveal(): void {
            open = true;
            collapse.restart();
        }

        visible: root.showPrivacy
        x: root.showMedia ? nowPlaying.width + 6 : 0
        anchors.verticalCenter: parent.verticalCenter
        width: open ? privacyRow.implicitWidth + 20 : 10
        height: open ? 28 : 10
        radius: height / 2
        color: "#3ddc84"

        Accessible.name: [root.cameraInUse ? i18n("Camera in use") : "", root.micInUse ? i18n("Microphone in use") : ""]
            .filter(part => part.length > 0).join(", ")

        Behavior on width {
            NumberAnimation { duration: M3.durationMedium2; easing.type: Easing.OutCubic }
        }
        Behavior on height {
            NumberAnimation { duration: M3.durationMedium2; easing.type: Easing.OutCubic }
        }

        Timer {
            id: collapse
            interval: 5000
            onTriggered: privacy.open = false
        }

        Row {
            id: privacyRow
            anchors.centerIn: parent
            spacing: 4
            opacity: privacy.open ? 1 : 0

            Behavior on opacity {
                NumberAnimation { duration: M3.durationShort4 }
            }

            MIcon {
                visible: root.cameraInUse
                size: 18
                source: "kernora-bar-camera"
                color: "#00210b"
            }
            MIcon {
                visible: root.micInUse
                size: 18
                source: "kernora-bar-mic"
                color: "#00210b"
            }
        }
    }

    MouseArea {
        id: mouse

        property real pressY: 0
        property bool draggingShade: false

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: draggingShade ? Qt.ClosedHandCursor : Qt.PointingHandCursor
        preventStealing: true

        onPressed: event => {
            pressY = event.y;
            draggingShade = false;
        }
        onPositionChanged: event => {
            if (!pressed) {
                return;
            }
            const upwards = pressY - event.y;
            if (!draggingShade && Math.abs(upwards) > Qt.styleHints.startDragDistance) {
                draggingShade = true;
                root.controller.beginDrag();
            }
            if (draggingShade) {
                root.controller.dragTo(upwards);
            }
        }
        onReleased: {
            if (draggingShade) {
                draggingShade = false;
                root.controller.endDrag();
            } else if (root.showMedia && mouseX < nowPlaying.x + nowPlaying.width) {
                root.mediaRequested();
            } else {
                root.controller.toggle();
            }
        }
        onCanceled: {
            if (draggingShade) {
                draggingShade = false;
                root.controller.cancelDrag();
            }
        }
    }

    MouseArea {
        id: playToggle
        visible: root.showMedia && root.backend.mediaCanPlayPause
        x: nowPlaying.x + 2
        y: nowPlaying.y + 2
        width: 28
        height: nowPlaying.height - 4
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.backend.mediaPlayPause()
    }

    WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: event => {
            if (event.pixelDelta.y !== 0) {
                root.controller.scrollBy(event.inverted ? -event.pixelDelta.y : event.pixelDelta.y);
            } else if (event.angleDelta.y !== 0) {
                const up = event.inverted ? -event.angleDelta.y : event.angleDelta.y;
                root.controller.wheelNotch(up > 0);
            }
        }
    }
}
