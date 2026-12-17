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
    property string title
    property string subtitle
    property bool checked: false
    property bool available: true
    property bool hasDetails: false
    property bool compact: false
    property bool toggleable: true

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
    signal detailsRequested()
    signal settingsRequested()

    readonly property real shapeRadius: container.radius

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
                role: "labelMedium"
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

    MMorph { id: onMorph; active: root.on; dampingRatio: M3.springExpressiveDefaultDamping; response: M3.springExpressiveDefaultResponse }
    MMorph { id: bodyPress; active: mouse.pressed && !mouse.onIcon }
    MMorph { id: iconPress; active: mouse.pressed && mouse.onIcon }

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
        readonly property real rest: height / 2 + (24 - height / 2) * onMorph.value
        radius: Math.max(0, rest + (14 - rest) * bodyPress.value)
        color: root.bodyColor

        Behavior on color {
            ColorAnimation {
                duration: M3.durationMedium2
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingEmphasized
            }
        }

        MStateLayer {
            radius: container.radius
            color: root.bodyContent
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
            height: 56
            readonly property real rest: width / 2 + (16 - width / 2) * onMorph.value
            radius: Math.max(0, rest + (8 - rest) * iconPress.value)
            color: root.iconBoxColor
            Behavior on color { ColorAnimation { duration: M3.durationMedium2 } }

            MStateLayer {
                radius: iconBox.radius
                color: root.iconColor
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

            MAnimatedSymbol {
                id: animatedIcon
                anchors.fill: parent
                symbol: root.symbol
                on: root.checked && root.available
                color: root.iconColor
                size: iconSlot.width
                visible: available
            }
            MIcon {
                anchors.fill: parent
                size: iconSlot.width
                visible: !animatedIcon.available
                source: root.icon
                color: root.iconColor
                opacity: root.on && root.iconOn.length > 0 ? 0 : 1
                Behavior on opacity { NumberAnimation { duration: M3.durationShort4 } }
            }
            MIcon {
                anchors.fill: parent
                size: iconSlot.width
                source: root.iconOn
                color: root.iconColor
                visible: root.iconOn.length > 0 && !animatedIcon.available
                opacity: root.on ? 1 : 0
                scale: 0.7 + 0.3 * Math.min(1, onMorph.value)
                Behavior on opacity { NumberAnimation { duration: M3.durationShort4 } }
            }
        }

        Column {
            visible: !root.compact
            transformOrigin: Item.Left
            scale: root.textBounce
            x: 70
            width: container.width - x - 8
            anchors.verticalCenter: parent.verticalCenter
            spacing: 0

            Item {
                id: titleClip
                width: parent.width
                height: titleText.implicitHeight
                readonly property bool overflowing: titleText.implicitWidth > width
                readonly property real lap: titleText.implicitWidth + width / 3
                property real shift: 0
                layer.enabled: overflowing
                layer.smooth: true
                layer.effect: MultiEffect {
                    maskEnabled: true
                    maskSource: titleMask
                    maskThresholdMin: 0
                    maskSpreadAtMin: 1
                }

                onOverflowingChanged: shift = 0

                MText {
                    id: titleText
                    x: -titleClip.shift
                    width: implicitWidth
                    role: "titleSmallEmphasized"
                    text: root.title
                    color: root.bodyContent
                    elide: Text.ElideNone
                }
                MText {
                    x: titleClip.lap - titleClip.shift
                    width: implicitWidth
                    visible: titleClip.shift > 0
                    role: "titleSmallEmphasized"
                    text: root.title
                    color: root.bodyContent
                    elide: Text.ElideNone
                }

                SequentialAnimation {
                    running: titleClip.overflowing && titleClip.visible && !root.compact && !root.editLook && M3.motionScale > 0
                    PauseAnimation { duration: 2000 }
                    NumberAnimation {
                        target: titleClip
                        property: "shift"
                        from: 0
                        to: titleClip.lap
                        duration: Math.max(1, Math.round(titleClip.lap / 30 * 1000))
                    }
                    PropertyAction { target: titleClip; property: "shift"; value: 0 }
                }
            }
            Item {
                id: titleMask
                width: titleClip.width
                height: titleClip.height
                visible: false
                layer.enabled: titleClip.overflowing
                parent: titleClip.parent.parent
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "#ffffffff" }
                        GradientStop { position: Math.max(0, 1 - 32 / Math.max(33, titleMask.width)); color: "#ffffffff" }
                        GradientStop { position: 1; color: "#00ffffff" }
                    }
                }
            }
            MText {
                width: parent.width
                role: "labelMedium"
                text: root.supportingText
                color: root.bodyContent
                elide: Text.ElideRight
                visible: text.length > 0 && !root.editLook
            }
        }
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
    PC3.ToolTip.visible: root.compact && mouse.containsMouse && !mouse.pressed
    PC3.ToolTip.delay: 600
}
