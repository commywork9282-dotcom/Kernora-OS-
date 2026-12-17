/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.plasma.private.volume as PA
import org.kernora.bartint
import "m3"

DialogPage {
    id: page

    required property QtObject backend
    signal requestClose()

    title: i18n("Sound")
    subtitle: i18n("Tap a device to use it")
    neutralText: i18n("Settings")
    onNeutralClicked: {
        backend.openSettings("sound");
        requestClose();
    }

    PA.SinkModel { id: sinks }
    PA.SourceModel { id: sources }

    component Heading: MText {
        x: 20
        width: parent.width - 40
        height: 36
        role: "titleSmall"
        color: M3.surfaceVariantContent
    }

    Heading {
        visible: sinkRows.count > 0
        text: i18n("Output")
    }
    Repeater {
        id: sinkRows
        model: sinks
        delegate: DialogRow {
            required property var model
            width: parent.width
            icon: String(model.Description || "").match(/head|науш/i) ? "audio-headphones" : "audio-speakers"
            title: model.Description || model.Name || ""
            subtitle: model.Default ? i18n("In use") : ""
            active: model.Default === true
            onClicked: {
                ShadeState.muffle();
                model.PulseObject.default = true;
            }
        }
    }
    Heading {
        visible: sourceRows.count > 0
        text: i18n("Input")
    }
    Repeater {
        id: sourceRows
        model: sources
        delegate: DialogRow {
            required property var model
            width: parent.width
            icon: "audio-input-microphone"
            title: model.Description || model.Name || ""
            subtitle: model.Default ? i18n("In use") : ""
            active: model.Default === true
            onClicked: {
                ShadeState.muffle();
                model.PulseObject.default = true;
            }
        }
    }
}
