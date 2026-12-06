/*
    SPDX-FileCopyrightText: 2023-2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Effects
import org.kde.plasma.core as PlasmaCore
import org.kde.kwin 3.0 as KWin
import org.kde.kirigami as Kirigami
import org.kernora.m3
import org.kernora.ui

KWin.TabBoxSwitcher {
    id: tabBox

    automaticallyHide: false

    function ms(value: real): int {
        return Math.max(1, Math.round(value * M3.motionScale));
    }

    function bezier(u: real, x1: real, y1: real, x2: real, y2: real): real {
        if (u <= 0 || u >= 1) {
            return Math.min(Math.max(u, 0), 1);
        }
        let t = u;
        for (let i = 0; i < 8; ++i) {
            const x = 3 * (1 - t) * (1 - t) * t * x1 + 3 * (1 - t) * t * t * x2 + t * t * t - u;
            const d = 3 * (1 - t) * (1 - t) * x1 + 6 * (1 - t) * t * (x2 - x1) + 3 * t * t * (1 - x2);
            if (Math.abs(x) < 1e-5 || d < 1e-6) {
                break;
            }
            t = Math.min(Math.max(t - x / d, 0), 1);
        }
        return 3 * (1 - t) * (1 - t) * t * y1 + 3 * (1 - t) * t * t * y2 + t * t * t;
    }

    function decelerate(u: real): real {
        return bezier(u, 0.05, 0.7, 0.1, 1);
    }

    function fluid(x: real): real {
        x *= 8;
        if (x < 1) {
            return x - (1 - Math.exp(-x));
        }
        return 0.36787944117 + (1 - Math.exp(1 - x)) * (1 - 0.36787944117);
    }

    function viscous(u: real): real {
        return fluid(u) / fluid(1);
    }

    component Ring: Rectangle {
        id: ring

        property bool lit: false
        property color tint: M3.secondary
        property real gap: 2
        property real stroke: 3
        property real corner: 18
        property real raw: 0
        readonly property real progress: curve(raw)
        readonly property real line: stroke * progress

        function curve(u: real): real {
            if (u <= 0 || u >= 1) {
                return Math.min(Math.max(u, 0), 1);
            }
            let t = u;
            for (let i = 0; i < 8; ++i) {
                const x = 3 * (1 - t) * (1 - t) * t * 0.05 + 3 * (1 - t) * t * t * 0.1 + t * t * t - u;
                const d = 3 * (1 - t) * (1 - t) * 0.05 + 6 * (1 - t) * t * 0.05 + 3 * t * t * 0.9;
                if (Math.abs(x) < 1e-5 || d < 1e-6) {
                    break;
                }
                t = Math.min(Math.max(t - x / d, 0), 1);
            }
            return 3 * (1 - t) * (1 - t) * t * 0.7 + 3 * (1 - t) * t * t + t * t * t;
        }

        function fadeTo(on: bool): void {
            fade.stop();
            fade.to = on ? 1 : 0;
            fade.duration = Math.max(1, Math.round((on ? 300 : 133) * M3.motionScale));
            fade.start();
        }

        function paint(next: color): void {
            if (raw > 0) {
                shade.stop();
                shade.to = next;
                shade.duration = Math.max(1, Math.round(300 * M3.motionScale));
                shade.start();
            } else {
                shade.stop();
                tint = next;
            }
        }

        onLitChanged: fadeTo(lit)
        Component.onCompleted: if (lit) fadeTo(true)

        anchors.fill: parent
        anchors.margins: -(gap + line)
        radius: corner + line
        color: "transparent"
        border.width: line
        border.color: tint
        opacity: progress
        visible: progress > 0

        NumberAnimation {
            id: fade
            target: ring
            property: "raw"
            easing.type: Easing.InOutSine
        }

        ColorAnimation {
            id: shade
            target: ring
            property: "tint"
            easing.type: Easing.InOutSine
        }
    }

    Instantiator {
        active: tabBox.visible
        delegate: PlasmaCore.Dialog {
            id: dialog

            property bool kernoraOwnMotion: true

            location: PlasmaCore.Types.Floating
            backgroundHints: PlasmaCore.Dialog.NoBackground
            visible: true
            flags: Qt.FramelessWindowHint | Qt.X11BypassWindowManagerHint
            x: tabBox.screenGeometry.x
            y: tabBox.screenGeometry.y + 56 - root.above

            mainItem: FocusScope {
                id: root

                readonly property int above: 40
                readonly property int below: 60
                readonly property int spacing: 16
                readonly property bool landscape: tabBox.screenGeometry.width >= tabBox.screenGeometry.height
                readonly property bool empty: cards.count === 0

                property int phase: 0
                property int lastIndex: -1
                property int focusIndex: -1
                property real viewAlpha: 0
                property real revealRaw: 0
                readonly property real reveal: tabBox.decelerate(revealRaw)
                property bool revealed: false
                property real shiftX: 0
                property real shiftY: 0
                property real contentAlpha: 0
                property real lastScroll: 0
                property real scrollFrom: 0
                property real scrollTo: 0
                property real scrollRaw: 0

                width: tabBox.screenGeometry.width
                height: above + pane.height + below
                focus: true

                function restart(): void {
                    closeAnim.stop();
                    openAnim.stop();
                    scrollAnim.stop();
                    phase = 0;
                    viewAlpha = 0;
                    revealRaw = 0;
                    revealed = false;
                    shiftX = -32;
                    shiftY = -40;
                    contentAlpha = 0;
                    focusIndex = -1;
                    lastScroll = 0;
                    scroller.contentX = 0;
                    lastIndex = tabBox.currentIndex;
                    delay.restart();
                }

                function open(): void {
                    delay.stop();
                    phase = 1;
                    moveFocus(-1, lastIndex);
                    openAnim.start();
                }

                function finishOpen(): void {
                    if (phase === 0) {
                        open();
                    }
                    if (phase === 1) {
                        openAnim.complete();
                        opened();
                    }
                }

                function opened(): void {
                    phase = 2;
                    revealed = true;
                }

                function close(): void {
                    delay.stop();
                    if (phase === 0 || phase === 4) {
                        phase = 4;
                        Qt.callLater(finish);
                        return;
                    }
                    openAnim.stop();
                    phase = 3;
                    closeAnim.start();
                }

                function finish(): void {
                    if (phase === 4 && tabBox.visible) {
                        tabBox.visible = false;
                    }
                }

                function cardAt(index: int): Item {
                    return index >= 0 && index < cards.count ? cards.itemAt(index) : null;
                }

                function moveFocus(from: int, to: int): void {
                    if (root.empty) {
                        return;
                    }
                    const target = cardAt(to);
                    if (!target) {
                        return;
                    }
                    row.forceLayout();
                    focusIndex = to;
                    if (from === -1) {
                        const first = to === 0 ? 0 : (cardAt(to - 1) ? to - 1 : to);
                        const truncate = first !== 0 && first !== to;
                        const anchor = cardAt(first);
                        scrollAnim.stop();
                        scroller.contentX = clampScroll(anchor.x - spacing + (truncate ? Math.floor(anchor.width / 2) : 0));
                    } else if (to > from || to === 0) {
                        if (truncated(target)) {
                            smoothScroll(target.x - spacing);
                        }
                    } else if (truncated(target)) {
                        smoothScroll(target.x + target.width + spacing - scroller.width);
                    }
                }

                function truncated(target: Item): bool {
                    return target.x + target.width + spacing > scroller.contentX + scroller.width
                        || Math.max(0, target.x - spacing) < scroller.contentX;
                }

                function clampScroll(value: real): real {
                    return Math.round(Math.min(Math.max(value, 0), Math.max(0, row.width - scroller.width)));
                }

                function smoothScroll(value: real): void {
                    const to = clampScroll(value);
                    const now = Date.now();
                    scrollAnim.stop();
                    if (now - lastScroll > 250) {
                        scrollFrom = scroller.contentX;
                        scrollTo = to;
                        scrollRaw = 0;
                        scrollAnim.start();
                    } else {
                        scroller.contentX = to;
                    }
                    lastScroll = now;
                }

                function step(delta: int): void {
                    if (cards.count === 0) {
                        return;
                    }
                    tabBox.currentIndex = (tabBox.currentIndex + delta + cards.count) % cards.count;
                }

                onScrollRawChanged: scroller.contentX = scrollFrom + (scrollTo - scrollFrom) * tabBox.viscous(scrollRaw)

                Component.onCompleted: restart()

                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Left) {
                        step(-1);
                    } else if (event.key === Qt.Key_Right) {
                        step(1);
                    } else {
                        return;
                    }
                    event.accepted = true;
                }

                Connections {
                    target: tabBox
                    function onAboutToShow() {
                        root.restart();
                    }
                    function onAboutToHide() {
                        root.close();
                    }
                    function onCurrentIndexChanged() {
                        const to = tabBox.currentIndex;
                        const from = root.lastIndex;
                        if (root.phase >= 3) {
                            return;
                        }
                        root.lastIndex = to;
                        if (from === to) {
                            return;
                        }
                        if (root.phase !== 2) {
                            root.finishOpen();
                        }
                        root.moveFocus(from, to);
                    }
                }

                Timer {
                    id: delay
                    interval: tabBox.ms(400)
                    onTriggered: root.open()
                }

                NumberAnimation {
                    id: scrollAnim
                    target: root
                    property: "scrollRaw"
                    from: 0
                    to: 1
                    duration: 250
                }

                ParallelAnimation {
                    id: openAnim
                    NumberAnimation {
                        target: root
                        property: "viewAlpha"
                        from: 0
                        to: 1
                        duration: tabBox.ms(83)
                        easing.type: Easing.InOutSine
                    }
                    NumberAnimation {
                        target: root
                        property: "revealRaw"
                        from: 0
                        to: 1
                        duration: tabBox.ms(333)
                        easing.type: Easing.InOutSine
                    }
                    NumberAnimation {
                        target: root
                        property: "shiftX"
                        from: -32
                        to: 0
                        duration: tabBox.ms(500)
                        easing.type: Easing.BezierSpline
                        easing.bezierCurve: [0.05, 0, 0.133333, 0.06, 0.166666, 0.4, 0.208333, 0.82, 0.25, 1, 1, 1]
                    }
                    NumberAnimation {
                        target: root
                        property: "shiftY"
                        from: -40
                        to: 0
                        duration: tabBox.ms(333)
                        easing.type: Easing.Bezier
                        easing.bezierCurve: [0.05, 0.7, 0.1, 1, 1, 1]
                    }
                    SequentialAnimation {
                        PauseAnimation {
                            duration: tabBox.ms(83)
                        }
                        NumberAnimation {
                            target: root
                            property: "contentAlpha"
                            from: 0
                            to: 1
                            duration: tabBox.ms(83)
                            easing.type: Easing.InOutSine
                        }
                    }
                    onFinished: if (root.phase === 1) root.opened()
                }

                ParallelAnimation {
                    id: closeAnim
                    SequentialAnimation {
                        PauseAnimation {
                            duration: tabBox.ms(67)
                        }
                        NumberAnimation {
                            target: root
                            property: "viewAlpha"
                            from: 1
                            to: 0
                            duration: tabBox.ms(83)
                            easing.type: Easing.InOutSine
                        }
                    }
                    NumberAnimation {
                        target: root
                        property: "shiftY"
                        from: 0
                        to: -40
                        duration: tabBox.ms(333)
                        easing.type: Easing.Bezier
                        easing.bezierCurve: [0.3, 0, 0.8, 0.15, 1, 1]
                    }
                    NumberAnimation {
                        target: root
                        property: "contentAlpha"
                        from: 1
                        to: 0
                        duration: tabBox.ms(83)
                        easing.type: Easing.InOutSine
                    }
                    onFinished: {
                        if (root.phase === 3) {
                            root.phase = 4;
                            Qt.callLater(root.finish);
                        }
                    }
                }

                Item {
                    id: pane

                    x: root.spacing
                    y: root.above
                    width: root.width - root.spacing * 2
                    height: root.empty ? 136 : 168
                    opacity: root.viewAlpha
                    Accessible.role: Accessible.Pane
                    Accessible.name: i18nd("kernora-ui", "Recent apps")

                    Rectangle {
                        id: plate
                        anchors.fill: parent
                        radius: 28
                        color: M3.surfaceBright
                        visible: false
                    }

                    MultiEffect {
                        anchors.fill: plate
                        source: plate
                        visible: root.revealed
                        shadowEnabled: true
                        shadowColor: "#000000"
                        shadowOpacity: M3.dark ? 51 / 255 : 25 / 255
                        shadowBlur: 1
                        blurMax: 40
                        shadowHorizontalOffset: 0
                        shadowVerticalOffset: 10
                    }

                    Item {
                        id: revealMask
                        anchors.fill: parent
                        visible: false
                        layer.enabled: true
                        layer.smooth: true

                        Rectangle {
                            width: parent.width
                            height: parent.height * (0.45 + 0.55 * root.reveal)
                            radius: 28 * (0.25 + 0.75 * root.reveal)
                            antialiasing: true
                        }
                    }

                    Item {
                        id: body
                        anchors.fill: parent
                        layer.enabled: true
                        layer.smooth: true
                        layer.effect: MultiEffect {
                            maskEnabled: true
                            maskSource: revealMask
                            maskThresholdMin: 0.5
                            maskSpreadAtMin: 1.0
                        }

                        Rectangle {
                            anchors.fill: parent
                            radius: 28
                            color: M3.surfaceBright
                            border.width: 1
                            border.color: Qt.alpha(M3.outline, 51 / 255)
                        }

                        Flickable {
                            id: scroller
                            x: root.shiftX
                            y: root.shiftY
                            width: Math.min(row.width, pane.width)
                            height: pane.height
                            opacity: root.contentAlpha
                            visible: !root.empty
                            clip: true
                            contentWidth: row.width
                            contentHeight: height
                            flickableDirection: Flickable.HorizontalFlick
                            boundsBehavior: Flickable.StopAtBounds
                            pixelAligned: true

                            onMovementStarted: scrollAnim.stop()

                            Row {
                                id: row
                                padding: root.spacing
                                spacing: root.spacing

                                Repeater {
                                    id: cards
                                    model: tabBox.model

                                    delegate: Item {
                                        id: card

                                        required property int index
                                        required property var model
                                        readonly property real frameWidth: thumb.implicitWidth
                                        readonly property real frameHeight: thumb.implicitHeight
                                        readonly property bool known: frameWidth > 0 && frameHeight > 0
                                        readonly property bool square: known
                                            && (Math.abs(frameWidth / frameHeight - 1) <= 0.05
                                                || (frameWidth > frameHeight) !== root.landscape)
                                        readonly property real cover: known ? Math.max(width / frameWidth, height / frameHeight) : 1
                                        readonly property bool focused: index === root.focusIndex
                                        readonly property bool hovered: pointer.containsMouse

                                        width: square ? 136 : Math.round(root.landscape ? 217.6 : 104)
                                        height: 136
                                        Accessible.role: Accessible.ListItem
                                        Accessible.name: model.caption

                                        onFocusedChanged: ring.paint(focused || !hovered ? M3.secondary : M3.primary)
                                        onHoveredChanged: ring.paint(hovered || !focused ? M3.primary : M3.secondary)

                                        RoundedClip {
                                            anchors.fill: parent
                                            radius: 16

                                            Rectangle {
                                                anchors.fill: parent
                                                color: "#ffffff"
                                            }

                                            KWin.WindowThumbnail {
                                                id: thumb
                                                anchors.centerIn: parent
                                                width: card.known ? card.frameWidth * card.cover : parent.width
                                                height: card.known ? card.frameHeight * card.cover : parent.height
                                                wId: card.model.windowId
                                            }

                                            Rectangle {
                                                anchors.fill: parent
                                                color: "#29000000"
                                            }
                                        }

                                        Kirigami.Icon {
                                            anchors.centerIn: parent
                                            width: 52
                                            height: 52
                                            source: card.model.icon
                                        }

                                        Ring {
                                            id: ring
                                            lit: card.focused || card.hovered
                                        }

                                        MouseArea {
                                            id: pointer
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            onClicked: tabBox.model.activate(card.index)
                                        }
                                    }
                                }
                            }
                        }

                        Item {
                            x: root.shiftX
                            y: root.shiftY
                            width: pane.width
                            height: pane.height
                            opacity: root.contentAlpha
                            visible: root.empty

                            Column {
                                anchors.centerIn: parent
                                spacing: 8

                                MIcon {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    size: 24
                                    source: "preferences-desktop-virtual"
                                    color: M3.surfaceContent
                                }

                                MText {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    role: "labelLarge"
                                    color: M3.surfaceContent
                                    text: i18nd("kernora-ui", "No recent items")
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
