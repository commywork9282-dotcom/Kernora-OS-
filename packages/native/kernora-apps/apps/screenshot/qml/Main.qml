/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import QtQuick.Window
import org.kernora.m3
import org.kernora.ui
import org.kernora.system
import org.kde.notification
import org.kde.layershell 1.0 as LayerShell

AppWindow {
    id: app

    width: 560
    height: 500
    minimumWidth: 400
    minimumHeight: 380
    color: M3.surfaceContainer
    visible: false
    title: i18n("Screenshot")

    property url saved
    property string mode: "region"
    property var current: null
    property int pending: 0
    property int captured: 0
    property string firstError: ""

    function start(): void {
        app.hide();
        startTimer.restart();
    }
    Timer {
        id: startTimer
        interval: 250
        onTriggered: app.captureScreens()
    }

    function captureScreens(): void {
        if (overlays.count === 0) {
            fail("");
            return;
        }
        pending = overlays.count;
        captured = 0;
        firstError = "";
        for (let i = 0; i < overlays.count; ++i) {
            const overlay = overlays.objectAt(i);
            overlay.frozen = "";
            Screenshot.captureScreen(overlay.screen.name, false, (ok, url, width, height) => {
                if (ok) {
                    overlay.frozen = url;
                    overlay.frozenWidth = width;
                    overlay.frozenHeight = height;
                    app.captured += 1;
                } else if (app.firstError.length === 0) {
                    app.firstError = url;
                }
                app.pending -= 1;
                if (app.pending === 0) {
                    app.openOverlays();
                }
            });
        }
    }

    function openOverlays(): void {
        if (captured === 0) {
            fail(firstError);
            return;
        }
        current = null;
        for (let i = 0; i < overlays.count; ++i) {
            const overlay = overlays.objectAt(i);
            if (String(overlay.frozen).length > 0) {
                overlay.open();
            }
        }
    }

    function closeOverlays(): void {
        for (let i = 0; i < overlays.count; ++i) {
            overlays.objectAt(i).hide();
        }
    }

    function cancel(): void {
        closeOverlays();
        if (!app.visible) {
            Qt.quit();
        }
    }

    function fail(message: string): void {
        saved = "";
        failure.text = message || i18n("The screen could not be captured.");
        app.show();
        app.raise();
    }

    function finish(url: url): void {
        closeOverlays();
        saved = Screenshot.save(url);
        if (String(saved).length === 0) {
            fail(i18n("The screenshot could not be saved."));
            return;
        }
        Screenshot.copyToClipboard(saved);
        shutterSound.sendEvent();
        failure.text = "";
        app.show();
        app.raise();
        app.requestActivate();
    }

    function capture(): void {
        const overlay = current;
        if (!overlay) {
            return;
        }
        if (mode === "screen") {
            finish(overlay.frozen);
        } else if (mode === "window") {
            closeOverlays();
            Screenshot.captureInteractive(0, false, (ok, url) => ok ? app.finish(url) : app.fail(""));
        } else if (overlay.area.valid) {
            const area = overlay.area;
            const scale = overlay.frozenWidth / overlay.width;
            finish(Screenshot.crop(overlay.frozen, Math.round(area.x * scale), Math.round(area.y * scale),
                                   Math.round(area.width * scale), Math.round(area.height * scale)));
        }
    }

    function route(args: var): bool {
        for (const argument of args || []) {
            const match = String(argument).match(/^kernora-screenshot:(window|select)\/([0-9A-Fa-f-]+)$/);
            if (match) {
                captureWindow(match[1], match[2]);
                return true;
            }
        }
        return false;
    }

    function captureWindow(kind: string, id: string): void {
        app.hide();
        Screenshot.captureWindow("{" + id + "}", (ok, url) => {
            if (!ok) {
                app.fail(url);
            } else if (kind === "select") {
                selectView.begin(url);
            } else {
                app.finish(url);
            }
        });
    }

    function handleArguments(args: var): void {
        if (!route(args)) {
            start();
        }
    }
    Component.onCompleted: {
        if (!route(startArguments)) {
            start();
        }
    }

    SelectView {
        id: selectView
        onClosed: app.quitWhenFree()
    }

    function quitWhenFree(): void {
        if (!app.visible && !selectView.open && !Screenshot.holdingClipboard) {
            Qt.quit();
        }
    }
    Connections {
        target: Screenshot
        function onHoldingClipboardChanged(): void {
            app.quitWhenFree();
        }
    }

    Instantiator {
        id: overlays
        model: Qt.application.screens

        delegate: Window {
            id: overlay

            required property var modelData
            property url frozen
            property int frozenWidth: 0
            property int frozenHeight: 0
            readonly property bool current: app.current === overlay
            readonly property Item area: selection

            function open(): void {
                selection.touched = false;
                show();
                raise();
                selection.reset();
                if (app.current === null) {
                    app.current = overlay;
                    requestActivate();
                }
            }

            screen: modelData
            transientParent: null
            width: modelData.width
            height: modelData.height
            LayerShell.Window.scope: "kernora-screenshot"
            LayerShell.Window.layer: LayerShell.Window.LayerOverlay
            LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
            LayerShell.Window.exclusionZone: -1
            LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityExclusive
            LayerShell.Window.screenConfiguration: LayerShell.Window.ScreenFromQWindow
            onWidthChanged: {
                if (!selection.touched) {
                    selection.reset();
                }
            }
            onHeightChanged: {
                if (!selection.touched) {
                    selection.reset();
                }
            }
            onActiveChanged: {
                if (active) {
                    app.current = overlay;
                }
            }

            flags: Qt.FramelessWindowHint
            color: "black"
            title: i18n("Take a screenshot")

            onClosing: close => {
                close.accepted = false;
                app.cancel();
            }

            Image {
                anchors.fill: parent
                source: overlay.frozen
                fillMode: Image.Stretch
                cache: false
            }

            HoverHandler {
                onHoveredChanged: {
                    if (hovered) {
                        app.current = overlay;
                    }
                }
            }

            Item {
                id: selection

                property real startX: 0
                property real startY: 0
                property bool touched: false
                readonly property bool valid: width >= 4 && height >= 4
                visible: app.mode === "region" && overlay.current

                function reset(): void {
                    width = overlay.width * 0.5;
                    height = overlay.height * 0.5;
                    x = overlay.width * 0.25;
                    y = overlay.height * 0.25;
                }

                Rectangle {
                    anchors.fill: parent
                    color: "transparent"
                    border.width: 2
                    border.color: M3.primary
                }
                Repeater {
                    model: [[0, 0], [1, 0], [0, 1], [1, 1]]
                    delegate: Rectangle {
                        required property var modelData
                        x: modelData[0] * selection.width - width / 2
                        y: modelData[1] * selection.height - height / 2
                        width: 16
                        height: 16
                        radius: 8
                        color: M3.primary
                        border.width: 2
                        border.color: M3.primaryContent
                    }
                }
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.top
                    anchors.bottomMargin: 8
                    visible: selection.valid
                    width: sizeLabel.implicitWidth + 20
                    height: 28
                    radius: M3.classic ? M3.cornerTooltip : 14
                    color: M3.inverseSurface
                    Text {
                        id: sizeLabel
                        anchors.centerIn: parent
                        color: M3.inverseOnSurface
                        font: M3.labelMedium
                        text: Math.round(selection.width * overlay.frozenWidth / Math.max(1, overlay.width)) + " × "
                            + Math.round(selection.height * overlay.frozenWidth / Math.max(1, overlay.width))
                    }
                }
            }
            Rectangle { visible: selection.visible; color: "#99000000"; x: 0; y: 0; width: parent.width; height: selection.y }
            Rectangle { visible: selection.visible; color: "#99000000"; x: 0; y: selection.y + selection.height; width: parent.width; height: parent.height - y }
            Rectangle { visible: selection.visible; color: "#99000000"; x: 0; y: selection.y; width: selection.x; height: selection.height }
            Rectangle { visible: selection.visible; color: "#99000000"; x: selection.x + selection.width; y: selection.y; width: parent.width - x; height: selection.height }
            Rectangle { visible: app.mode === "window"; anchors.fill: parent; color: "#66000000" }
            Rectangle { visible: app.mode === "region" && !overlay.current; anchors.fill: parent; color: "#99000000" }

            MouseArea {
                anchors.fill: parent
                enabled: app.mode === "region"
                cursorShape: Qt.CrossCursor
                property bool moving: false
                property point grab
                onPressed: mouse => {
                    app.current = overlay;
                    selection.touched = true;
                    const inside = mouse.x > selection.x && mouse.x < selection.x + selection.width
                        && mouse.y > selection.y && mouse.y < selection.y + selection.height;
                    moving = inside;
                    if (inside) {
                        grab = Qt.point(mouse.x - selection.x, mouse.y - selection.y);
                    } else {
                        selection.startX = mouse.x;
                        selection.startY = mouse.y;
                        selection.x = mouse.x;
                        selection.y = mouse.y;
                        selection.width = 0;
                        selection.height = 0;
                    }
                }
                onPositionChanged: mouse => {
                    if (moving) {
                        selection.x = Math.max(0, Math.min(overlay.width - selection.width, mouse.x - grab.x));
                        selection.y = Math.max(0, Math.min(overlay.height - selection.height, mouse.y - grab.y));
                    } else {
                        const x = Math.max(0, Math.min(overlay.width, mouse.x));
                        const y = Math.max(0, Math.min(overlay.height, mouse.y));
                        selection.x = Math.min(selection.startX, x);
                        selection.y = Math.min(selection.startY, y);
                        selection.width = Math.abs(x - selection.startX);
                        selection.height = Math.abs(y - selection.startY);
                    }
                }
                onDoubleClicked: app.capture()
            }

            Rectangle {
                visible: overlay.current
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 40
                width: toolbar.implicitWidth + 24
                height: 72
                radius: M3.classic ? M3.cornerCard : 36
                color: M3.surfaceContainerHigh

                RowLayout {
                    id: toolbar
                    anchors.centerIn: parent
                    spacing: 12

                    SegmentedButtons {
                        implicitWidth: 380
                        options: [
                            { value: "region", label: i18n("Area"), icon: "kernora-select-region" },
                            { value: "screen", label: i18n("Screen"), icon: "video-display" },
                            { value: "window", label: i18n("Window"), icon: "kernora-select-window" }
                        ]
                        currentValue: app.mode
                        onSelected: value => app.mode = value
                    }
                    QQC2.AbstractButton {
                        id: shutter
                        implicitWidth: 56
                        implicitHeight: 56
                        enabled: app.mode !== "region" || selection.valid
                        opacity: enabled ? 1 : 0.38
                        Accessible.name: i18n("Take the screenshot")
                        QQC2.ToolTip.text: i18n("Take the screenshot (Enter)")
                        QQC2.ToolTip.visible: hovered
                        MMorph { id: shutterMorph; active: shutter.pressed && !M3.classic }
                        background: Rectangle {
                            radius: 28 - 12 * shutterMorph.value
                            color: M3.primary
                            MStateLayer {
                                radius: parent.radius
                                color: M3.primaryContent
                                hovered: shutter.hovered
                                pressed: shutter.pressed
                            }
                            MIcon {
                                anchors.centerIn: parent
                                size: 26
                                source: "camera-photo"
                                color: M3.primaryContent
                            }
                        }
                        onClicked: app.capture()
                    }
                    IconButton {
                        iconName: "window-close"
                        text: i18n("Cancel (Esc)")
                        onClicked: app.cancel()
                    }
                }
            }

            Shortcut { sequences: ["Escape"]; onActivated: app.cancel() }
            Shortcut { sequences: ["Return", "Enter", "Space"]; onActivated: app.capture() }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 16

        RoundedClip {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: M3.classic ? M3.cornerImage : 24
            visible: String(app.saved).length > 0
            Rectangle { anchors.fill: parent; color: M3.surfaceContainerHighest }
            Image {
                anchors.fill: parent
                anchors.margins: 8
                source: app.saved
                fillMode: Image.PreserveAspectFit
                cache: false
                asynchronous: true
            }
        }
        EmptyState {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: failure.text.length > 0
            icon: "dialog-error"
            title: i18n("No screenshot")
            text: failure.text
        }
        Text { id: failure; visible: false }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            visible: String(app.saved).length > 0
            MText { role: "titleMedium"; text: i18n("Saved and copied") }
            MText {
                Layout.fillWidth: true
                role: "bodySmall"
                color: M3.surfaceVariantContent
                text: decodeURIComponent(String(app.saved).replace(/^file:\/\//, ""))
                elide: Text.ElideMiddle
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            QQC2.Button {
                text: i18n("Take another")
                icon.name: "camera-photo"
                highlighted: true
                onClicked: app.start()
            }
            Item { Layout.fillWidth: true }
            IconButton {
                visible: String(app.saved).length > 0
                iconName: "document-open"
                text: i18n("Open")
                onClicked: Process.openUrl(app.saved)
            }
            IconButton {
                visible: String(app.saved).length > 0
                iconName: "system-file-manager"
                text: i18n("Show in Files")
                onClicked: Process.launchApplication("org.kernora.files.desktop", [app.saved])
            }
            IconButton {
                visible: String(app.saved).length > 0
                iconName: "user-trash"
                text: i18n("Delete")
                onClicked: {
                    Screenshot.discard(app.saved);
                    app.saved = "";
                    Qt.quit();
                }
            }
        }
    }

    Notification {
        id: shutterSound
        componentName: "kernora-screenshot"
        eventId: "captured"
        title: i18n("Screenshot taken")
        iconName: "org.kernora.screenshot"
    }
}
