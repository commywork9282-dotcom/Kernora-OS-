/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Effects
import org.kde.plasma.components as PC3

Item {
    id: root

    property string icon
    property string iconOn
    property string symbol
    property bool symbolOn: checked && available
    property string symbolMode: symbolOn ? "on" : "off"
    property Component glyph: null
    property string title
    property string subtitle
    property bool checked: false
    property bool available: true
    property bool hasDetails: false
    property bool compact: false
    property bool toggleable: true
    property real squish: 1

    readonly property bool bounceOnPress: !M3.classic && toggleable && available && (compact || !split)
    readonly property bool pressing: mouse.pressed
    property real iconBounce: 1
    property real textBounce: 1

    function contentBounce(): void {
        if (M3.classic || M3.motionScale <= 0) {
            return;
        }
        if (compact) {
            iconBounceAnimation.restart();
        } else {
            textBounceAnimation.restart();
        }
    }

    SequentialAnimation {
        id: iconBounceAnimation
        NumberAnimation { target: root; property: "iconBounce"; to: 1.1; duration: Math.round(167 * M3.motionScale); easing.type: Easing.Bezier; easing.bezierCurve: [0.05, 0, 0, 1, 1, 1] }
        NumberAnimation { target: root; property: "iconBounce"; to: 1; duration: Math.round(167 * M3.motionScale); easing.type: Easing.Bezier; easing.bezierCurve: [1, 0, 0.95, 1, 1, 1] }
    }
    SequentialAnimation {
        id: textBounceAnimation
        NumberAnimation { target: root; property: "textBounce"; to: 1.06; duration: Math.round(167 * M3.motionScale); easing.type: Easing.Bezier; easing.bezierCurve: [0.05, 0, 0, 1, 1, 1] }
        NumberAnimation { target: root; property: "textBounce"; to: 1; duration: Math.round(167 * M3.motionScale); easing.type: Easing.Bezier; easing.bezierCurve: [1, 0, 0.95, 1, 1, 1] }
    }

    signal toggled()
    signal flipped()
    signal detailsRequested()
    signal settingsRequested()

    readonly property real shapeRadius: container.radius
    property color shapeColor: bodyColor
    property bool bare: false
    Behavior on shapeColor { enabled: !root.calm; Fade {} }

    function activateLong(): void {
        if (hasDetails && compact && available) {
            detailsRequested();
        } else {
            settingsRequested();
        }
    }

    implicitWidth: M3.classic ? 80 : 180
    implicitHeight: M3.classic ? 100 : 72
    activeFocusOnTab: !editLook

    Accessible.role: Accessible.CheckBox
    Accessible.name: title
    Accessible.description: subtitle
    Accessible.checkable: true
    Accessible.checked: checked
    Accessible.onPressAction: activate()

    function activate(): void {
        if (available) {
            toggled();
            if (compact && toggleable) {
                flipped();
            }
        }
    }

    Keys.onSpacePressed: activate()
    Keys.onReturnPressed: activate()
    Keys.onMenuPressed: {
        if (!M3.classic) {
            activateLong();
        } else if (hasDetails) {
            detailsRequested();
        }
    }

    property bool editLook: false
    property bool calm: false
    readonly property bool on: checked && available && !editLook

    readonly property color containerColor: on ? M3.primary : M3.surfaceContainerHighest
    readonly property color contentColor: on ? M3.primaryContent : M3.surfaceContent
    readonly property color supportingColor: on ? M3.primaryContent : M3.surfaceVariantContent

    Item {
        id: classicTile
        anchors.fill: parent
        visible: M3.classic
        opacity: root.available ? 1 : 0.5

        readonly property bool round: M3.tileStyle === "circle"

        Item {
            id: classicIcon
            anchors.horizontalCenter: parent.horizontalCenter
            y: 4
            width: 48
            height: 48

            Rectangle {
                anchors.fill: parent
                radius: width / 2
                visible: classicTile.round
                color: root.containerColor
                Behavior on color { ColorAnimation { duration: M3.durationMedium2 } }
            }
            MIcon {
                anchors.centerIn: parent
                source: root.on && root.iconOn.length > 0 ? root.iconOn : root.icon
                color: classicTile.round ? root.contentColor
                     : root.on ? M3.primary : M3.surfaceVariantContent
            }
            MStateLayer {
                radius: width / 2
                color: classicTile.round ? root.contentColor : M3.surfaceContent
                hovered: mouse.containsMouse && mouse.mouseY < classicIcon.height + 8
                pressed: mouse.pressed && mouse.mouseY < classicIcon.height + 8
                focused: root.activeFocus
                pressPoint: Qt.point(width / 2, height / 2)
            }
        }

        Row {
            id: classicLabel
            anchors.top: classicIcon.bottom
            anchors.topMargin: 6
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 2

            readonly property real room: classicTile.width - 4
            readonly property bool arrowFits: root.hasDetails && root.available
                && classicTitle.implicitWidth + 16 <= room

            MText {
                id: classicTitle
                width: Math.min(implicitWidth, classicLabel.room - (classicLabel.arrowFits ? 16 : 0))
                role: "plainLabelMedium"
                text: root.title
                color: M3.surfaceContent
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                maximumLineCount: 2
            }
            MIcon {
                anchors.verticalCenter: parent.verticalCenter
                size: 14
                source: "arrow-down"
                visible: classicLabel.arrowFits
            }
        }
    }

    MSpring {
        id: onMorph
        readonly property bool active: root.on
        dampingRatio: 1
        response: 2 * Math.PI / Math.sqrt(1500)
        onActiveChanged: {
            if (root.calm) {
                jumpTo(active ? 1 : 0);
            } else {
                animateTo(active ? 1 : 0);
            }
        }
        Component.onCompleted: jumpTo(active ? 1 : 0)
    }

    readonly property bool split: hasDetails && !compact && available
    readonly property bool filled: on && !split
    readonly property bool dimmed: !available && !editLook
    readonly property color bodyColor: dimmed ? MShade.unavailable : filled ? M3.primary : MShade.tile
    readonly property color bodyContent: dimmed ? MShade.unavailableContent : filled ? M3.primaryContent : M3.surfaceContent
    readonly property color iconBoxColor: !editLook && on ? M3.primary : MShade.circle
    readonly property color iconColor: split && on ? M3.primaryContent : bodyContent
    readonly property string supportingText: dimmed ? (subtitle.length > 0 ? subtitle : i18n("Unavailable")) : subtitle

    Rectangle {
        id: container

        visible: !M3.classic
        anchors.fill: parent
        radius: Math.min(height / 2, 50 - 26 * onMorph.value)
        color: root.bare ? "transparent" : root.shapeColor

        MStateLayer {
            visible: !root.bare
            radius: container.radius
            color: M3.surfaceContent
            pressedOpacity: 0.15
            hovered: mouse.containsMouse && !mouse.onIcon && !root.dimmed
            pressed: mouse.pressed && !mouse.onIcon && !root.dimmed
            focused: root.activeFocus
            pressPoint: Qt.point(mouse.mouseX, mouse.mouseY)
        }

        Rectangle {
            id: iconBox
            visible: root.split || (root.editLook && root.hasDetails && !root.compact)
            x: 8
            anchors.verticalCenter: parent.verticalCenter
            width: 56
            height: 56 * root.squish
            radius: Math.min(height / 2, 50 - 34 * onMorph.value)
            color: root.iconBoxColor
            Behavior on color { enabled: !root.calm; Fade {} }

            MStateLayer {
                radius: iconBox.radius
                color: M3.surfaceContent
                pressedOpacity: 0.15
                hovered: mouse.containsMouse && mouse.onIcon
                pressed: mouse.pressed && mouse.onIcon
                pressPoint: Qt.point(width / 2, height / 2)
            }
        }

        Item {
            id: iconSlot
            anchors.centerIn: root.compact ? parent : iconBox
            width: root.compact ? 32 : 28
            height: width
            scale: root.iconBounce

            property color ink: root.iconColor
            Behavior on ink { enabled: !root.calm; Fade {} }

            MAnimatedSymbol {
                id: animatedIcon
                anchors.fill: parent
                symbol: root.symbol
                on: root.symbolOn
                mode: root.symbolMode
                color: iconSlot.ink
                size: iconSlot.width
                visible: available && !drawn.active
            }
            Loader {
                id: drawn
                anchors.centerIn: parent
                active: root.glyph !== null && !M3.classic
                sourceComponent: root.glyph
                onLoaded: item.color = Qt.binding(() => iconSlot.ink)
            }
            MIcon {
                anchors.fill: parent
                size: iconSlot.width
                visible: !animatedIcon.available && !drawn.active
                source: root.icon
                color: iconSlot.ink
                opacity: root.on && root.iconOn.length > 0 ? 0 : 1
                Behavior on opacity { enabled: !root.calm; NumberAnimation { duration: M3.durationShort4 } }
            }
            MIcon {
                anchors.fill: parent
                size: iconSlot.width
                source: root.iconOn
                color: iconSlot.ink
                visible: root.iconOn.length > 0 && !animatedIcon.available
                opacity: root.on ? 1 : 0
                scale: 0.7 + 0.3 * Math.min(1, onMorph.value)
                Behavior on opacity { enabled: !root.calm; NumberAnimation { duration: M3.durationShort4 } }
            }
        }

        Column {
            visible: !root.compact
            transformOrigin: Item.Left
            scale: root.textBounce
            x: 70
            width: container.width - x - (root.dimmed ? 12 : 8)
            readonly property bool twoLines: root.supportingText.length > 0 && !root.editLook
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: twoLines ? 0.5 : 0.7
            spacing: twoLines ? -1.9 : 0

            Ticker {
                width: parent.width
                tracking: -0.12
                role: "titleSmallEmphasized"
                text: root.title
            }
            Ticker {
                width: parent.width
                role: "plainLabelMedium"
                text: root.supportingText
                visible: text.length > 0 && !root.editLook
            }
        }
    }

    component Fade: ColorAnimation {
        duration: Math.round(180 * M3.motionScale)
        easing.type: Easing.Bezier
        easing.bezierCurve: [0.2, 0.1, 0.15, 1, 1, 1]
    }

    component Ticker: Item {
        id: ticker

        property string text
        property string role
        property real tracking: 0
        readonly property bool overflowing: first.implicitWidth > width
        readonly property real lap: first.implicitWidth + width / 3
        property real shift: 0

        height: first.implicitHeight
        onTextChanged: {
            roll.stop();
            shift = 0;
            roll.running = Qt.binding(() => wanders);
        }
        readonly property bool wanders: overflowing && visible && !root.compact && !root.editLook && M3.motionScale > 0
        onWandersChanged: if (!wanders) shift = 0

        Item {
            id: lane
            anchors.fill: parent
            layer.enabled: ticker.overflowing
            layer.smooth: true
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: edge
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1
            }

            MText {
                id: first
                x: -ticker.shift
                width: implicitWidth
                role: ticker.role
                tracking: ticker.tracking
                text: ticker.text
                color: root.bodyContent
                elide: Text.ElideNone
            }
            MText {
                x: ticker.lap - ticker.shift
                width: implicitWidth
                visible: ticker.shift > 0
                role: ticker.role
                tracking: ticker.tracking
                text: ticker.text
                color: root.bodyContent
                elide: Text.ElideNone
            }
        }
        Item {
            id: edge
            anchors.fill: parent
            visible: false
            layer.enabled: ticker.overflowing
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "#ffffffff" }
                    GradientStop { position: Math.max(0, 1 - 32 / Math.max(33, edge.width)); color: "#ffffffff" }
                    GradientStop { position: 1; color: "#00ffffff" }
                }
            }
        }
        SequentialAnimation {
            id: roll
            running: ticker.wanders
            PauseAnimation { duration: 2000 }
            NumberAnimation {
                target: ticker
                property: "shift"
                from: 0
                to: ticker.lap
                duration: Math.max(1, Math.round(ticker.lap / 30 * 1000))
            }
            PropertyAction { target: ticker; property: "shift"; value: 0 }
        }
    }

    MFocusRing {
        corner: container.radius
        shown: root.activeFocus
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: !root.editLook && (root.available || root.hasDetails || !M3.classic)
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: root.dimmed && !root.hasDetails ? Qt.ArrowCursor : Qt.PointingHandCursor
        readonly property bool onIcon: !M3.classic && root.split && mouseX < iconBox.x + iconBox.width
        pressAndHoldInterval: M3.classic ? 800 : 400
        onPressAndHold: event => {
            if (M3.classic || event.button !== Qt.LeftButton) {
                event.accepted = false;
                return;
            }
            root.activateLong();
        }
        onClicked: event => {
            if (M3.classic) {
                const onLabel = root.hasDetails && event.y >= classicLabel.y - 2;
                if (event.button === Qt.RightButton || onLabel) {
                    if (root.hasDetails) {
                        root.detailsRequested();
                    }
                    return;
                }
                root.activate();
                return;
            }
            if (!root.bounceOnPress && event.button === Qt.LeftButton) {
                root.contentBounce();
            }
            if (event.button === Qt.RightButton) {
                root.activateLong();
                return;
            }
            if ((root.split && !onIcon) || (!root.available && root.hasDetails)) {
                if (root.hasDetails) {
                    root.detailsRequested();
                }
                return;
            }
            root.activate();
        }
    }

    PC3.ToolTip.text: root.subtitle.length > 0 ? root.title + " · " + root.subtitle : root.title
    PC3.ToolTip.visible: M3.classic && root.compact && mouse.containsMouse && !mouse.pressed
    PC3.ToolTip.delay: 600

    Timer {
        interval: 2000
        running: !M3.classic && mouse.containsMouse && root.title.length > 0
        onTriggered: tip.active = true
    }
    Loader {
        id: tip
        anchors.fill: parent
        active: false
        sourceComponent: Item {
            MTip {
                anchor: root
                text: root.title
                wanted: mouse.containsMouse && root.visible
                onGone: tip.active = false
            }
        }
    }
}
