/*
    SPDX-FileCopyrightText: 2024-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQml.Models
import org.kde.plasma.private.volume as PA
import org.kernora.bartint
import "m3"
import "SoundKinds.js" as SoundKinds

FocusScope {
    id: host

    required property QtObject backend
    property real columnX: 0
    property real columnWidth: 412

    property bool open: false
    property real dim: 0
    property real presence: 0
    readonly property bool shown: open || dim > 0 || presence > 0

    signal outputRequested(Item source)

    visible: shown

    DialogFocusTrap {
        scope: host.open ? host : null
    }

    function show(): void {
        if (open) {
            return;
        }
        open = true;
        leaving.stop();
        if (M3.motionScale <= 0) {
            dim = 1;
            presence = 1;
        } else {
            entering.restart();
        }
        host.forceActiveFocus();
    }

    function hide(): void {
        if (!open) {
            return;
        }
        open = false;
        entering.stop();
        if (M3.motionScale <= 0) {
            dim = 0;
            presence = 0;
        } else {
            leaving.restart();
        }
    }

    component Dim: NumberAnimation {
        target: host
        property: "dim"
        duration: Math.round(95 * M3.motionScale)
    }
    component Slide: NumberAnimation {
        target: host
        property: "presence"
        duration: Math.round(150 * M3.motionScale)
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
    }

    ParallelAnimation {
        id: entering
        Dim {
            to: 1
        }
        Slide {
            to: 1
        }
    }
    ParallelAnimation {
        id: leaving
        Dim {
            to: 0
        }
        Slide {
            to: 0
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: 0.6 * host.dim
    }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onClicked: host.hide()
        onWheel: wheel => wheel.accepted = true
    }

    Instantiator {
        model: PA.StreamRestoreModel {}
        delegate: QtObject {
            required property var model
            readonly property string name: model.Name
            readonly property bool muted: model.Muted === true
            readonly property real volume: model.Volume || 0

            function assign(value: real): void {
                if (model.Muted && value > 0) {
                    model.Muted = false;
                }
                model.Volume = Math.round(value);
            }
        }
        onObjectAdded: (index, object) => {
            if (object.name === "sink-input-by-media-role:event") {
                host.notices = object;
            }
        }
        onObjectRemoved: (index, object) => {
            if (host.notices === object) {
                host.notices = null;
            }
        }
    }
    property QtObject notices: null
    readonly property var microphone: PA.PreferredDevice.source
    readonly property bool microphoneReady: !!microphone && microphone.name !== "auto_null"

    component Row: Item {
        id: row

        property string label
        property string glyph
        property bool muted: false
        property alias value: slider.value

        signal moved(real value)

        width: parent ? parent.width : 0
        height: caption.height + 64

        MText {
            id: caption
            y: 3
            width: parent.width
            role: "titleMedium"
            lineHeight: Math.round(M3.sp(20))
            color: M3.surfaceContent
            text: row.label
        }
        MSlider {
            id: slider
            y: caption.height + 8
            width: parent.width
            height: 52
            trackHeight: 40
            handleHeight: 52
            trackColor: M3.surfaceContainerHigh
            iconAtEnd: true
            endIconSize: 24
            endIconInk: M3.primary
            endIconActiveInk: M3.surfaceContainerHigh
            endDot: false
            bubbleEnabled: false
            to: PA.PulseAudio.NormalVolume
            stepSize: to / 100
            icon: row.muted || shownValue < stepSize / 2 ? "kernora-platform-volume-off" : row.glyph
            text: row.label
            onMoved: value => row.moved(value)
        }
    }

    Rectangle {
        id: plate
        x: host.columnX
        y: parent.height - height + 0.2 * parent.height * (1 - host.presence)
        width: host.columnWidth
        height: Math.min(parent.height - 64, 24 + flick.contentHeight + 24 + bar.height + 20 + 24)
        topLeftRadius: 28
        topRightRadius: 28
        color: MShade.sheet
        opacity: host.presence

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
        }

        Flickable {
            id: flick
            y: 24
            width: parent.width
            height: bar.y - 24 - y
            contentWidth: width
            contentHeight: list.height + 20
            clip: contentHeight > height + 0.5
            interactive: contentHeight > height + 0.5
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: list
                x: 24
                width: flick.width - 48

                Item {
                    id: output
                    readonly property real shapeRadius: 12
                    readonly property color shapeColor: "transparent"

                    width: parent.width
                    height: Math.max(56, texts.height)
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: target.text
                    Accessible.description: caption.text
                    Accessible.onPressAction: host.outputRequested(output)
                    Keys.onSpacePressed: host.outputRequested(output)
                    Keys.onReturnPressed: host.outputRequested(output)

                    MStateLayer {
                        radius: 12
                        color: M3.surfaceContent
                        hovered: area.containsMouse
                        pressed: area.pressed
                        focused: output.activeFocus
                        pressPoint: Qt.point(area.mouseX, area.mouseY)
                    }
                    Item {
                        id: texts
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 56
                        height: caption.height + 4 + target.height

                        MText {
                            id: caption
                            y: 1
                            width: parent.width
                            role: "labelMedium"
                            lineHeight: Math.round(M3.sp(15))
                            color: M3.surfaceContent
                            maximumLineCount: 1
                            text: host.backend.mediaPlaying && host.backend.mediaIdentity.length > 0
                                  ? i18nc("app name; followed by the output device", "Playing %1 on", host.backend.mediaIdentity)
                                  : i18nc("followed by the output device", "Media will play on")
                        }
                        MText {
                            id: target
                            y: caption.height + 4
                            width: parent.width
                            role: "titleMedium"
                            lineHeight: Math.round(M3.sp(20))
                            color: M3.surfaceContent
                            maximumLineCount: 1
                            text: host.backend.outputName
                        }
                    }
                    Rectangle {
                        readonly property bool live: host.backend.mediaPlaying
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: 56
                        height: 56
                        radius: 16
                        color: live ? M3.primary : "transparent"

                        MIcon {
                            anchors.centerIn: parent
                            size: 24
                            source: SoundKinds.icons[host.backend.outputKind] || "kernora-platform-speaker"
                            color: parent.live ? M3.primaryContent : M3.primary
                        }
                    }
                    MouseArea {
                        id: area
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: host.outputRequested(output)
                    }
                }
                Item {
                    width: 1
                    height: 16
                }
                Row {
                    visible: host.backend.soundAvailable
                    label: i18nc("volume of music and videos", "Media")
                    glyph: "kernora-platform-music"
                    muted: host.backend.soundMuted
                    value: muted ? 0 : host.backend.volume
                    onMoved: value => host.backend.setVolume(value)
                }
                Row {
                    visible: host.notices !== null
                    label: i18nc("volume of notification sounds", "Notification")
                    glyph: "kernora-platform-bell"
                    muted: host.notices !== null && host.notices.muted
                    value: host.notices === null || muted ? 0 : host.notices.volume
                    onMoved: value => host.notices.assign(value)
                }
                Row {
                    visible: host.microphoneReady
                    label: i18nc("microphone level", "Microphone")
                    glyph: "audio-input-microphone"
                    muted: host.microphoneReady && host.microphone.muted
                    value: !host.microphoneReady || muted ? 0 : host.microphone.volume
                    onMoved: value => {
                        if (host.microphone.muted && value > 0) {
                            host.microphone.muted = false;
                        }
                        host.microphone.volume = Math.round(value);
                    }
                }
            }
        }

        Item {
            id: bar
            x: 24
            y: plate.height - 44 - height
            width: parent.width - 48
            height: Math.max(48, done.height)

            DialogButton {
                role: "labelLarge"
                compose: true
                text: i18n("Settings")
                onClicked: {
                    host.backend.openSettings("sound");
                    host.hide();
                }
            }
            DialogButton {
                id: done
                anchors.right: parent.right
                filled: true
                role: "labelLarge"
                compose: true
                text: i18n("Done")
                onClicked: host.hide()
            }
        }
    }
}
