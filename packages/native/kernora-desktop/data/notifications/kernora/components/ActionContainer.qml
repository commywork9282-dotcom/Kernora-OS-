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
    readonly property color pillInk: M3.accent1_200
    readonly property color pillOutline: M3.dark ? M3.neutral2_400 : M3.neutral2_300

    property var jobButtons: null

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
                    role: "bodyMedium"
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

                function trigger() {
                    actionContainer.modelInterface.actionInvoked(modelData.actionName);
                }

                Rectangle {
                    anchors.fill: parent
                    radius: height / 2
                    color: "transparent"
                    border.width: 1
                    border.color: actionContainer.pillOutline
                }

                MStateLayer {
                    radius: height / 2
                    color: actionContainer.pillInk
                    hovered: pillMouse.containsMouse
                    pressed: pillMouse.pressed
                    focused: pill.activeFocus
                    pressPoint: Qt.point(pillMouse.mouseX, pillMouse.mouseY)
                }

                MText {
                    id: pillLabel
                    anchors {
                        fill: parent
                        leftMargin: 16
                        rightMargin: 16
                    }
                    role: "bodyMedium"
                    color: actionContainer.pillInk
                    horizontalAlignment: Text.AlignHCenter
                    maximumLineCount: 1
                    text: pill.modelData.label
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
