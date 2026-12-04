/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma Singleton

import QtQuick

QtObject {
    signal toggleRequested(string screen)

    function requestToggle(screen: string): void {
        toggleRequested(screen);
    }
}
