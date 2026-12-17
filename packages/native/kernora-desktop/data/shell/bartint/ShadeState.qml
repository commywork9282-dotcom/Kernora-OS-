/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma Singleton

import QtQuick

QtObject {
    id: state

    property var screens: []
    property var guests: ({})
    property string screen: ""
    property bool shown: false
    property bool opening: false
    property bool quick: false
    property double quietUntil: 0

    function muffle(): void {
        quietUntil = Date.now() + 700;
    }

    signal toggleRequested(string screen)
    signal openRequested(string screen)
    signal closeRequested()
    signal volumeRequested(string screen)

    function requestToggle(screen: string): void {
        toggleRequested(screen);
    }

    function requestOpen(screen: string): void {
        openRequested(screen);
    }

    function requestVolume(screen: string): bool {
        if (screens.length === 0) {
            return false;
        }
        volumeRequested(screens.includes(screen) ? screen : screens[0]);
        return true;
    }

    function requestClose(): void {
        closeRequested();
    }

    function register(screen: string): void {
        if (screen.length > 0 && !screens.includes(screen)) {
            screens = screens.concat([screen]);
        }
    }

    function unregister(screen: string): void {
        screens = screens.filter(name => name !== screen);
        if (state.screen === screen) {
            state.shown = false;
            state.opening = false;
            state.quick = false;
            state.screen = "";
        }
    }

    function provide(screen: string, guest: Item): void {
        const next = Object.assign({}, guests);
        if (guest) {
            next[screen] = guest;
        } else {
            delete next[screen];
        }
        guests = next;
    }
}
