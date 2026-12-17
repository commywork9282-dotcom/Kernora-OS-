/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.plasma.private.sessions

SessionManagement {
    function logout(): void { requestLogout(); }
    function reboot(): void { requestReboot(); }
    function shutdown(): void { requestShutdown(); }
    function powerMenu(): void { requestLogoutPrompt(); }
    function act(name: string): void {
        switch (name) {
        case "lock":
            lock();
            break;
        case "shutdown":
            requestShutdown(SessionManagement.ConfirmationMode.Skip);
            break;
        case "reboot":
            requestReboot(SessionManagement.ConfirmationMode.Skip);
            break;
        case "suspend":
            suspend();
            break;
        case "hibernate":
            hibernate();
            break;
        case "logout":
            requestLogout(SessionManagement.ConfirmationMode.Skip);
            break;
        }
    }
}
