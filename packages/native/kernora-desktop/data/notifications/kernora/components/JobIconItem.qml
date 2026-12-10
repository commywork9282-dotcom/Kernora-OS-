/*
    SPDX-FileCopyrightText: 2019 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2024 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick

import org.kde.kirigami as Kirigami

import org.kde.plasma.private.notifications as Notifications

import org.kernora.m3

Item {
    id: jobDragIconItem

    property ModelInterface modelInterface

    readonly property bool shown: modelInterface.jobOpenUrl !== ""
    readonly property alias dragging: jobDragArea.dragging

    Notifications.FileMenu {
        id: otherFileActionsMenu
        url: jobDragIconItem.modelInterface.jobOpenUrl
        onActionTriggered: action => jobDragIconItem.modelInterface.fileActionInvoked(action)
    }

    Rectangle {
        id: jobDragIcon
        anchors.fill: parent
        radius: width / 2
        color: "#607d8b"

        Kirigami.Icon {
            anchors.centerIn: parent
            width: 24
            height: 24
            isMask: true
            roundToIconSize: false
            color: "white"
            source: PixelGlyphs.downloadDone
        }

        DraggableFileArea {
            id: jobDragArea
            anchors.fill: parent

            dragParent: jobDragIcon
            dragUrl: jobDragIconItem.modelInterface.jobOpenUrl
            dragPixmap: "folder-download"

            onActivated: jobDragIconItem.modelInterface.openUrl(jobDragIconItem.modelInterface.jobOpenUrl)
            onContextMenuRequested: pos => {
                otherFileActionsMenu.visualParent = this;
                otherFileActionsMenu.open(pos.x, pos.y);
            }
        }
    }
}
