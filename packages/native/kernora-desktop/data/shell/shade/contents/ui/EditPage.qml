/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import "m3"

Item {
    id: page

    property bool active: false
    readonly property alias entries: tileGrid.entries
    required property var tiles
    required property var names
    required property var icons
    property var symbols: ({})
    required property var categories
    required property var defaultLayout
    property bool confirmReset: false

    signal back()

    visible: opacity > 0
    opacity: active ? 1 : 0

    Behavior on opacity {
        NumberAnimation {
            duration: Math.round(M3.durationMedium2 * M3.motionScale)
            easing.type: Easing.Bezier
            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
        }
    }

    onActiveChanged: {
        confirmReset = false;
        scroller.contentY = 0;
    }

    Connections {
        target: tileGrid
        function onResetRequested(): void {
            page.confirmReset = true;
        }
        function onScrollToTopRequested(): void {
            scrollTop.restart();
        }
        function onDragPointChanged(): void {
            page.autoScroll();
        }
        function onDraggedChanged(): void {
            page.autoScroll();
        }
    }

    function autoScroll(): void {
        if (tileGrid.dragged.length === 0 || scrollTop.running) {
            autoScrolling.stop();
            return;
        }
        const y = scroller.mapFromItem(null, tileGrid.dragPoint.x, tileGrid.dragPoint.y).y;
        const bottom = Math.max(0, scroller.contentHeight - scroller.height);
        const target = y < 100 ? 0 : y > scroller.height - 100 ? bottom : -1;
        if (target < 0 || Math.abs(target - scroller.contentY) < 1) {
            autoScrolling.stop();
            return;
        }
        if (autoScrolling.running && autoScrolling.to === target) {
            return;
        }
        autoScrolling.stop();
        autoScrolling.to = target;
        autoScrolling.duration = Math.max(1, Math.round(Math.abs(target - scroller.contentY) * 2));
        autoScrolling.start();
    }

    NumberAnimation {
        id: autoScrolling
        target: scroller
        property: "contentY"
        easing.type: Easing.Linear
    }

    NumberAnimation {
        id: scrollTop
        target: scroller
        property: "contentY"
        to: 0
        duration: Math.max(1, Math.round(M3.durationMedium4 * M3.motionScale))
        easing.type: Easing.Bezier
        easing.bezierCurve: M3.easingEmphasizedDecelerate
    }

    EditTopBar {
        id: editBar
        x: 16
        width: parent.width - 32
        height: implicitHeight
        z: 1
        grid: tileGrid
        collapsed: Math.max(0, scroller.contentY)
        onBack: page.back()
    }

    Flickable {
        id: scroller
        anchors.top: editBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        contentWidth: width
        contentHeight: tileGrid.y + tileGrid.implicitHeight + 16
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        TileGrid {
            id: tileGrid
            x: 16
            y: Math.min(editBar.expandedHeight, Math.max(0, scroller.contentY))
            width: scroller.width - 32
            height: implicitHeight
            tiles: page.tiles
            names: page.names
            icons: page.icons
            symbols: page.symbols
            categories: page.categories
            defaultLayout: page.defaultLayout
            category: "PixelTiles"
            legacyCategory: "GooglebookTiles"
            googlebook: true
            gap: 6
            editing: page.active
            idle: !page.visible
            dragLayer: layer
        }
    }

    MScrollIndicator {
        flickable: scroller
        visible: scroller.contentHeight > scroller.height
    }

    Item {
        id: layer
        anchors.fill: parent
        z: 25
    }

    Item {
        id: dialog
        anchors.fill: parent
        z: 30
        opacity: page.confirmReset ? 1 : 0
        visible: opacity > 0

        Behavior on opacity {
            NumberAnimation { duration: M3.durationShort4; easing.type: Easing.Bezier; easing.bezierCurve: M3.easingStandard }
        }

        MouseArea {
            anchors.fill: parent
            onClicked: page.confirmReset = false
            onWheel: wheel => wheel.accepted = true
        }

        Rectangle {
            anchors.centerIn: parent
            width: Math.max(280, parent.width - 48)
            height: column.implicitHeight + 24 + 18
            radius: 28
            color: M3.surfaceContainerHigh
            scale: 0.9 + 0.1 * dialog.opacity

            MouseArea {
                anchors.fill: parent
            }

            ColumnLayout {
                id: column
                x: 24
                y: 24
                width: parent.width - 48
                spacing: 0

                MText {
                    Layout.fillWidth: true
                    role: "brandHeadlineSmall"
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: i18n("Reset all tiles?")
                }
                MText {
                    Layout.fillWidth: true
                    Layout.topMargin: 16
                    role: "plainBodyMedium"
                    color: M3.surfaceVariantContent
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: i18n("All Quick Settings tiles will reset to the device’s original settings")
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 32
                    spacing: 8

                    Item {
                        Layout.fillWidth: true
                    }
                    MButton {
                        variant: "text"
                        text: i18n("Cancel")
                        onClicked: page.confirmReset = false
                    }
                    MButton {
                        variant: "filled"
                        text: i18n("OK")
                        onClicked: {
                            tileGrid.reset();
                            page.confirmReset = false;
                        }
                    }
                }
            }
        }
    }
}
