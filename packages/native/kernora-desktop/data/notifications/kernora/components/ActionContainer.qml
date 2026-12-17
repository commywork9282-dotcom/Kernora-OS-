/*
    SPDX-FileCopyrightText: 2018-2019 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2024 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick
import QtQuick.Layouts

import org.kernora.m3

Item {
    id: actionContainer

    property ModelInterface modelInterface
    property real indent: 0
    property real replyInset: 0
    property bool emphasized: false
    readonly property bool onFill: modelInterface !== null && modelInterface.colorized
    readonly property color pillInk: M3.classic ? M3.accent1_200 : onFill ? contrastOnDark(M3.primary, modelInterface.colorizedFill, 4.5) : M3.primary
    readonly property color pillOutline: M3.classic ? (M3.dark ? M3.neutral2_400 : M3.neutral2_300)
        : onFill ? contrastOnDark(M3.outlineVariant, modelInterface.colorizedFill, 3) : M3.outlineVariant

    function luminance(c: color): real {
        const lin = v => v < 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4);
        return 0.2126 * lin(c.r) + 0.7152 * lin(c.g) + 0.0722 * lin(c.b);
    }

    function contrast(a: color, b: color): real {
        const la = luminance(a) + 0.05;
        const lb = luminance(b) + 0.05;
        return Math.max(la, lb) / Math.min(la, lb);
    }

    function contrastOnDark(ink: color, fill: color, ratio: real): color {
        if (luminance(fill) > 0.17912878474 || contrast(ink, fill) >= ratio) {
            return ink;
        }
        const hue = Math.max(0, ink.hslHue);
        const saturation = ink.hslSaturation;
        let low = ink.hslLightness;
        let high = 1;
        let found = ink;
        for (let i = 0; i < 15 && high - low > 0.00001; ++i) {
            const lightness = (low + high) / 2;
            found = Qt.hsla(hue, saturation, lightness, 1);
            if (contrast(found, fill) > ratio) {
                high = lightness;
            } else {
                low = lightness;
            }
        }
        return found;
    }

    property var jobButtons: null
    readonly property var roles: modelInterface && modelInterface.androidData ? (modelInterface.androidData.roles || ({})) : ({})
    readonly property color declineColor: M3.dark ? "#e66a5e" : "#d93025"
    readonly property color answerColor: M3.dark ? "#5dba80" : "#1d873b"
    readonly property color callInk: M3.dark ? Qt.rgba(0, 0, 0, 0.87) : "white"

    readonly property var buttons: {
        if (jobButtons) {
            return jobButtons;
        }
        const list = [];
        const actionNames = (modelInterface.actionNames || []);
        const actionLabels = (modelInterface.actionLabels || []);

        if (modelInterface.hasReplyAction) {
            list.push({
                actionName: "inline-reply",
                label: modelInterface.replyActionLabel || i18ndc("plasma_applet_org.kde.plasma.notifications", "Reply to message", "Reply")
            });
        }
        for (let i = 0; i < actionNames.length && list.length < 3; ++i) {
            list.push({
                actionName: actionNames[i],
                label: actionLabels[i] || ""
            });
        }
        return list;
    }
    readonly property bool fits: indent + actionRow.implicitWidth <= width

    implicitWidth: actionRow.implicitWidth
    implicitHeight: emphasized ? 40 : replyLoader.active ? Math.max(48, replyLoader.implicitHeight + 18) : 48

    function beginReply() {
        modelInterface.replying = true;
        modelInterface.forceActiveFocusRequested();
        if (replyLoader.item) {
            replyLoader.item.activate();
        }
    }

    RowLayout {
        id: actionRow
        x: (actionContainer.fits ? actionContainer.indent : 0) + 4
        width: actionContainer.width - x
        height: parent.height
        spacing: 4
        opacity: replyLoader.active ? 0 : 1
        visible: opacity > 0 && !actionContainer.emphasized

        Behavior on opacity {
            NumberAnimation {
                duration: M3.durationShort4
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingStandardAccelerate
            }
        }

        Repeater {
            model: actionContainer.emphasized ? [] : actionContainer.buttons

            Item {
                id: actionButton

                required property var modelData

                Layout.fillWidth: true
                Layout.preferredWidth: implicitWidth
                Layout.maximumWidth: implicitWidth
                Layout.fillHeight: true
                implicitWidth: Math.ceil(label.implicitWidth) + 24
                implicitHeight: 48

                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: label.text
                Accessible.onPressAction: actionButton.trigger()
                Keys.onSpacePressed: actionButton.trigger()
                Keys.onReturnPressed: actionButton.trigger()

                function trigger() {
                    if (modelData.actionName === "inline-reply") {
                        actionContainer.beginReply();
                        return;
                    }
                    if (modelData.actionName === "job-pause") {
                        actionContainer.modelInterface.suspendJobClicked();
                        return;
                    }
                    if (modelData.actionName === "job-resume") {
                        actionContainer.modelInterface.resumeJobClicked();
                        return;
                    }
                    if (modelData.actionName === "job-cancel") {
                        actionContainer.modelInterface.killJobClicked();
                        return;
                    }
                    actionContainer.modelInterface.actionInvoked(modelData.actionName);
                }

                Item {
                    anchors {
                        fill: parent
                        leftMargin: 4
                        rightMargin: 4
                        topMargin: 6
                        bottomMargin: 6
                    }

                    MStateLayer {
                        radius: height / 2
                        color: M3.primary
                        hovered: buttonMouse.containsMouse
                        pressed: buttonMouse.pressed
                        focused: actionButton.activeFocus
                        pressPoint: Qt.point(buttonMouse.mouseX - 4, buttonMouse.mouseY - 6)
                    }
                }

                MText {
                    id: label
                    anchors {
                        fill: parent
                        leftMargin: 12
                        rightMargin: 12
                    }
                    role: actionContainer.modelInterface.titleRole
                    color: M3.primary
                    horizontalAlignment: Text.AlignHCenter
                    maximumLineCount: 1
                    text: actionButton.modelData.label
                }

                MouseArea {
                    id: buttonMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: actionButton.trigger()
                }
            }
        }

        Item {
            Layout.fillWidth: true
        }
    }

    Row {
        id: pillRow
        x: 16
        width: actionContainer.width - 32
        height: 40
        spacing: 8
        visible: actionContainer.emphasized

        Repeater {
            id: pills
            model: actionContainer.emphasized ? actionContainer.buttons : []

            Item {
                id: pill

                required property var modelData

                width: (pillRow.width - pillRow.spacing * Math.max(0, pills.count - 1)) / Math.max(1, pills.count)
                height: 40

                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: pillLabel.text
                Accessible.onPressAction: pill.trigger()
                Keys.onSpacePressed: pill.trigger()
                Keys.onReturnPressed: pill.trigger()

                readonly property string callRole: actionContainer.roles[modelData.actionName] || ""
                readonly property bool filled: callRole === "answer" || callRole === "decline"
                readonly property color ink: filled ? actionContainer.callInk : actionContainer.pillInk

                function trigger() {
                    if (modelData.actionName === "inline-reply") {
                        actionContainer.beginReply();
                        return;
                    }
                    actionContainer.modelInterface.actionInvoked(modelData.actionName);
                }

                Rectangle {
                    anchors.fill: parent
                    radius: height / 2
                    color: pill.callRole === "answer" ? actionContainer.answerColor
                         : pill.callRole === "decline" ? actionContainer.declineColor : "transparent"
                    border.width: pill.filled ? 0 : 1
                    border.color: actionContainer.pillOutline
                }

                MStateLayer {
                    radius: height / 2
                    color: pill.ink
                    hovered: pillMouse.containsMouse
                    pressed: pillMouse.pressed
                    focused: pill.activeFocus
                    pressPoint: Qt.point(pillMouse.mouseX, pillMouse.mouseY)
                }

                Row {
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, pill.width - 32)
                    spacing: 8

                    CallGlyph {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: pill.filled
                        answer: pill.callRole === "answer"
                        color: pill.ink
                    }

                    MText {
                        id: pillLabel
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, pill.width - 32 - (pill.filled ? 28 : 0))
                        role: M3.classic ? actionContainer.modelInterface.titleRole : "titleSmallEmphasized"
                        color: pill.ink
                        horizontalAlignment: Text.AlignHCenter
                        maximumLineCount: 1
                        elide: Text.ElideRight
                        text: pill.modelData.label
                    }
                }

                MouseArea {
                    id: pillMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: pill.trigger()
                }
            }
        }
    }

    Loader {
        id: replyLoader
        x: actionContainer.replyInset
        width: actionContainer.width - actionContainer.replyInset * 2
        anchors.verticalCenter: parent.verticalCenter
        active: actionContainer.modelInterface.replying
        opacity: status === Loader.Ready ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: M3.durationMedium2
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingStandardDecelerate
            }
        }

        sourceComponent: NotificationReplyField {
            modelInterface: actionContainer.modelInterface
            onBeginReplyRequested: actionContainer.beginReply()
        }

        onLoaded: item.activate()
    }
}
