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

    readonly property var buttons: {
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
    implicitHeight: replyLoader.active ? Math.max(48, replyLoader.implicitHeight + 18) : 48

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
        visible: opacity > 0

        Behavior on opacity {
            NumberAnimation {
                duration: M3.durationShort4
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingStandardAccelerate
            }
        }

        Repeater {
            model: actionContainer.buttons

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
                    role: "titleSmallEmphasized"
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
