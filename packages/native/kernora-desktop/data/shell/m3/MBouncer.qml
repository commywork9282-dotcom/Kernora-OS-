/*
    SPDX-FileCopyrightText: 2023-2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Effects
import QtQuick.Shapes
import org.kde.kirigami as Kirigami

FocusScope {
    id: root

    property real progress: 0
    property bool closing: false
    property bool active: false
    property string userName
    property string avatar
    property var users: []
    property int userIndex: 0
    property string primaryMessage
    property string secondaryMessage
    property string layoutLabel
    property bool inputEnabled: true
    property bool passwordless: false
    property string backLabel: "Back"
    property string signInLabel: "Sign in"
    property string showLabel: "Show password"
    property string hideLabel: "Hide password"
    property alias text: input.text
    property bool revealed: false
    property bool menuOpen: false

    readonly property bool wide: width >= 840 && height >= 480
    readonly property bool containerized: width >= 1600 && height >= 900
    readonly property real frameWidth: containerized ? Math.max(1280, Math.min(1440, width * 0.72)) : width
    readonly property real frameHeight: containerized ? Math.max(720, Math.min(810, height * 0.72)) : height
    readonly property real padTop: containerized ? 96 : height >= 900 ? 128 : 56
    readonly property real padBottom: containerized ? 96 : height >= 900 ? 128 : 48
    readonly property real contentOpacity: closing ? Math.max(0, 2 * progress - 1) : progress
    readonly property real backdropOpacity: closing ? Math.min(1, 2 * progress) : progress
    readonly property real contentShift: 48 * (1 - progress)
    readonly property bool canSignIn: passwordless || (inputEnabled && input.text.length > 0)
    readonly property bool multiUser: users.length > 1
    readonly property bool settled: echo.settled
    readonly property color tint: M3.withAlpha(M3.surfaceContainerHigh, 1 - (M3.dark ? 0.28 : 0.38))
    readonly property string eyeOpen: "M12 4.5C7 4.5 2.73 7.61 1 12c1.73 4.39 6 7.5 11 7.5s9.27-3.11 11-7.5c-1.73-4.39-6-7.5-11-7.5zM12 17c-2.76 0-5-2.24-5-5s2.24-5 5-5 5 2.24 5 5-2.24 5-5 5zm0-8c-1.66 0-3 1.34-3 3s1.34 3 3 3 3-1.34 3-3-1.34-3-3-3z"
    readonly property string eyeClosed: "M12 7c2.76 0 5 2.24 5 5 0 .65-.13 1.26-.36 1.83l2.92 2.92c1.51-1.26 2.7-2.89 3.43-4.75-1.73-4.39-6-7.5-11-7.5-1.4 0-2.74.25-3.98.7l2.16 2.16C10.74 7.13 11.35 7 12 7zM2 4.27l2.28 2.28.46.46C3.08 8.3 1.78 10.02 1 12c1.73 4.39 6 7.5 11 7.5 1.55 0 3.03-.3 4.38-.84l.42.42L19.73 22 21 20.73 3.27 3 2 4.27zM7.53 9.8l1.55 1.55c-.05.21-.08.43-.08.65 0 1.66 1.34 3 3 3 .22 0 .44-.03.65-.08l1.55 1.55c-.67.33-1.41.53-2.2.53-2.76 0-5-2.24-5-5 0-.79.2-1.53.53-2.2zm4.31-.78l3.15 3.15.02-.16c0-1.66-1.34-3-3-3l-.17.01z"
    readonly property string arrowDown: "M7.41 8.59L12 13.17l4.59-4.58L18 10l-6 6-6-6 1.41-1.41z"

    signal submitted(string text)
    signal back()
    signal wake()
    signal layoutClicked()
    signal userPicked(int index)

    function time(ms: real): int {
        return Math.max(1, Math.round(ms * M3.motionScale));
    }

    function focusInput(): void {
        input.forceActiveFocus();
    }

    function signIn(): void {
        if (canSignIn) {
            root.submitted(input.text);
        }
    }

    function reset(): void {
        menuOpen = false;
        revealed = false;
        input.text = "";
        hideTimer.stop();
        clearTimer.stop();
    }

    onProgressChanged: {
        if (progress >= 1) {
            closing = true;
        } else if (progress <= 0) {
            closing = false;
        }
    }

    onActiveChanged: {
        if (!active) {
            menuOpen = false;
            revealed = false;
        }
    }

    onRevealedChanged: {
        if (revealed) {
            hideTimer.restart();
        }
    }

    onMenuOpenChanged: {
        menuScale.animateTo(menuOpen ? 1 : 0.8);
        menuAlpha.animateTo(menuOpen ? 1 : 0);
    }

    Timer {
        id: hideTimer
        interval: 5000
        onTriggered: root.revealed = false
    }

    Timer {
        id: clearTimer
        interval: 30000
        onTriggered: input.text = ""
    }

    Timer {
        id: blink
        property bool lit: true
        interval: 500
        repeat: true
        running: input.activeFocus && root.active
        onTriggered: lit = !lit
        onRunningChanged: lit = true
    }

    MSpring {
        id: menuScale
        value: 0.8
        target: 0.8
        dampingRatio: 0.9
        response: 0.168
    }

    MSpring {
        id: menuAlpha
        dampingRatio: 1
        response: 0.102
    }

    Rectangle {
        x: Math.round((root.width - root.frameWidth) / 2)
        y: Math.round((root.height - root.frameHeight) / 2)
        width: root.frameWidth
        height: root.frameHeight
        radius: root.containerized ? 28 : 0
        color: root.tint
        opacity: root.backdropOpacity
        visible: opacity > 0
    }

    Item {
        id: content

        x: Math.round((root.width - root.frameWidth) / 2)
        y: Math.round((root.height - root.frameHeight) / 2)
        width: root.frameWidth
        height: root.frameHeight
        opacity: root.contentOpacity
        transform: Translate { y: root.contentShift }

        MouseArea {
            anchors.fill: parent
            enabled: root.active
            onPressed: root.focusInput()
        }

        Item {
            id: halves
            anchors.fill: parent
            anchors.topMargin: root.padTop
            anchors.bottomMargin: root.padBottom

            Item {
                id: userHalf
                width: root.wide ? halves.width / 2 : halves.width
                height: root.wide ? halves.height : Math.round(halves.height * 0.45)

                Column {
                    id: userColumn
                    anchors.centerIn: parent

                    Face {
                        id: face
                        anchors.horizontalCenter: parent.horizontalCenter
                        size: root.wide ? 190 : Math.max(64, Math.min(190, userHalf.height - 116))
                        source: root.avatar
                        name: root.userName
                    }

                    Item {
                        width: 1
                        height: root.multiUser ? 30 : 24
                    }

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: !root.multiUser
                        width: Math.min(248, Math.ceil(pillText.implicitWidth) + 48)
                        height: 56
                        radius: height / 2
                        color: M3.surfaceContainer

                        MText {
                            id: pillText
                            anchors.fill: parent
                            anchors.leftMargin: 24
                            anchors.rightMargin: 24
                            role: "titleMedium"
                            horizontalAlignment: Text.AlignHCenter
                            maximumLineCount: 1
                            text: root.userName
                        }
                    }

                    Rectangle {
                        id: dropdown
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: root.multiUser
                        width: 248
                        height: 60
                        radius: height / 2
                        color: M3.surfaceContainerHighest
                        activeFocusOnTab: root.active && root.multiUser
                        Keys.onReturnPressed: root.menuOpen = !root.menuOpen
                        Keys.onEnterPressed: root.menuOpen = !root.menuOpen
                        Keys.onSpacePressed: root.menuOpen = !root.menuOpen

                        MStateLayer {
                            radius: dropdown.radius
                            color: M3.surfaceContent
                            hovered: dropdownMouse.containsMouse
                            pressed: dropdownMouse.pressed
                            focused: dropdown.activeFocus
                            pressPoint: Qt.point(dropdownMouse.mouseX, dropdownMouse.mouseY)
                        }

                        MText {
                            x: 24
                            width: dropdown.width - 24 - 24 - 32
                            height: dropdown.height
                            role: "headlineSmall"
                            maximumLineCount: 1
                            text: root.userName
                        }

                        Glyph {
                            x: dropdown.width - 24 - 32
                            anchors.verticalCenter: parent.verticalCenter
                            size: 32
                            path: root.arrowDown
                            color: M3.surfaceContent
                        }

                        MouseArea {
                            id: dropdownMouse
                            anchors.fill: parent
                            enabled: root.active
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.menuOpen = !root.menuOpen
                        }
                    }
                }
            }

            Item {
                id: inputHalf
                x: root.wide ? halves.width / 2 : 0
                y: root.wide ? 0 : userHalf.height
                width: root.wide ? halves.width / 2 : halves.width
                height: root.wide ? halves.height : halves.height - userHalf.height

                Column {
                    anchors.centerIn: parent
                    width: Math.max(field.width, Math.min(inputHalf.width - 48, 480))

                    Message {
                        width: parent.width
                        role: "titleLargeEmphasized"
                        lines: 2
                        text: root.primaryMessage
                    }

                    Item {
                        width: 1
                        height: 10
                    }

                    Message {
                        width: parent.width
                        role: "titleMediumEmphasized"
                        lines: 2
                        text: root.secondaryMessage
                    }

                    Item {
                        width: 1
                        height: 24
                    }

                    Rectangle {
                        id: field

                        readonly property color line: root.inputEnabled ? M3.surfaceVariantContent : M3.withAlpha(M3.surfaceContent, 0.12)

                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 276
                        height: 56
                        radius: 28
                        visible: !root.passwordless
                        color: "transparent"
                        border.width: input.activeFocus ? 2 : 1
                        border.color: line
                        antialiasing: true

                        Behavior on border.width {
                            NumberAnimation { duration: root.time(150) }
                        }

                        MouseArea {
                            anchors.fill: parent
                            enabled: root.active
                            cursorShape: Qt.IBeamCursor
                            onPressed: root.focusInput()
                        }

                        Item {
                            id: textArea
                            x: 16
                            width: field.width - 16 - trailing.width - 4
                            height: field.height
                            opacity: root.inputEnabled ? 1 : 0.38

                            Item {
                                anchors.fill: parent
                                clip: true

                                TextInput {
                                    id: input
                                    width: root.active ? parent.width : 0
                                    height: parent.height
                                    focus: true
                                    activeFocusOnTab: true
                                    readOnly: !root.inputEnabled
                                    echoMode: root.revealed ? TextInput.Normal : TextInput.NoEcho
                                    inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                                    verticalAlignment: TextInput.AlignVCenter
                                    font: M3.bodyLarge
                                    color: M3.surfaceContent
                                    selectionColor: M3.withAlpha(M3.primary, 0.4)
                                    selectedTextColor: M3.surfaceContent
                                    selectByMouse: false
                                    cursorDelegate: Item {}
                                    renderType: Text.QtRendering

                                    onTextChanged: {
                                        blink.lit = true;
                                        blink.restart();
                                        if (root.revealed) {
                                            hideTimer.restart();
                                        }
                                        if (text.length > 0) {
                                            clearTimer.restart();
                                        } else {
                                            clearTimer.stop();
                                        }
                                    }
                                    onAccepted: root.signIn()

                                    Keys.onPressed: event => {
                                        if (event.matches(StandardKey.Copy) || event.matches(StandardKey.Cut)) {
                                            event.accepted = true;
                                            return;
                                        }
                                        if (root.menuOpen && event.key === Qt.Key_Escape) {
                                            root.menuOpen = false;
                                            event.accepted = true;
                                            return;
                                        }
                                        if (root.active) {
                                            if (event.key === Qt.Key_Escape) {
                                                root.back();
                                                event.accepted = true;
                                            }
                                            return;
                                        }
                                        const opener = event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter;
                                        const printable = event.text.length > 0 && event.text.charCodeAt(0) >= 32 && event.text.charCodeAt(0) !== 127;
                                        if (opener || printable) {
                                            root.wake();
                                        }
                                        event.accepted = opener;
                                    }
                                }
                            }

                            MShapeEcho {
                                id: echo
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width
                                cell: 30
                                centred: false
                                bleed: 8
                                count: input.text.length
                                color: M3.surfaceContent
                                visible: !root.revealed
                            }

                            Rectangle {
                                width: 2
                                height: 24
                                anchors.verticalCenter: parent.verticalCenter
                                x: root.revealed ? Math.min(textArea.width - 2, input.cursorRectangle.x) : Math.min(textArea.width - 2, echo.contentWidth)
                                color: M3.primary
                                visible: input.activeFocus && root.active && !input.readOnly && blink.lit
                            }
                        }

                        Row {
                            id: trailing
                            anchors.right: parent.right
                            height: parent.height

                            FieldButton {
                                visible: root.layoutLabel.length > 0
                                label: root.layoutLabel
                                onClicked: {
                                    root.layoutClicked();
                                    root.focusInput();
                                }

                                MText {
                                    anchors.centerIn: parent
                                    role: "labelLarge"
                                    color: M3.surfaceVariantContent
                                    text: root.layoutLabel.toUpperCase()
                                }
                            }

                            FieldButton {
                                label: root.revealed ? root.hideLabel : root.showLabel
                                onClicked: {
                                    root.revealed = !root.revealed;
                                    root.focusInput();
                                }

                                Glyph {
                                    anchors.centerIn: parent
                                    size: 24
                                    path: root.revealed ? root.eyeClosed : root.eyeOpen
                                    color: M3.surfaceVariantContent
                                }
                            }
                        }
                    }
                }
            }
        }

        ActionButton {
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: 24
            label: root.backLabel
            onClicked: root.back()
        }

        ActionButton {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 24
            filled: true
            usable: root.canSignIn
            label: root.signInLabel
            onClicked: root.signIn()
        }

        MouseArea {
            anchors.fill: parent
            enabled: root.menuOpen
            onPressed: root.menuOpen = false
            onWheel: wheel => wheel.accepted = true
        }

        Kirigami.ShadowedRectangle {
            id: menu

            readonly property var order: {
                const list = [];
                if (root.userIndex >= 0 && root.userIndex < root.users.length) {
                    list.push(root.userIndex);
                }
                for (let i = 0; i < root.users.length; ++i) {
                    if (i !== root.userIndex) {
                        list.push(i);
                    }
                }
                return list;
            }

            x: halves.x + userHalf.x + userColumn.x + dropdown.x
            y: halves.y + userHalf.y + userColumn.y + dropdown.y
            width: 248
            height: menuColumn.height + 16
            radius: 28
            color: M3.surfaceContainer
            shadow.xOffset: 0
            shadow.yOffset: 2
            shadow.size: 8
            shadow.color: Qt.rgba(0, 0, 0, M3.dark ? 0.4 : 0.16)
            transformOrigin: Item.Top
            scale: menuScale.value
            opacity: menuAlpha.value
            visible: root.multiUser && opacity > 0.001

            MouseArea {
                anchors.fill: parent
                enabled: root.menuOpen
            }

            Column {
                id: menuColumn
                y: 8
                width: parent.width

                Repeater {
                    model: menu.order

                    delegate: Item {
                        id: item

                        required property int modelData
                        readonly property var user: root.users[modelData] || ({})

                        width: menuColumn.width
                        height: 48

                        MStateLayer {
                            color: M3.surfaceContent
                            hovered: itemMouse.containsMouse
                            pressed: itemMouse.pressed
                            pressPoint: Qt.point(itemMouse.mouseX, itemMouse.mouseY)
                        }

                        Face {
                            id: itemFace
                            x: 12
                            anchors.verticalCenter: parent.verticalCenter
                            size: 28
                            source: item.user.avatar || ""
                            name: item.user.name || ""
                        }

                        MText {
                            x: itemFace.x + itemFace.width + 12
                            width: item.width - x - 12
                            height: item.height
                            role: "bodyLarge"
                            maximumLineCount: 1
                            text: item.user.name || ""
                        }

                        MouseArea {
                            id: itemMouse
                            anchors.fill: parent
                            enabled: root.menuOpen
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.menuOpen = false;
                                root.userPicked(item.modelData);
                                root.focusInput();
                            }
                        }
                    }
                }
            }
        }
    }

    component Glyph: Shape {
        id: glyph

        property real size: 24
        property string path
        property color color

        width: size
        height: size
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            scale: Qt.size(glyph.size / 24, glyph.size / 24)
            strokeWidth: -1
            strokeColor: "transparent"
            fillColor: glyph.color
            fillRule: ShapePath.OddEvenFill
            PathSvg { path: glyph.path }
        }
    }

    component Face: Item {
        id: avatarFace

        property real size: 190
        property string source
        property string name

        width: size
        height: size

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: M3.primaryContainer
            visible: photo.status !== Image.Ready

            Text {
                anchors.centerIn: parent
                text: avatarFace.name.charAt(0).toUpperCase()
                color: M3.primaryContainerContent
                font.family: M3.typeface
                font.pixelSize: Math.round(avatarFace.size * 0.44)
                font.weight: Font.Medium
                renderType: Text.QtRendering
            }
        }

        Image {
            id: photo
            anchors.fill: parent
            source: avatarFace.source
            sourceSize: Qt.size(Math.ceil(avatarFace.size * 2), Math.ceil(avatarFace.size * 2))
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            visible: false
        }

        Rectangle {
            id: faceMask
            anchors.fill: parent
            radius: width / 2
            visible: false
            layer.enabled: true
        }

        MultiEffect {
            anchors.fill: parent
            source: photo
            visible: photo.status === Image.Ready
            maskEnabled: true
            maskSource: faceMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }
    }

    component Message: Item {
        id: message

        property string text
        property string role
        property int lines: 1
        property bool flipped: false

        implicitHeight: Math.max(M3[role + "LineHeight"], first.implicitHeight, second.implicitHeight)
        height: implicitHeight

        Component.onCompleted: first.text = text

        onTextChanged: {
            const into = flipped ? first : second;
            const from = flipped ? second : first;
            into.text = text;
            swapIn.target = into;
            swapOut.target = from;
            swap.restart();
            flipped = !flipped;
        }

        MText {
            id: first
            width: message.width
            role: message.role
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: message.lines
        }

        MText {
            id: second
            width: message.width
            role: message.role
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: message.lines
            opacity: 0
        }

        ParallelAnimation {
            id: swap
            onFinished: swapOut.target.text = ""
            NumberAnimation { id: swapIn; property: "opacity"; to: 1; duration: root.time(300); easing.type: Easing.Bezier; easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1] }
            NumberAnimation { id: swapOut; property: "opacity"; to: 0; duration: root.time(300); easing.type: Easing.Bezier; easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1] }
        }
    }

    component FieldButton: Item {
        id: fieldButton

        property string label
        default property alias content: holder.data

        signal clicked()

        width: 48
        height: parent ? parent.height : 56
        Accessible.role: Accessible.Button
        Accessible.name: label

        Item {
            id: holder
            anchors.centerIn: parent
            width: 40
            height: 40

            MStateLayer {
                radius: 20
                color: M3.surfaceVariantContent
                hovered: fieldMouse.containsMouse
                pressed: fieldMouse.pressed
                pressPoint: Qt.point(fieldMouse.mouseX, fieldMouse.mouseY)
            }
        }

        MouseArea {
            id: fieldMouse
            anchors.centerIn: parent
            width: 40
            height: 40
            enabled: root.active
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: fieldButton.clicked()
        }
    }

    component ActionButton: Item {
        id: action

        property string label
        property bool filled: false
        property bool usable: true
        readonly property color ink: filled ? (usable ? M3.primaryContent : M3.withAlpha(M3.surfaceContent, 0.38)) : M3.primary

        signal clicked()

        implicitWidth: Math.max(58, Math.ceil(actionText.implicitWidth) + 48)
        implicitHeight: 56
        activeFocusOnTab: root.active && usable
        Accessible.role: Accessible.Button
        Accessible.name: label
        Keys.onReturnPressed: if (usable) action.clicked()
        Keys.onEnterPressed: if (usable) action.clicked()
        Keys.onSpacePressed: if (usable) action.clicked()

        Rectangle {
            anchors.fill: parent
            radius: height / 2
            color: action.filled ? (action.usable ? M3.primary : M3.withAlpha(M3.surfaceContent, 0.1)) : "transparent"
            border.width: action.filled ? 0 : 1
            border.color: M3.outlineVariant
            antialiasing: true
        }

        MStateLayer {
            radius: height / 2
            color: action.ink
            visible: action.usable
            hovered: actionMouse.containsMouse
            pressed: actionMouse.pressed
            focused: action.activeFocus
            pressPoint: Qt.point(actionMouse.mouseX, actionMouse.mouseY)
        }

        MText {
            id: actionText
            anchors.centerIn: parent
            role: "titleMedium"
            color: action.ink
            text: action.label
        }

        MouseArea {
            id: actionMouse
            anchors.fill: parent
            enabled: root.active && action.usable
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: action.clicked()
        }
    }
}
