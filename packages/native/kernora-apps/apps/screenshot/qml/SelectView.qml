/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import QtQuick.Window
import org.kernora.m3
import org.kernora.system
import org.kde.layershell 1.0 as LayerShell

Window {
    id: view

    signal closed()

    property bool open: false

    property url shot
    property int shotWidth: 1
    property int shotHeight: 1
    property var words: []
    property bool reading: false
    property int first: -1
    property int last: -1
    property rect region: Qt.rect(0, 0, 0, 0)
    property string mode: ""
    property string notice: ""

    readonly property real scale: card.width / Math.max(1, shotWidth)
    readonly property bool hasText: first >= 0 && last >= 0
    readonly property bool hasRegion: region.width > 8 && region.height > 8

    function begin(url: url): void {
        shot = url;
        words = [];
        first = -1;
        last = -1;
        region = Qt.rect(0, 0, 0, 0);
        mode = "";
        notice = "";
        reading = true;
        open = true;
        show();
        raise();
        requestActivate();
        Process.run("tesseract", [localPath(url), "stdout", "-l", "rus+eng", "tsv"], (code, out) => {
            view.reading = false;
            view.words = code === 0 ? parse(out) : [];
        });
    }

    function localPath(url: url): string {
        return decodeURIComponent(String(url).replace(/^file:\/\//, ""));
    }

    function parse(tsv: string): var {
        const found = [];
        for (const line of tsv.split("\n")) {
            const cells = line.split("\t");
            if (cells.length < 12 || cells[0] !== "5") {
                continue;
            }
            const text = cells.slice(11).join("\t").trim();
            if (text.length === 0 || Number(cells[10]) < 50 || !/[0-9A-Za-z\u00C0-\u024F\u0400-\u04FF]/.test(text)) {
                continue;
            }
            found.push({
                x: Number(cells[6]), y: Number(cells[7]), w: Number(cells[8]), h: Number(cells[9]),
                line: cells[2] + "." + cells[3] + "." + cells[4], text: text
            });
        }
        return found;
    }

    function wordAt(px: real, py: real): int {
        const x = px / scale;
        const y = py / scale;
        for (let i = 0; i < words.length; ++i) {
            const w = words[i];
            if (x >= w.x - 3 && x <= w.x + w.w + 3 && y >= w.y - 3 && y <= w.y + w.h + 3) {
                return i;
            }
        }
        return -1;
    }

    function nearestWord(px: real, py: real): int {
        const x = px / scale;
        const y = py / scale;
        let best = -1;
        let distance = Infinity;
        for (let i = 0; i < words.length; ++i) {
            const w = words[i];
            const dx = Math.max(w.x - x, 0, x - (w.x + w.w));
            const dy = Math.max(w.y - y, 0, y - (w.y + w.h));
            const d = dx * dx + dy * dy * 4;
            if (d < distance) {
                distance = d;
                best = i;
            }
        }
        return best;
    }

    function selectedText(): string {
        const from = Math.min(first, last);
        const to = Math.max(first, last);
        let text = "";
        for (let i = from; i <= to; ++i) {
            if (i > from) {
                text += words[i].line === words[i - 1].line ? " " : "\n";
            }
            text += words[i].text;
        }
        return text;
    }

    function selectionBox(): rect {
        if (mode === "image") {
            return region;
        }
        if (!hasText) {
            return Qt.rect(0, 0, 0, 0);
        }
        let left = Infinity, top = Infinity, right = -Infinity, bottom = -Infinity;
        for (let i = Math.min(first, last); i <= Math.max(first, last); ++i) {
            const w = words[i];
            left = Math.min(left, w.x * scale);
            top = Math.min(top, w.y * scale);
            right = Math.max(right, (w.x + w.w) * scale);
            bottom = Math.max(bottom, (w.y + w.h) * scale);
        }
        return Qt.rect(left, top, right - left, bottom - top);
    }

    function croppedImage(): url {
        return Screenshot.crop(shot, Math.round(region.x / scale), Math.round(region.y / scale),
                               Math.round(region.width / scale), Math.round(region.height / scale));
    }

    function clearSelection(): void {
        first = -1;
        last = -1;
        region = Qt.rect(0, 0, 0, 0);
        mode = "";
    }

    function copy(): void {
        if (mode === "image") {
            Screenshot.copyToClipboard(croppedImage());
        } else {
            Screenshot.copyText(selectedText());
        }
        notice = i18n("Copied");
        noticeTimer.restart();
    }

    function share(): void {
        if (mode === "image") {
            Process.launchApplication("org.kernora.share.desktop", [croppedImage()]);
            dismiss();
            return;
        }
        const path = Process.environment("XDG_RUNTIME_DIR") + "/kernora-select-" + Date.now() + ".txt";
        Process.run("sh", ["-c", "cat > \"$1\"", "sh", path], code => {
            if (code === 0) {
                Process.launchApplication("org.kernora.share.desktop", ["file://" + path]);
            }
            view.dismiss();
        }, selectedText());
    }

    function edit(): void {
        const image = Screenshot.save(croppedImage());
        Process.launchApplication("org.kernora.photos.desktop", [image]);
        dismiss();
    }

    function dismiss(): void {
        open = false;
        hide();
        Screenshot.discard(shot);
        closed();
    }

    Timer {
        id: noticeTimer
        interval: 1500
        onTriggered: {
            view.notice = "";
            view.clearSelection();
        }
    }

    width: Screen.width
    height: Screen.height
    color: "transparent"
    flags: Qt.FramelessWindowHint
    title: i18n("Select")
    LayerShell.Window.scope: "kernora-select"
    LayerShell.Window.layer: LayerShell.Window.LayerOverlay
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: -1
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityExclusive

    Item {
        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: view.dismiss()

        Rectangle {
            anchors.fill: parent
            color: "#000000"
            opacity: 0.6
        }
        MouseArea {
            anchors.fill: parent
            onClicked: view.dismiss()
        }

        Rectangle {
            id: hint
            anchors.horizontalCenter: parent.horizontalCenter
            y: Math.max(16, card.y - height - 24)
            width: hintText.implicitWidth + 48
            height: 48
            radius: 24
            color: M3.surfaceBright
            MText {
                id: hintText
                anchors.centerIn: parent
                role: "bodyLarge"
                color: M3.surfaceContent
                text: view.notice.length > 0 ? view.notice
                    : view.reading ? i18n("Looking for text…")
                    : view.words.length > 0 ? i18n("Select text or drag over a picture")
                    : i18n("Drag over a picture to select it")
            }
        }

        Item {
            id: card
            readonly property real fitHeight: Math.round(view.height * 0.62)
            width: Math.round(fitHeight * view.shotWidth / Math.max(1, view.shotHeight))
            height: fitHeight
            anchors.centerIn: parent

            Item {
                anchors.fill: parent
                layer.enabled: true
                layer.effect: MultiEffect {
                    maskEnabled: true
                    maskSource: mask
                    maskThresholdMin: 0.5
                    maskSpreadAtMin: 1.0
                }
                Image {
                    anchors.fill: parent
                    source: view.shot
                    fillMode: Image.Stretch
                    smooth: true
                    onStatusChanged: {
                        if (status === Image.Ready) {
                            view.shotWidth = sourceSize.width;
                            view.shotHeight = sourceSize.height;
                        }
                    }
                }
                Rectangle {
                    anchors.fill: parent
                    color: "#000000"
                    opacity: view.hasText || view.hasRegion ? 0.12 : 0
                }
            }
            Rectangle {
                id: mask
                anchors.fill: parent
                radius: 28
                visible: false
                layer.enabled: true
            }

            Repeater {
                model: view.words
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    readonly property bool chosen: view.hasText
                        && index >= Math.min(view.first, view.last) && index <= Math.max(view.first, view.last)
                    x: modelData.x * view.scale - 2
                    y: modelData.y * view.scale - 2
                    width: modelData.w * view.scale + 4
                    height: modelData.h * view.scale + 4
                    radius: 3
                    color: M3.primary
                    opacity: chosen ? 0.45 : 0.14
                }
            }

            Rectangle {
                visible: view.mode === "image" && view.hasRegion
                x: view.region.x
                y: view.region.y
                width: view.region.width
                height: view.region.height
                radius: 12
                color: "transparent"
                border.width: 3
                border.color: M3.primary
            }

            MouseArea {
                anchors.fill: parent
                property point start
                cursorShape: view.wordAt(mouseX, mouseY) >= 0 ? Qt.IBeamCursor : Qt.CrossCursor
                hoverEnabled: true
                onPressed: mouse => {
                    start = Qt.point(mouse.x, mouse.y);
                    const hit = view.wordAt(mouse.x, mouse.y);
                    if (hit >= 0) {
                        view.mode = "text";
                        view.first = hit;
                        view.last = hit;
                        view.region = Qt.rect(0, 0, 0, 0);
                    } else {
                        view.mode = "image";
                        view.first = -1;
                        view.last = -1;
                        view.region = Qt.rect(mouse.x, mouse.y, 0, 0);
                    }
                }
                onPositionChanged: mouse => {
                    if (!pressed) {
                        return;
                    }
                    if (view.mode === "text") {
                        const near = view.nearestWord(mouse.x, mouse.y);
                        if (near >= 0) {
                            view.last = near;
                        }
                    } else {
                        const x = Math.max(0, Math.min(width, mouse.x));
                        const y = Math.max(0, Math.min(height, mouse.y));
                        view.region = Qt.rect(Math.min(start.x, x), Math.min(start.y, y),
                                              Math.abs(x - start.x), Math.abs(y - start.y));
                    }
                }
            }

            Rectangle {
                id: toolbar
                readonly property rect box: view.selectionBox()
                visible: (view.hasText || (view.mode === "image" && view.hasRegion)) && view.notice.length === 0
                x: Math.max(0, Math.min(card.width - width, box.x + box.width / 2 - width / 2))
                y: box.y - height - 12 >= 8 ? box.y - height - 12 : box.y + box.height + 12
                width: actions.implicitWidth + 16
                height: 48
                radius: 24
                color: M3.surfaceContainerHigh

                Row {
                    id: actions
                    anchors.centerIn: parent
                    Repeater {
                        model: view.mode === "image"
                            ? [{ text: i18n("Copy"), run: () => view.copy() },
                               { text: i18n("Share"), run: () => view.share() },
                               { text: i18n("Edit"), run: () => view.edit() }]
                            : [{ text: i18n("Copy"), run: () => view.copy() },
                               { text: i18n("Share"), run: () => view.share() }]
                        delegate: Item {
                            id: action
                            required property var modelData
                            width: label.implicitWidth + 24
                            height: 40
                            MStateLayer {
                                radius: 20
                                color: M3.surfaceContent
                                hovered: actionMouse.containsMouse
                                pressed: actionMouse.pressed
                                pressPoint: Qt.point(actionMouse.mouseX, actionMouse.mouseY)
                            }
                            MText {
                                id: label
                                anchors.centerIn: parent
                                role: "labelLarge"
                                color: M3.surfaceContent
                                text: action.modelData.text
                            }
                            MouseArea {
                                id: actionMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: action.modelData.run()
                            }
                        }
                    }
                }
            }
        }
    }
}
