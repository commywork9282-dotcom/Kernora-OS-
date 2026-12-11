/*
    SPDX-FileCopyrightText: 2016 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PC3

Item {
    id: root

    readonly property real itemWidth: 216
    readonly property real itemHeight: 52
    readonly property real gap: 2
    readonly property real outerRadius: 24
    readonly property real innerRadius: 0
    readonly property real arrowWidth: 12
    readonly property real arrowHeight: 10
    readonly property real arrowCenter: 26
    readonly property real arrowSpace: 13
    readonly property real headerTouch: 48
    readonly property bool rtl: Qt.application.layoutDirection === Qt.RightToLeft

    property Item target: null
    property var header: []
    property var groups: []
    property bool shown: false
    property bool above: true
    property bool leftAligned: true
    property bool arrowShown: true
    property real menuScale: 1
    property real contentOpacity: 1
    property bool keyboardUsed: false
    property int focusIndex: -1

    readonly property real menuWidth: Math.max(itemWidth, header.length * headerTouch)
    readonly property var entries: {
        const list = [];
        for (const item of header) {
            list.push(item);
        }
        for (const group of groups) {
            for (const item of group) {
                list.push(item);
            }
        }
        return list;
    }

    signal closed()

    visible: shown || closeAnimation.running

    function ms(value: real): int {
        return Math.max(1, Math.round(value * M3.motionScale));
    }

    function measuredHeight(): real {
        let height = header.length > 0 ? itemHeight : 0;
        for (const group of groups) {
            height += group.length * itemHeight;
        }
        return height;
    }

    function containerCount(): int {
        return (header.length > 0 ? 1 : 0) + groups.length;
    }

    function place(rect: rect): void {
        const width = menuWidth;
        const measured = measuredHeight();
        const margins = (containerCount() - 1) * gap;
        let height = measured + arrowSpace + margins;
        const offset = rect.width / 2 - arrowCenter;

        let left = !rtl;
        let x = left ? rect.x + offset : rect.x + rect.width - width - offset;
        const fitsLeft = rect.x + offset + width < root.width;
        const fitsRight = rect.x + rect.width - width - offset > 0;
        let centreH = false;
        if (left ? !fitsLeft : !fitsRight) {
            left = !left;
            x = left ? rect.x + offset : rect.x + rect.width - width - offset;
            centreH = left ? !fitsLeft : !fitsRight;
        }

        let y = rect.y - height;
        let isAbove = y > 0;
        if (!isAbove) {
            y = rect.y + rect.height + arrowSpace;
            height -= arrowSpace;
        }
        let top = isAbove ? y - margins : y;
        let centreV = false;
        if (y + height > root.height) {
            centreV = true;
            const rightSide = rect.x + rect.width;
            const leftSide = rect.x - width;
            if (!rtl) {
                left = rightSide + width < root.width;
                x = left ? rightSide : leftSide;
            } else {
                left = !(leftSide > 0);
                x = left ? rightSide : leftSide;
            }
            isAbove = true;
            top = root.height / 2 - (measured + margins) / 2;
        }
        if (centreH || x < 0 || x + width > root.width) {
            x = root.width / 2 - width / 2;
            centreH = true;
        }

        leftAligned = left;
        above = isAbove;
        arrowShown = !centreH && !centreV;
        menu.x = Math.round(x);
        menu.y = Math.round(top);
    }

    function openShortcuts(anchor: Item, rect: rect, system: var, shortcuts: var): bool {
        const deep = (shortcuts || []).slice(0, 4);
        let headerItems = [];
        const groupItems = [];
        if (deep.length > 0 && deep.length + system.length > 6) {
            headerItems = system.filter(item => item.collapsible);
            const rest = system.filter(item => !item.collapsible);
            if (rest.length > 0) {
                groupItems.push(rest);
            }
        } else if (system.length > 0) {
            groupItems.push(system);
        }
        if (deep.length > 0) {
            groupItems.push(deep);
        }
        if (headerItems.length === 0 && groupItems.length === 0) {
            return false;
        }
        openFor(anchor, rect, headerItems, groupItems);
        return true;
    }

    function openFor(anchor: Item, rect: rect, headerItems: var, groupItems: var): void {
        openAnimation.stop();
        closeAnimation.stop();
        target = anchor;
        header = headerItems;
        groups = groupItems;
        place(rect);
        keyboardUsed = false;
        focusIndex = -1;
        menuScale = 0.5;
        menu.opacity = 0;
        contentOpacity = 0;
        shown = true;
        root.forceActiveFocus();
        openAnimation.restart();
    }

    function close(): void {
        if (!shown) {
            return;
        }
        shown = false;
        openAnimation.stop();
        closeAnimation.restart();
        root.closed();
    }

    function closeNow(): void {
        if (!shown && !closeAnimation.running) {
            return;
        }
        const wasShown = shown;
        shown = false;
        openAnimation.stop();
        closeAnimation.stop();
        menu.opacity = 0;
        if (wasShown) {
            root.closed();
        }
    }

    function activate(item: var): void {
        if (!shown || !item) {
            return;
        }
        close();
        item.action();
    }

    function overTarget(x: real, y: real): bool {
        if (!target) {
            return false;
        }
        const point = target.mapFromItem(root, x, y);
        return point.x >= 0 && point.y >= 0 && point.x < target.width && point.y < target.height;
    }

    Keys.onPressed: event => {
        if (!shown) {
            return;
        }
        const count = entries.length;
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back || event.key === Qt.Key_Menu) {
            close();
            event.accepted = true;
        } else if (event.key === Qt.Key_Down || event.key === Qt.Key_Tab) {
            keyboardUsed = true;
            focusIndex = (focusIndex + 1) % count;
            event.accepted = true;
        } else if (event.key === Qt.Key_Up || event.key === Qt.Key_Backtab) {
            keyboardUsed = true;
            focusIndex = focusIndex <= 0 ? count - 1 : focusIndex - 1;
            event.accepted = true;
        } else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space)
                   && focusIndex >= 0) {
            activate(entries[focusIndex]);
            event.accepted = true;
        } else {
            event.accepted = true;
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        enabled: root.shown
        onPressed: mouse => {
            mouse.accepted = !root.overTarget(mouse.x, mouse.y);
            root.close();
        }
        onWheel: wheel => {
            wheel.accepted = true;
            root.close();
        }
    }

    Shape {
        id: arrow

        visible: root.arrowShown
        width: root.arrowWidth
        height: root.arrowHeight
        x: menu.x + (root.leftAligned ? root.arrowCenter - root.arrowWidth / 2
                                      : root.menuWidth - root.arrowCenter - root.arrowWidth / 2)
        y: root.above ? menu.y + menu.height - 1 : menu.y - root.arrowHeight + 1
        opacity: menu.opacity
        preferredRendererType: Shape.CurveRenderer

        readonly property real theta: Math.atan(root.arrowWidth / (2 * root.arrowHeight))
        readonly property real tip: 2
        readonly property real along: tip / Math.tan(theta)
        readonly property real sideX: along * Math.sin(theta)
        readonly property real sideY: root.arrowHeight - along * Math.cos(theta)

        transform: Scale {
            origin.y: root.arrowHeight / 2
            yScale: root.above ? 1 : -1
        }

        ShapePath {
            strokeWidth: -1
            fillColor: M3.surfaceContainer
            startX: 0
            startY: 0
            PathLine {
                x: root.arrowWidth
                y: 0
            }
            PathLine {
                x: root.arrowWidth / 2 + arrow.sideX
                y: arrow.sideY
            }
            PathArc {
                x: root.arrowWidth / 2 - arrow.sideX
                y: arrow.sideY
                radiusX: arrow.tip
                radiusY: arrow.tip
                direction: PathArc.Clockwise
            }
            PathLine {
                x: 0
                y: 0
            }
        }
    }

    Item {
        id: menu

        width: root.menuWidth
        height: column.implicitHeight
        visible: root.shown || closeAnimation.running
        opacity: 0

        transform: Scale {
            origin.x: root.leftAligned ? root.arrowCenter : root.menuWidth - root.arrowCenter
            origin.y: root.above ? menu.height : 0
            xScale: root.menuScale
            yScale: root.menuScale
        }

        Accessible.role: Accessible.PopupMenu

        Column {
            id: column
            width: root.menuWidth
            spacing: root.gap

            Item {
                id: headerRow

                visible: root.header.length > 0
                width: root.menuWidth
                height: root.itemHeight

                Kirigami.ShadowedRectangle {
                    anchors.fill: parent
                    color: M3.surfaceContainer
                    radius: root.outerRadius
                    shadow.size: 6
                    shadow.yOffset: 1
                    shadow.color: Qt.rgba(0, 0, 0, M3.dark ? 0.32 : 0.14)
                }

                Repeater {
                    model: root.header

                    delegate: Item {
                        id: headerButton

                        required property var modelData
                        required property int index
                        readonly property int count: root.header.length
                        readonly property real spread: count > 1
                            ? (root.menuWidth - count * root.headerTouch) / (count - 1) : 0
                        readonly property real start: index === 0 ? 16 : index === count - 1 ? 12 : 14
                        readonly property real logicalX: index * (root.headerTouch + spread)

                        x: root.rtl ? root.menuWidth - logicalX - width : logicalX
                        y: (root.itemHeight - height) / 2
                        width: root.headerTouch
                        height: root.headerTouch
                        opacity: root.contentOpacity

                        MStateLayer {
                            anchors.centerIn: glyph
                            width: 40
                            height: 40
                            radius: 20
                            color: M3.surfaceContent
                            hovered: headerPointer.containsMouse
                            pressed: headerPointer.pressed
                            focused: root.keyboardUsed && root.focusIndex === headerButton.index
                            pressPoint: Qt.point(headerPointer.mouseX - x, headerPointer.mouseY - y)
                        }

                        MIcon {
                            id: glyph
                            x: root.rtl ? parent.width - headerButton.start - width : headerButton.start
                            anchors.verticalCenter: parent.verticalCenter
                            size: 20
                            source: headerButton.modelData.icon
                            color: M3.surfaceContent
                        }

                        MouseArea {
                            id: headerPointer
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: root.activate(headerButton.modelData)
                        }

                        PC3.ToolTip.text: headerButton.modelData.text
                        PC3.ToolTip.visible: headerPointer.containsMouse && !headerPointer.pressed
                        PC3.ToolTip.delay: Kirigami.Units.toolTipDelay

                        Accessible.role: Accessible.MenuItem
                        Accessible.name: headerButton.modelData.text
                    }
                }
            }

            Repeater {
                model: root.groups

                delegate: Item {
                    id: group

                    required property var modelData
                    required property int index
                    readonly property int offset: {
                        let value = root.header.length;
                        for (let i = 0; i < index; ++i) {
                            value += root.groups[i].length;
                        }
                        return value;
                    }

                    width: root.menuWidth
                    height: group.modelData.length * root.itemHeight

                    Kirigami.ShadowedRectangle {
                        anchors.fill: parent
                        color: M3.surfaceContainer
                        radius: root.outerRadius
                        shadow.size: 6
                        shadow.yOffset: 1
                        shadow.color: Qt.rgba(0, 0, 0, M3.dark ? 0.32 : 0.14)
                    }

                    Repeater {
                        model: group.modelData

                        delegate: Item {
                            id: row

                            required property var modelData
                            required property int index
                            readonly property bool first: index === 0
                            readonly property bool last: index === group.modelData.length - 1
                            readonly property real topRadius: first ? root.outerRadius : root.innerRadius
                            readonly property real bottomRadius: last ? root.outerRadius : root.innerRadius
                            readonly property bool deep: !!modelData.deep
                            readonly property real textStart: deep ? 54 : 44

                            y: index * root.itemHeight
                            width: root.menuWidth
                            height: root.itemHeight

                            MStateLayer {
                                anchors.fill: parent
                                topLeftRadius: row.topRadius
                                topRightRadius: row.topRadius
                                bottomLeftRadius: row.bottomRadius
                                bottomRightRadius: row.bottomRadius
                                color: M3.surfaceContent
                                hovered: pointer.containsMouse
                                pressed: pointer.pressed
                                focused: root.keyboardUsed && root.focusIndex === group.offset + row.index
                                pressPoint: Qt.point(pointer.mouseX, pointer.mouseY)
                            }

                            Item {
                                anchors.fill: parent
                                opacity: root.contentOpacity

                                MIcon {
                                    visible: !row.deep
                                    x: root.rtl ? parent.width - 16 - width : 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    size: 20
                                    source: row.deep ? "" : row.modelData.icon
                                    color: M3.surfaceContent
                                }

                                Item {
                                    visible: row.deep
                                    x: root.rtl ? parent.width - 10 - width : 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 35
                                    height: 35

                                    Rectangle {
                                        anchors.centerIn: parent
                                        visible: !!row.modelData.themed
                                        width: 32
                                        height: 32
                                        radius: 16
                                        color: M3.primaryContainer

                                        MIcon {
                                            anchors.centerIn: parent
                                            size: 18
                                            source: row.modelData.themed ? row.modelData.icon : ""
                                            color: M3.primaryContainerContent
                                        }
                                    }

                                    Kirigami.Icon {
                                        anchors.centerIn: parent
                                        visible: row.deep && !row.modelData.themed
                                        width: 32
                                        height: 32
                                        source: row.deep && !row.modelData.themed ? row.modelData.icon : ""
                                        animated: false
                                        roundToIconSize: false
                                    }
                                }

                                MText {
                                    x: root.rtl ? 14 : row.textStart
                                    width: parent.width - row.textStart - 14
                                    anchors.verticalCenter: parent.verticalCenter
                                    role: "labelLarge"
                                    text: row.modelData.text
                                    color: M3.surfaceContent
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                    horizontalAlignment: Text.AlignLeft
                                }
                            }

                            MouseArea {
                                id: pointer
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: root.activate(row.modelData)
                            }

                            Accessible.role: Accessible.MenuItem
                            Accessible.name: row.modelData.text
                        }
                    }
                }
            }
        }
    }

    ParallelAnimation {
        id: openAnimation

        SequentialAnimation {
            NumberAnimation {
                target: root
                property: "menuScale"
                from: 0.5
                to: 1.02
                duration: root.ms(200)
                easing.type: Easing.Bezier
                easing.bezierCurve: [0.05, 0.7, 0.1, 1, 1, 1]
            }
            NumberAnimation {
                target: root
                property: "menuScale"
                from: 1.02
                to: 1
                duration: root.ms(200)
                easing.type: Easing.Bezier
                easing.bezierCurve: [0.3, 0, 0.33, 1, 1, 1]
            }
        }
        NumberAnimation {
            target: menu
            property: "opacity"
            from: 0
            to: 1
            duration: root.ms(83)
        }
        NumberAnimation {
            target: root
            property: "contentOpacity"
            from: 0
            to: 1
            duration: root.ms(83)
        }
    }

    ParallelAnimation {
        id: closeAnimation

        NumberAnimation {
            target: root
            property: "menuScale"
            to: 0.5
            duration: root.ms(233)
            easing.type: Easing.Bezier
            easing.bezierCurve: [0.3, 0, 0.8, 0.15, 1, 1]
        }
        SequentialAnimation {
            PauseAnimation {
                duration: root.ms(150)
            }
            NumberAnimation {
                target: menu
                property: "opacity"
                to: 0
                duration: root.ms(83)
            }
        }
        SequentialAnimation {
            PauseAnimation {
                duration: root.ms(150)
            }
            NumberAnimation {
                target: root
                property: "contentOpacity"
                to: 0
                duration: root.ms(83)
            }
        }
    }
}
