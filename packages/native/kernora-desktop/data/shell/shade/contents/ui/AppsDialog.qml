/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.taskmanager as TaskManager
import "m3"

DialogPage {
    id: page

    required property QtObject backend
    signal requestClose()

    title: i18n("Active apps")
    subtitle: i18n("These apps are open and running, even when you’re not using them. Stop the ones you don’t need to free up memory.")
    bodyMargin: 24
    bodyGap: 24
    neutralText: i18n("Task Manager")
    onNeutralClicked: {
        backend.launch("kernora-taskmanager");
        requestClose();
    }

    TaskManager.TasksModel {
        id: tasks
        groupMode: TaskManager.TasksModel.GroupApplications
        groupInline: false
        filterByVirtualDesktop: false
        filterByActivity: false
        filterByScreen: false
        filterHidden: false
    }

    Repeater {
        model: tasks
        delegate: Item {
            id: app
            required property var model
            required property int index
            property bool stopping: false
            width: parent.width
            height: 64

            Kirigami.Icon {
                anchors.verticalCenter: parent.verticalCenter
                width: 28
                height: 28
                roundToIconSize: false
                source: app.model.decoration
            }
            Column {
                anchors.left: parent.left
                anchors.leftMargin: 40
                anchors.right: stop.left
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter

                MText {
                    width: parent.width
                    role: "plainLabelLarge"
                    text: app.model.AppName || app.model.display || ""
                }
                MText {
                    width: parent.width
                    role: "plainBodyMedium"
                    color: M3.surfaceVariantContent
                    text: app.model.IsGroupParent ? i18np("%1 window", "%1 windows", app.model.ChildCount) : (app.model.display || "")
                }
            }
            DialogButton {
                id: stop
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                filled: true
                enabled: !app.stopping
                text: app.stopping ? i18n("Stopping…") : i18n("Stop")
                onClicked: {
                    app.stopping = true;
                    tasks.requestClose(tasks.makeModelIndex(app.index));
                    giveUp.restart();
                }
                Timer {
                    id: giveUp
                    interval: 5000
                    onTriggered: app.stopping = false
                }
            }
        }
    }
}
