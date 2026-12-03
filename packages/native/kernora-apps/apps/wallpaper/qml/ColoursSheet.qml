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
    property var entry: null
    property string style: "tonal-spot"
    property string tempStyle: ""
    readonly property string shownStyle: tempStyle.length > 0 ? tempStyle : style
    readonly property var styleNames: ["spritz", "tonal-spot", "vibrant", "expressive"]
    property string screen: "landing"
    property string previous: "landing"
    readonly property bool freeform: screen === "freeform"
    property real hue: 180
    property bool hueMoved: false
    readonly property int liveHue: Math.round(hue) % 360

    signal pick(string id, string source)
    signal darkPicked(bool on)
    signal customPicked(int hue)
    signal stylePicked(string style)

    function hasVariants(option: var): bool {
        return !!(option && option.styles && option.styles.vibrant);
    }

    function rolesOf(option: var, style: string): var {
        if (!option || !option.styles) {
            return null;
        }
        const modes = option.styles[style] || option.styles["tonal-spot"];
        return modes ? modes[dark ? "dark" : "light"] || null : null;
    }

    readonly property var scheme: M3.classic ? null : rolesOf(entry, shownStyle)

    function tone(name: string, fallback: color): var {
        return scheme && scheme[name] ? scheme[name] : fallback;
    }

    QtObject {
        id: tint

        readonly property var target: ({
            surfaceBright: sheet.tone("surfaceBright", M3.surfaceBright),
            surfaceDim: sheet.tone("surfaceDim", M3.surfaceDim),
            onSurface: sheet.tone("onSurface", M3.surfaceContent),
            onSurfaceVariant: sheet.tone("onSurfaceVariant", M3.surfaceVariantContent),
            primary: sheet.tone("primary", M3.primary),
            onPrimary: sheet.tone("onPrimary", M3.primaryContent),
            secondaryContainer: sheet.tone("secondaryContainer", M3.secondaryContainer),
            onSecondaryContainer: sheet.tone("onSecondaryContainer", M3.secondaryContainerContent),
            onPrimaryFixedVariant: sheet.tone("onPrimaryFixedVariant", M3.dark ? M3.primaryContainer : M3.primary),
            primaryContainer: sheet.tone("primaryContainer", M3.primaryContainer),
            onPrimaryContainer: sheet.tone("onPrimaryContainer", M3.primaryContainerContent),
            surfaceContainerHighest: sheet.tone("surfaceContainerHighest", M3.surfaceContainerHighest),
            outline: sheet.tone("outline", M3.outline)
        })
        property var from: null
        property var to: null
        property real progress: 1
        readonly property var shown: {
            if (!to) {
                return target;
            }
            const result = {};
            for (const name in to) {
                result[name] = progress >= 1 ? to[name] : mix(from[name] ?? to[name], to[name], progress);
            }
            return result;
        }

        readonly property color surfaceBright: shown.surfaceBright
        readonly property color surfaceDim: shown.surfaceDim
        readonly property color surfaceContent: shown.onSurface
        readonly property color surfaceVariantContent: shown.onSurfaceVariant
        readonly property color primary: shown.primary
        readonly property color primaryContent: shown.onPrimary
        readonly property color secondaryContainer: shown.secondaryContainer
        readonly property color secondaryContainerContent: shown.onSecondaryContainer
        readonly property color primaryFixedVariantContent: shown.onPrimaryFixedVariant

        function linear(value: real): real {
            return value <= 0.04045 ? value / 12.92 : Math.pow((value + 0.055) / 1.055, 2.4);
        }

        function encode(value: real): real {
            const out = value <= 0.0031308 ? value * 12.92 : 1.055 * Math.pow(value, 1 / 2.4) - 0.055;
            return Math.max(0, Math.min(1, out));
        }

        function oklab(value: var): var {
            const c = Qt.tint(value, "transparent");
            const r = linear(c.r);
            const g = linear(c.g);
            const b = linear(c.b);
            const l = Math.cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
            const m = Math.cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
            const s = Math.cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
            return [0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
                    1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
                    0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s,
                    c.a];
        }

        function mix(start: var, end: var, t: real): var {
            const a = oklab(start);
            const b = oklab(end);
            const at = i => a[i] + (b[i] - a[i]) * t;
            const l = Math.pow(at(0) + 0.3963377774 * at(1) + 0.2158037573 * at(2), 3);
            const m = Math.pow(at(0) - 0.1055613458 * at(1) - 0.0638541728 * at(2), 3);
            const s = Math.pow(at(0) - 0.0894841775 * at(1) - 1.2914855480 * at(2), 3);
            return Qt.rgba(encode(4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s),
                           encode(-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s),
                           encode(-0.0041960863 * l - 0.5003581225 * m + 1.5129983863 * s),
                           at(3));
        }

        onTargetChanged: {
            if (!to) {
                return;
            }
            from = shown;
            progress = 0;
            to = target;
            tintMotion.restart();
        }
        Component.onCompleted: to = target
    }

    NumberAnimation {
        id: tintMotion
        target: tint
        property: "progress"
        from: 0
        to: 1
        duration: 500
    }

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
    readonly property real targetHeight: screen === "freeform" ? freeformScreen.implicitHeight
                                       : screen === "variant" ? variantScreen.implicitHeight : landing.implicitHeight

    implicitHeight: switchTime >= 1 ? targetHeight : fromHeight + (targetHeight - fromHeight) * ease
    clip: switchTime < 1

    function shown(name: string): real {
        return screen === name ? ease : previous === name ? 1 - ease : 0;
    }

    function go(next: string): void {
        if (next === screen) {
            return;
        }
        fromHeight = implicitHeight;
        previous = screen;
        screen = next;
        switchMotion.restart();
    }

    function openFreeform(): void {
        hue = customHue >= 0 ? customHue : 180;
        hueMoved = false;
        go("freeform");
    }

    function cancelFreeform(): void {
        go("landing");
    }

    function confirmFreeform(): void {
        if (hueMoved || customHue < 0) {
            customPicked(liveHue);
        }
        go("landing");
    }

    function openVariants(): void {
        tempStyle = "";
        go("variant");
    }

    function cancelVariant(): void {
        tempStyle = "";
        go("landing");
    }

    function confirmVariant(): void {
        const picked = tempStyle;
        tempStyle = "";
        if (picked.length > 0) {
            stylePicked(picked);
        }
        go("landing");
    }

    function back(): void {
        if (screen === "variant") {
            cancelVariant();
        } else if (screen === "freeform") {
            cancelFreeform();
        }
    }

    function reset(): void {
        switchMotion.stop();
        screen = "landing";
        previous = "landing";
        tempStyle = "";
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
        opacity: sheet.shown("landing")
        visible: opacity > 0
        enabled: sheet.screen === "landing"

        Rectangle {
            anchors.fill: parent
            radius: 28
            color: tint.surfaceBright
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
                color: tint.surfaceContent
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
                color: tint.surfaceContent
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
                color: tint.surfaceDim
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
                        fillColor: tint.surfaceContent
                        strokeColor: "transparent"
                        scale: Qt.size(20 / 960, 20 / 960)
                        PathSvg {
                            path: "M480,880Q398,880 325,848.5Q252,817 197.5,762.5Q143,708 111.5,635Q80,562 80,480Q80,397 112.5,324Q145,251 200.5,197Q256,143 330,111.5Q404,80 488,80Q568,80 639,107.5Q710,135 763.5,183.5Q817,232 848.5,298.5Q880,365 880,442Q880,557 810,618.5Q740,680 640,680L566,680Q557,680 553.5,685Q550,690 550,696Q550,708 565,730.5Q580,753 580,782Q580,832 552.5,856Q525,880 480,880ZM260,520Q286,520 303,503Q320,486 320,460Q320,434 303,417Q286,400 260,400Q234,400 217,417Q200,434 200,460Q200,486 217,503Q234,520 260,520ZM380,360Q406,360 423,343Q440,326 440,300Q440,274 423,257Q406,240 380,240Q354,240 337,257Q320,274 320,300Q320,326 337,343Q354,360 380,360ZM580,360Q606,360 623,343Q640,326 640,300Q640,274 623,257Q606,240 580,240Q554,240 537,257Q520,274 520,300Q520,326 537,343Q554,360 580,360ZM700,520Q726,520 743,503Q760,486 760,460Q760,434 743,417Q726,400 700,400Q674,400 657,417Q640,434 640,460Q640,486 657,503Q674,520 700,520Z"
                        }
                    }
                }
                MStateLayer {
                    radius: 16
                    color: tint.surfaceContent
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
            y: 48
            width: parent.width
            height: 62
            contentWidth: sheet.rowWidth + 40
            contentHeight: height
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            onMovementStarted: scrollMotion.stop()

            Item {
                x: 20
                y: 8
                width: sheet.rowWidth
                height: 54

                Repeater {
                    model: sheet.items

                    delegate: Item {
                        id: cell
                        required property var modelData
                        required property int index
                        x: modelData.x
                        z: !modelData.divider && sheet.colour === modelData.entry.id && sheet.source === modelData.source ? 1 : 0
                        width: modelData.width
                        height: 54

                        Rectangle {
                            visible: cell.modelData.divider
                            x: 5
                            anchors.verticalCenter: parent.verticalCenter
                            width: 2
                            height: 28
                            radius: 1
                            color: tint.surfaceVariantContent
                        }

                        Loader {
                            anchors.fill: parent
                            active: !cell.modelData.divider
                            sourceComponent: SeedOption {
                                readonly property var entry: cell.modelData.entry
                                name: cell.modelData.kind === "freeform" ? i18n("Your color") : String(entry.name || "")
                                colours: sheet.dark ? entry.previewDark || [] : entry.previewLight || []
                                selected: sheet.colour === entry.id && sheet.source === cell.modelData.source
                                editable: selected && sheet.hasVariants(entry)
                                ring: tint.primary
                                badgeEdge: tint.surfaceBright
                                badge: tint.primaryFixedVariantContent
                                growStart: cell.modelData.first ? 0 : sheet.bounceOf(cell.index) - sheet.bounceOf(cell.index - 1)
                                growEnd: cell.modelData.last ? 0 : sheet.bounceOf(cell.index) - sheet.bounceOf(cell.index + 1)
                                onClicked: {
                                    if (editable) {
                                        sheet.openVariants();
                                    } else if (!selected) {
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
                color: tint.surfaceContent
                text: i18n("Dark theme")
            }
            MSwitch {
                id: darkSwitch
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                scheme: M3.classic ? null : tint.shown
                text: darkLabel.text
                checked: sheet.dark
                onToggled: {
                    sheet.darkPicked(checked);
                    checked = Qt.binding(() => sheet.dark);
                }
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

        Shape {
            anchors.centerIn: parent
            width: 24
            height: 24
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                fillColor: drill.content
                strokeColor: "transparent"
                PathSvg {
                    path: drill.icon === "check" ? "M9,16.17L4.83,12l-1.42,1.41L9,19 21,7l-1.41,-1.41L9,16.17z"
                                                 : "M6.225,18.825L5.175,17.775L10.95,12L5.175,6.225L6.225,5.175L12,10.95L17.775,5.175L18.825,6.225L13.05,12L18.825,17.775L17.775,18.825L12,13.05L6.225,18.825Z"
                }
            }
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
        opacity: sheet.shown("freeform")
        visible: opacity > 0
        enabled: sheet.screen === "freeform"

        Rectangle {
            width: parent.width
            height: 112
            radius: 28
            color: tint.surfaceBright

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
                color: tint.surfaceContent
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
                color: tint.secondaryContainer
                content: tint.secondaryContainerContent
                icon: "close"
                name: i18n("Undo theme style change")
                onActivated: sheet.cancelFreeform()
            }
            DrillButton {
                color: tint.primary
                content: tint.primaryContent
                icon: "check"
                name: i18n("Apply theme style change")
                onActivated: sheet.confirmFreeform()
            }
        }
    }

    Item {
        id: variantScreen
        width: sheet.width
        implicitHeight: 191
        height: implicitHeight
        opacity: sheet.shown("variant")
        visible: opacity > 0
        enabled: sheet.screen === "variant"

        readonly property int labelPixels: {
            const base = M3.labelSmall.pixelSize;
            const widest = Math.max(1, ...sheet.styleNames.map(name => labelMetrics.advanceWidth(variantScreen.label(name))));
            return Math.min(base, Math.max(11, Math.floor(base * 68 / widest)));
        }

        function label(style) {
            return style === "spritz" ? i18nc("colour style", "Neutral")
                 : style === "tonal-spot" ? i18nc("colour style", "Soft")
                 : style === "vibrant" ? i18nc("colour style", "Bright")
                 : i18nc("colour style", "Bold");
        }

        FontMetrics {
            id: labelMetrics
            font.family: M3.labelSmall.family
            font.pixelSize: M3.labelSmall.pixelSize
            font.letterSpacing: M3.labelSmall.letterSpacing
            font.weight: 600
        }

        Rectangle {
            x: Math.round((parent.width - width) / 2)
            width: 318
            height: 127
            radius: 28
            color: tint.surfaceBright

            Row {
                x: 20
                y: 20
                spacing: 2

                Repeater {
                    model: sheet.styleNames

                    delegate: Item {
                        id: variant
                        required property string modelData
                        required property int index
                        readonly property bool chosen: sheet.shownStyle === modelData
                        readonly property var roles: sheet.rolesOf(sheet.entry, modelData)
                        readonly property string label: variantScreen.label(modelData)
                        width: 68
                        height: 87

                        SeedOption {
                            width: 68
                            height: 68
                            name: variant.label
                            selected: variant.chosen
                            ring: tint.primary
                            swatch: variant.roles ? {
                                background: variant.modelData === "spritz" ? variant.roles.secondaryFixed : variant.roles.tertiaryFixed,
                                middle: variant.roles.secondaryFixed,
                                top: variant.roles.primaryFixed
                            } : null
                            growStart: variant.index === 0 ? 0 : sheet.bounceOf(1000 + variant.index) - sheet.bounceOf(999 + variant.index)
                            growEnd: variant.index === sheet.styleNames.length - 1 ? 0
                                     : sheet.bounceOf(1000 + variant.index) - sheet.bounceOf(1001 + variant.index)
                            onClicked: {
                                sheet.tempStyle = variant.modelData;
                                sheet.bounce(1000 + variant.index);
                            }
                        }

                        MText {
                            y: 71
                            width: 68
                            height: 16
                            horizontalAlignment: Text.AlignHCenter
                            role: "labelSmall"
                            elide: Text.ElideNone
                            font.pixelSize: variantScreen.labelPixels
                            font.weight: variant.chosen ? 600 : 500
                            color: tint.surfaceContent
                            opacity: variant.chosen ? 1 : 0.25
                            text: variant.label

                            Behavior on opacity {
                                NumberAnimation {
                                    duration: 150
                                    easing.type: Easing.OutCubic
                                }
                            }
                        }
                    }
                }
            }
        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 135
            spacing: 8

            DrillButton {
                color: tint.secondaryContainer
                content: tint.secondaryContainerContent
                icon: "close"
                name: i18n("Undo theme style change")
                onActivated: sheet.cancelVariant()
            }
            DrillButton {
                color: tint.primary
                content: tint.primaryContent
                icon: "check"
                name: i18n("Apply theme style change")
                onActivated: sheet.confirmVariant()
            }
        }
    }
}
