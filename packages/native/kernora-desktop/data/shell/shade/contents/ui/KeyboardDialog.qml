/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.plasma.workspace.keyboardlayout as Keyboards

DialogPage {
    id: page

    required property QtObject backend
    signal requestClose()

    title: i18n("Keyboard")
    subtitle: i18n("Tap a layout to switch to it")
    neutralText: i18n("Settings")
    onNeutralClicked: {
        backend.openSettings("input");
        requestClose();
    }

    Keyboards.KeyboardLayout { id: keyboard }

    Repeater {
        model: keyboard.layoutsList
        delegate: DialogRow {
            required property var modelData
            required property int index
            width: parent.width
            icon: "kernora-tile-keyboard"
            title: modelData.longName || modelData.displayName || modelData.shortName
            subtitle: String(modelData.displayName || modelData.shortName).toUpperCase()
            active: keyboard.layout === index
            onClicked: keyboard.layout = index
        }
    }
}
