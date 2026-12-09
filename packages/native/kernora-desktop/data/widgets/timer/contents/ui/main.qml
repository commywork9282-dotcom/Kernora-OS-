/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Layouts
import org.kde.notification
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid

PlasmoidItem {
    id: root

    readonly property bool inPanel: Plasmoid.formFactor !== PlasmaCore.Types.Planar
    preferredRepresentation: inPanel ? null : fullRepresentation
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground

    switchWidth: Plasmoid.configuration.placed ? 0 : 120
    switchHeight: Plasmoid.configuration.placed ? 0 : 120

    Timer {
        running: !Plasmoid.configuration.placed
        interval: 2000
        onTriggered: Plasmoid.configuration.placed = true
    }

    property real now: Date.now()
    property var timers: ({})
    property QtObject expiredNote: null
    property QtObject runningNote: null
    property string expiredKey: ""
    property string runningKey: ""
    readonly property int sendLag: 110

    readonly property var presets: {
        const list = [];
        const raw = String(Plasmoid.configuration.presets || "").split(",");
        for (let i = 0; i < raw.length && list.length < 3; ++i) {
            const value = Number(raw[i]);
            if (value > 0 && list.indexOf(value) < 0) {
                list.push(value);
            }
        }
        return list.length > 0 ? list : [600, 60, 300];
    }

    readonly property var items: presets.map(seconds => {
        const state = timers[String(seconds)];
        const total = seconds * 1000;
        if (!state) {
            return { label: presetLabel(seconds), state: "idle", remaining: total, total: total };
        }
        const remaining = state.state === "running" ? Math.max(0, state.endsAt - now)
            : state.state === "paused" ? state.left : 0;
        return { label: presetLabel(seconds), state: state.state, remaining: remaining, total: total };
    })

    readonly property bool ticking: {
        for (const key in timers) {
            if (timers[key].state === "running") {
                return true;
            }
        }
        return false;
    }

    toolTipMainText: i18n("Timers")
    toolTipSubText: ""

    function presetLabel(seconds: int): string {
        const hours = Math.floor(seconds / 3600);
        const minutes = Math.floor(seconds % 3600 / 60);
        const rest = seconds % 60;
        if (hours > 0) {
            return minutes > 0 ? i18nc("@label timer length", "%1h %2m", hours, minutes) : i18nc("@label timer length", "%1h", hours);
        }
        if (minutes > 0) {
            return rest > 0 ? i18nc("@label timer length", "%1m %2s", minutes, rest) : i18nc("@label timer length", "%1m", minutes);
        }
        return i18nc("@label timer length", "%1s", rest);
    }

    function chronometer(seconds: int): string {
        const total = Math.abs(seconds);
        const hours = Math.floor(total / 3600);
        const pad = number => (number < 10 ? "0" : "") + number;
        const text = (hours > 0 ? hours + ":" : "") + pad(Math.floor(total % 3600 / 60)) + ":" + pad(total % 60);
        return seconds < 0 ? "\u2212" + text : text;
    }

    function aligned(endsAt: real): real {
        const rest = endsAt - (Date.now() + (runningNote ? sendLag : 10));
        const shift = ((990 - rest) % 1000 + 1000) % 1000;
        return endsAt + (shift > 500 ? shift - 1000 : shift);
    }

    function store(next: var) {
        timers = next;
        Plasmoid.configuration.timers = JSON.stringify(next);
        sync();
    }

    function copy(): var {
        return JSON.parse(JSON.stringify(timers));
    }

    function start(seconds: int) {
        const next = copy();
        next[String(seconds)] = { state: "running", endsAt: Date.now() + seconds * 1000 };
        now = Date.now();
        store(next);
    }

    function clear(seconds: int) {
        const next = copy();
        delete next[String(seconds)];
        store(next);
    }

    function pause(key: string) {
        const state = timers[key];
        if (!state || state.state !== "running") {
            return;
        }
        const next = copy();
        next[key] = { state: "paused", left: Math.max(0, state.endsAt - Date.now()) };
        now = Date.now();
        store(next);
    }

    function resume(key: string) {
        const state = timers[key];
        if (!state || state.state !== "paused") {
            return;
        }
        const next = copy();
        next[key] = { state: "running", endsAt: aligned(Date.now() + state.left) };
        now = Date.now();
        store(next);
    }

    function addMinute(key: string) {
        const state = timers[key];
        if (!state) {
            return;
        }
        const next = copy();
        if (state.state === "running") {
            next[key] = { state: "running", endsAt: state.endsAt + 60000 };
        } else if (state.state === "paused") {
            next[key] = { state: "paused", left: state.left + 60000 };
        } else {
            next[key] = { state: "running", endsAt: aligned(Date.now() + 60000) };
        }
        now = Date.now();
        store(next);
    }

    function reset(states: var) {
        const next = copy();
        for (const key in next) {
            if (states.indexOf(next[key].state) >= 0) {
                delete next[key];
            }
        }
        store(next);
    }

    function activate(index: int) {
        const seconds = presets[index];
        if (seconds === undefined) {
            return;
        }
        const key = String(seconds);
        const state = timers[key];
        if (!state) {
            start(seconds);
        } else if (state.state === "running") {
            pause(key);
        } else if (state.state === "paused") {
            resume(key);
        } else {
            clear(seconds);
        }
    }

    function cancel(index: int) {
        if (presets[index] !== undefined) {
            clear(presets[index]);
        }
    }

    function add(seconds: int) {
        if (seconds <= 0) {
            return;
        }
        const list = [seconds].concat(presets.filter(value => value !== seconds));
        while (list.length > 3) {
            let drop = list.length - 1;
            for (let i = list.length - 1; i > 0; --i) {
                if (!timers[String(list[i])]) {
                    drop = i;
                    break;
                }
            }
            list.splice(drop, 1);
        }
        Plasmoid.configuration.presets = list.join(",");
        start(seconds);
    }

    function check() {
        const time = Date.now();
        now = time;
        let changed = false;
        const next = copy();
        for (const key in next) {
            const state = next[key];
            if (state.state === "running" && state.endsAt <= time) {
                next[key] = { state: "done", endsAt: state.endsAt };
                changed = true;
            }
        }
        if (changed) {
            store(next);
        }
    }

    function action(label: string, handler: var): QtObject {
        const item = actionComponent.createObject(root, { label: label });
        item.activated.connect(handler);
        return item;
    }

    function post(note: QtObject, category: string, title: string, text: string, actions: var, signature: string, previous: string) {
        note.hints = { "category": category, "resident": true, "x-kde-origin-name": category === "x-kernora.timer.expired" ? category : "x-kernora.timer" };
        note.title = title;
        note.text = text;
        if (previous.split("|")[0] !== signature.split("|")[0]) {
            note.actions = actions.map(entry => action(entry[0], entry[1]));
        }
    }

    function drop(note: QtObject) {
        if (note) {
            note.close();
            note.destroy();
        }
    }

    function sync() {
        const time = Date.now();
        const keys = Object.keys(timers);
        const expired = keys.filter(key => timers[key].state === "done")
            .sort((a, b) => (timers[a].endsAt || 0) - (timers[b].endsAt || 0));
        const running = keys.filter(key => timers[key].state === "running")
            .sort((a, b) => timers[a].endsAt - timers[b].endsAt);
        const paused = keys.filter(key => timers[key].state === "paused")
            .sort((a, b) => timers[a].left - timers[b].left);
        const wait = Math.min(syncRunning(running.concat(paused), running.length > 0, time), syncExpired(expired, time));
        if (wait < 1000) {
            syncLater.interval = wait;
            syncLater.restart();
        }
    }

    function syncRunning(list: var, anyRunning: bool, time: real): int {
        if (list.length === 0) {
            const note = runningNote;
            runningNote = null;
            runningKey = "";
            drop(note);
            return 1000;
        }
        const key = list[0];
        const first = timers[key];
        const fresh = runningNote === null;
        const lag = fresh ? 10 : sendLag;
        const single = list.length === 1;
        const text = single ? (anyRunning ? i18n("Timer") : i18n("Timer paused"))
                            : anyRunning ? i18n("%1 timers", list.length) : i18n("%1 timers paused", list.length);
        const actions = !single ? [[i18n("Reset all timers"), () => reset(["running", "paused"])]]
                      : anyRunning ? [[i18n("Pause"), () => pause(key)], [i18n("Add 1 min"), () => addMinute(key)]]
                      : [[i18n("Resume"), () => resume(key)], [i18n("Reset"), () => clear(Number(key))]];
        const base = anyRunning ? "e" + first.endsAt : "l" + first.left;
        const signature = [actions.map(entry => entry[0]).join(",") + "/" + key, text, base].join("|");
        if (signature === runningKey) {
            return 1000;
        }
        if (anyRunning) {
            const rest = first.endsAt - (time + lag);
            const wait = ((rest - 990) % 1000 + 1000) % 1000;
            if (wait > 30 && wait < 970) {
                return wait;
            }
        }
        const seconds = anyRunning ? Math.floor((first.endsAt - (time + lag)) / 1000) : Math.floor(first.left / 1000);
        const note = runningNote || runningComponent.createObject(root);
        post(note, anyRunning ? "x-kernora.timer.running" : "x-kernora.timer.paused", chronometer(seconds), text, actions, signature, runningKey);
        runningKey = signature;
        if (fresh) {
            runningNote = note;
            note.sendEvent();
        }
        return 1000;
    }

    function syncExpired(list: var, time: real): int {
        if (list.length === 0) {
            const note = expiredNote;
            expiredNote = null;
            expiredKey = "";
            drop(note);
            return 1000;
        }
        const key = list[0];
        const first = timers[key];
        const fresh = expiredNote === null;
        const lag = fresh ? 10 : sendLag;
        const single = list.length === 1;
        const text = single ? i18n("Time's up") : i18n("%1 timers expired", list.length);
        const actions = single ? [[i18n("Stop"), () => reset(["done"])], [i18n("Add 1 min"), () => addMinute(key)]]
                               : [[i18n("Stop all timers"), () => reset(["done"])]];
        const signature = [actions.map(entry => entry[0]).join(",") + "/" + key, text, "e" + first.endsAt].join("|");
        if (signature === expiredKey) {
            return 1000;
        }
        const elapsed = time + lag - first.endsAt;
        if (!fresh) {
            const wait = ((10 - elapsed) % 1000 + 1000) % 1000;
            if (wait > 30 && wait < 970) {
                return wait;
            }
        }
        const note = expiredNote || expiredComponent.createObject(root);
        post(note, "x-kernora.timer.expired", chronometer(-Math.floor(Math.max(0, elapsed) / 1000)), text, actions, signature, expiredKey);
        expiredKey = signature;
        if (fresh) {
            expiredNote = note;
            note.sendEvent();
        }
        return 1000;
    }

    Timer {
        id: syncLater
        onTriggered: root.sync()
    }

    Component {
        id: actionComponent

        NotificationAction {}
    }

    Component {
        id: expiredComponent

        Notification {
            id: expiredAlert

            componentName: "kernora-clock"
            eventId: "timerFinished"
            iconName: "org.kernora.clock"
            urgency: Notification.HighUrgency
            flags: Notification.Persistent | Notification.LoopSound
            autoDelete: false
            onClosed: {
                if (root.expiredNote === expiredAlert) {
                    root.expiredNote = null;
                    root.expiredKey = "";
                    root.reset(["done"]);
                }
            }
        }
    }

    Component {
        id: runningComponent

        Notification {
            id: runningAlert

            componentName: "kernora-clock"
            eventId: "timerRunning"
            iconName: "org.kernora.clock"
            urgency: Notification.NormalUrgency
            flags: Notification.Persistent
            autoDelete: false
            onClosed: {
                if (root.runningNote === runningAlert) {
                    root.runningNote = null;
                    root.runningKey = "";
                }
            }
        }
    }

    Component.onCompleted: {
        let saved = {};
        try {
            saved = JSON.parse(Plasmoid.configuration.timers || "{}");
        } catch (error) {
            saved = {};
        }
        const time = Date.now();
        const next = {};
        for (const key in saved) {
            const state = saved[key];
            if (state.state === "running" && state.endsAt <= time - 60000) {
                continue;
            }
            if (state.state === "done") {
                continue;
            }
            next[key] = state;
        }
        timers = next;
        Plasmoid.configuration.timers = JSON.stringify(next);
        check();
        sync();
    }

    Component.onDestruction: {
        drop(expiredNote);
        drop(runningNote);
    }

    Timer {
        running: root.ticking
        repeat: true
        triggeredOnStart: true
        interval: {
            let wait = 1000;
            for (const key in root.timers) {
                const state = root.timers[key];
                if (state.state === "running") {
                    const left = state.endsAt - root.now;
                    wait = Math.min(wait, left > 0 ? (left % 1000 || 1000) + 5 : 5);
                }
            }
            return Math.max(5, wait);
        }
        onTriggered: root.check()
    }

    fullRepresentation: Item {
        id: full

        LiftHandler {}

        Layout.preferredWidth: root.inPanel ? 272 : -1
        Layout.preferredHeight: root.inPanel ? 284 : -1
        Layout.minimumWidth: 80
        Layout.minimumHeight: 80
        Layout.maximumWidth: root.inPanel ? Layout.preferredWidth : Infinity
        Layout.maximumHeight: root.inPanel ? Layout.preferredHeight : Infinity

        TimerFace {
            anchors.fill: parent
            items: root.items
            title: i18n("Timers")
            onActivated: index => root.activate(index)
            onCancelled: index => root.cancel(index)
            onAdded: keypad.openFor(full)
        }

        TimerKeypad {
            id: keypad
            onStarted: seconds => root.add(seconds)
        }
    }
}
