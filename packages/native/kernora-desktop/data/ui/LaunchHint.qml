/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.plasma.workspace.dbus as DBus

QtObject {
    function appId(id: var, url: var): string {
        let app = String(id ?? "");
        if (app.startsWith("applications:")) {
            app = app.substring(13);
        }
        if (!app.endsWith(".desktop")) {
            const path = String(url ?? "");
            app = path.endsWith(".desktop") ? path.substring(path.lastIndexOf("/") + 1) : "";
        }
        return app;
    }

    function prepare(id: var, url: var, icon: Item): void {
        const app = appId(id, url);
        if (app.length === 0 || !icon || !icon.visible || !icon.Window.window || icon.width <= 0 || icon.height <= 0) {
            return;
        }
        const point = icon.mapToGlobal(0, 0);
        const corner = icon.mapToGlobal(icon.width, icon.height);
        DBus.SessionBus.asyncCall({
            service: "org.kde.KWin",
            path: "/org/kernora/Launch",
            iface: "org.kernora.Launch",
            member: "Prepare",
            arguments: [new DBus.string(app), new DBus.int32(Math.round(point.x)), new DBus.int32(Math.round(point.y)),
                        new DBus.int32(Math.round(corner.x - point.x)), new DBus.int32(Math.round(corner.y - point.y))],
            signature: "(siiii)"
        });
    }
}
