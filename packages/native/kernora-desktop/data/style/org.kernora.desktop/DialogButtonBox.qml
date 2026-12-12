/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.desktop as Desktop
import "impl"

Desktop.DialogButtonBox {
    id: control

    spacing: M3.classic ? Kirigami.Units.mediumSpacing : 8
    padding: M3.classic ? Kirigami.Units.largeSpacing : 24
    topPadding: M3.classic ? Kirigami.Units.largeSpacing : 0

    function pixelButtons(): void {
        if (M3.classic) {
            return;
        }
        for (let i = 0; i < count; ++i) {
            const button = itemAt(i);
            if (button) {
                button.icon.name = "";
            }
        }
    }

    onStandardButtonsChanged: pixelButtons()
    Component.onCompleted: {
        if (!M3.classic) {
            buttonLayout = T.DialogButtonBox.AndroidLayout;
        }
        pixelButtons();
    }
}
