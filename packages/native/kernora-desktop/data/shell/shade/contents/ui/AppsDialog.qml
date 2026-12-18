/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQml.Models
import org.kde.kirigami as Kirigami
import org.kde.plasma.plasma5support as P5Support
import org.kde.taskmanager as TaskManager
import "m3"

DialogPage {
    id: page

    required property QtObject backend
    signal requestClose()

    title: i18n("Active apps")
    subtitle: backend.hasBattery
        ? i18n("These apps are active and running, even when you’re not using them. This improves their functionality, but it may also affect battery life.")
        : i18n("These apps are active and running, even when you’re not using them. This improves their functionality, but it may also take up memory.")
    subtitleRole: "plainBodyMedium"
    subtitleGap: 16
    bodyMargin: 24
    bodyGap: 18
    buttons: false

    property var icons: ({})
    property int live: 0

    bodyStop: live === 0

    function recount(): void {
        let count = 0;
        for (let i = 0; i < shown.count; ++i) {
            if (!shown.get(i).stopped) {
                ++count;
            }
        }
        live = count;
    }

    function find(key: string): int {
        for (let i = 0; i < shown.count; ++i) {
            if (shown.get(i).key === key) {
                return i;
            }
        }
        return -1;
    }

    function add(app: QtObject): void {
        const row = find(app.key);
        icons[app.key] = app.icon;
        if (row < 0) {
            shown.append({ key: app.key, name: app.name, pid: app.pid, seconds: -1, stopped: false });
        } else {
            shown.set(row, { name: app.name, pid: app.pid, seconds: -1, stopped: false });
        }
        recount();
        ask.restart();
    }

    function drop(key: string): void {
        const row = find(key);
        if (row >= 0) {
            shown.setProperty(row, "stopped", true);
        }
        recount();
    }

    function stop(key: string): void {
        for (let i = 0; i < running.count; ++i) {
            if (running.objectAt(i).key === key) {
                tasks.requestClose(tasks.makeModelIndex(i));
                return;
            }
        }
    }

    function age(seconds: int): string {
        return seconds >= 3600
            ? i18nc("how long an app has been running, hours", "%1 hr", Math.round(seconds / 3600))
            : i18nc("how long an app has been running, minutes", "%1 min", Math.max(1, Math.round(seconds / 60)));
    }

    function aged(table: string): void {
        const known = {};
        for (const line of table.trim().split("\n")) {
            const part = line.trim().split(/\s+/);
            if (part.length === 2) {
                known[part[0]] = parseInt(part[1]);
            }
        }
        for (let i = 0; i < shown.count; ++i) {
            const found = known[shown.get(i).pid];
            if (found !== undefined) {
                shown.setProperty(i, "seconds", found);
            }
        }
        for (let i = 1; i < shown.count; ++i) {
            const own = shown.get(i).seconds;
            let to = i;
            while (to > 0 && own >= 0 && (shown.get(to - 1).seconds < 0 || shown.get(to - 1).seconds > own)) {
                --to;
            }
            if (to < i) {
                shown.move(i, to, 1);
            }
        }
    }

    Timer {
        id: ask
        interval: 0
        onTriggered: {
            const pids = [];
            for (let i = 0; i < shown.count; ++i) {
                if (shown.get(i).pid > 0) {
                    pids.push(shown.get(i).pid);
                }
            }
            if (pids.length > 0) {
                ages.connectSource("ps -o pid=,etimes= -p " + pids.join(","));
            }
        }
    }

    P5Support.DataSource {
        id: ages
        engine: "executable"
        onNewData: (source, data) => {
            disconnectSource(source);
            page.aged(String(data.stdout || ""));
        }
    }

    TaskManager.TasksModel {
        id: tasks
        groupMode: TaskManager.TasksModel.GroupApplications
        groupInline: false
        filterByVirtualDesktop: false
        filterByActivity: false
        filterByScreen: false
        filterHidden: false
    }

    Instantiator {
        id: running
        model: tasks
        delegate: QtObject {
            required property var model
            readonly property string key: String(model.AppId || model.display || "")
            readonly property string name: model.AppName || model.display || ""
            readonly property int pid: model.AppPid || 0
            readonly property var icon: model.decoration
        }
        onObjectAdded: (index, object) => page.add(object)
        onObjectRemoved: (index, object) => page.drop(object.key)
    }

    ListModel { id: shown }

    Repeater {
        model: shown
        delegate: Item {
            id: app
            required property string key
            required property string name
            required property int seconds
            required property bool stopped
            width: parent.width
            height: Math.max(stop.implicitHeight, words.height) + 32

            Item {
                width: parent.width
                height: parent.height - 32

                Kirigami.Icon {
                    x: 14 - width / 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: 30
                    height: width
                    roundToIconSize: false
                    smooth: true
                    source: page.icons[app.key]
                }
                Column {
                    id: words
                    anchors.left: parent.left
                    anchors.leftMargin: 40
                    anchors.right: stop.left
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter

                    MText {
                        width: parent.width
                        height: 21
                        topPadding: 1
                        role: "plainBodyMedium"
                        weight: 700
                        color: M3.surfaceVariantContent
                        text: app.name
                    }
                    MText {
                        width: parent.width
                        height: 20
                        topPadding: 1
                        role: "plainBodyMedium"
                        color: M3.surfaceVariantContent
                        visible: !app.stopped && app.seconds >= 0
                        text: page.age(app.seconds)
                    }
                }
                DialogButton {
                    id: stop
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    enabled: !app.stopped
                    text: app.stopped ? i18n("Stopped") : i18n("Stop")
                    onClicked: page.stop(app.key)
                }
            }
        }
    }
}
