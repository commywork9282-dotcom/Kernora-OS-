/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import org.kde.plasma.plasma5support as P5Support
import org.kernora.bartint
import "m3"

Item {
    id: root

    required property QtObject backend
    required property QtObject controller
    property string screenName: ""
    property bool frosted: false
    property real dim: 0
    readonly property string detail: dialog.open ? dialog.name : ""
    readonly property bool floating: dialog.floating
    property bool editing: false
    property string versionText: ""
    property string feedback: ""

    readonly property real progress: Math.max(0, Math.min(1, controller.progress))
    readonly property real expansion: Math.max(0, Math.min(1, controller.expansion))
    readonly property real folded: expansion * (1 - progress)
    readonly property real late: span(progress, 0.58, 1)
    readonly property real sag: controller.sag
    readonly property real tileSag: Math.max(0, sag) * 0.5 * (1 - expansion)
    readonly property real climb: scroller.climb
    readonly property bool moving: progress < 1 || expansion > 0 || sag !== 0 || climb > 0
    readonly property real leaving: 1 - Math.min(1, editMorph.value / 0.5)
    readonly property real entering: Math.max(0, (editMorph.value - 0.5) / 0.5)
    readonly property color ink: M3.dark ? "#ffffff" : "#000000"
    readonly property bool mirrored: brightnessSlider.dragging
    readonly property real mirror: Math.max(0, Math.min(1, mirrorMorph.value))

    readonly property real headerHeight: 48 + 72 * expansion
    readonly property real headerFactor: M3.sp(14) / 14
    readonly property real headerRow: Math.max(24, 17.7 * headerFactor)
    readonly property real sliderTop: 120 + 30
    readonly property int sliders: (backend.brightnessAvailable ? 1 : 0) + (backend.soundAvailable ? 1 : 0)
    readonly property real sliderSpace: sliders > 0 ? sliders * 60 - 8 + 30 : 0
    readonly property real quickTop: 48
    readonly property real fullTop: sliderTop + sliderSpace
    readonly property real tilesTop: lerp(quickTop, fullTop, expansion)
    readonly property bool media: backend.mediaActive
    readonly property real mediaHeight: 164
    readonly property bool mediaFits: fullTop + pager.fullHeight + 48 + mediaHeight + 72 <= height
    readonly property real listTop: quickTop + pager.quickHeight + 16 + (media ? mediaHeight + 16 : 0)

    signal requestClose()

    function openDetail(name: string, source: Item): void {
        const pages = {
            internet: internetPage,
            bluetooth: bluetoothPage,
            modes: modesPage,
            audio: soundPage,
            keyboard: keyboardPage,
            font: fontPage,
            apps: appsPage,
            power: powerPage
        };
        if (pages[name]) {
            const afloat = name === "font";
            dialog.show(name, pages[name], source, afloat);
            if (afloat) {
                requestClose();
            }
        }
    }

    function floatSound(source: Item): void {
        dialog.show("audio", soundPage, source, true);
    }

    function dismissDetail(): void {
        dialog.hide();
    }

    function backFromDetail(): void {
        dialog.back();
    }

    function lerp(from: real, to: real, at: real): real {
        return from + (to - from) * at;
    }

    function span(value: real, from: real, to: real): real {
        return Math.max(0, Math.min(1, (value - from) / (to - from)));
    }

    function legacy(x: real): real {
        if (x <= 0 || x >= 1) {
            return x <= 0 ? 0 : 1;
        }
        let low = 0;
        let high = 1;
        for (let step = 0; step < 16; ++step) {
            const t = (low + high) / 2;
            if (t * (1.2 * (1 - t) * (1 - t) + 0.6 * (1 - t) * t + t * t) < x) {
                low = t;
            } else {
                high = t;
            }
        }
        const t = (low + high) / 2;
        return t * t * (3 - 2 * t);
    }

    function snap(value: real): real {
        return Math.round(value * Screen.devicePixelRatio) / Screen.devicePixelRatio;
    }

    function showFeedback(id: string): void {
        feedback = id;
        feedbackTimer.restart();
    }

    function reset(): void {
        if (!dialog.floating) {
            dialog.finish();
        }
        feedbackTimer.stop();
        feedback = "";
        editing = false;
        editMorph.stop();
        editMorph.value = 0;
        pager.goTo(0, false);
        scroller.reset();
    }

    onEditingChanged: {
        editMorph.stop();
        editMorph.to = editing ? 1 : 0;
        editMorph.start();
    }

    NumberAnimation {
        id: editMorph
        property real value: 0
        target: editMorph
        property: "value"
        duration: Math.max(1, Math.round(500 * M3.motionScale))
        easing.type: Easing.Bezier
        easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
    }

    ShadeScroll {
        id: scroller
        controller: root.controller
        list: notificationSlot.guest
        room: root.listTop - root.quickTop
        restHeight: root.height - root.listTop
    }

    MMorph {
        id: mirrorMorph
        active: root.mirrored
        dampingRatio: 1
        response: 2 * Math.PI / Math.sqrt(1500)
    }

    onProgressChanged: {
        if (progress <= 0) {
            reset();
        }
    }

    Binding {
        target: root.controller
        property: "spreadTravel"
        value: Math.max(200, root.height - root.listTop + root.climb)
    }

    P5Support.DataSource {
        engine: "executable"
        connectedSources: [". /etc/os-release; printf '%s\\n' \"$PRETTY_NAME\"; dpkg-query -W -f='${Version}' kernora-desktop"]
        onNewData: (source, data) => {
            const lines = String(data.stdout || "").trim().split("\n");
            root.versionText = lines.length > 1 ? i18nc("system name and build", "%1 (%2)", lines[0], lines[1]) : lines[0];
            disconnectSource(source);
        }
    }

    Timer {
        id: feedbackTimer
        interval: 2000
        onTriggered: root.feedback = ""
    }

    TileSet {
        id: tileSet
        backend: root.backend
        dialogs: true
        onDetailRequested: (name, tile) => root.openDetail(name, tile)
        onCloseRequested: root.requestClose()
    }

    component PullHandler: DragHandler {
        property string mode: ""
        property real skipped: 0
        enabled: !dialog.visible && !root.editing
        target: null
        xAxis.enabled: false
        dragThreshold: 8
        grabPermissions: PointerHandler.CanTakeOverFromItems
            | PointerHandler.CanTakeOverFromHandlersOfDifferentType
            | PointerHandler.ApprovesTakeOverByAnything
        onActiveChanged: {
            if (active) {
                const down = centroid.position.y > centroid.pressPosition.y;
                skipped = down ? dragThreshold : -dragThreshold;
                mode = down === root.controller.expanding ? (down ? "pull" : "shade") : "spread";
                if (mode === "pull") {
                    root.controller.beginPull();
                } else if (mode === "spread") {
                    root.controller.beginSpread();
                } else if (mode === "shade") {
                    root.controller.beginDrag();
                }
                return;
            }
            if (mode === "pull") {
                root.controller.endPull(root.controller.fingerSpeed());
            } else if (mode === "spread") {
                root.controller.endSpread(root.controller.fingerSpeed());
            } else if (mode === "shade") {
                root.controller.endDrag(root.controller.fingerSpeed());
            }
            mode = "";
        }
        onTranslationChanged: {
            if (!active) {
                return;
            }
            const moved = translation.y - skipped;
            if (mode === "pull") {
                root.controller.pullTo(Math.max(0, moved));
            } else if (mode === "spread") {
                root.controller.spreadTo(moved);
            } else if (mode === "shade") {
                root.controller.dragTo(-moved);
            }
        }
    }

    component NotchHandler: WheelHandler {
        property real turned: 0
        property double lastAt: 0
        enabled: !root.editing
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onActiveChanged: {
            if (!active) {
                grip.settlePad();
            }
        }
        onWheel: event => {
            const raw = event.angleDelta.y !== 0 ? event.angleDelta.y : event.pixelDelta.y * 2;
            const delta = event.inverted ? -raw : raw;
            if (!root.controller.expanding || grip.pad) {
                if (event.pixelDelta.y !== 0) {
                    const spot = parent.mapToItem(null, event.x, event.y);
                    grip.padBy(spot.x, spot.y, event.inverted ? -event.pixelDelta.y : event.pixelDelta.y);
                } else if (grip.mode === "") {
                    scroller.turnBy(-delta / 120 * 64);
                }
                return;
            }
            if (delta * turned < 0) {
                turned = 0;
            }
            turned += delta;
            if (Math.abs(turned) < 120 || Date.now() - lastAt < 250) {
                return;
            }
            lastAt = Date.now();
            root.notch(turned < 0);
            turned = 0;
        }
    }

    function notch(down: bool): void {
        if (down) {
            pager.goTo(pager.page + 1, true);
        } else if (pager.page > 0) {
            pager.goTo(pager.page - 1, true);
        } else {
            controller.collapse();
        }
    }

    component Pill: Item {
        id: pill

        property string icon
        property string symbol
        property string text
        property color fill: MShade.tile
        property color content: M3.surfaceContent

        signal clicked()

        readonly property real shapeRadius: pillShape.radius
        readonly property color shapeColor: fill
        property bool bare: false

        width: 40
        height: 40
        activeFocusOnTab: visible && enabled
        Accessible.role: Accessible.Button
        Accessible.name: text
        Keys.onReturnPressed: clicked()
        Keys.onSpacePressed: clicked()

        Rectangle {
            id: pillShape
            anchors.fill: parent
            radius: height / 2
            color: pill.bare ? "transparent" : pill.fill

            MIcon {
                anchors.centerIn: parent
                size: 20
                visible: !pillSymbol.available
                source: pill.icon
                color: pill.content
            }
            MAnimatedSymbol {
                id: pillSymbol
                anchors.centerIn: parent
                size: 20
                symbol: pill.symbol
                color: pill.content
            }
            MStateLayer {
                visible: !pill.bare
                radius: pillShape.radius
                color: M3.surfaceContent
                pressedOpacity: 0.15
                hovered: pillMouse.containsMouse
                pressed: pillMouse.pressed
                focused: pill.activeFocus
                pressPoint: Qt.point(pillMouse.mouseX, pillMouse.mouseY)
            }
        }
        MFocusRing {
            corner: 20
        }
        MouseArea {
            id: pillMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: pill.clicked()
        }
    }

    Item {
        id: curtain
        width: root.width
        height: root.height
        clip: true
        opacity: 1 - root.mirror

        Rectangle {
            width: parent.width
            height: parent.height
            bottomLeftRadius: 32
            bottomRightRadius: 32
            color: root.frosted ? MShade.overDim(M3.withAlpha(MShade.glass, MShade.glass.a * root.progress), root.dim)
                : M3.withAlpha(MShade.solid, root.progress)

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
                onWheel: wheel => wheel.accepted = true
            }
        }

        Item {
            id: stage
            width: root.width
            height: root.height
            layer.enabled: dialog.blur > 0
            layer.effect: MultiEffect {
                blurEnabled: true
                blurMax: 64
                blurMultiplier: 0.1
                blur: dialog.blur
                autoPaddingEnabled: false
            }

            NotchHandler {}

            Item {
                id: upper
                width: parent.width
                height: Math.max(0, listPanel.y)
                clip: root.moving

                PullHandler {}

                Item {
                    id: under
                    width: parent.width
                    height: root.height

                    Item {
                        id: body
                        y: root.sag * root.expansion
                        width: parent.width
                        height: root.height
                        opacity: root.leaving
                        visible: opacity > 0

                        Item {
                            id: controls
                            width: parent.width
                            height: root.height
                            opacity: root.span(root.expansion, 0.43, 1)
                            visible: opacity > 0
                            y: root.tilesTop - root.fullTop - (root.fullTop - 60) * root.folded

                            Rectangle {
                                x: 6
                                y: root.sliderTop - 6
                                width: parent.width - 12
                                height: brightnessSlider.height + 12
                                radius: 24
                                color: MShade.solid
                                opacity: root.mirror
                                visible: !root.mirrored && opacity > 0
                            }

                            Column {
                                x: 16
                                y: root.sliderTop + (root.fullTop - 232) * (1 - root.expansion + root.folded)
                                width: parent.width - 32
                                spacing: 8
                                opacity: root.lerp(1, root.late, root.expansion)

                                MSlider {
                                    id: brightnessSlider
                                    width: parent.width
                                    visible: root.backend.brightnessAvailable
                                    springy: true
                                    bubbleEnabled: false
                                    trackColor: MShade.tile
                                    endDot: false
                                    readonly property real level: 100 * shownValue / Math.max(1, root.backend.brightnessMax)
                                    iconAtEnd: true
                                    symbol: level <= 20 ? "brightness_low" : level >= 80 ? "brightness_full" : "brightness_medium"
                                    text: i18n("Brightness")
                                    from: 0
                                    to: root.backend.brightnessMax
                                    stepSize: Math.max(1, root.backend.brightnessMax / 100)
                                    value: root.backend.brightness
                                    onMoved: value => root.backend.setBrightness(value)
                                }
                                MSlider {
                                    width: parent.width
                                    visible: root.backend.soundAvailable
                                    springy: true
                                    bubbleEnabled: false
                                    trackColor: MShade.tile
                                    endDot: false
                                    iconAtEnd: true
                                    endIconSize: 24
                                    icon: root.backend.volumeIcon
                                    text: i18n("Volume")
                                    from: 0
                                    to: root.backend.volumeMax
                                    stepSize: root.backend.volumeMax / 100
                                    value: root.backend.soundMuted ? 0 : root.backend.volume
                                    onMoved: value => root.backend.setVolume(value)
                                }
                            }

                            Item {
                                id: buildRow
                                x: 16
                                y: root.fullTop + pager.fullHeight
                                width: parent.width - 32
                                height: 48

                                MText {
                                    anchors.left: parent.left
                                    anchors.right: dots.left
                                    anchors.rightMargin: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    role: "plainBodySmall"
                                    color: M3.surfaceContent
                                    text: root.versionText
                                }

                                PagerDots {
                                    id: dots
                                    anchors.centerIn: parent
                                    pages: pager.pages
                                    page: pager.page
                                    position: pager.position
                                    onPageRequested: page => pager.goTo(page, true)
                                }

                                Item {
                                    id: editButton
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 48
                                    height: 48
                                    activeFocusOnTab: true
                                    Accessible.role: Accessible.Button
                                    Accessible.name: i18n("Edit tiles")
                                    Keys.onReturnPressed: root.editing = true
                                    Keys.onSpacePressed: root.editing = true

                                    MIcon {
                                        anchors.centerIn: parent
                                        size: 24
                                        source: "kernora-tiles-edit"
                                        color: M3.surfaceContent
                                    }
                                    MStateLayer {
                                        anchors.margins: 4
                                        radius: 20
                                        color: M3.surfaceContent
                                        pressedOpacity: 0.08
                                        hovered: editMouse.containsMouse
                                        pressed: editMouse.pressed
                                        focused: editButton.activeFocus
                                        pressPoint: Qt.point(editMouse.mouseX - 4, editMouse.mouseY - 4)
                                    }
                                    MFocusRing {
                                        corner: 24
                                    }
                                    MouseArea {
                                        id: editMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.editing = true
                                    }
                                }
                            }
                        }

                        TilePager {
                            id: pager
                            width: parent.width
                            y: root.tilesTop - (root.fullTop - 60) * root.folded + root.tileSag
                            height: implicitHeight
                            squish: root.lerp(0.37 + 0.63 * root.progress, 1, root.expansion)
                            tiles: tileSet.components
                            onFlipped: id => root.showFeedback(id)
                            entries: editPage.entries
                            expansion: root.expansion
                            covered: dialog.visible
                            rows: Math.max(2, Math.min(4, Math.floor((root.height - root.fullTop - 48 - 64 + 8) / 80)))
                        }

                        MediaCard {
                            id: mediaCard
                            readonly property real quickY: root.quickTop + pager.quickHeight + 16 - pager.quickLines * pager.tileHeight * (1 - pager.squish)
                            readonly property real fullY: root.fullTop + pager.fullHeight + 48 + 8
                            x: 16
                            y: root.lerp(quickY, fullY, root.expansion) - (root.fullTop - 60) * root.folded + root.tileSag
                            width: parent.width - 32
                            backend: root.backend
                            visible: root.media && opacity > 0
                            opacity: root.mediaFits ? 1 : 1 - root.span(root.expansion, 0, 0.3)
                            onRequestClose: root.requestClose()
                        }

                        Item {
                            id: header
                            width: parent.width
                            height: root.headerHeight
                            opacity: root.lerp(root.span(root.progress, 0, 0.5), root.late, root.expansion)

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.controller.expanding ? root.controller.collapse() : root.controller.expand()
                            }

                            MText {
                                id: clock
                                readonly property real zoom: root.lerp(14 / 36, 1, root.expansion)
                                readonly property real smallWidth: implicitWidth * 14 / 36
                                readonly property real box: Math.max(48, smallWidth)
                                font: Qt.font({ family: M3.displaySmallEmphasized.family, weight: M3.displaySmallEmphasized.weight, pixelSize: Math.round(36 * root.headerFactor), letterSpacing: 0.52 * root.headerFactor, variableAxes: M3.displaySmallEmphasized.variableAxes })
                                lineHeightMode: Text.ProportionalHeight
                                lineHeight: 1
                                renderType: Text.CurveRendering
                                color: root.ink
                                text: root.backend.shortTime
                                transformOrigin: Item.Left
                                scale: zoom
                                x: root.lerp(16 + (box - smallWidth) / 2, 16, root.expansion)
                                y: root.lerp(24, 80.8 - root.headerRow, root.expansion) - 48 * root.folded - height / 2
                            }

                            MText {
                                x: 16 + clock.box + 12.6
                                y: 24 - height / 2 + 48 * root.expansion
                                role: "bodyMediumEmphasized"
                                tracking: -0.08
                                color: root.ink
                                text: root.backend.shortDate
                                opacity: 1 - root.span(root.expansion, 0, 0.14)
                                visible: opacity > 0
                            }

                            StatusIcons {
                                anchors.right: parent.right
                                anchors.rightMargin: 24
                                y: 24 - height / 2 + 48 * root.expansion
                                backend: root.backend
                                ink: root.ink
                                factor: root.headerFactor
                                opacity: 1 - root.span(root.expansion, 0, 0.14)
                                visible: opacity > 0
                            }

                            Item {
                                width: parent.width
                                height: 18
                                y: 111 - root.headerRow / 2 - 72 * (1 - root.expansion + root.folded)
                                opacity: root.span(root.expansion, 0.58, 1)
                                visible: opacity > 0

                                MText {
                                    x: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    role: "bodyMediumEmphasized"
                                    tracking: -0.08
                                    color: root.ink
                                    text: root.backend.shortDate
                                }
                                StatusIcons {
                                    anchors.right: parent.right
                                    anchors.rightMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    backend: root.backend
                                    ink: root.ink
                                    factor: root.headerFactor
                                }
                            }
                        }

                        Item {
                            id: strip
                            x: 16
                            y: root.height - 16 - height
                            width: parent.width - 32
                            height: 40
                            opacity: Math.min(1, root.expansion / 0.166) * root.lerp(1, root.late, root.expansion)
                            visible: opacity > 0

                            FooterText {
                                id: activeApps
                                anchors.left: parent.left
                                room: (counter.visible ? counter.x : settingsPill.x) - 8
                                icon: root.feedback.length > 0 ? tileSet.icons[root.feedback] : "kernora-shade-info"
                                text: root.feedback.length > 0 ? tileSet.names[root.feedback]
                                    : root.backend.activeApps > 0 ? i18np("%1 app is active", "%1 apps are active", root.backend.activeApps) : ""
                                actionable: root.feedback.length === 0
                                onClicked: root.openDetail("apps", activeApps)
                            }

                            Pill {
                                id: counter
                                readonly property bool wanted: root.feedback.length > 0 && root.backend.activeApps > 0
                                anchors.right: settingsPill.left
                                anchors.rightMargin: 8
                                visible: wanted || opacity > 0
                                opacity: wanted ? 1 : 0
                                text: i18np("%1 app is active", "%1 apps are active", root.backend.activeApps)
                                onClicked: root.openDetail("apps", counter)

                                Behavior on opacity { NumberAnimation { duration: Math.round(180 * M3.motionScale) } }

                                MText {
                                    anchors.centerIn: parent
                                    role: "plainBodyLarge"
                                    size: Math.round(M3.sp(18))
                                    text: String(root.backend.activeApps)
                                }
                            }
                            Pill {
                                id: settingsPill
                                anchors.right: powerPill.left
                                anchors.rightMargin: 8
                                icon: "kernora-shade-settings"
                                text: i18n("Settings")
                                onClicked: {
                                    root.backend.openSettings("");
                                    root.requestClose();
                                }
                            }
                            Pill {
                                id: powerPill
                                anchors.right: parent.right
                                symbol: "power"
                                text: i18n("Power")
                                fill: M3.primary
                                content: M3.primaryContent
                                onClicked: root.openDetail("power", powerPill)
                            }
                        }
                    }

                    EditPage {
                        id: editPage
                        y: -root.height * (1 - root.progress)
                        width: root.width
                        height: root.height
                        active: root.editing
                        opacity: root.entering
                        tiles: tileSet.components
                        names: tileSet.names
                        icons: tileSet.icons
                        symbols: tileSet.symbols
                        categories: tileSet.categories
                        defaultLayout: tileSet.defaultLayout
                        onBack: root.editing = false
                    }
                }
            }

            Item {
                y: listPanel.y
                width: parent.width
                height: 32
                visible: root.moving && listPanel.visible && root.progress > 0

                ShaderEffectSource {
                    id: beneath
                    anchors.fill: parent
                    visible: false
                    sourceItem: under
                    sourceRect: Qt.rect(0, listPanel.y, width, height)
                }
                Item {
                    id: shoulders
                    anchors.fill: parent
                    visible: false
                    layer.enabled: parent.visible

                    Rectangle {
                        x: -32
                        y: -32
                        width: parent.width + 64
                        height: 160
                        radius: listPanel.shoulder + 32
                        color: "transparent"
                        border.width: 32
                        border.color: "#ffffff"
                    }
                }
                MultiEffect {
                    anchors.fill: parent
                    source: beneath
                    maskEnabled: true
                    maskSource: shoulders
                    maskThresholdMin: 0.5
                    maskSpreadAtMin: 1
                }
            }

            Item {
                id: listPanel
                readonly property real fullHeight: root.height - root.listTop + root.climb
                readonly property real shoulder: 32 * root.span(root.progress, 0, 0.1)
                width: parent.width
                height: fullHeight
                y: root.snap(root.progress * root.lerp(root.listTop - root.climb, root.height, root.expansion) + root.sag * (1 - root.expansion))
                visible: y < root.height

                Item {
                    id: plate
                    readonly property real half: root.snap(height / 2)
                    width: parent.width
                    height: root.height - parent.y
                    opacity: Math.min(1, root.progress / 0.3)

                    Item {
                        width: parent.width
                        height: plate.half
                        clip: true

                        Rectangle {
                            width: parent.width
                            height: parent.height + 64
                            topLeftRadius: listPanel.shoulder
                            topRightRadius: listPanel.shoulder
                            color: MShade.panel
                        }
                    }
                    Item {
                        y: plate.half
                        width: parent.width
                        height: parent.height - y
                        clip: true

                        Rectangle {
                            y: -64
                            width: parent.width
                            height: parent.height + 64
                            bottomLeftRadius: 32
                            bottomRightRadius: 32
                            color: MShade.panel
                        }
                    }
                }

                Item {
                    id: window
                    readonly property bool scrolled: scroller.scrolled > 0.5
                    readonly property real brim: scrolled ? Math.min(height, 5) : 0
                    width: parent.width
                    height: Math.max(0, Math.min(parent.height, root.height - parent.y))

                    ShaderEffectSource {
                        id: rim
                        width: parent.width
                        height: 5
                        visible: false
                        live: window.scrolled
                        sourceItem: window.scrolled ? notificationSlot : null
                        sourceRect: Qt.rect(0, 0, width, height)
                    }
                    Item {
                        id: rimShape
                        width: parent.width
                        height: 5
                        visible: false
                        layer.enabled: window.scrolled

                        Rectangle {
                            width: parent.width
                            height: 128
                            topLeftRadius: listPanel.shoulder
                            topRightRadius: listPanel.shoulder
                        }
                    }
                    MultiEffect {
                        width: parent.width
                        height: 5
                        visible: window.scrolled
                        opacity: notificationSlot.opacity
                        source: rim
                        maskEnabled: true
                        maskSource: rimShape
                        maskThresholdMin: 0.5
                        maskSpreadAtMin: 1
                    }

                    Item {
                        y: window.brim
                        width: parent.width
                        height: parent.height - y
                        clip: root.moving || window.scrolled

                        Item {
                            id: notificationSlot
                            y: -window.brim
                            readonly property Item guest: ShadeState.guests[root.screenName] ?? null
                            width: listPanel.width
                            height: listPanel.height
                            opacity: root.lerp(root.legacy(root.span(root.progress, 0.42, 1)), root.legacy(root.span(root.progress, 0.1, 1)), root.expansion)

                            function settle(): void {
                                if (!guest) {
                                    return;
                                }
                                guest.parent = notificationSlot;
                                guest.x = 0;
                                guest.y = 0;
                                guest.width = Qt.binding(() => notificationSlot.width);
                                guest.height = Qt.binding(() => notificationSlot.height);
                                guest.stackFraction = Qt.binding(() => 0.5 + 0.5 * root.lerp(root.progress, root.span(root.progress, 0.15, 0.45), root.expansion));
                            }

                            onGuestChanged: settle()
                            Component.onCompleted: settle()
                        }
                    }
                }

                Item {
                    anchors.fill: parent

                    PointHandler {
                        id: grip
                        property string mode: ""
                        property bool decided: false
                        property real origin: 0
                        property real reached: 0
                        property bool pad: false
                        property real padX: 0
                        property real padY: 0
                        property real padMoved: 0
                        property var padTrace: []
                        readonly property int slop: 8
                        enabled: !dialog.visible && (active || !root.controller.expanding)
                        onActiveChanged: {
                            if (active) {
                                settlePad();
                                decided = false;
                                if (scroller.running) {
                                    decided = true;
                                    begin(notificationSlot.guest, 0, "scroll");
                                }
                                return;
                            }
                            finish(root.controller.fingerSpeed());
                        }
                        onPointChanged: {
                            if (!active) {
                                return;
                            }
                            const dx = point.scenePosition.x - point.scenePressPosition.x;
                            const dy = point.scenePosition.y - point.scenePressPosition.y;
                            if (!decided && Math.max(Math.abs(dx), Math.abs(dy)) >= slop) {
                                decided = true;
                                if (Math.abs(dx) <= Math.abs(dy)) {
                                    const down = dy > 0;
                                    begin(notificationSlot.guest, down ? slop : -slop, choose(notificationSlot.guest, point.scenePressPosition.x, point.scenePressPosition.y, down));
                                }
                            }
                            moveTo(dy - origin);
                        }

                        function choose(guest: Item, x: real, y: real, down: bool): string {
                            if (scroller.canMove(down)) {
                                return "scroll";
                            }
                            if (!down) {
                                return "shade";
                            }
                            const spot = guest ? guest.mapFromItem(null, x, y) : Qt.point(0, 0);
                            return guest && guest.beginStretch(spot.x, spot.y) ? "stretch" : "spread";
                        }

                        function begin(guest: Item, from: real, kind: string): void {
                            mode = kind;
                            origin = from;
                            reached = 0;
                            if (kind === "scroll") {
                                scroller.grab();
                            } else if (kind === "stretch") {
                                root.controller.beginPull();
                            } else if (kind === "spread") {
                                root.controller.beginSpread();
                            } else {
                                root.controller.beginDrag();
                            }
                            if (guest) {
                                guest.held = true;
                            }
                        }

                        function moveTo(moved: real): void {
                            const guest = notificationSlot.guest;
                            if (mode === "scroll") {
                                const step = moved - reached;
                                reached = moved;
                                if (step !== 0) {
                                    scroller.dragBy(step);
                                }
                            } else if (mode === "shade") {
                                root.controller.dragTo(-moved);
                            } else if (mode === "spread") {
                                root.controller.spreadTo(moved);
                            } else if (mode === "stretch" && guest) {
                                root.controller.pullTo(guest.stretchTo(moved));
                            }
                        }

                        function finish(speed: var): void {
                            const guest = notificationSlot.guest;
                            if (mode === "scroll") {
                                scroller.release(speed);
                            } else if (mode === "shade") {
                                root.controller.endDrag(speed);
                            } else if (mode === "spread") {
                                root.controller.endSpread(speed);
                            } else if (mode === "stretch" && (!guest || guest.endStretch(speed ?? 0))) {
                                root.controller.endPull(speed);
                            }
                            mode = "";
                            if (guest) {
                                guest.held = false;
                            }
                        }

                        function padBy(x: real, y: real, downwards: real): void {
                            if (active || dialog.visible) {
                                return;
                            }
                            if (!pad) {
                                pad = true;
                                padX = x;
                                padY = y;
                                padMoved = 0;
                                padTrace = [];
                                decided = false;
                                scroller.halt();
                            }
                            padMoved += downwards;
                            const now = Date.now();
                            padTrace.push({ t: now, v: padMoved });
                            while (padTrace.length > 2 && now - padTrace[0].t > 100) {
                                padTrace.shift();
                            }
                            if (!decided && Math.abs(padMoved) >= slop) {
                                decided = true;
                                const down = padMoved > 0;
                                begin(notificationSlot.guest, down ? slop : -slop, choose(notificationSlot.guest, padX, padY, down));
                            }
                            if (decided) {
                                moveTo(padMoved - origin);
                            }
                        }

                        function settlePad(): void {
                            if (!pad) {
                                return;
                            }
                            pad = false;
                            const first = padTrace[0];
                            const last = padTrace[padTrace.length - 1];
                            const span = last && first ? (last.t - first.t) / 1000 : 0;
                            if (mode !== "") {
                                finish(span > 0 ? (last.v - first.v) / span : 0);
                            }
                        }
                    }

                    NotchHandler {}

                    DragHandler {
                        target: null
                        enabled: grip.enabled
                        dragThreshold: grip.mode === "" ? 30000 : 1
                        grabPermissions: PointerHandler.CanTakeOverFromAnything
                    }

                    Connections {
                        target: notificationSlot.guest
                        ignoreUnknownSignals: true
                        function onStretchSettled(): void {
                            if (grip.mode === "" && root.controller.pulling) {
                                root.controller.endPull(0);
                            }
                        }
                    }
                }
            }
        }
    }

    Item {
        x: 16
        y: controls.y + root.sliderTop
        width: brightnessSlider.width
        height: brightnessSlider.height
        visible: root.mirrored

        Rectangle {
            anchors.fill: parent
            anchors.leftMargin: -10
            anchors.rightMargin: -10
            anchors.topMargin: -6
            anchors.bottomMargin: -6
            radius: 24
            color: MShade.solid
            opacity: root.mirror
        }
        ShaderEffectSource {
            anchors.fill: parent
            sourceItem: brightnessSlider
            hideSource: root.mirrored
            live: true
        }
    }

    DialogHost {
        id: dialog
        width: root.width
        height: root.height
        opacity: floating ? 1 : root.span(root.progress, 0.5, 1)
    }

    Component {
        id: powerPage
        PowerDialog {
            backend: root.backend
            onRequestClose: root.requestClose()
        }
    }
    Component {
        id: internetPage
        InternetDialog {
            backend: root.backend
            onRequestClose: root.requestClose()
        }
    }
    Component {
        id: bluetoothPage
        BluetoothDialog {
            backend: root.backend
            onRequestClose: root.requestClose()
        }
    }
    Component {
        id: modesPage
        ModesDialog {
            backend: root.backend
            onRequestClose: root.requestClose()
        }
    }
    Component {
        id: soundPage
        SoundDialog {
            backend: root.backend
            onRequestClose: root.requestClose()
        }
    }
    Component {
        id: keyboardPage
        KeyboardDialog {
            backend: root.backend
            onRequestClose: root.requestClose()
        }
    }
    Component {
        id: fontPage
        FontDialog {
            backend: root.backend
            onRequestClose: root.requestClose()
        }
    }
    Component {
        id: appsPage
        AppsDialog {
            backend: root.backend
            onRequestClose: root.requestClose()
        }
    }
}
