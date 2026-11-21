/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Effects
import QtCore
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
        property real shown: 0
        property bool leaving: false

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

        Keys.onEscapePressed: leave(null)
        Keys.onLeftPressed: cards.decrementCurrentIndex()
        Keys.onRightPressed: cards.incrementCurrentIndex()
        Keys.onReturnPressed: {
            if (cards.currentItem) {
                leave(cards.currentItem.window);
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
            onTapped: scene.leave(null)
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
            preferredHighlightBegin: (width - scene.cardWidth) / 2
            preferredHighlightEnd: (width + scene.cardWidth) / 2
            highlightMoveDuration: Math.max(1, Math.round(300 * M3.motionScale))
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: true
            cacheBuffer: 2000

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
                width: clearAll.width + 16 + Math.max(0, (cards.width - scene.cardWidth) / 2 - clearAll.width - 16)
                height: cards.height
                visible: cards.count > 0

                Rectangle {
                    id: clearAll
                    anchors.right: parent.right
                    anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    width: clearLabel.implicitWidth + 32
                    height: 48
                    radius: 24
                    color: M3.dark ? M3.surfaceContainer : M3.surfaceBright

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
                readonly property bool current: ListView.isCurrentItem
                readonly property string appName: {
                    const parts = (card.window.caption || "").split(" — ");
                    return parts[parts.length - 1] || card.window.resourceClass || "";
                }
                property bool closing: false

                width: scene.cardWidth
                height: scene.cardHeight

                function dismiss(): void {
                    closing = true;
                    flyAway.start();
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
                            id: thumbnail
                            anchors.fill: parent
                            wId: card.window.internalId
                        }
                        Rectangle {
                            id: flash
                            anchors.fill: parent
                            color: "#ffffff"
                            opacity: 0
                            SequentialAnimation on opacity {
                                id: flashAnimation
                                running: false
                                NumberAnimation { to: 0.8; duration: 60 }
                                NumberAnimation { to: 0; duration: 300 }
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
                        id: chip
                        x: 8
                        y: 8
                        height: 36
                        width: Math.min(156, chipRow.implicitWidth + 6 + 8)
                        radius: 18
                        color: M3.surfaceBright

                        Row {
                            id: chipRow
                            x: 6
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 8
                            Kirigami.Icon {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 24
                                height: 24
                                source: card.window.icon
                            }
                            MText {
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.min(implicitWidth, 86)
                                role: "titleSmall"
                                color: M3.surfaceContent
                                elide: Text.ElideRight
                                text: card.appName
                            }
                            MIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                size: 24
                                source: "arrow-down"
                                color: M3.surfaceContent
                            }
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
                            onClicked: {
                                cards.currentIndex = card.index;
                                taskMenu.items = [
                                    { icon: "osd-sbs-left", text: i18nd("kernora-ui", "Split"), action: () => scene.split(card.window) },
                                    { icon: "window-close", text: i18nd("kernora-ui", "Close window"), action: () => card.dismiss() }
                                ];
                                taskMenu.openAt(chip, 0, chip.height + 4);
                            }
                        }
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
                        visible: cardHover.hovered && !card.closing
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
                    onTapped: scene.leave(card.window)
                }
                TapHandler {
                    acceptedButtons: Qt.MiddleButton
                    onTapped: card.dismiss()
                }

                function screenshot(): void {
                    const folder = StandardPaths.writableLocation(StandardPaths.PicturesLocation).toString().replace("file://", "");
                    const stamp = new Date().toISOString().replace(/[-:]/g, "").replace("T", "_").slice(0, 15);
                    const size = Qt.size(card.window.width, card.window.height);
                    thumbnail.grabToImage(result => {
                        result.saveToFile(folder + "/Screenshot_" + stamp + ".png");
                        flashAnimation.restart();
                    }, size);
                }
            }

            WheelHandler {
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

        function split(window): void {
            KWinComponents.Workspace.activeWindow = window;
            KWinComponents.Workspace.slotWindowQuickTileLeft();
            leave(window);
        }

        MText {
            anchors.centerIn: parent
            visible: cards.count === 0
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
            visible: cards.count > 0
            opacity: scene.shown

            Repeater {
                model: [
                    { icon: "camera-photo", text: i18nd("kernora-ui", "Screenshot"), run: () => { if (cards.currentItem) cards.currentItem.screenshot(); } },
                    { icon: "osd-sbs-left", text: i18nd("kernora-ui", "Split"), run: () => { if (cards.currentItem) scene.split(cards.currentItem.window); } }
                ]
                delegate: Rectangle {
                    id: action
                    required property var modelData
                    width: actionRow.implicitWidth + 32
                    height: 48
                    radius: 24
                    color: M3.dark ? M3.surfaceContainer : M3.surfaceBright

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

        MMenu {
            id: taskMenu
            parent: scene
        }
    }

    KWinComponents.ShortcutHandler {
        name: "Kernora Recents"
        text: i18nd("kernora-ui", "Recents")
        sequence: "Meta+W"
        onActivated: effect.toggle()
    }

    KWinComponents.ScreenEdgeHandler {
        enabled: true
        edge: KWinComponents.ScreenEdgeHandler.TopLeftEdge
        onActivated: effect.toggle()
    }
}
