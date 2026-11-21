/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Effects
import org.kde.kwin as KWinComponents
import org.kde.kirigami as Kirigami
import org.kernora.m3

KWinComponents.SceneEffect {
    id: effect

    function toggle(): void {
        effect.visible = !effect.visible;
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

        function startSplit(window): void {
            closeMenu();
            splitFirst = window;
        }

        function finishSplit(second): void {
            const first = splitFirst;
            splitFirst = null;
            KWinComponents.Workspace.activeWindow = first;
            KWinComponents.Workspace.slotWindowQuickTileLeft();
            KWinComponents.Workspace.activeWindow = second;
            KWinComponents.Workspace.slotWindowQuickTileRight();
            leave(second);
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
                splitFirst = null;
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
                } else if (!scene.splitFirst) {
                    scene.leave(null);
                }
            }
        }

        KWinComponents.WindowModel {
            id: stack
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
            highlightRangeMode: ListView.StrictlyEnforceRange
            readonly property real currentWidth: currentItem ? currentItem.width : scene.cardWidth
            preferredHighlightBegin: (width - currentWidth) / 2
            preferredHighlightEnd: (width + currentWidth) / 2
            highlightMoveDuration: Math.max(1, Math.round(300 * M3.motionScale))
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: true
            cacheBuffer: 2000
            interactive: !scene.menuCard

            model: KWinComponents.WindowFilterModel {
                activity: KWinComponents.Workspace.currentActivity
                windowModel: stack
                minimizedWindows: true
                windowType: ~KWinComponents.WindowFilterModel.Dock
                    & ~KWinComponents.WindowFilterModel.Desktop
                    & ~KWinComponents.WindowFilterModel.Notification
                    & ~KWinComponents.WindowFilterModel.CriticalNotification
            }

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

            delegate: Item {
                id: card

                required property QtObject window
                required property int index
                readonly property string appName: {
                    const parts = (card.window.caption || "").split(" — ");
                    return parts[parts.length - 1] || card.window.resourceClass || "";
                }
                readonly property bool splitSource: scene.splitFirst === card.window
                property bool closing: false
                property bool menuOpen: false

                width: Math.round(scene.cardHeight * Math.min(2.2, Math.max(0.45, card.window.width / Math.max(1, card.window.height))))
                height: scene.cardHeight
                z: menuOpen ? 10 : 0

                function dismiss(): void {
                    menuOpen = false;
                    closing = true;
                    flyAway.start();
                }

                function open(): void {
                    if (scene.splitFirst) {
                        if (!splitSource) {
                            scene.finishSplit(card.window);
                        }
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
                    cards.currentIndex = card.index;
                    menuOpen = true;
                    scene.menuCard = card;
                }

                readonly property var menuItems: {
                    const items = [
                        { icon: "kernora-app-info", text: i18nd("kernora-ui", "App info"), run: () => { Qt.openUrlExternally("kernora-settings:apps"); scene.leave(null); } },
                        { icon: "osd-sbs-left", text: i18nd("kernora-ui", "Split screen"), run: () => scene.startSplit(card.window) },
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
                    opacity: (card.splitSource ? 0.35 : 1) * (1 - Math.min(1, Math.max(0, -y) / (scene.cardHeight * 0.6)))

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
                    y: 8
                    width: chip.width
                    height: chip.height + (card.menuOpen ? 2 + menuBox.height : 0)
                    visible: !card.splitSource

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
            visible: cards.count === 0
            role: "titleMedium"
            color: M3.surfaceContent
            opacity: scene.shown
            text: i18nd("kernora-ui", "No recent items")
        }

        Rectangle {
            id: splitHint
            anchors.horizontalCenter: parent.horizontalCenter
            y: Math.max(16, cards.y - height - 24)
            visible: !!scene.splitFirst
            width: splitRow.implicitWidth + 48
            height: 48
            radius: 24
            color: M3.surfaceBright

            Row {
                id: splitRow
                anchors.centerIn: parent
                spacing: 16
                MText {
                    anchors.verticalCenter: parent.verticalCenter
                    role: "bodyLarge"
                    color: M3.surfaceContent
                    text: i18nd("kernora-ui", "Tap another app to use split screen")
                }
                MText {
                    anchors.verticalCenter: parent.verticalCenter
                    role: "labelLarge"
                    color: M3.primary
                    text: i18nd("kernora-ui", "Cancel")
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -8
                        cursorShape: Qt.PointingHandCursor
                        onClicked: scene.splitFirst = null
                    }
                }
            }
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
    }

    KWinComponents.ShortcutHandler {
        name: "Kernora Recents"
        text: i18nd("kernora-ui", "Recents")
        sequence: "Meta+W"
        onActivated: effect.toggle()
    }
}
