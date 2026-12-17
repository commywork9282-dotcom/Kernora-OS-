/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.kirigami as Kirigami

Item {
    id: root

    property real from: 0
    property real to: 100
    property real value: 0
    property real stepSize: 1
    property string icon
    property string text
    property var formatValue: v => Math.round(100 * (v - from) / Math.max(to - from, 1e-9)) + "%"

    property int trackHeight: 40
    property bool googlebook: false
    property bool iconClickable: false
    property bool endDot: true
    property bool iconAtEnd: false
    property string symbol
    property int endIconSize: 28
    property color endIconInk: M3.surfaceContent
    property color endIconActiveInk: M3.primaryContent
    property color trackColor: googlebook ? (M3.dark ? M3.surfaceContainer : M3.surfaceContainerLowest) : M3.secondaryContainer
    readonly property int outerRadius: googlebook ? trackHeight / 2 : Math.min(12, trackHeight / 2)
    readonly property int innerRadius: 2
    property real gap: trackHeight >= 32 ? 6 : 4
    property real handleHeight: height
    property bool bubbleEnabled: true
    readonly property bool iconInTrack: trackHeight >= 32

    property bool springy: false
    property bool keyboardFocus: false

    readonly property bool pressed: mouse.pressed
    readonly property bool dragging: mouse.dragging
    readonly property int stops: stepSize > 0 ? Math.round((to - from) / stepSize) + 1 : 0
    property bool stepDots: true
    property bool wheelEnabled: true
    readonly property bool showStops: stepDots && stops > 1 && stops <= 21

    signal moved(real value)
    signal iconClicked()

    implicitWidth: 280
    implicitHeight: M3.classic ? 40 : trackHeight >= 32 ? trackHeight + 12 : trackHeight >= 16 ? 44 : trackHeight + 20
    activeFocusOnTab: true
    opacity: enabled ? 1 : 0.38

    Accessible.role: Accessible.Slider
    Accessible.name: text
    Accessible.description: formatValue(shownValue)

    property real userValue: 0
    property bool userOwnsValue: false

    readonly property real shownValue: userOwnsValue ? userValue : value
    readonly property real targetPosition: Math.max(0, Math.min(1,
        (shownValue - from) / Math.max(to - from, 1e-9)))

    readonly property real restPosition: springy ? chase.value : targetPosition
    property real position: restPosition
    Behavior on position {
        enabled: !mouse.dragging && !root.springy
        NumberAnimation {
            duration: M3.durationMedium2
            easing.type: Easing.Bezier
            easing.bezierCurve: M3.easingEmphasizedDecelerate
        }
    }

    onTargetPositionChanged: {
        if (springy && visible) {
            chase.animateTo(targetPosition);
        } else {
            chase.jumpTo(targetPosition);
        }
    }
    Component.onCompleted: chase.jumpTo(targetPosition)

    MSpring {
        id: chase
        dampingRatio: 1
        response: 2 * Math.PI / Math.sqrt(1500)
    }

    onActiveFocusChanged: keyboardFocus = activeFocus && !mouse.pressed

    function snap(v: real): real {
        const clamped = Math.max(from, Math.min(to, v));
        if (stepSize <= 0) {
            return clamped;
        }
        return from + Math.round((clamped - from) / stepSize) * stepSize;
    }

    function setUserValue(v: real): void {
        const snapped = snap(v);
        const previous = shownValue;
        userValue = snapped;
        userOwnsValue = true;
        releaseTimer.restart();
        if (snapped !== previous) {
            moved(snapped);
        }
    }

    function nudge(steps: real): void {
        const unit = stepSize > 0 ? Math.max(stepSize, (to - from) / 20) : (to - from) / 20;
        setUserValue(shownValue + steps * unit);
        bubble.flash();
    }

    Timer {
        id: releaseTimer
        interval: 600
        onTriggered: if (!mouse.pressed) root.userOwnsValue = false
    }

    Keys.onLeftPressed: nudge(-1)
    Keys.onDownPressed: nudge(-1)
    Keys.onRightPressed: nudge(1)
    Keys.onUpPressed: nudge(1)
    Keys.onPressed: event => {
        if (event.key === Qt.Key_PageUp) {
            nudge(2);
        } else if (event.key === Qt.Key_PageDown) {
            nudge(-2);
        } else if (event.key === Qt.Key_Home) {
            setUserValue(from);
        } else if (event.key === Qt.Key_End) {
            setUserValue(to);
        } else {
            return;
        }
        event.accepted = true;
    }

    readonly property real handleWidth: mouse.pressed ? 2 : 4
    readonly property real handleSlot: 4
    readonly property real trackLeft: M3.classic && icon.length > 0 ? 40 : 0
    readonly property real handleX: trackLeft + position * (width - trackLeft - handleSlot)
    readonly property real trackInset: M3.classic || googlebook ? 0 : handleSlot / 2
    readonly property real activeWidth: Math.max(0, handleX - gap - trackInset)
    readonly property real inactiveX: handleX + handleSlot + gap - trackInset
    readonly property real inactiveWidth: Math.max(0, trackArea.width - inactiveX)
    readonly property real iconRoom: 12 + 24 + 8

    Item {
        anchors.fill: parent
        visible: M3.classic

        MIcon {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.icon.length > 0
            source: root.icon
            color: M3.surfaceVariantContent
        }

        readonly property real trackStart: root.trackLeft + root.handleSlot / 2
        readonly property real thumbCenter: root.handleX + root.handleSlot / 2

        Rectangle {
            x: parent.trackStart
            width: root.width - root.handleSlot / 2 - x
            height: 2
            anchors.verticalCenter: parent.verticalCenter
            color: M3.withAlpha(M3.primary, 0.26)
        }
        Rectangle {
            x: parent.trackStart
            width: Math.max(0, parent.thumbCenter - x)
            height: M3.generation === "md2" ? 4 : 2
            radius: height / 2
            anchors.verticalCenter: parent.verticalCenter
            color: M3.primary
        }
        Rectangle {
            width: 40
            height: 40
            radius: 20
            x: parent.thumbCenter - width / 2
            anchors.verticalCenter: parent.verticalCenter
            color: M3.primary
            opacity: mouse.pressed ? M3.statePressed + 0.06 : root.activeFocus ? M3.stateFocus
                   : mouse.containsMouse ? M3.stateHover : 0
            Behavior on opacity { NumberAnimation { duration: M3.durationShort4 } }
        }
        Kirigami.ShadowedRectangle {
            readonly property real diameter: mouse.pressed ? 20 : 12
            width: diameter
            height: diameter
            radius: diameter / 2
            x: parent.thumbCenter - width / 2
            anchors.verticalCenter: parent.verticalCenter
            color: M3.primary
            shadow.size: M3.generation === "md2" ? 2 : 0
            shadow.yOffset: 1
            shadow.color: Qt.rgba(0, 0, 0, 0.3)
            Behavior on width { NumberAnimation { duration: M3.durationShort3 } }
            Behavior on height { NumberAnimation { duration: M3.durationShort3 } }
        }
    }

    Item {
        id: trackArea
        visible: !M3.classic
        anchors.left: parent.left
        anchors.leftMargin: root.trackInset
        anchors.right: parent.right
        anchors.rightMargin: root.trackInset
        anchors.verticalCenter: parent.verticalCenter
        height: root.trackHeight

        Rectangle {
            id: activeTrack
            width: root.activeWidth
            height: parent.height
            visible: width > 0.5
            color: M3.primary
            topLeftRadius: Math.min(root.outerRadius, width / 2)
            bottomLeftRadius: Math.min(root.outerRadius, width / 2)
            topRightRadius: Math.min(root.innerRadius, width / 2)
            bottomRightRadius: Math.min(root.innerRadius, width / 2)
        }

        Rectangle {
            id: inactiveTrack
            x: root.inactiveX
            width: root.inactiveWidth
            height: parent.height
            visible: width > 0.5
            color: root.trackColor
            topLeftRadius: Math.min(root.innerRadius, width / 2)
            bottomLeftRadius: Math.min(root.innerRadius, width / 2)
            topRightRadius: Math.min(root.outerRadius, width / 2)
            bottomRightRadius: Math.min(root.outerRadius, width / 2)

            Rectangle {
                width: 4
                height: 4
                radius: 2
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                anchors.rightMargin: 8
                color: M3.primary
                visible: parent.width > 24 && root.endDot && !root.googlebook && !root.showStops && root.trackHeight >= 24
            }
        }

        Repeater {
            model: root.showStops ? root.stops : 0

            Rectangle {
                required property int index
                readonly property real at: Math.min(trackArea.width - root.trackHeight / 2,
                                                    Math.max(root.trackHeight / 2, root.trackLeft + index / (root.stops - 1) * (trackArea.width - root.trackLeft)))
                readonly property real handleCenter: root.handleX + root.handleSlot / 2 - root.trackInset
                x: at - 2
                anchors.verticalCenter: parent.verticalCenter
                width: 4
                height: 4
                radius: 2
                visible: Math.abs(at - handleCenter) > root.gap + root.handleWidth / 2 + 4
                color: at < handleCenter ? M3.primaryContent : M3.secondaryContainerContent
            }
        }

        readonly property bool iconOnActive: root.activeWidth >= root.iconRoom

        MIcon {
            x: 12
            anchors.verticalCenter: parent.verticalCenter
            source: root.icon
            color: M3.primaryContent
            visible: root.icon.length > 0 && root.iconInTrack && !root.googlebook && !root.iconAtEnd
            opacity: trackArea.iconOnActive ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: M3.durationShort3 } }
        }
        MIcon {
            x: root.inactiveX + 12
            anchors.verticalCenter: parent.verticalCenter
            source: root.icon
            color: M3.secondaryContainerContent
            visible: root.icon.length > 0 && root.iconInTrack && root.inactiveWidth >= root.iconRoom && !root.googlebook && !root.iconAtEnd
            opacity: trackArea.iconOnActive ? 0 : 1
            Behavior on opacity { NumberAnimation { duration: M3.durationShort3 } }
        }
        component EndIcon: Item {
            id: mark
            property bool shown: false
            property color tint: M3.surfaceContent
            width: root.endIconSize
            height: root.endIconSize
            anchors.verticalCenter: parent.verticalCenter
            opacity: shown ? 1 : 0
            visible: root.iconAtEnd && opacity > 0

            Behavior on opacity {
                SequentialAnimation {
                    PauseAnimation { duration: mark.shown ? Math.round(33 * M3.motionScale) : 0 }
                    NumberAnimation { duration: Math.max(1, Math.round((mark.shown ? 100 : 50) * M3.motionScale)) }
                }
            }

            MAnimatedSymbol {
                id: glyph
                anchors.centerIn: parent
                symbol: root.symbol
                size: root.endIconSize
                color: mark.tint
            }
            MIcon {
                anchors.centerIn: parent
                size: root.endIconSize
                visible: !glyph.available
                source: root.icon
                color: mark.tint
            }
        }

        readonly property bool endIconInactive: root.endIconSize < root.inactiveWidth - 12
        readonly property bool endIconActive: !endIconInactive && root.endIconSize < root.activeWidth - 12

        EndIcon {
            x: trackArea.width - 20 - width / 2
            shown: trackArea.endIconInactive
            tint: root.endIconInk
        }
        EndIcon {
            x: root.activeWidth - 20 - width / 2
            shown: trackArea.endIconActive
            tint: root.endIconActiveInk
        }

        MIcon {
            id: endIcon
            x: trackArea.width - 14 - width
            anchors.verticalCenter: parent.verticalCenter
            source: root.icon
            visible: root.googlebook && root.icon.length > 0
            color: root.handleX > x + width / 2 ? M3.primaryContent : M3.surfaceVariantContent
        }
    }

    MFocusRing {
        anchors.fill: trackArea
        anchors.margins: -3.5
        corner: root.outerRadius
        shown: root.keyboardFocus
    }

    Rectangle {
        id: handle
        visible: !M3.classic
        x: root.handleX + (root.handleSlot - width) / 2
        anchors.verticalCenter: parent.verticalCenter
        width: root.handleWidth
        height: root.handleHeight
        radius: width / 2
        color: M3.primary
    }

    Rectangle {
        id: bubble

        readonly property bool shown: root.bubbleEnabled && (mouse.pressed || flashTimer.running)

        function flash(): void {
            flashTimer.restart();
        }

        width: Math.max(48, label.implicitWidth + 24)
        height: M3.classic ? 32 : 44
        radius: M3.classic ? M3.cornerSnackbar : height / 2
        x: root.handleX + root.handleSlot / 2 - width / 2
        y: -height - 4
        color: M3.inverseSurface
        opacity: shown ? 1 : 0
        scale: shown ? 1 : 0.6
        transformOrigin: Item.Bottom
        visible: opacity > 0

        Behavior on opacity {
            NumberAnimation {
                duration: bubble.shown ? M3.durationShort4 : M3.durationShort3
                easing.type: Easing.Bezier
                easing.bezierCurve: bubble.shown ? M3.easingEmphasizedDecelerate : M3.easingEmphasizedAccelerate
            }
        }
        Behavior on scale {
            NumberAnimation {
                duration: bubble.shown ? M3.durationMedium1 : M3.durationShort3
                easing.type: Easing.Bezier
                easing.bezierCurve: bubble.shown ? M3.easingEmphasizedDecelerate : M3.easingEmphasizedAccelerate
            }
        }

        MText {
            id: label
            anchors.centerIn: parent
            role: "labelLarge"
            color: M3.inverseOnSurface
            text: root.formatValue(root.shownValue)
        }

        Timer {
            id: flashTimer
            interval: 900
        }
    }

    MouseArea {
        id: mouse

        property bool dragging: false
        property real pressX: 0

        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.PointingHandCursor

        function positionAt(x: real): real {
            return Math.max(0, Math.min(1, (x - root.trackLeft - root.handleSlot / 2)
                                           / (root.width - root.trackLeft - root.handleSlot)));
        }
        function valueAt(x: real): real {
            return root.from + positionAt(x) * (root.to - root.from);
        }

        onPressed: event => {
            root.forceActiveFocus(Qt.MouseFocusReason);
            root.keyboardFocus = false;
            pressX = event.x;
            dragging = false;
            if (M3.classic) {
                root.setUserValue(valueAt(event.x));
            }
        }
        onPositionChanged: event => {
            if (!pressed) {
                return;
            }
            if (!dragging && Math.abs(event.x - pressX) > 2) {
                dragging = true;
            }
            if (dragging) {
                root.setUserValue(valueAt(event.x));
                if (!root.springy) {
                    root.position = positionAt(event.x);
                }
            }
        }
        onReleased: event => {
            if (!dragging && !M3.classic) {
                root.setUserValue(valueAt(event.x));
            }
            dragging = false;
            root.position = Qt.binding(() => root.restPosition);
            releaseTimer.restart();
        }
        onCanceled: {
            dragging = false;
            root.position = Qt.binding(() => root.restPosition);
            releaseTimer.restart();
        }
    }

    WheelHandler {
        enabled: root.wheelEnabled
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        property real accumulated: 0
        onWheel: event => {
            const delta = event.angleDelta.y !== 0 ? event.angleDelta.y : -event.angleDelta.x;
            accumulated += (event.inverted ? -delta : delta);
            while (accumulated >= 120) {
                accumulated -= 120;
                root.nudge(1);
            }
            while (accumulated <= -120) {
                accumulated += 120;
                root.nudge(-1);
            }
        }
    }

    MouseArea {
        visible: root.googlebook && root.iconClickable
        x: root.width - 52
        width: 52
        height: root.height
        cursorShape: Qt.PointingHandCursor
        onClicked: root.iconClicked()
    }
}
