/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC2
import org.kernora.m3
import org.kernora.ui
import org.kernora.system
import "../components"

SettingsPage {
    id: page

    title: i18n("Status bar")

    ConfigEntry { id: icons; file: "kernorarc"; group: "StatusBar"; key: "notificationIcons"; defaultValue: "priority" }

    readonly property string choice: ["all", "priority", "none"].indexOf(String(icons.value)) >= 0 ? String(icons.value) : "priority"

    component Choice: ListItem {
        id: option

        property string value
        readonly property bool selected: page.choice === value

        Accessible.role: Accessible.RadioButton
        Accessible.checked: selected
        leading: Component {
            QQC2.RadioButton {
                checked: option.selected
                focusPolicy: Qt.NoFocus
                onClicked: icons.value = option.value
                Accessible.ignored: true
            }
        }
        onClicked: icons.value = value
    }

    Group {
        title: i18n("Notification icons")

        Choice {
            value: "all"
            title: i18n("All")
            subtitle: i18n("Show all notification icons")
        }
        Choice {
            value: "priority"
            title: i18n("Priority only")
            subtitle: i18n("Show priority notifications only")
        }
        Choice {
            value: "none"
            title: i18n("None")
            subtitle: i18n("Show no notification icons")
        }
    }
}
