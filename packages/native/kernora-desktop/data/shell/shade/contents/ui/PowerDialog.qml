/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import "m3"

FocusScope {
    id: page

    required property QtObject backend
    property real limit: 0
    readonly property color plateColor: MShade.panel
    readonly property real plateRadius: 28
    readonly property bool blurred: true
    readonly property real cardWidth: menu.implicitWidth
    readonly property real shift: 12
    property Component cover: null

    signal dismissed()
    signal requestClose()

    implicitHeight: menu.implicitHeight

    function back(): bool {
        return false;
    }

    function act(name: string): void {
        requestClose();
        backend.powerAction(name);
    }

    MPowerMenu {
        id: menu
        anchors.horizontalCenter: parent.horizontalCenter
        focus: true
        actions: {
            const all = [];
            if (page.backend.canLock) {
                all.push({ icon: "kernora-power-lock", text: i18n("Lock"), run: () => page.act("lock") });
            }
            if (page.backend.canShutdown) {
                all.push({ icon: "kernora-power-off", text: i18n("Power off"), run: () => page.act("shutdown") });
            }
            if (page.backend.canReboot) {
                all.push({ icon: "kernora-power-restart", text: i18n("Restart"), run: () => page.act("reboot") });
            }
            if (page.backend.canSuspend) {
                all.push({ icon: "system-suspend", text: i18n("Sleep"), run: () => page.act("suspend") });
            }
            if (page.backend.canHibernate) {
                all.push({ icon: "system-suspend-hibernate", text: i18n("Hibernate"), run: () => page.act("hibernate") });
            }
            if (page.backend.canLogout) {
                all.push({ icon: "kernora-power-sign-out", text: i18n("Sign out"), run: () => page.act("logout") });
            }
            return all;
        }
        onDismissed: page.dismissed()
    }
}
