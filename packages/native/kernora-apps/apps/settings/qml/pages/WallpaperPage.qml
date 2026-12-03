/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Controls as QQC2
import org.kernora.m3
import org.kernora.host

Rectangle {
    id: page

    readonly property var app: QQC2.ApplicationWindow.window
    readonly property string title: i18n("Wallpaper & style")
    readonly property var picker: loader.item
    readonly property bool ownsBack: picker !== null && (picker.route !== "main" || picker.inOption)

    function back(): void {
        if (picker) {
            picker.navigate();
        }
    }

    color: M3.surface

    DomainLoader {
        id: loader
        anchors.fill: parent
        focus: true
        folder: "wallpaper"
        file: "Picker.qml"
        domain: "kernora-wallpaper"
    }

    Binding {
        when: page.picker !== null
        target: page.picker
        property: "background"
        value: page.color
    }

    Binding {
        when: page.picker !== null
        target: page.picker
        property: "closable"
        value: page.app ? page.app.canGoBack && (page.QQC2.StackView.index > 0 || page.app.narrow) : false
    }

    Connections {
        target: page.picker
        function onCloseRequested(): void {
            page.app.goBack();
        }
    }
}
