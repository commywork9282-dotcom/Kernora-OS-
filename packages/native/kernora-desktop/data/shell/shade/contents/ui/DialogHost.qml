/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window
import "m3"

Item {
    id: host

    property string name: ""
    property bool open: false
    property bool floating: false
    property real presence: 1
    property Item source: null
    property Component page: null
    property real sideMargin: 16

    property real progress: 0
    property real contentFade: 0
    property real sourceFade: 1
    property real dim: 0
    readonly property bool blurred: loader.item !== null && loader.item.blurred === true
    readonly property real blur: blurred ? dim : 0
    property rect from: Qt.rect(0, 0, 0, 0)
    property real fromRadius: 28
    readonly property color fromColor: source && source.shapeColor !== undefined ? source.shapeColor : "transparent"
    readonly property real plateAlpha: loader.item ? loader.item.plateColor.a : 1
    readonly property real underlayAlpha: plateAlpha >= 1 || sourceFade >= 1 ? 1
        : 1 - (1 - sourceFade) * (1 - plateAlpha) / (1 - plateAlpha * (1 - sourceFade))

    readonly property real pageHeight: loader.item ? loader.item.implicitHeight : 0
    property real shownHeight: 0
    readonly property Component cover: loader.item ? loader.item.cover : null
    property Component shownCover: null
    property real spread: 0
    property real coverFade: 0
    property real underFade: 1

    readonly property real pageWidth: loader.item && loader.item.cardWidth !== undefined ? loader.item.cardWidth : width - 2 * sideMargin
    readonly property real pageShift: loader.item && loader.item.shift !== undefined ? loader.item.shift : 0
    readonly property rect window: Qt.rect((width - pageWidth) / 2, (height - shownHeight) / 2 + pageShift, pageWidth, shownHeight)
    readonly property rect card: Qt.rect(lerp(window.x, 0, spread), lerp(window.y, 0, spread), lerp(window.width, width, spread), lerp(window.height, height, spread))

    visible: name.length > 0

    function lerp(a: real, b: real, at: real): real {
        return a + (b - a) * at;
    }

    Binding {
        target: host.source
        property: "bare"
        value: true
        when: host.source !== null && host.source.bare !== undefined
    }

    function locate(): void {
        if (source) {
            const corner = source.mapToItem(host, 0, 0);
            from = Qt.rect(corner.x, corner.y, source.width, source.height);
            fromRadius = source.shapeRadius !== undefined ? source.shapeRadius : 28;
        } else {
            from = Qt.rect(card.x + card.width / 4, card.y + card.height / 4, card.width / 2, card.height / 2);
            fromRadius = 28;
        }
    }

    onCoverChanged: {
        if (!open) {
            return;
        }
        covering.stop();
        uncovering.stop();
        if (cover) {
            shownCover = cover;
            if (M3.motionScale <= 0) {
                spread = 1;
                coverFade = 1;
                underFade = 0;
            } else {
                covering.start();
            }
            coverLoader.forceActiveFocus();
        } else if (M3.motionScale <= 0) {
            uncover();
        } else {
            uncovering.start();
        }
    }

    function uncover(): void {
        covering.stop();
        uncovering.stop();
        shownCover = null;
        spread = 0;
        coverFade = 0;
        underFade = 1;
        if (open) {
            loader.forceActiveFocus();
        }
    }

    function show(what: string, component: Component, item: Item, afloat: bool): void {
        closing.stop();
        vanishing.stop();
        presence = 1;
        floating = afloat;
        opening.stop();
        grow.enabled = false;
        uncover();
        page = component;
        name = what;
        source = item;
        open = true;
        shownHeight = Qt.binding(() => host.pageHeight);
        locate();
        if (M3.motionScale <= 0) {
            progress = 1;
            contentFade = 1;
            sourceFade = 0;
            dim = 1;
            grow.enabled = false;
        } else {
            progress = 0;
            contentFade = 0;
            sourceFade = 1;
            dim = 0;
            opening.start();
        }
        loader.forceActiveFocus();
    }

    function hide(): void {
        if (!open) {
            return;
        }
        open = false;
        opening.stop();
        grow.enabled = false;
        if (M3.motionScale <= 0) {
            finish();
            return;
        }
        if (floating) {
            vanishing.start();
            return;
        }
        locate();
        closing.start();
    }

    function finish(): void {
        opening.stop();
        closing.stop();
        vanishing.stop();
        grow.enabled = false;
        open = false;
        floating = false;
        presence = 1;
        uncover();
        name = "";
        page = null;
        source = null;
        progress = 0;
        contentFade = 0;
        sourceFade = 1;
        dim = 0;
    }

    function back(): void {
        if (loader.item && loader.item.back()) {
            return;
        }
        hide();
    }

    ParallelAnimation {
        id: opening
        onFinished: grow.enabled = true
        NumberAnimation {
            target: host
            property: "dim"
            to: 1
            duration: Math.round(300 * M3.motionScale)
        }
        NumberAnimation {
            target: host
            property: "progress"
            to: 1
            duration: Math.round(500 * M3.motionScale)
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingEmphasized
        }
        NumberAnimation {
            target: host
            property: "sourceFade"
            to: 0
            duration: Math.round(150 * M3.motionScale)
            easing.type: Easing.Bezier
            easing.bezierCurve: [0, 0, 0.2, 1, 1, 1]
        }
        SequentialAnimation {
            PauseAnimation { duration: Math.round(150 * M3.motionScale) }
            NumberAnimation {
                target: host
                property: "contentFade"
                to: 1
                duration: Math.round(183 * M3.motionScale)
                easing.type: Easing.Bezier
                easing.bezierCurve: [0, 0, 0.6, 1, 1, 1]
            }
        }
    }

    ParallelAnimation {
        id: closing
        onFinished: host.finish()
        NumberAnimation {
            target: host
            property: "dim"
            to: 0
            duration: Math.round(300 * M3.motionScale)
        }
        NumberAnimation {
            target: host
            property: "progress"
            to: 0
            duration: Math.round(500 * M3.motionScale)
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingEmphasized
        }
        NumberAnimation {
            target: host
            property: "contentFade"
            to: 0
            duration: Math.round(150 * M3.motionScale)
            easing.type: Easing.Bezier
            easing.bezierCurve: [0, 0, 0.2, 1, 1, 1]
        }
        SequentialAnimation {
            PauseAnimation { duration: Math.round(150 * M3.motionScale) }
            NumberAnimation {
                target: host
                property: "sourceFade"
                to: 1
                duration: Math.round(183 * M3.motionScale)
                easing.type: Easing.Bezier
                easing.bezierCurve: [0, 0, 0.6, 1, 1, 1]
            }
        }
    }

    NumberAnimation {
        id: vanishing
        target: host
        property: "presence"
        to: 0
        duration: Math.round(90 * M3.motionScale)
        onFinished: host.finish()
    }

    ParallelAnimation {
        id: covering
        NumberAnimation {
            target: host
            property: "spread"
            to: 1
            duration: Math.round(500 * M3.motionScale)
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingEmphasized
        }
        NumberAnimation {
            target: host
            property: "underFade"
            to: 0
            duration: Math.round(150 * M3.motionScale)
            easing.type: Easing.Bezier
            easing.bezierCurve: [0, 0, 0.2, 1, 1, 1]
        }
        SequentialAnimation {
            PauseAnimation { duration: Math.round(150 * M3.motionScale) }
            NumberAnimation {
                target: host
                property: "coverFade"
                to: 1
                duration: Math.round(183 * M3.motionScale)
                easing.type: Easing.Bezier
                easing.bezierCurve: [0, 0, 0.6, 1, 1, 1]
            }
        }
    }

    ParallelAnimation {
        id: uncovering
        onFinished: host.uncover()
        NumberAnimation {
            target: host
            property: "spread"
            to: 0
            duration: Math.round(500 * M3.motionScale)
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingEmphasized
        }
        NumberAnimation {
            target: host
            property: "coverFade"
            to: 0
            duration: Math.round(150 * M3.motionScale)
            easing.type: Easing.Bezier
            easing.bezierCurve: [0, 0, 0.2, 1, 1, 1]
        }
        SequentialAnimation {
            PauseAnimation { duration: Math.round(150 * M3.motionScale) }
            NumberAnimation {
                target: host
                property: "underFade"
                to: 1
                duration: Math.round(183 * M3.motionScale)
                easing.type: Easing.Bezier
                easing.bezierCurve: [0, 0, 0.6, 1, 1, 1]
            }
        }
    }

    Behavior on shownHeight {
        id: grow
        enabled: false
        NumberAnimation {
            duration: Math.round(500 * M3.motionScale)
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingEmphasized
        }
    }

    Rectangle {
        id: shadow
        readonly property point corner: host.floating ? host.mapFromItem(null, 0, 0) : Qt.point(0, 0)
        x: corner.x
        y: corner.y
        width: host.floating ? host.Window.width : host.width
        height: host.floating ? host.Window.height : host.height
        bottomLeftRadius: host.floating ? 0 : 32
        bottomRightRadius: bottomLeftRadius
        color: M3.scrim
        opacity: 0.6 * host.dim * host.presence
    }

    MouseArea {
        anchors.fill: shadow
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onClicked: host.hide()
        onWheel: wheel => wheel.accepted = true
    }

    component FocusStop: Item {
        id: stop
        property real lowerRadius: 0
        z: 1
        activeFocusOnTab: host.open && host.shownCover === null && host.source !== null

        Rectangle {
            anchors.fill: parent
            bottomLeftRadius: stop.lowerRadius
            bottomRightRadius: stop.lowerRadius
            color: MShade.ripple
            opacity: stop.activeFocus ? 0.12 : 0
            Behavior on opacity {
                NumberAnimation {
                    duration: 80
                }
            }
        }
    }

    FocusStop {
        x: shadow.x
        y: shadow.y
        width: shadow.width
        height: shadow.height
        lowerRadius: shadow.bottomLeftRadius
        Keys.onReturnPressed: host.hide()
        Keys.onEnterPressed: host.hide()
        Keys.onSpacePressed: host.hide()
    }

    FocusStop {
        x: host.card.x - 16
        y: host.card.y - 16
        width: host.card.width + 32
        height: host.card.height + 32
    }

    Item {
        id: shell
        x: host.lerp(host.from.x, host.card.x, host.progress)
        y: host.lerp(host.from.y, host.card.y, host.progress)
        width: host.lerp(host.from.width, host.card.width, host.progress)
        height: host.lerp(host.from.height, host.card.height, host.progress)
        opacity: host.presence
        layer.enabled: host.presence < 1

        MPlateShadow {
            anchors.fill: parent
            visible: host.blurred
            radius: board.round
            opacity: board.opacity
        }

        Item {
            anchors.fill: parent
            visible: host.sourceFade > 0 && host.source !== null
            opacity: host.underlayAlpha

            Rectangle {
                anchors.fill: parent
                radius: board.round
                color: host.fromColor
            }
            ShaderEffectSource {
                width: host.from.width
                height: host.from.height
                anchors.centerIn: parent
                scale: host.from.width > 0 && host.from.height > 0 ? Math.min(shell.width / host.from.width, shell.height / host.from.height) : 1
                textureSize: Qt.size(Math.ceil(width * 2 * Screen.devicePixelRatio), Math.ceil(height * 2 * Screen.devicePixelRatio))
                sourceItem: host.source
                hideSource: host.source !== null
                live: true
            }
        }

        Rectangle {
            id: board
            readonly property real round: host.lerp(host.fromRadius, loader.item ? loader.item.plateRadius : 28, host.progress)
            anchors.fill: parent
            topLeftRadius: round * (1 - host.spread)
            topRightRadius: topLeftRadius
            bottomLeftRadius: host.lerp(round, 32, host.spread)
            bottomRightRadius: bottomLeftRadius
            color: loader.item ? loader.item.plateColor : M3.surfaceBright
            opacity: 1 - host.sourceFade

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
            }
        }

        Item {
            anchors.fill: parent
            clip: host.progress < 1 || loader.height > height
            opacity: host.contentFade * host.underFade
            visible: opacity > 0

            Loader {
                id: loader
                anchors.horizontalCenter: parent.horizontalCenter
                width: host.window.width
                focus: true
                sourceComponent: host.page
                onLoaded: {
                    item.limit = Qt.binding(() => host.height - 96);
                    item.focus = true;
                }
            }
            Connections {
                target: loader.item
                function onDismissed(): void {
                    host.hide();
                }
            }
        }

        Rectangle {
            anchors.fill: parent
            topLeftRadius: board.topLeftRadius
            topRightRadius: board.topRightRadius
            bottomLeftRadius: board.bottomLeftRadius
            bottomRightRadius: board.bottomRightRadius
            color: coverLoader.item ? coverLoader.item.background : M3.surfaceBright
            opacity: host.contentFade * host.coverFade
            visible: host.shownCover !== null

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
            }
            Item {
                anchors.fill: parent
                clip: host.spread < 1

                Loader {
                    id: coverLoader
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: host.width
                    height: host.height
                    focus: true
                    sourceComponent: host.shownCover
                }
            }
        }
    }

    DialogFocusTrap {
        scope: !host.open ? null : host.shownCover !== null ? coverLoader : host
    }
}
