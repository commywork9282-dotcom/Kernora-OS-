/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.plasma.workspace.dbus as DBus

Item {
    id: root

    property bool invertAvailable: false
    property bool invertOn: false
    property bool colorsAvailable: false
    property bool colorsOn: false

    function call(service: string, path: string, iface: string, member: string, name: string, done: var): void {
        const reply = DBus.SessionBus.asyncCall({
            service: service,
            path: path,
            iface: iface,
            member: member,
            arguments: [new DBus.string(name)],
            signature: "(s)"
        });
        reply.finished.connect(() => {
            if (!reply.isError && done) {
                const value = reply.value;
                done((value !== null && typeof value === "object" ? value.value : value) === true);
            }
        });
    }

    function effects(member: string, name: string, done: var): void {
        call("org.kde.KWin", "/Effects", "org.kde.kwin.Effects", member, name, done);
    }

    function refresh(): void {
        effects("isEffectSupported", "invert", value => root.invertAvailable = value);
        effects("isEffectLoaded", "invert", value => root.invertOn = value);
        effects("isEffectSupported", "colorblindnesscorrection", value => root.colorsAvailable = value);
        effects("isEffectLoaded", "colorblindnesscorrection", value => root.colorsOn = value);
    }

    function toggleInvert(): void {
        if (invertOn) {
            invertOn = false;
            effects("unloadEffect", "invert", null);
            return;
        }
        effects("loadEffect", "invert", loaded => {
            root.invertOn = loaded;
            if (loaded) {
                invertShortcut.restart();
            }
        });
    }

    function toggleColors(): void {
        if (colorsOn) {
            colorsOn = false;
            effects("unloadEffect", "colorblindnesscorrection", null);
            return;
        }
        effects("loadEffect", "colorblindnesscorrection", loaded => root.colorsOn = loaded);
    }

    Timer {
        id: invertShortcut
        interval: 100
        onTriggered: root.call("org.kde.kglobalaccel", "/component/kwin", "org.kde.kglobalaccel.Component", "invokeShortcut", "Invert", null)
    }

    Component.onCompleted: refresh()
}
