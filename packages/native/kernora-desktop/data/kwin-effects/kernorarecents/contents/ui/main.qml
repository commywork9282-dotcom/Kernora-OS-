/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Effects
import QtQml.Models
import org.kde.kwin as KWinComponents
import org.kde.kirigami as Kirigami
import org.kernora.m3
import org.kernora.windows

KWinComponents.SceneEffect {
    id: effect

    property QtObject splitStart: null

    function toggle(): void {
        effect.visible = !effect.visible;
    }

    function splitWith(window): void {
        if (!window || effect.visible) {
            return;
        }
        effect.splitStart = window;
        effect.visible = true;
    }

    onVisibleChanged: {
        if (!visible) {
            splitStart = null;
        }
    }

    delegate: Item {
        id: scene

        readonly property QtObject targetScreen: KWinComponents.SceneView.screen
        readonly property real cardHeight: Math.round(height * 0.62)
        readonly property real cardWidth: Math.round(cardHeight * width / Math.max(1, height))
        readonly property real cardTop: Math.round((height - cardHeight - 24 - 48) / 2)
        readonly property color pill: M3.dark ? M3.withAlpha(M3.surfaceContainerHighest, 0.72) : M3.withAlpha("#ffffff", 0.62)
        property real shown: 0
        property bool leaving: false
        property QtObject splitFirst: null
        property Item menuCard: null

        focus: true
        Component.onCompleted: {
            const start = effect.splitStart;
            if (start && (!start.output || start.output === targetScreen)) {
                effect.splitStart = null;
                const frame = start.frameGeometry;
                const area = targetScreen.geometry;
                startSplit(start, Qt.rect(frame.x - area.x, frame.y - area.y, frame.width, frame.height));
            }
            shown = 1;
            cards.positionViewAtEnd();
            cards.currentIndex = cards.count - 1;
            forceActiveFocus();
        }
        Behavior on shown {
            NumberAnimation {
                duration: Math.max(1, Math.round(350 * M3.motionScale))
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingEmphasizedDecelerate
            }
        }

        function leave(window): void {
            if (leaving) {
                return;
            }
            leaving = true;
            if (window) {
                KWinComponents.Workspace.activeWindow = window;
            }
            exit.start();
        }

        function closeMenu(): void {
            if (menuCard) {
                menuCard.menuOpen = false;
                menuCard = null;
            }
        }

        function isLarge(window): bool {
            if (!window) {
                return false;
            }
            if (window.fullScreen) {
                return true;
            }
            const screen = scene.targetScreen.geometry;
            return window.width >= screen.width - 2 && window.height >= screen.height * 0.85;
        }

        function makeFreeform(window): void {
            if (window.fullScreen) {
                window.fullScreen = false;
            } else {
                window.setMaximize(false, false);
            }
            leave(window);
        }

        function ms(value: real): int {
            return Math.max(1, Math.round(value * M3.motionScale));
        }

        function startSplit(window, from: rect): void {
            if (leaving || splitFirst) {
                return;
            }
            closeMenu();
            staged.from = from;
            splitFirst = window;
            for (let i = 0; i < visual.items.count; ++i) {
                const entry = visual.items.get(i);
                if (entry.model.window === window) {
                    cards.holdRange();
                    entry.inShown = false;
                    break;
                }
            }
            splitEnter.restart();
        }

        function inHalf(window, right: bool): bool {
            const tile = window.tile;
            if (!tile) {
                return false;
            }
            const part = tile.relativeGeometry;
            return Math.abs(part.x - (right ? 0.5 : 0)) < 0.01 && Math.abs(part.y) < 0.01
                && Math.abs(part.width - 0.5) < 0.01 && Math.abs(part.height - 1) < 0.01;
        }

        function finishSplit(second): void {
            if (leaving || !splitFirst || second === splitFirst) {
                return;
            }
            if (!inHalf(splitFirst, true)) {
                KWinComponents.Workspace.activeWindow = splitFirst;
                KWinComponents.Workspace.slotWindowQuickTileRight();
            }
            if (!inHalf(second, false)) {
                KWinComponents.Workspace.activeWindow = second;
                KWinComponents.Workspace.slotWindowQuickTileLeft();
            }
            leave(second);
        }

        function cancelSplit(): void {
            if (leaving || !splitFirst) {
                return;
            }
            splitAway.restart();
            leave(null);
        }

        function openStaged(): void {
            if (leaving || !splitFirst) {
                return;
            }
            leave(splitFirst);
        }

        function bounceHint(): void {
            if (boing.running || hintBounce.running) {
                return;
            }
            boing.start();
        }

        function screenshot(card): void {
            closeMenu();
            card.flash();
            const window = card.window;
            later.callback = () => {
                Qt.openUrlExternally("kernora-screenshot:window/" + String(window.internalId).replace(/[{}]/g, ""));
                leave(null);
            };
            later.restart();
        }

        function select(card): void {
            closeMenu();
            const window = card.window;
            Qt.openUrlExternally("kernora-screenshot:select/" + String(window.internalId).replace(/[{}]/g, ""));
            leave(null);
        }

        Timer {
            id: later
            property var callback: null
            interval: 320
            onTriggered: if (callback) callback()
        }

        SequentialAnimation {
            id: exit
            NumberAnimation {
                target: scene
                property: "shown"
                to: 0
                duration: Math.max(1, Math.round(200 * M3.motionScale))
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingEmphasizedAccelerate
            }
            ScriptAction { script: effect.visible = false }
        }

        Keys.onEscapePressed: {
            if (menuCard) {
                closeMenu();
            } else if (splitFirst) {
                cancelSplit();
            } else {
                leave(null);
            }
        }
        Keys.onLeftPressed: cards.decrementCurrentIndex()
        Keys.onRightPressed: cards.incrementCurrentIndex()
        Keys.onReturnPressed: {
            if (cards.currentItem) {
                cards.currentItem.open();
            }
        }
        Keys.onDeletePressed: {
            if (cards.currentItem) {
                cards.currentItem.dismiss();
            }
        }

        KWinComponents.DesktopBackground {
            id: wallpaper
            anchors.fill: parent
            activity: KWinComponents.Workspace.currentActivity
            desktop: KWinComponents.Workspace.currentDesktop
            outputName: scene.targetScreen.name
            visible: false
            layer.enabled: true
        }
        MultiEffect {
            anchors.fill: parent
            source: wallpaper
            blurEnabled: true
            blurMax: 64
            blur: scene.shown
            autoPaddingEnabled: false
        }
        Rectangle {
            anchors.fill: parent
            color: M3.dark ? "#000000" : "#ffffff"
            opacity: 0.5 * scene.shown
        }

        TapHandler {
            onTapped: {
                if (scene.menuCard) {
                    scene.closeMenu();
                } else if (scene.splitFirst) {
                    scene.bounceHint();
                } else {
                    scene.leave(null);
                }
            }
        }

        KWinComponents.WindowModel {
            id: stack
        }

        DelegateModel {
            id: visual
            model: KWinComponents.WindowFilterModel {
                activity: KWinComponents.Workspace.currentActivity
                windowModel: stack
                minimizedWindows: true
                windowType: ~KWinComponents.WindowFilterModel.Dock
                    & ~KWinComponents.WindowFilterModel.Desktop
                    & ~KWinComponents.WindowFilterModel.Notification
                    & ~KWinComponents.WindowFilterModel.CriticalNotification
            }
            groups: DelegateModelGroup {
                name: "shown"
                includeByDefault: true
            }
            filterOnGroup: "shown"

            delegate: Item {
                id: card

                required property QtObject window
                required property int index
                readonly property string appName: card.window
                    ? AppNames.name(card.window.resourceName, card.window.resourceClass, card.window.desktopFileName, card.window.caption)
                    : ""
                property bool closing: false
                property bool menuOpen: false

                width: Math.round(scene.cardHeight * Math.min(2.2, Math.max(0.45, card.window.width / Math.max(1, card.window.height))))
                height: scene.cardHeight
                z: menuOpen ? 10 : 0

                function dismiss(): void {
                    menuOpen = false;
                    closing = true;
                    cards.holdRange();
                    flyAway.start();
                }

                function open(): void {
                    if (scene.splitFirst) {
                        scene.finishSplit(card.window);
                        return;
                    }
                    scene.leave(card.window);
                }

                function flash(): void {
                    flashAnimation.restart();
                }

                function toggleMenu(): void {
                    if (menuOpen) {
                        scene.closeMenu();
                        return;
                    }
                    scene.closeMenu();
                    cards.currentIndex = card.DelegateModel.shownIndex;
                    menuOpen = true;
                    scene.menuCard = card;
                }

                readonly property var menuItems: {
                    const items = [
                        { icon: "kernora-app-info", text: i18nd("kernora-ui", "App info"), run: () => { Qt.openUrlExternally("kernora-settings:apps"); scene.leave(null); } },
                        { icon: "osd-sbs-left", text: i18nd("kernora-ui", "Split screen"), run: () => scene.startSplit(card.window, card.mapToItem(scene, 0, 0, card.width, card.height)) },
                        { icon: "pin", text: card.window.keepAbove ? i18nd("kernora-ui", "Unpin") : i18nd("kernora-ui", "Pin"), run: () => { card.window.keepAbove = !card.window.keepAbove; scene.closeMenu(); } }
                    ];
                    if (scene.isLarge(card.window)) {
                        items.push({ icon: "kernora-select-window", text: i18nd("kernora-ui", "Freeform"), run: () => scene.makeFreeform(card.window) });
                    }
                    items.push({ icon: "kernora-recents-screenshot", text: i18nd("kernora-ui", "Screenshot"), run: () => scene.screenshot(card) });
                    items.push({ icon: "kernora-recents-select", text: i18nd("kernora-ui", "Select"), run: () => scene.select(card) });
                    items.push({ icon: "window-close", text: i18nd("kernora-ui", "Close"), run: () => card.dismiss() });
                    return items;
                }

                SequentialAnimation {
                    id: flyAway
                    ParallelAnimation {
                        NumberAnimation { target: body; property: "y"; to: -scene.cardHeight; duration: Math.max(1, Math.round(250 * M3.motionScale)); easing.type: Easing.Bezier; easing.bezierCurve: M3.easingEmphasizedAccelerate }
                        NumberAnimation { target: body; property: "opacity"; to: 0; duration: Math.max(1, Math.round(250 * M3.motionScale)) }
                    }
                    ScriptAction { script: card.window.closeWindow() }
                }

                Item {
                    id: body
                    width: parent.width
                    height: parent.height
                    opacity: 1 - Math.min(1, Math.max(0, -y) / (scene.cardHeight * 0.6))

                    Behavior on y {
                        enabled: !drag.active && !card.closing
                        NumberAnimation { duration: Math.max(1, Math.round(250 * M3.motionScale)); easing.type: Easing.OutCubic }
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

                        Rectangle {
                            anchors.fill: parent
                            color: M3.surfaceContainer
                        }
                        KWinComponents.WindowThumbnail {
                            anchors.fill: parent
                            wId: card.window.internalId
                        }
                        Rectangle {
                            anchors.fill: parent
                            color: "#ffffff"
                            opacity: 0
                            SequentialAnimation on opacity {
                                id: flashAnimation
                                running: false
                                NumberAnimation { to: 0.85; duration: 60 }
                                NumberAnimation { to: 0; duration: 260 }
                            }
                        }
                    }
                    Rectangle {
                        id: shape
                        anchors.fill: parent
                        radius: 28
                        visible: false
                        layer.enabled: true
                    }

                    Rectangle {
                        id: dismissButton
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 12
                        width: 24
                        height: 24
                        radius: 12
                        color: M3.primary
                        visible: cardHover.hovered && !card.closing && !card.menuOpen && !scene.splitFirst
                        MIcon {
                            anchors.centerIn: parent
                            size: 16
                            source: "window-close"
                            color: M3.primaryContent
                        }
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -4
                            onClicked: card.dismiss()
                        }
                    }
                }

                HoverHandler {
                    id: cardHover
                }
                DragHandler {
                    id: drag
                    target: body
                    enabled: !card.menuOpen && !scene.splitFirst
                    xAxis.enabled: false
                    yAxis.maximum: 0
                    onActiveChanged: {
                        if (!active) {
                            if (-body.y > 72) {
                                card.dismiss();
                            } else {
                                body.y = 0;
                            }
                        }
                    }
                }
                TapHandler {
                    acceptedButtons: Qt.LeftButton
                    enabled: !card.menuOpen
                    onTapped: card.open()
                }
                TapHandler {
                    acceptedButtons: Qt.MiddleButton
                    onTapped: card.dismiss()
                }

                Item {
                    id: chipArea
                    x: 8
                    y: 8 + body.y
                    opacity: body.opacity
                    width: chip.width
                    height: chip.height + (card.menuOpen ? 2 + menuBox.height : 0)

                    Rectangle {
                        id: chip
                        readonly property real progress: card.menuOpen ? 1 : 0
                        property real morph: progress
                        Behavior on morph {
                            NumberAnimation { duration: Math.max(1, Math.round(300 * M3.motionScale)); easing.type: Easing.Bezier; easing.bezierCurve: M3.easingEmphasizedDecelerate }
                        }
                        readonly property real collapsedWidth: Math.min(156, 6 + chipRow.implicitWidth + 8 + 24 + 8)
                        width: Math.round(collapsedWidth + (216 - collapsedWidth) * morph)
                        height: Math.round(36 + 16 * morph)
                        radius: height / 2
                        color: M3.surfaceBright

                        Row {
                            id: chipRow
                            x: 6 + 4 * chip.morph
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 8
                            Kirigami.Icon {
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.round(24 + 8 * chip.morph)
                                height: width
                                source: card.window.icon
                            }
                            MText {
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.min(implicitWidth, card.menuOpen ? 118 : 86)
                                role: "titleSmall"
                                color: M3.surfaceContent
                                elide: Text.ElideRight
                                text: card.appName
                            }
                        }
                        MIcon {
                            anchors.right: parent.right
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            size: 24
                            source: card.menuOpen ? "arrow-up" : "arrow-down"
                            color: M3.surfaceContent
                        }
                        MStateLayer {
                            radius: chip.radius
                            color: M3.surfaceContent
                            hovered: chipMouse.containsMouse
                            pressed: chipMouse.pressed
                            pressPoint: Qt.point(chipMouse.mouseX, chipMouse.mouseY)
                        }
                        MouseArea {
                            id: chipMouse
                            anchors.fill: parent
                            enabled: !scene.splitFirst
                            hoverEnabled: true
                            onClicked: card.toggleMenu()
                        }
                    }

                    Rectangle {
                        id: menuBox
                        y: chip.height + 2
                        width: 216
                        height: menuColumn.implicitHeight
                        radius: 26
                        color: M3.surfaceBright
                        visible: card.menuOpen || opacity > 0
                        opacity: card.menuOpen ? 1 : 0
                        scale: card.menuOpen ? 1 : 0.9
                        transformOrigin: Item.Top
                        clip: true
                        Behavior on opacity { NumberAnimation { duration: Math.max(1, Math.round(150 * M3.motionScale)) } }
                        Behavior on scale { NumberAnimation { duration: Math.max(1, Math.round(300 * M3.motionScale)); easing.type: Easing.Bezier; easing.bezierCurve: M3.easingEmphasizedDecelerate } }

                        Column {
                            id: menuColumn
                            width: parent.width
                            Repeater {
                                model: card.menuOpen ? card.menuItems : []
                                delegate: Item {
                                    id: option
                                    required property var modelData
                                    required property int index
                                    width: menuColumn.width
                                    height: 52

                                    MStateLayer {
                                        radius: 0
                                        topLeftRadius: option.index === 0 ? 26 : 0
                                        topRightRadius: option.index === 0 ? 26 : 0
                                        bottomLeftRadius: option.index === card.menuItems.length - 1 ? 26 : 0
                                        bottomRightRadius: option.index === card.menuItems.length - 1 ? 26 : 0
                                        color: M3.surfaceContent
                                        hovered: optionMouse.containsMouse
                                        pressed: optionMouse.pressed
                                        pressPoint: Qt.point(optionMouse.mouseX, optionMouse.mouseY)
                                    }
                                    MIcon {
                                        id: optionIcon
                                        x: 16
                                        anchors.verticalCenter: parent.verticalCenter
                                        size: 20
                                        source: option.modelData.icon
                                        color: M3.surfaceContent
                                    }
                                    MText {
                                        anchors.left: optionIcon.right
                                        anchors.leftMargin: 18
                                        anchors.right: parent.right
                                        anchors.rightMargin: 16
                                        anchors.verticalCenter: parent.verticalCenter
                                        role: "bodyLarge"
                                        color: M3.surfaceContent
                                        elide: Text.ElideRight
                                        text: option.modelData.text
                                    }
                                    MouseArea {
                                        id: optionMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: option.modelData.run()
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        ListView {
            id: cards
            x: 0
            y: scene.cardTop
            width: parent.width
            height: scene.cardHeight
            orientation: ListView.Horizontal
            spacing: 16
            opacity: scene.shown
            scale: 0.92 + 0.08 * scene.shown
            highlightRangeMode: rangeHeld || gapClose.running ? ListView.NoHighlightRange : ListView.StrictlyEnforceRange
            readonly property real currentWidth: currentItem ? currentItem.width : scene.cardWidth
            preferredHighlightBegin: (width - currentWidth) / 2
            preferredHighlightEnd: (width + currentWidth) / 2
            highlightMoveDuration: Math.max(1, Math.round(300 * M3.motionScale))
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: true
            cacheBuffer: 2000
            interactive: !scene.menuCard

            property int seenCount: 0
            property real seenX: 0
            property bool rangeHeld: false

            function holdRange(): void {
                rangeHeld = true;
                rangeRelease.restart();
            }

            Timer {
                id: rangeRelease
                interval: 2000
                onTriggered: cards.rangeHeld = false
            }

            onContentXChanged: {
                if (count === seenCount) {
                    seenX = contentX;
                }
            }
            onCountChanged: {
                const removed = count < seenCount;
                const from = seenX;
                seenCount = count;
                if (removed && count > 0 && !scene.leaving) {
                    closeGap(from);
                }
                seenX = contentX;
            }

            function closeGap(from: real): void {
                const index = Math.max(0, Math.min(currentIndex, count - 1));
                const item = itemAtIndex(index);
                if (!item) {
                    return;
                }
                let left = 0;
                for (let i = 0; i < index; ++i) {
                    const before = itemAtIndex(i);
                    left += (before ? before.width : scene.cardWidth) + spacing;
                }
                const to = left - (width - item.width) / 2;
                gapClose.stop();
                contentX = from;
                gapHold.from = from;
                gapHold.to = from;
                gapScroll.from = from;
                gapScroll.to = to;
                gapClose.start();
                rangeHeld = false;
            }

            SequentialAnimation {
                id: gapClose
                NumberAnimation {
                    id: gapHold
                    target: cards
                    property: "contentX"
                    duration: scene.ms(67)
                }
                NumberAnimation {
                    id: gapScroll
                    target: cards
                    property: "contentX"
                    duration: scene.ms(500)
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: [0.05, 0, 0.133333, 0.06, 0.166666, 0.4, 0.208333, 0.82, 0.25, 1, 1, 1]
                }
            }

            removeDisplaced: Transition {
                SequentialAnimation {
                    PauseAnimation { duration: scene.ms(67) }
                    NumberAnimation {
                        property: "x"
                        duration: scene.ms(500)
                        easing.type: Easing.BezierSpline
                        easing.bezierCurve: [0.05, 0, 0.133333, 0.06, 0.166666, 0.4, 0.208333, 0.82, 0.25, 1, 1, 1]
                    }
                }
            }

            model: visual

            header: Item {
                width: Math.max(clearAll.width + 32, (cards.width - scene.cardWidth) / 2)
                height: cards.height
                visible: cards.count > 0 && !scene.splitFirst

                Rectangle {
                    id: clearAll
                    anchors.right: parent.right
                    anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    width: clearLabel.implicitWidth + 32
                    height: 48
                    radius: 24
                    color: scene.pill

                    MText {
                        id: clearLabel
                        anchors.centerIn: parent
                        role: "labelLarge"
                        color: M3.surfaceContent
                        text: i18nd("kernora-ui", "Clear all")
                    }
                    MStateLayer {
                        radius: parent.radius
                        color: M3.surfaceContent
                        hovered: clearMouse.containsMouse
                        pressed: clearMouse.pressed
                        pressPoint: Qt.point(clearMouse.mouseX, clearMouse.mouseY)
                    }
                    MouseArea {
                        id: clearMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            for (let i = cards.count - 1; i >= 0; --i) {
                                const item = cards.itemAtIndex(i);
                                if (item) {
                                    item.dismiss();
                                }
                            }
                            scene.leave(null);
                        }
                    }
                }
            }
            footer: Item {
                width: Math.max(0, (cards.width - scene.cardWidth) / 2)
                height: cards.height
            }

            WheelHandler {
                enabled: !scene.menuCard
                onWheel: event => {
                    const delta = event.angleDelta.y !== 0 ? event.angleDelta.y : event.angleDelta.x;
                    if (delta > 0) {
                        cards.decrementCurrentIndex();
                    } else if (delta < 0) {
                        cards.incrementCurrentIndex();
                    }
                }
            }
        }

        MText {
            anchors.centerIn: parent
            visible: cards.count === 0 && !scene.splitFirst
            role: "titleMedium"
            color: M3.surfaceContent
            opacity: scene.shown
            text: i18nd("kernora-ui", "No recent items")
        }

        Row {
            id: actions
            anchors.horizontalCenter: parent.horizontalCenter
            y: cards.y + cards.height + 24
            spacing: 16
            visible: cards.count > 0 && !scene.splitFirst
            opacity: scene.shown

            Repeater {
                model: [
                    { icon: "kernora-recents-screenshot", text: i18nd("kernora-ui", "Screenshot"), run: () => { if (cards.currentItem) scene.screenshot(cards.currentItem); } },
                    { icon: "kernora-recents-select", text: i18nd("kernora-ui", "Select"), run: () => { if (cards.currentItem) scene.select(cards.currentItem); } }
                ]
                delegate: Rectangle {
                    id: action
                    required property var modelData
                    width: actionRow.implicitWidth + 32
                    height: 48
                    radius: 24
                    color: scene.pill

                    Row {
                        id: actionRow
                        anchors.centerIn: parent
                        spacing: 8
                        MIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            size: 20
                            source: action.modelData.icon
                            color: M3.surfaceContent
                        }
                        MText {
                            anchors.verticalCenter: parent.verticalCenter
                            role: "labelLarge"
                            color: M3.surfaceContent
                            text: action.modelData.text
                        }
                    }
                    MStateLayer {
                        radius: action.radius
                        color: M3.surfaceContent
                        hovered: actionMouse.containsMouse
                        pressed: actionMouse.pressed
                        pressPoint: Qt.point(actionMouse.mouseX, actionMouse.mouseY)
                    }
                    MouseArea {
                        id: actionMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: action.modelData.run()
                    }
                }
            }
        }

        ParallelAnimation {
            id: splitEnter
            NumberAnimation { target: staged; property: "travel"; from: 0; to: 1; duration: scene.ms(417) }
            NumberAnimation { target: staged; property: "fade"; from: 0; to: 1; duration: scene.ms(133) }
            SequentialAnimation {
                PropertyAction { target: staged; property: "iconAlpha"; value: 0 }
                PauseAnimation { duration: scene.ms(167) }
                NumberAnimation { target: staged; property: "iconAlpha"; to: 1; duration: scene.ms(83) }
            }
            SequentialAnimation {
                PropertyAction { target: hint; property: "alpha"; value: 0 }
                PauseAnimation { duration: scene.ms(167) }
                NumberAnimation { target: hint; property: "alpha"; to: 1; duration: scene.ms(83) }
            }
            SequentialAnimation {
                PropertyAction { target: hint; property: "textAlpha"; value: 0 }
                PauseAnimation { duration: scene.ms(217) }
                NumberAnimation { target: hint; property: "textAlpha"; to: 1; duration: scene.ms(83) }
            }
            SequentialAnimation {
                PropertyAction { target: hint; property: "unfold"; value: 0.1 }
                PauseAnimation { duration: scene.ms(167) }
                NumberAnimation {
                    target: hint
                    property: "unfold"
                    to: 1
                    duration: scene.ms(333)
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingEmphasizedDecelerate
                }
            }
        }

        NumberAnimation {
            id: splitAway
            target: staged
            property: "away"
            to: 1
            duration: scene.ms(200)
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingEmphasizedAccelerate
        }

        Item {
            id: staged

            property rect from: Qt.rect(0, 0, 0, 0)
            property real travel: 0
            property real fade: 0
            property real iconAlpha: 0
            property real away: 0
            readonly property real inset: 16
            readonly property real strip: 72
            readonly property rect to: Qt.rect(scene.width - strip, inset,
                                               Math.round(scene.width / 2 * (scene.height - 2 * inset) / Math.max(1, scene.height)),
                                               scene.height - 2 * inset)
            readonly property real eased: 1 - Math.pow(1 - travel, 4)
            readonly property real centreX: from.x + from.width / 2 + (to.x + to.width / 2 - from.x - from.width / 2) * eased
            readonly property real centreY: from.y + from.height / 2 + (to.y + to.height / 2 - from.y - from.height / 2) * eased
            readonly property real onScreen: Math.min(scene.width, x + width) - x

            z: 5
            visible: !!scene.splitFirst
            width: from.width + (to.width - from.width) * eased
            height: from.height + (to.height - from.height) * eased
            x: centreX - width / 2 + away * strip
            y: centreY - height / 2
            opacity: scene.leaving ? scene.shown : 1

            Rectangle {
                anchors.fill: parent
                radius: 28
                color: M3.surfaceContainer
                opacity: staged.fade
            }
            Item {
                anchors.fill: parent
                opacity: 1 - staged.fade
                visible: opacity > 0
                layer.enabled: visible
                layer.effect: MultiEffect {
                    maskEnabled: true
                    maskSource: stagedShape
                    maskThresholdMin: 0.5
                    maskSpreadAtMin: 1.0
                }
                KWinComponents.WindowThumbnail {
                    anchors.fill: parent
                    wId: scene.splitFirst ? scene.splitFirst.internalId : ""
                }
            }
            Rectangle {
                id: stagedShape
                anchors.fill: parent
                radius: 28
                visible: false
                layer.enabled: true
            }
            Kirigami.Icon {
                x: Math.round(staged.onScreen / 2 - width / 2)
                y: Math.round(staged.height / 2 - height / 2)
                width: 44
                height: 44
                source: scene.splitFirst ? scene.splitFirst.icon : ""
                opacity: staged.iconAlpha
            }
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
                onClicked: scene.openStaged()
            }
        }

        MSpring {
            id: hintBounce
            dampingRatio: 0.5
            response: 2 * Math.PI / Math.sqrt(200)
        }

        SequentialAnimation {
            id: boing
            NumberAnimation {
                target: hintBounce
                property: "value"
                from: 0
                to: -20
                duration: scene.ms(250)
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingStandard
            }
            ScriptAction { script: hintBounce.animateTo(0, 0) }
        }

        Kirigami.ShadowedRectangle {
            id: hint

            property real alpha: 0
            property real textAlpha: 0
            property real unfold: 0.1

            z: 5
            visible: !!scene.splitFirst
            anchors.horizontalCenter: parent.horizontalCenter
            y: Math.round(cards.y + cards.height + 24 + (48 - height) / 2)
            width: hintRow.implicitWidth + 48
            height: hintRow.implicitHeight + 24
            radius: 22
            color: M3.accent1_100
            shadow.size: 2
            shadow.yOffset: 1
            shadow.color: Qt.rgba(0, 0, 0, 0.2)
            opacity: alpha * (scene.leaving ? scene.shown : 1)
            transform: [
                Scale {
                    origin.y: hint.height
                    yScale: hint.unfold
                },
                Translate {
                    y: hintBounce.value
                }
            ]

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
            }

            Row {
                id: hintRow
                anchors.centerIn: parent
                spacing: 8
                opacity: hint.textAlpha

                MText {
                    anchors.verticalCenter: parent.verticalCenter
                    role: "bodyMedium"
                    color: M3.accent1_800
                    text: i18nd("kernora-ui", "Choose another app to use split screen")
                }
                MText {
                    anchors.verticalCenter: parent.verticalCenter
                    role: "bodyMedium"
                    font: Qt.font({ family: M3.bodyMedium.family, pixelSize: M3.bodyMedium.pixelSize, weight: Font.Bold })
                    color: M3.accent1_800
                    text: i18nd("kernora-ui", "Cancel")

                    MouseArea {
                        anchors.centerIn: parent
                        width: Math.max(48, parent.width + 16)
                        height: 48
                        cursorShape: Qt.PointingHandCursor
                        onClicked: scene.cancelSplit()
                    }
                }
            }
        }
    }

    KWinComponents.ShortcutHandler {
        name: "Kernora Recents Split"
        text: i18nd("kernora-ui", "Split screen with another app")
        sequence: ""
        onActivated: effect.splitWith(KWinComponents.Workspace.activeWindow)
    }

    KWinComponents.ShortcutHandler {
        name: "Kernora Recents"
        text: i18nd("kernora-ui", "Recents")
        sequence: "Meta+W"
        onActivated: effect.toggle()
    }
}
