/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import org.kernora.m3

Item {
    id: sheet

    property var wallpaperColours: []
    property var colours: []
    property var custom: null
    property int customHue: -1
    property string colour
    property string source
    property bool dark: false
    property bool freeform: false
    property real hue: 180
    property bool hueMoved: false
    readonly property int liveHue: Math.round(hue) % 360

    signal pick(string id, string source)
    signal darkPicked(bool on)
    signal customPicked(int hue)

    readonly property var groups: {
        const result = [];
        if (custom) {
            result.push({ kind: "freeform", source: "preset", options: [custom] });
        }
        if (wallpaperColours.length > 0) {
            result.push({ kind: "wallpaper", source: "wallpaper", options: wallpaperColours });
        }
        result.push({ kind: "preset", source: "preset", options: colours });
        return result;
    }
    readonly property var items: {
        const result = [];
        let x = 0;
        for (const group of groups) {
            if (group.options.length === 0) {
                continue;
            }
            if (result.length > 0) {
                result.push({ divider: true, kind: group.kind, x: x, width: 12 });
                x += 14;
            }
            group.options.forEach((entry, i) => {
                result.push({ divider: false, kind: group.kind, source: group.source, entry: entry,
                              first: i === 0, last: i === group.options.length - 1, x: x, width: 54 });
                x += 56;
            });
        }
        return result;
    }
    readonly property real rowWidth: items.length > 0 ? items[items.length - 1].x + items[items.length - 1].width : 0
    readonly property int selectedIndex: items.findIndex(item => !item.divider && item.entry.id === colour && item.source === source)

    onItemsChanged: Qt.callLater(focusSelected)

    function scrollRange(to: real): real {
        return Math.max(0, Math.min(list.contentWidth - list.width, to));
    }

    function focusSelected(): void {
        scrollMotion.stop();
        list.contentX = scrollRange(selectedIndex >= 0 ? items[selectedIndex].x : 0);
    }

    function centre(index: int): void {
        const target = scrollRange(20 + items[index].x + items[index].width / 2 - list.width / 2);
        const distance = Math.abs(target - list.contentX);
        if (distance < 1) {
            return;
        }
        scrollMotion.to = target;
        scrollMotion.duration = Math.min(2000, Math.round((distance / list.width + 1) * 300));
        scrollMotion.restart();
    }

    NumberAnimation {
        id: scrollMotion
        target: list
        property: "contentX"
        easing.type: Easing.OutQuint
    }
    readonly property int firstVisible: {
        for (let i = 0; i < items.length; ++i) {
            if (items[i].x + items[i].width + 2 > list.contentX) {
                return i;
            }
        }
        return 0;
    }
    readonly property string title: {
        const kind = items.length > 0 ? items[firstVisible].kind : "wallpaper";
        return kind === "freeform" ? i18n("Your colors") : kind === "preset" ? i18n("Other colors") : i18n("Your wallpaper colors");
    }
    property string shownTitle: ""
    property string oldTitle: ""
    property bool ready: false

    onTitleChanged: {
        if (!ready) {
            shownTitle = title;
            return;
        }
        oldTitle = shownTitle;
        shownTitle = title;
        titleSwap.restart();
    }

    Component.onCompleted: {
        shownTitle = title;
        ready = true;
    }

    property int bounceIndex: -1
    property real bounceTime: 0.301
    readonly property real bounceValue: {
        const omega = Math.sqrt(1500);
        if (bounceTime >= 0.301) {
            return 0;
        }
        if (bounceTime < 0.1505) {
            return 5 * (1 - (1 + omega * bounceTime) * Math.exp(-omega * bounceTime));
        }
        const t = bounceTime - 0.1505;
        return 5 * (1 + omega * t) * Math.exp(-omega * t);
    }

    function bounceOf(index: int): real {
        return index === bounceIndex ? bounceValue : 0;
    }

    function bounce(index: int): void {
        bounceIndex = index;
        bounceMotion.restart();
    }

    NumberAnimation {
        id: bounceMotion
        target: sheet
        property: "bounceTime"
        from: 0
        to: 0.301
        duration: 301
    }

    property real switchTime: 1
    property real fromHeight: 0
    readonly property real ease: switchTime >= 1 ? 1 : 1 - (1 + 6.64 * switchTime) * Math.exp(-6.64 * switchTime)
    readonly property real targetHeight: freeform ? freeformScreen.implicitHeight : landing.implicitHeight

    implicitHeight: switchTime >= 1 ? targetHeight : fromHeight + (targetHeight - fromHeight) * ease
    clip: switchTime < 1

    function show(open: bool): void {
        fromHeight = implicitHeight;
        freeform = open;
        switchMotion.restart();
    }

    function openFreeform(): void {
        hue = customHue >= 0 ? customHue : 180;
        hueMoved = false;
        show(true);
    }

    function cancelFreeform(): void {
        show(false);
    }

    function confirmFreeform(): void {
        if (hueMoved || customHue < 0) {
            customPicked(liveHue);
        }
        show(false);
    }

    function reset(): void {
        switchMotion.stop();
        freeform = false;
        switchTime = 1;
        Qt.callLater(focusSelected);
    }

    NumberAnimation {
        id: switchMotion
        target: sheet
        property: "switchTime"
        from: 0
        to: 1
        duration: 332
    }

    Item {
        id: landing
        width: sheet.width
        implicitHeight: 194
        height: implicitHeight
        opacity: sheet.freeform ? 1 - sheet.ease : sheet.ease
        visible: opacity > 0
        enabled: !sheet.freeform

        Rectangle {
            anchors.fill: parent
            radius: 28
            color: M3.surfaceBright
        }

        Item {
            x: 20
            y: 16
            width: parent.width - 40
            height: 32

            MText {
                id: oldTitleText
                anchors.left: parent.left
                anchors.right: paletteButton.left
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                role: "titleMedium"
                font.pixelSize: 16
                font.weight: 500
                color: M3.surfaceContent
                elide: Text.ElideRight
                opacity: 0
                text: sheet.oldTitle
            }
            MText {
                id: titleText
                anchors.left: parent.left
                anchors.right: paletteButton.left
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                role: "titleMedium"
                font.pixelSize: 16
                font.weight: 500
                color: M3.surfaceContent
                elide: Text.ElideRight
                text: sheet.shownTitle
            }

            Rectangle {
                id: paletteButton
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: 32
                height: 32
                radius: 16
                color: M3.surfaceDim
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: i18n("Select a color")
                Accessible.onPressAction: sheet.openFreeform()
                Keys.onSpacePressed: sheet.openFreeform()
                Keys.onReturnPressed: sheet.openFreeform()

                Shape {
                    anchors.centerIn: parent
                    width: 20
                    height: 20
                    preferredRendererType: Shape.CurveRenderer

                    ShapePath {
                        fillColor: M3.surfaceContent
                        strokeColor: "transparent"
                        scale: Qt.size(20 / 960, 20 / 960)
                        PathSvg {
                            path: "M480,880Q398,880 325,848.5Q252,817 197.5,762.5Q143,708 111.5,635Q80,562 80,480Q80,397 112.5,324Q145,251 200.5,197Q256,143 330,111.5Q404,80 488,80Q568,80 639,107.5Q710,135 763.5,183.5Q817,232 848.5,298.5Q880,365 880,442Q880,557 810,618.5Q740,680 640,680L566,680Q557,680 553.5,685Q550,690 550,696Q550,708 565,730.5Q580,753 580,782Q580,832 552.5,856Q525,880 480,880ZM260,520Q286,520 303,503Q320,486 320,460Q320,434 303,417Q286,400 260,400Q234,400 217,417Q200,434 200,460Q200,486 217,503Q234,520 260,520ZM380,360Q406,360 423,343Q440,326 440,300Q440,274 423,257Q406,240 380,240Q354,240 337,257Q320,274 320,300Q320,326 337,343Q354,360 380,360ZM580,360Q606,360 623,343Q640,326 640,300Q640,274 623,257Q606,240 580,240Q554,240 537,257Q520,274 520,300Q520,326 537,343Q554,360 580,360ZM700,520Q726,520 743,503Q760,486 760,460Q760,434 743,417Q726,400 700,400Q674,400 657,417Q640,434 640,460Q640,486 657,503Q674,520 700,520Z"
                        }
                    }
                }
                MStateLayer {
                    radius: 16
                    color: M3.surfaceContent
                    hovered: paletteMouse.containsMouse
                    pressed: paletteMouse.pressed
                    focused: paletteButton.activeFocus
                }
                MouseArea {
                    id: paletteMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: sheet.openFreeform()
                }
            }
        }

        Flickable {
            id: list
            y: 56
            width: parent.width
            height: 54
            contentWidth: sheet.rowWidth + 40
            contentHeight: height
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            onMovementStarted: scrollMotion.stop()

            Item {
                x: 20
                width: sheet.rowWidth
                height: 54

                Repeater {
                    model: sheet.items

                    delegate: Item {
                        id: cell
                        required property var modelData
                        required property int index
                        x: modelData.x
                        width: modelData.width
                        height: 54

                        Rectangle {
                            visible: cell.modelData.divider
                            x: 5
                            anchors.verticalCenter: parent.verticalCenter
                            width: 2
                            height: 28
                            radius: 1
                            color: M3.surfaceVariantContent
                        }

                        Loader {
                            anchors.fill: parent
                            active: !cell.modelData.divider
                            sourceComponent: SeedOption {
                                readonly property var entry: cell.modelData.entry
                                name: cell.modelData.kind === "freeform" ? i18n("Your color") : String(entry.name || "")
                                colours: sheet.dark ? entry.previewDark || [] : entry.previewLight || []
                                selected: sheet.colour === entry.id && sheet.source === cell.modelData.source
                                growStart: cell.modelData.first ? 0 : sheet.bounceOf(cell.index) - sheet.bounceOf(cell.index - 1)
                                growEnd: cell.modelData.last ? 0 : sheet.bounceOf(cell.index) - sheet.bounceOf(cell.index + 1)
                                onClicked: {
                                    if (!selected) {
                                        sheet.pick(entry.id, cell.modelData.source);
                                        sheet.bounce(cell.index);
                                        sheet.centre(cell.index);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        Item {
            x: 20
            y: 126
            width: parent.width - 40
            height: 48

            MText {
                id: darkLabel
                anchors.left: parent.left
                anchors.right: darkSwitch.left
                anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                role: "titleMedium"
                font.pixelSize: 16
                font.weight: 500
                color: M3.surfaceContent
                text: i18n("Dark theme")
            }
            MSwitch {
                id: darkSwitch
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: darkLabel.text
                checked: sheet.dark
                onToggled: sheet.darkPicked(checked)
            }
            MouseArea {
                anchors.left: parent.left
                anchors.right: darkSwitch.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                cursorShape: Qt.PointingHandCursor
                onClicked: darkSwitch.toggle()
            }
        }
    }

    ParallelAnimation {
        id: titleSwap
        NumberAnimation {
            target: oldTitleText
            property: "opacity"
            from: 1
            to: 0
            duration: 200
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
        }
        SequentialAnimation {
            PropertyAction {
                target: titleText
                property: "opacity"
                value: 0
            }
            PauseAnimation {
                duration: 200
            }
            NumberAnimation {
                target: titleText
                property: "opacity"
                to: 1
                duration: 200
                easing.type: Easing.BezierSpline
                easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
            }
        }
    }

    component DrillButton: Rectangle {
        id: drill
        property string icon
        property color content
        property string name
        signal activated()

        width: 72
        height: 56
        radius: 28
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: name
        Accessible.onPressAction: activated()
        Keys.onSpacePressed: activated()
        Keys.onReturnPressed: activated()

        MIcon {
            anchors.centerIn: parent
            size: 24
            source: drill.icon
            color: drill.content
        }
        MStateLayer {
            radius: 28
            color: drill.content
            hovered: drillMouse.containsMouse
            pressed: drillMouse.pressed
            focused: drill.activeFocus
            pressPoint: Qt.point(drillMouse.mouseX, drillMouse.mouseY)
        }
        MouseArea {
            id: drillMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: drill.activated()
        }
    }

    Item {
        id: freeformScreen
        width: sheet.width
        implicitHeight: 176
        height: implicitHeight
        opacity: sheet.freeform ? sheet.ease : 1 - sheet.ease
        visible: opacity > 0
        enabled: sheet.freeform

        Rectangle {
            width: parent.width
            height: 112
            radius: 28
            color: M3.surfaceBright

            MText {
                x: 20
                y: 20
                width: parent.width - 40
                height: 24
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                role: "titleMedium"
                font.pixelSize: 16
                font.weight: 500
                color: M3.surfaceContent
                elide: Text.ElideRight
                text: i18n("Select a color")
            }

            HueSlider {
                x: 20
                y: 44
                width: parent.width - 40
                height: 48
                name: i18n("Select a color")
                value: sheet.hue
                onMoved: to => {
                    sheet.hue = to;
                    sheet.hueMoved = true;
                }
            }
        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 120
            spacing: 8

            DrillButton {
                color: M3.secondaryContainer
                content: M3.secondaryContainerContent
                icon: "window-close"
                name: i18n("Undo theme style change")
                onActivated: sheet.cancelFreeform()
            }
            DrillButton {
                color: M3.primary
                content: M3.primaryContent
                icon: "checkmark"
                name: i18n("Apply theme style change")
                onActivated: sheet.confirmFreeform()
            }
        }
    }
}
