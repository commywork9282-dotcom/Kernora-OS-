/*
    SPDX-FileCopyrightText: 2023-2025 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Window
import org.kde.kwin
import org.kernora.m3

QtObject {
    readonly property Window view: Window {
        id: window

        property bool __kwin_outline: true

        property bool inside: false
        property real fraction: 0
        property real progress: 1
        property rect from: Qt.rect(0, 0, 0, 0)
        property rect to: Qt.rect(0, 0, 0, 0)
        property rect area: Qt.rect(0, 0, 0, 0)
        readonly property int duration: Math.max(1, Math.round(200 * M3.motionScale))

        flags: Qt.BypassWindowManagerHint | Qt.FramelessWindowHint | Qt.WindowTransparentForInput
        color: "transparent"
        visible: false

        function screenOf(geometry) {
            return Workspace.screenAt(Qt.point(geometry.x + geometry.width / 2, geometry.y + geometry.height / 2));
        }

        function target(geometry) {
            const screen = screenOf(geometry);
            const full = Workspace.clientArea(Workspace.FullScreenArea, screen, Workspace.currentDesktop);
            const area = Workspace.clientArea(Workspace.MaximizeArea, screen, Workspace.currentDesktop);
            const padding = area.y > full.y ? area.y - full.y : M3.px(24);
            const whole = geometry.x === area.x && geometry.y === area.y
                && geometry.width === area.width && geometry.height === area.height;
            const left = geometry.x + padding;
            const top = geometry.y > area.y || whole ? geometry.y + padding : geometry.y;
            const right = geometry.x + geometry.width - padding;
            const bottom = geometry.y + geometry.height - padding;
            return Qt.rect(left - window.x, top - window.y, Math.max(0, right - left), Math.max(0, bottom - top));
        }

        function shrunk(bounds) {
            const dx = Math.trunc(bounds.width * 0.015);
            const dy = Math.trunc(bounds.height * 0.015);
            return Qt.rect(bounds.x + dx, bounds.y + dy, bounds.width - 2 * dx, bounds.height - 2 * dy);
        }

        function current() {
            return Qt.rect(window.from.x + (window.to.x - window.from.x) * window.progress,
                           window.from.y + (window.to.y - window.from.y) * window.progress,
                           window.from.width + (window.to.width - window.from.width) * window.progress,
                           window.from.height + (window.to.height - window.from.height) * window.progress);
        }

        function dragging() {
            const windows = Workspace.stackingOrder;
            for (let i = 0; i < windows.length; ++i) {
                if (windows[i] && windows[i].move) {
                    return true;
                }
            }
            return false;
        }

        function play(start, end, fade) {
            bounds.stop();
            window.from = start;
            window.to = end;
            window.progress = 0;
            if (fade !== 0) {
                alpha.stop();
                alpha.to = fade > 0 ? 1 : 0;
            }
            if (M3.motionScale <= 0) {
                window.progress = 1;
                if (fade !== 0) {
                    window.fraction = alpha.to;
                }
                return;
            }
            bounds.start();
            if (fade !== 0) {
                alpha.start();
            }
        }

        function same(a, b) {
            return a.x === b.x && a.y === b.y && a.width === b.width && a.height === b.height;
        }

        function enter() {
            const screen = screenOf(outline.geometry);
            const full = Workspace.clientArea(Workspace.FullScreenArea, screen, Workspace.currentDesktop);
            if (window.inside && same(full, window.area)) {
                const end = target(outline.geometry);
                if (!same(end, window.to)) {
                    play(current(), end, 0);
                }
                return;
            }
            window.inside = true;
            window.area = full;
            window.x = full.x;
            window.y = full.y;
            window.width = full.width;
            window.height = full.height;
            const end = target(outline.geometry);
            window.fraction = 0;
            play(shrunk(end), end, 1);
            window.visible = true;
        }

        function leave() {
            if (!window.inside) {
                return;
            }
            window.inside = false;
            if (!dragging() || M3.motionScale <= 0) {
                bounds.stop();
                alpha.stop();
                window.visible = false;
                window.fraction = 0;
                return;
            }
            const start = current();
            play(start, shrunk(start), -1);
        }

        Connections {
            target: outline

            function onActiveChanged() {
                if (outline.active) {
                    window.enter();
                } else {
                    window.leave();
                }
            }

            function onGeometryChanged() {
                if (outline.active && window.inside) {
                    window.enter();
                }
            }
        }

        Component.onCompleted: {
            if (outline.active) {
                enter();
            }
        }

        NumberAnimation {
            id: bounds
            target: window
            property: "progress"
            from: 0
            to: 1
            duration: window.duration
            easing.type: Easing.OutQuad
        }

        NumberAnimation {
            id: alpha
            target: window
            property: "fraction"
            duration: window.duration
            easing.type: Easing.OutQuad
            onFinished: {
                if (!window.inside && window.fraction <= 0) {
                    window.visible = false;
                }
            }
        }

        Item {
            readonly property rect box: window.current()

            x: box.x
            y: box.y
            width: box.width
            height: box.height

            Rectangle {
                anchors.fill: parent
                radius: M3.px(28)
                color: M3.withAlpha(M3.primaryFixed, 0.35 * window.fraction)
            }

            Rectangle {
                anchors.fill: parent
                radius: M3.px(28)
                color: "transparent"
                border.width: M3.px(2)
                border.color: M3.withAlpha(M3.primaryFixed, window.fraction)
            }
        }
    }
}
