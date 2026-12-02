/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Window
import org.kernora.system
import org.kernora.ui

Item {
    id: icon

    property var names: []
    property string name: names.length > 0 ? names[Math.min(attempt, names.length - 1)] : ""
    property string iconStyle: "default"
    property string shape: "circle"
    property real size: 48
    property int attempt: 0
    property url held
    readonly property url wanted: name.length === 0 ? "" : "image://appicon/" + iconStyle + "/" + shape + "/" + (Appearance.dark ? "dark" : "light")
                                                         + "/" + name + "?" + Appearance.colour
    readonly property bool failed: names.length > 0 && attempt >= names.length

    width: size
    height: size
    onNamesChanged: attempt = 0

    Image {
        anchors.fill: parent
        visible: picture.status !== Image.Ready && !icon.failed
        source: icon.held
        sourceSize: Qt.size(icon.size * Screen.devicePixelRatio, icon.size * Screen.devicePixelRatio)
        asynchronous: true
        smooth: true
        mipmap: true
    }
    Image {
        id: picture
        anchors.fill: parent
        source: icon.wanted
        sourceSize: Qt.size(icon.size * Screen.devicePixelRatio, icon.size * Screen.devicePixelRatio)
        asynchronous: true
        smooth: true
        mipmap: true
        onStatusChanged: {
            if (status === Image.Ready) {
                icon.held = source;
            } else if (status === Image.Error && icon.names.length > 0) {
                icon.attempt += 1;
            }
        }
    }
    AppIcon {
        anchors.centerIn: parent
        visible: icon.failed
        size: icon.size
        name: icon.names.length > 0 ? icon.names[icon.names.length - 1] : icon.name
    }
}
