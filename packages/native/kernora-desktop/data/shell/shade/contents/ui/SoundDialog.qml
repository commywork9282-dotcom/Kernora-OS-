/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import org.kde.plasma.private.volume as PA
import org.kernora.bartint
import "m3"
import "SoundKinds.js" as SoundKinds

FocusScope {
    id: page

    required property QtObject backend
    property real limit: 800
    property Component cover: null
    readonly property color plateColor: M3.surfaceContainer
    readonly property real plateRadius: 20

    signal dismissed()
    signal requestClose()

    readonly property real head: (backend.mediaActive ? 104 : 32) + connect.height + 8
    readonly property real foot: 4 + done.height + 18
    readonly property bool inputChoice: sourceRows.count > 1
    readonly property real listHeight: Math.min(355, list.implicitHeight + 8, Math.max(64, limit - head - foot))

    implicitHeight: head + listHeight + foot
    height: implicitHeight

    function back(): bool {
        return false;
    }

    function title(device: var, rows: Repeater): string {
        const kind = SoundKinds.kind(device);
        if (kind === "wired") {
            return i18n("Wired headphones");
        }
        if (kind === "computer") {
            let found = 0;
            for (let i = 0; i < rows.count; ++i) {
                if (SoundKinds.kind(rows.itemAt(i)?.model.PulseObject) === "computer") {
                    ++found;
                }
            }
            if (found < 2) {
                return i18n("This computer");
            }
        }
        return device.description || device.name || "";
    }

    function choose(device: var): void {
        if (!device.Default) {
            ShadeState.muffle();
            device.PulseObject.default = true;
        }
    }

    component Devices: PA.PulseObjectFilterModel {
        sortRoleName: "SortByDefault"
        sortOrder: Qt.DescendingOrder
        dynamicSortFilter: false
        filterOutInactiveDevices: true
    }

    Devices {
        id: sinks
        sourceModel: PA.SinkModel {}
    }
    Devices {
        id: sources
        sourceModel: PA.SourceModel {}
    }

    component Heading: MText {
        x: 16
        width: parent.width - 32
        height: Math.max(40, implicitHeight)
        role: "labelLargeEmphasized"
        color: M3.primary
        Accessible.role: Accessible.Heading
    }

    component Line: Item {
        id: line

        property string icon
        property string text
        property bool current: false
        property bool plated: false
        readonly property bool iconic: plated || !current
        readonly property color ink: plated ? M3.primaryContent : M3.surfaceContent

        signal chosen()

        x: 16
        width: parent ? parent.width - 32 : 0
        height: Math.max(48, label.implicitHeight) + (current && !plated ? 0 : 8)
        activeFocusOnTab: !current
        Accessible.role: Accessible.RadioButton
        Accessible.name: text
        Accessible.checkable: true
        Accessible.checked: current
        Accessible.onPressAction: chosen()
        Keys.onSpacePressed: chosen()
        Keys.onReturnPressed: chosen()

        Rectangle {
            anchors.fill: parent
            visible: line.plated
            radius: 20
            color: M3.primary
        }
        DialogFocusRing {
            shown: line.activeFocus
            corner: Math.min(24, height / 2)
        }
        MStateLayer {
            visible: !line.current
            radius: Math.min(24, height / 2)
            color: MShade.ripple
            pressedOpacity: 0.167
            hoverOpacity: 0.04
            focusOpacity: 0.12
            stateDuration: 80
            stateLinear: true
            hovered: area.containsMouse
            pressed: area.pressed
            focused: line.activeFocus
            pressPoint: Qt.point(area.mouseX, area.mouseY)
        }
        MIcon {
            x: 12
            anchors.verticalCenter: parent.verticalCenter
            visible: line.iconic
            size: 24
            source: line.icon
            color: line.ink
        }
        MText {
            id: label
            x: line.iconic ? 52 : 0
            width: parent.width - x - (line.iconic ? 12 : 0)
            anchors.verticalCenter: parent.verticalCenter
            role: line.current ? "titleMediumEmphasized" : "titleSmall"
            size: line.current ? Math.round(M3.sp(14)) : 0
            lineHeight: M3.titleSmallLineHeight
            color: line.ink
            text: line.text
        }
        MouseArea {
            id: area
            anchors.fill: parent
            enabled: !line.current
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: line.chosen()
        }
    }

    Row {
        x: 16
        y: 16
        visible: page.backend.mediaActive
        spacing: 16

        Item {
            width: 72
            height: 72

            Rectangle {
                anchors.fill: parent
                radius: 16
                color: M3.surfaceContainerHighest
                visible: !art.visible

                MIcon {
                    anchors.centerIn: parent
                    size: 32
                    source: "kernora-platform-speaker"
                    color: M3.surfaceVariantContent
                }
            }
            Rectangle {
                id: artMask
                anchors.fill: parent
                radius: 16
                visible: false
                layer.enabled: true
            }
            Image {
                id: art
                anchors.fill: parent
                source: page.backend.mediaArtUrl
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                sourceSize.width: 216
                visible: status === Image.Ready
                layer.enabled: visible
                layer.effect: MultiEffect {
                    maskEnabled: true
                    maskSource: artMask
                    maskThresholdMin: 0.5
                    maskSpreadAtMin: 1.0
                }
            }
        }
        Column {
            width: page.width - 120

            MText {
                width: Math.min(implicitWidth, parent.width)
                role: "titleMediumEmphasized"
                text: page.backend.mediaTrack
            }
            MText {
                width: Math.min(implicitWidth, parent.width)
                role: "titleSmall"
                color: M3.surfaceVariantContent
                text: page.backend.mediaArtist
            }
        }
    }

    Item {
        id: connect
        x: 16
        y: page.backend.mediaActive ? 104 : 32
        width: connectRow.width + 20
        height: Math.max(48, connectText.implicitHeight + 28)
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: connectText.text
        Accessible.onPressAction: pair()
        Keys.onSpacePressed: pair()
        Keys.onReturnPressed: pair()

        function pair(): void {
            page.backend.openSettings("bluetooth");
            page.requestClose();
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: parent.height - 16
            radius: 8
            color: "transparent"
            border.width: 1
            border.color: M3.outlineVariant

            MStateLayer {
                radius: 8
                color: M3.surfaceVariantContent
                pressedOpacity: 0.083
                hovered: connectArea.containsMouse
                pressed: connectArea.pressed
                focused: connect.activeFocus
                pressPoint: Qt.point(connectArea.mouseX, connectArea.mouseY)
            }
        }
        Row {
            id: connectRow
            x: 8
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4

            MIcon {
                anchors.verticalCenter: parent.verticalCenter
                size: 18
                source: "kernora-platform-add"
                color: M3.primary
            }
            MText {
                id: connectText
                anchors.verticalCenter: parent.verticalCenter
                role: "labelLarge"
                tracking: 0.2
                color: M3.surfaceVariantContent
                text: i18n("Connect device")
            }
        }
        MouseArea {
            id: connectArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: connect.pair()
        }
    }

    Flickable {
        id: flick
        y: page.head
        width: parent.width
        height: page.listHeight
        contentWidth: width
        contentHeight: list.implicitHeight + 8
        clip: contentHeight > height + 0.5
        interactive: contentHeight > height + 0.5
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: list
            y: 8
            width: flick.width

            Heading {
                visible: page.inputChoice
                text: i18nc("@title:group sound devices", "Output")
            }
            Repeater {
                id: sinkRows
                model: sinks
                delegate: Column {
                    id: output

                    required property var model
                    readonly property bool current: model.Default === true
                    readonly property string glyph: SoundKinds.icons[SoundKinds.kind(model.PulseObject)]

                    width: list.width

                    Line {
                        text: page.title(output.model.PulseObject, sinkRows)
                        icon: output.glyph
                        current: output.current
                        onChosen: page.choose(output.model)
                    }
                    MSlider {
                        id: slider
                        x: 15.5
                        width: parent.width - 31
                        height: 54
                        visible: output.current
                        trackHeight: 32
                        handleHeight: 44
                        gap: 4
                        iconAtEnd: true
                        endIconSize: 20
                        endDot: false
                        bubbleEnabled: false
                        to: PA.PulseAudio.NormalVolume
                        stepSize: to / 100
                        value: output.model.Muted ? 0 : output.model.Volume
                        icon: shownValue < stepSize / 2 ? "kernora-platform-muted" : output.glyph
                        text: i18n("Volume")
                        onMoved: value => {
                            ShadeState.muffle();
                            const device = output.model.PulseObject;
                            if (device.muted && value > 0) {
                                device.muted = false;
                            }
                            device.volume = Math.round(value);
                        }
                    }
                }
            }
            Heading {
                visible: page.inputChoice
                text: i18nc("@title:group sound devices", "Input")
            }
            Repeater {
                id: sourceRows
                model: sources
                delegate: Line {
                    required property var model
                    visible: page.inputChoice
                    text: page.title(model.PulseObject, sourceRows)
                    icon: "kernora-platform-microphone"
                    current: model.Default === true
                    plated: current
                    onChosen: page.choose(model)
                }
            }
        }
    }

    DialogButton {
        id: done
        anchors.right: parent.right
        anchors.rightMargin: 24
        y: page.height - 18 - height
        filled: true
        role: "labelLarge"
        text: i18n("Done")
        onClicked: page.dismissed()
    }
}
