/*
    SPDX-FileCopyrightText: 2015 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import org.kde.kirigami as Kirigami
import "m3"

Item {
    id: root

    property GridView view: null
    property var sections: []
    property int columns: 1

    readonly property int thumbHeight: 52
    readonly property real travel: Math.max(1, height - thumbHeight)
    readonly property real range: view ? Math.max(0, view.contentHeight + view.topMargin + view.bottomMargin - view.height) : 0
    readonly property bool dragging: mouse.dragging
    property int spotlight: -1

    property real thumbY: 0
    property bool detached: false
    property real lastContentY: 0
    property int target: -1
    property string letter: ""
    property real trackWidth: dragging ? 8 : 6
    readonly property color accent: M3.dark ? M3.accent1_100 : M3.accent1_600

    width: 32
    visible: range > 1

    Behavior on trackWidth {
        NumberAnimation {
            duration: root.ms(150)
            easing.type: Easing.InOutSine
        }
    }

    function ms(value: real): int {
        return Math.max(1, Math.round(value * M3.motionScale));
    }

    function reattach(): void {
        halt();
        detached = false;
        follow();
    }

    function halt(): void {
        glide.stop();
    }

    function follow(): void {
        if (!view) {
            return;
        }
        const dy = view.contentY - lastContentY;
        lastContentY = view.contentY;
        if (dragging) {
            return;
        }
        const scrolled = view.contentY - view.originY + view.topMargin;
        const at = range > 0 ? Math.max(0, Math.min(1, scrolled / range)) * travel : 0;
        if (!detached) {
            thumbY = at;
            return;
        }
        const gap = at - thumbY;
        if (gap * dy > 0) {
            const step = dy < 0 ? Math.max(dy * thumbY / at, gap)
                                : Math.min(dy * (travel - thumbY) / (travel - at), gap);
            thumbY = Math.max(0, Math.min(travel, thumbY + step));
        }
        if (Math.abs(at - thumbY) < 0.5) {
            thumbY = at;
            detached = false;
        }
    }

    function reveal(index: int): void {
        const top = view.originY - view.topMargin;
        const end = top + range;
        let to = end;
        if (index >= 0) {
            const header = view.headerItem ? view.headerItem.height : 0;
            const row = view.originY + header + Math.floor(index / columns) * view.cellHeight;
            const above = row - header;
            const below = row + view.cellHeight + view.bottomMargin - view.height;
            to = view.contentY > above ? above : Math.max(view.contentY, below);
        }
        to = Math.max(top, Math.min(end, to));
        glide.stop();
        const distance = to - view.contentY;
        const landing = Math.sign(distance) * Math.min(Math.abs(distance), view.height);
        seek.to = to - landing;
        seek.duration = Math.round(Math.abs(distance - landing) * 0.15625 * M3.motionScale);
        land.from = to - landing;
        land.to = to;
        land.duration = ms(Math.ceil(Math.abs(landing) * 0.15625) / 0.3356);
        glide.index = index;
        glide.start();
    }

    function drag(y: real): void {
        thumbY = Math.max(0, Math.min(travel, y - mouse.grip));
        const count = sections.length;
        if (count === 0) {
            return;
        }
        const next = Math.max(0, Math.min(count - 1, Math.floor(thumbY / travel * count)));
        letter = sections[next].name;
        if (next !== target) {
            target = next;
            reveal(sections[next].index);
        }
    }

    function release(): void {
        mouse.dragging = false;
        target = -1;
        spotlight = -1;
    }

    onViewChanged: reattach()
    onRangeChanged: follow()
    onTravelChanged: follow()
    onVisibleChanged: if (!visible) release()

    Connections {
        target: root.view
        function onContentYChanged(): void {
            root.follow();
        }
    }

    SequentialAnimation {
        id: glide

        property int index: -1

        NumberAnimation {
            id: seek
            target: root.view
            property: "contentY"
        }
        NumberAnimation {
            id: land
            target: root.view
            property: "contentY"
            easing.type: Easing.OutQuad
        }
        onFinished: {
            if (root.dragging) {
                root.spotlight = index;
            }
        }
    }

    Rectangle {
        x: root.width - 3 - width / 2
        width: root.trackWidth
        height: root.height
        radius: width / 2
        color: M3.withAlpha(M3.surfaceContent, 0.12)
    }

    Rectangle {
        x: root.width - 3 - width / 2
        y: root.thumbY
        width: root.trackWidth + 2
        height: root.thumbHeight
        radius: width / 2
        color: root.accent
    }

    Item {
        id: popup

        readonly property bool shown: root.dragging && root.letter.length > 0

        x: root.width - 19 - 75
        y: Math.max(0, root.thumbY + (root.trackWidth + 2) / 2 - height / 2)
        width: 62
        height: 62
        opacity: shown ? 1 : 0
        visible: opacity > 0

        Behavior on opacity {
            NumberAnimation {
                duration: root.ms(popup.shown ? 200 : 150)
                easing.type: Easing.InOutSine
            }
        }

        Kirigami.ShadowedRectangle {
            anchors.fill: parent
            rotation: -45
            color: root.accent
            corners {
                topLeftRadius: 31
                topRightRadius: 31
                bottomLeftRadius: 31
                bottomRightRadius: 6.2
            }
            shadow {
                size: 6
                xOffset: -1
                yOffset: 1
                color: Qt.rgba(0, 0, 0, 0.3)
            }
        }

        Text {
            anchors.centerIn: parent
            text: root.letter
            color: (M3.dark ? M3.lightScheme : M3.darkScheme).surfaceContent
            font.family: M3.headlineSmall.family
            font.pixelSize: 32
            font.weight: Font.Medium
            renderType: Text.QtRendering
        }
    }

    MouseArea {
        id: mouse

        property bool dragging: false
        property real grip: 0
        property real pressY: 0
        property real pressedAt: 0

        anchors.fill: parent
        preventStealing: true

        onPressed: event => {
            const inside = event.y - root.thumbY;
            if (inside < 0 || inside > root.thumbHeight) {
                event.accepted = false;
                return;
            }
            root.halt();
            pressY = event.y;
            grip = inside;
            pressedAt = Date.now();
        }
        onPositionChanged: event => {
            if (!dragging) {
                if (Date.now() - pressedAt <= 40) {
                    return;
                }
                grip += event.y - pressY;
                root.letter = "";
                dragging = true;
                root.detached = true;
            }
            root.drag(event.y);
        }
        onReleased: root.release()
        onCanceled: root.release()
    }
}
