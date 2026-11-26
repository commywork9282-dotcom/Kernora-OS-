/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kernora.m3
import org.kernora.ui

Item {
    id: glyph

    property bool themed: false
    property bool original: false
    property real size: 54

    width: size
    height: size

    AppIcon {
        anchors.centerIn: parent
        visible: !glyph.themed
        size: glyph.size
        name: "org.kernora.files"
    }
    Rectangle {
        anchors.fill: parent
        visible: glyph.themed
        radius: glyph.original ? glyph.size * 0.22 : glyph.size / 2
        color: M3.primaryContainer

        MIcon {
            anchors.centerIn: parent
            size: glyph.size * 0.5
            source: "folder"
            color: M3.primaryContainerContent
        }
    }
}
