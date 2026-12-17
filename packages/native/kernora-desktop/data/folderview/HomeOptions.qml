/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2025 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Shapes
import QtQuick.Window
import QtCore
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import org.kde.plasma.plasma5support as P5Support
import org.kernora.m3
import org.kernora.ui as UI
import org.kernora.system

PlasmaCore.Dialog {
    id: window

    property rect area: Qt.rect(0, 0, 0, 0)
    readonly property bool away: scene.launching
    property QtObject blur: null

    signal widgetsRequested()

    type: PlasmaCore.Dialog.AppletPopup
    location: PlasmaCore.Types.Floating
    backgroundHints: PlasmaCore.Dialog.NoBackground
    flags: Qt.WindowStaysOnTopHint | Qt.FramelessWindowHint
    visible: false

    x: area.x
    y: area.y

    function openAt(point: point): void {
        scene.openAt(point);
    }

    Component.onCompleted: {
        try {
            blur = Qt.createQmlObject("import org.kernora.shell\nWindowBlur {}", window, "HomeOptionsBlur");
        } catch (error) {
            blur = null;
        }
        if (blur) {
            blur.window = window;
            blur.radius = Qt.binding(() => scene.cardRadius * scene.menuScale);
            blur.rect = Qt.binding(() => scene.menuRect);
            blur.enabled = Qt.binding(() => window.visible && menu.visible && menu.opacity > 0.5);
        }
        scene.readRecents();
    }

    onActiveChanged: {
        if (active) {
            return;
        }
        if (scene.launching) {
            scene.settingsShown();
        } else {
            scene.dismiss();
        }
    }

    component PathIcon: Shape {
        id: pathIcon

        property string path
        property color color: M3.surfaceContent
        property real size: 24

        width: size
        height: size
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeWidth: -1
            strokeColor: "transparent"
            fillColor: pathIcon.color
            fillRule: ShapePath.WindingFill
            scale: Qt.size(pathIcon.size / 24, pathIcon.size / 24)

            PathSvg {
                path: pathIcon.path
            }
        }
    }

    mainItem: Item {
        id: scene

        readonly property real cardRadius: 32
        readonly property real rowHeight: 52
        readonly property real iconSize: 24
        readonly property real iconStart: 12
        readonly property real textStart: 44
        readonly property real textEnd: 16
        readonly property real carouselTop: 56
        readonly property real carouselHeight: 80
        readonly property real carouselBottom: 12
        readonly property real carouselPadding: 8
        readonly property real tileGap: 8
        readonly property real tileLarge: 137
        readonly property real tileRadius: 28
        readonly property real badgeSize: 40
        readonly property real wideWidth: 348
        readonly property real narrowWidth: 216
        readonly property real thumb: 32
        readonly property real arrowCenter: 26
        readonly property real arrowSpace: 13
        readonly property bool rtl: Qt.application.layoutDirection === Qt.RightToLeft

        readonly property string paletteIcon: "M10,20 C4.49,20 0,15.51 0,10 C0,4.49 4.49,0 10,0 C15.51,0 20,4.04 20,9 C20,12.31 17.31,15 14,15 L12.23,15 C11.95,15 11.73,15.22 11.73,15.5 C11.73,15.62 11.78,15.73 11.86,15.83 C12.27,16.3 12.5,16.89 12.5,17.5 C12.5,18.88 11.38,20 10,20 Z M10,2 C5.59,2 2,5.59 2,10 C2,14.41 5.59,18 10,18 C10.28,18 10.5,17.78 10.5,17.5 C10.5,17.34 10.42,17.22 10.36,17.15 C9.95,16.69 9.73,16.1 9.73,15.5 C9.73,14.12 10.85,13 12.23,13 L14,13 C16.21,13 18,11.21 18,9 C18,5.14 14.41,2 10,2 Z M4.5,11 C5.32842712,11 6,10.3284271 6,9.5 C6,8.67157288 5.32842712,8 4.5,8 C3.67157288,8 3,8.67157288 3,9.5 C3,10.3284271 3.67157288,11 4.5,11 Z M7.5,7 C8.32842712,7 9,6.32842712 9,5.5 C9,4.67157288 8.32842712,4 7.5,4 C6.67157288,4 6,4.67157288 6,5.5 C6,6.32842712 6.67157288,7 7.5,7 Z M12.5,7 C13.3284271,7 14,6.32842712 14,5.5 C14,4.67157288 13.3284271,4 12.5,4 C11.6715729,4 11,4.67157288 11,5.5 C11,6.32842712 11.6715729,7 12.5,7 Z M15.5,11 C16.3284271,11 17,10.3284271 17,9.5 C17,8.67157288 16.3284271,8 15.5,8 C14.6715729,8 14,8.67157288 14,9.5 C14,10.3284271 14.6715729,11 15.5,11 Z"
        readonly property string widgetIcon: "M16.66,4.52l2.83,2.83l-2.83,2.83l-2.83-2.83L16.66,4.52 M9,5v4H5V5H9 M19,15v4h-4v-4H19 M9,15v4H5v-4H9 M16.66,1.69 L11,7.34L16.66,13l5.66-5.66L16.66,1.69L16.66,1.69z M11,3H3v8h8V7.34V3L11,3z M21,13h-4.34H13v8h8V13L21,13z M11,13H3v8h8V13L11,13z"
        readonly property string appsIcon: "M4,8h4L8,4L4,4v4zM10,20h4v-4h-4v4zM4,20h4v-4L4,16v4zM4,14h4v-4L4,10v4zM10,14h4v-4h-4v4zM16,4v4h4L20,4h-4zM10,8h4L14,4h-4v4zM16,14h4v-4h-4v4zM16,20h4v-4h-4v4z"
        readonly property string settingIcon: "M13.85,22.25h-3.7c-0.74,0-1.36-0.54-1.45-1.27l-0.27-1.89c-0.27-0.14-0.53-0.29-0.79-0.46l-1.8,0.72 c-0.7,0.26-1.47-0.03-1.81-0.65L2.2,15.53c-0.35-0.66-0.2-1.44,0.36-1.88l1.53-1.19c-0.01-0.15-0.02-0.3-0.02-0.46 c0-0.15,0.01-0.31,0.02-0.46l-1.52-1.19C1.98,9.9,1.83,9.09,2.2,8.47l1.85-3.19c0.34-0.62,1.11-0.9,1.79-0.63l1.81,0.73 c0.26-0.17,0.52-0.32,0.78-0.46l0.27-1.91c0.09-0.7,0.71-1.25,1.44-1.25h3.7c0.74,0,1.36,0.54,1.45,1.27l0.27,1.89 c0.27,0.14,0.53,0.29,0.79,0.46l1.8-0.72c0.71-0.26,1.48,0.03,1.82,0.65l1.84,3.18c0.36,0.66,0.2,1.44-0.36,1.88l-1.52,1.19 c0.01,0.15,0.02,0.3,0.02,0.46s-0.01,0.31-0.02,0.46l1.52,1.19c0.56,0.45,0.72,1.23,0.37,1.86l-1.86,3.22 c-0.34,0.62-1.11,0.9-1.8,0.63l-1.8-0.72c-0.26,0.17-0.52,0.32-0.78,0.46l-0.27,1.91C15.21,21.71,14.59,22.25,13.85,22.25z M13.32,20.72c0,0.01,0,0.01,0,0.02L13.32,20.72z M10.68,20.7l0,0.02C10.69,20.72,10.69,20.71,10.68,20.7z M10.62,20.25h2.76 l0.37-2.55l0.53-0.22c0.44-0.18,0.88-0.44,1.34-0.78l0.45-0.34l2.38,0.96l1.38-2.4l-2.03-1.58l0.07-0.56 c0.03-0.26,0.06-0.51,0.06-0.78c0-0.27-0.03-0.53-0.06-0.78l-0.07-0.56l2.03-1.58l-1.39-2.4l-2.39,0.96l-0.45-0.35 c-0.42-0.32-0.87-0.58-1.33-0.77L13.75,6.3l-0.37-2.55h-2.76L10.25,6.3L9.72,6.51C9.28,6.7,8.84,6.95,8.38,7.3L7.93,7.63 L5.55,6.68L4.16,9.07l2.03,1.58l-0.07,0.56C6.09,11.47,6.06,11.74,6.06,12c0,0.26,0.02,0.53,0.06,0.78l0.07,0.56l-2.03,1.58 l1.38,2.4l2.39-0.96l0.45,0.35c0.43,0.33,0.86,0.58,1.33,0.77l0.53,0.22L10.62,20.25z M18.22,17.72c0,0.01-0.01,0.02-0.01,0.03 L18.22,17.72z M5.77,17.71l0.01,0.02C5.78,17.72,5.77,17.71,5.77,17.71z M3.93,9.47L3.93,9.47C3.93,9.47,3.93,9.47,3.93,9.47z M18.22,6.27c0,0.01,0.01,0.02,0.01,0.02L18.22,6.27z M5.79,6.25L5.78,6.27C5.78,6.27,5.79,6.26,5.79,6.25z M13.31,3.28 c0,0.01,0,0.01,0,0.02L13.31,3.28z M10.69,3.26l0,0.02C10.69,3.27,10.69,3.27,10.69,3.26z M8.5,12a3.5,3.5 0 1,0 7,0a3.5,3.5 0 1,0 -7,0"
        readonly property string checkIcon: "M9,16.17L4.83,12l-1.42,1.41L9,19L21,7l-1.41,-1.41z"

        readonly property var options: [
            { label: i18nd("kernora-ui", "Wallpaper & style"), path: paletteIcon, page: "appearance", app: "kernora-wallpaper", splash: "preferences-desktop-wallpaper" },
            { label: i18nd("kernora-ui", "Widgets"), path: widgetIcon, action: "widgets" },
            { label: i18nd("kernora-ui", "Apps list"), path: appsIcon, action: "apps" },
            { label: i18nd("kernora-ui", "Home settings"), path: settingIcon, page: "home" }
        ]

        readonly property string appletsrc: "plasma-org.kde.plasma.desktop-appletsrc"
        readonly property string recentFile: {
            const location = StandardPaths.GenericStateLocation !== undefined
                ? StandardPaths.writableLocation(StandardPaths.GenericStateLocation)
                : StandardPaths.writableLocation(StandardPaths.HomeLocation) + "/.local/state";
            return decodeURIComponent(String(location).replace(/^file:\/\//, "")) + "/kernora/wallpapers";
        }

        property var recents: []
        property int selected: 0
        readonly property bool carousel: recents.length >= 2
        readonly property real menuWidth: carousel ? wideWidth : narrowWidth
        readonly property real menuHeight: carousel ? carouselTop + carouselHeight + carouselBottom + 3 * rowHeight : options.length * rowHeight
        readonly property real tileSmall: recents.length < 2 ? 0
            : Math.min((wideWidth - 2 * carouselPadding - tileLarge - (recents.length - 1) * tileGap) / (recents.length - 1), carouselHeight)
        readonly property var focusOrder: {
            const order = [0];
            if (carousel) {
                for (let i = 0; i < recents.length; ++i) {
                    order.push(100 + i);
                }
            }
            return order.concat([1, 2, 3]);
        }
        readonly property real originX: leftAligned ? arrowCenter : menuWidth - arrowCenter
        readonly property real originY: above ? menuHeight : 0
        readonly property rect menuRect: Qt.rect(menu.x + originX * (1 - menuScale), menu.y + originY * (1 - menuScale),
                                                 menuWidth * menuScale, menuHeight * menuScale)
        readonly property bool frosted: window.blur !== null && window.blur.available

        property bool menuOpen: false
        property bool leftAligned: true
        property bool above: true
        property bool keyboardUsed: false
        property int focusIndex: -1
        property real menuScale: 1
        property real contentOpacity: 1

        property bool launching: false
        property bool shown: false

        width: window.area.width
        height: window.area.height

        P5Support.DataSource {
            id: executable
            engine: "executable"
            onNewData: sourceName => disconnectSource(sourceName)
        }

        function ms(value: real): int {
            return Math.max(1, Math.round(value * M3.motionScale));
        }

        function rowY(index: int): real {
            if (!carousel || index === 0) {
                return index * rowHeight;
            }
            return carouselTop + carouselHeight + carouselBottom + (index - 1) * rowHeight;
        }

        function entryKey(entry: string): string {
            return entry.startsWith("file://") ? decodeURIComponent(entry.slice(7)) : entry;
        }

        function currentEntry(): string {
            const containment = Plasmoid.containment;
            if (!containment) {
                return "";
            }
            const plugin = String(containment.wallpaperPlugin || "");
            if (plugin !== "org.kde.image") {
                return plugin;
            }
            return String(Config.read(appletsrc, "Containments/" + containment.id + "/Wallpaper/org.kde.image/General", "Image", ""));
        }

        function readRecents(): void {
            const live = Files.liveWallpapers();
            const list = [];
            const add = value => {
                const entry = String(value || "");
                if (entry.length === 0 || list.length >= 4) {
                    return;
                }
                const key = entryKey(entry);
                if (list.some(item => item.key === key)) {
                    return;
                }
                if (/^org\.kernora\.[a-z0-9]+$/.test(entry)) {
                    const found = live.find(item => item.id === entry);
                    if (found) {
                        list.push({ key: key, entry: entry, live: true, scene: String(found.scene), picture: "", name: found.name });
                    }
                    return;
                }
                if (!entry.startsWith("file://") && !entry.startsWith("/")) {
                    return;
                }
                const url = entry.startsWith("/") ? "file://" + entry : entry;
                if (!Files.exists(url)) {
                    return;
                }
                const name = key.replace(/\/+$/, "").split("/").pop();
                list.push({ key: key, entry: url, live: false, scene: "", picture: Files.wallpaperPicture(url, M3.dark), name: name });
            };
            add(currentEntry());
            const stored = String(Config.read(recentFile, "Wallpaper", "Recent", "") || "");
            let part = "";
            for (let i = 0; i < stored.length; ++i) {
                if (stored[i] === "\\" && i + 1 < stored.length) {
                    part += stored[++i];
                } else if (stored[i] === ",") {
                    add(part);
                    part = "";
                } else {
                    part += stored[i];
                }
            }
            add(part);
            selected = 0;
            recents = list;
        }

        function place(point: point): void {
            const half = thumb / 2;
            const left = point.x - half;
            const top = point.y - half;
            const right = point.x + half;
            const offset = thumb / 2 - arrowCenter;
            let height = menuHeight + arrowSpace;

            let leftFirst = !rtl;
            let x = leftFirst ? left + offset : right - menuWidth - offset;
            let centreH = false;
            const fitsLeft = left + offset + menuWidth < scene.width;
            const fitsRight = right - menuWidth - offset > 0;
            if (leftFirst ? !fitsLeft : !fitsRight) {
                leftFirst = !leftFirst;
                x = leftFirst ? left + offset : right - menuWidth - offset;
                centreH = leftFirst ? !fitsLeft : !fitsRight;
            }

            let y = top - height;
            let isAbove = y > 0;
            if (!isAbove) {
                y = top + thumb + arrowSpace;
                height -= arrowSpace;
            }

            let menuY = y;
            if (y + height > scene.height) {
                const rightSide = left + thumb;
                const leftSide = right - menuWidth - thumb;
                if (!rtl) {
                    leftFirst = rightSide + menuWidth < scene.width;
                    x = leftFirst ? rightSide : leftSide;
                } else {
                    leftFirst = !(leftSide > 0);
                    x = leftFirst ? rightSide : leftSide;
                }
                isAbove = true;
                menuY = scene.height / 2 - menuHeight / 2;
            }
            if (centreH || x < 0 || x + menuWidth > scene.width) {
                x = scene.width / 2 - menuWidth / 2;
            }

            leftAligned = leftFirst;
            above = isAbove;
            menu.x = Math.round(x);
            menu.y = Math.round(menuY);
        }

        function openAt(point: point): void {
            if (launching || closeAnimation.running) {
                return;
            }
            card.visible = false;
            followTimer.stop();
            readRecents();
            place(point);
            keyboardUsed = false;
            focusIndex = -1;
            menuOpen = true;
            menuScale = 0.5;
            menu.opacity = 0;
            contentOpacity = 0;
            window.visible = true;
            window.requestActivate();
            scene.forceActiveFocus();
            openAnimation.restart();
        }

        function dismiss(): void {
            if (!menuOpen || launching) {
                return;
            }
            menuOpen = false;
            openAnimation.stop();
            closeAnimation.restart();
        }

        function activate(index: int): void {
            if (!menuOpen || launching) {
                return;
            }
            const option = options[index];
            if (!option) {
                return;
            }
            if (option.action === "widgets") {
                dismiss();
                window.widgetsRequested();
                return;
            }
            if (option.action === "apps") {
                dismiss();
                DBus.call("session", "org.kde.plasmashell", "/PlasmaShell", "org.kde.PlasmaShell", "activateLauncherMenu", [], null);
                return;
            }
            launch(index, option.page);
        }

        function pick(index: int): void {
            if (!menuOpen || launching || index === selected) {
                return;
            }
            const item = recents[index];
            if (!item) {
                return;
            }
            selected = index;
            followTimer.stop();
            if (item.live) {
                Files.setLiveWallpaper(item.entry);
            } else {
                Files.setWallpaper(item.entry);
                followTimer.entry = item.entry;
                followTimer.restart();
            }
        }

        function launch(index: int, page: string): void {
            const row = rows.itemAt(index);
            const glyph = row.glyph.mapToItem(scene, 0, 0, row.glyph.width, row.glyph.height);
            shown = false;
            launching = true;
            menuOpen = false;
            openAnimation.stop();
            closeAnimation.restart();

            card.startX = glyph.x + glyph.width / 2;
            card.startY = glyph.y + glyph.height / 2;
            card.startSize = glyph.width;
            card.path = options[index].path;
            card.splashIcon = options[index].splash || "org.kernora.settings";
            card.progress = 0;
            card.xProgress = 0;
            card.fill = 0;
            card.glyphOpacity = 1;
            card.splash = 0;
            card.opacity = 1;
            card.visible = true;
            cardAnimation.restart();
            splashTimer.restart();
            fallbackTimer.restart();
            const command = options[index].app ? options[index].app + " --fullscreen" : "kernora-settings --fullscreen " + page;
            executable.connectSource(command + " >/dev/null 2>&1 &");
        }

        function settingsShown(): void {
            shown = true;
            if (!cardAnimation.running) {
                revealTimer.restart();
            }
        }

        function reveal(): void {
            if (!card.visible || revealAnimation.running) {
                return;
            }
            fallbackTimer.stop();
            splashTimer.stop();
            revealAnimation.restart();
        }

        function finishLaunch(): void {
            card.visible = false;
            launching = false;
            window.visible = false;
        }

        function focusedAt(target: int): bool {
            return keyboardUsed && focusIndex >= 0 && focusOrder[focusIndex] === target;
        }

        Keys.onPressed: event => {
            if (launching && !cardAnimation.running && event.key === Qt.Key_Escape) {
                reveal();
                event.accepted = true;
                return;
            }
            if (!menuOpen) {
                return;
            }
            const count = focusOrder.length;
            if (event.key === Qt.Key_Escape || event.key === Qt.Key_Back) {
                dismiss();
                event.accepted = true;
            } else if (event.key === Qt.Key_Down || event.key === Qt.Key_Tab
                       || (event.key === (rtl ? Qt.Key_Left : Qt.Key_Right) && focusIndex >= 0 && focusOrder[focusIndex] >= 100)) {
                keyboardUsed = true;
                focusIndex = (focusIndex + 1) % count;
                event.accepted = true;
            } else if (event.key === Qt.Key_Up || event.key === Qt.Key_Backtab
                       || (event.key === (rtl ? Qt.Key_Right : Qt.Key_Left) && focusIndex >= 0 && focusOrder[focusIndex] >= 100)) {
                keyboardUsed = true;
                focusIndex = focusIndex <= 0 ? count - 1 : focusIndex - 1;
                event.accepted = true;
            } else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space)
                       && focusIndex >= 0) {
                const target = focusOrder[focusIndex];
                if (target >= 100) {
                    pick(target - 100);
                } else {
                    activate(target);
                }
                event.accepted = true;
            }
        }

        Timer {
            id: followTimer

            property string entry

            interval: 350
            onTriggered: Appearance.followWallpaper(entry)
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            enabled: scene.menuOpen
            onPressed: mouse => {
                mouse.accepted = true;
                scene.dismiss();
            }
        }

        Item {
            id: menu

            width: scene.menuWidth
            height: scene.menuHeight
            visible: scene.menuOpen || closeAnimation.running
            opacity: 0

            transform: Scale {
                origin.x: scene.originX
                origin.y: scene.originY
                xScale: scene.menuScale
                yScale: scene.menuScale
            }

            Kirigami.ShadowedRectangle {
                anchors.fill: parent
                radius: scene.cardRadius
                color: scene.frosted ? Qt.alpha(M3.surfaceContainerHigh, M3.dark ? 0.8 : 0.78) : M3.surfaceContainer
                shadow.size: scene.frosted ? 0 : 6
                shadow.yOffset: scene.frosted ? 0 : 1
                shadow.color: Qt.rgba(0, 0, 0, scene.frosted ? 0 : M3.dark ? 0.32 : 0.14)
            }

            Repeater {
                id: rows
                model: scene.options

                delegate: Item {
                    id: row

                    required property var modelData
                    required property int index
                    readonly property real topRadius: index === 0 ? scene.cardRadius : 0
                    readonly property real bottomRadius: index === scene.options.length - 1 ? scene.cardRadius : 0
                    readonly property alias glyph: glyph

                    y: scene.rowY(index)
                    width: scene.menuWidth
                    height: scene.rowHeight

                    MStateLayer {
                        topLeftRadius: row.topRadius
                        topRightRadius: row.topRadius
                        bottomLeftRadius: row.bottomRadius
                        bottomRightRadius: row.bottomRadius
                        color: M3.surfaceContent
                        hovered: pointer.containsMouse
                        pressed: pointer.pressed
                        focused: scene.focusedAt(row.index)
                        pressPoint: Qt.point(pointer.mouseX, pointer.mouseY)
                    }

                    Item {
                        anchors.fill: parent
                        opacity: scene.contentOpacity

                        PathIcon {
                            id: glyph
                            x: scene.rtl ? parent.width - scene.iconStart - width : scene.iconStart
                            anchors.verticalCenter: parent.verticalCenter
                            size: scene.iconSize
                            path: row.modelData.path
                            color: M3.surfaceContent
                        }

                        MText {
                            x: scene.rtl ? scene.textEnd : scene.textStart
                            width: parent.width - scene.textStart - scene.textEnd
                            anchors.verticalCenter: parent.verticalCenter
                            role: "labelMedium"
                            font: Qt.font({ family: M3.labelMedium.family, pixelSize: M3.labelMedium.pixelSize, weight: 500, letterSpacing: 0, variableAxes: { "opsz": 12, "ROND": 2 } })
                            text: row.modelData.label
                            color: M3.surfaceContent
                            elide: Text.ElideRight
                            maximumLineCount: 1
                            horizontalAlignment: Text.AlignLeft
                        }
                    }

                    MouseArea {
                        id: pointer
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        onClicked: scene.activate(row.index)
                    }

                    Accessible.role: Accessible.MenuItem
                    Accessible.name: row.modelData.label
                }
            }

            Row {
                x: scene.carouselPadding
                y: scene.carouselTop
                width: scene.menuWidth - 2 * scene.carouselPadding
                height: scene.carouselHeight
                spacing: scene.tileGap
                layoutDirection: scene.rtl ? Qt.RightToLeft : Qt.LeftToRight
                visible: scene.carousel
                opacity: scene.contentOpacity

                Repeater {
                    id: tiles
                    model: scene.carousel ? scene.recents : []

                    delegate: Item {
                        id: tile

                        required property var modelData
                        required property int index
                        readonly property bool current: index === scene.selected
                        property real grow: current ? 1 : 0

                        width: scene.tileSmall + (scene.tileLarge - scene.tileSmall) * grow
                        height: scene.carouselHeight

                        Behavior on grow {
                            NumberAnimation {
                                duration: scene.ms(300)
                                easing.type: Easing.InOutSine
                            }
                        }

                        UI.RoundedClip {
                            anchors.fill: parent
                            radius: Math.min(scene.tileSmall, scene.carouselHeight) / 2
                                    + (scene.tileRadius - Math.min(scene.tileSmall, scene.carouselHeight) / 2) * tile.grow

                            Rectangle {
                                anchors.fill: parent
                                color: M3.surfaceContainerHighest
                            }

                            Loader {
                                anchors.fill: parent
                                active: tile.modelData.live
                                source: tile.modelData.scene
                                onLoaded: {
                                    item.intro = 1;
                                    item.phase = 0.3;
                                }
                            }

                            Image {
                                id: picture
                                anchors.fill: parent
                                visible: !tile.modelData.live
                                source: tile.modelData.picture
                                sourceSize: Qt.size(300, 176)
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true
                                opacity: status === Image.Ready ? 1 : 0

                                Behavior on opacity {
                                    NumberAnimation {
                                        duration: scene.ms(150)
                                    }
                                }
                            }

                            MStateLayer {
                                radius: Math.min(tile.width, tile.height) / 2
                                color: "white"
                                hovered: tilePointer.containsMouse
                                pressed: tilePointer.pressed
                                focused: scene.focusedAt(100 + tile.index)
                                pressPoint: Qt.point(tilePointer.mouseX, tilePointer.mouseY)
                            }
                        }

                        Rectangle {
                            anchors.centerIn: parent
                            width: scene.badgeSize
                            height: scene.badgeSize
                            radius: width / 2
                            color: M3.accent1_200
                            opacity: tile.current ? 1 : 0
                            visible: opacity > 0

                            Behavior on opacity {
                                NumberAnimation {
                                    duration: scene.ms(300)
                                }
                            }

                            PathIcon {
                                anchors.centerIn: parent
                                size: 20
                                path: scene.checkIcon
                                color: M3.primaryFixedContent
                            }
                        }

                        MouseArea {
                            id: tilePointer
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton
                            onClicked: scene.pick(tile.index)
                        }

                        Accessible.role: Accessible.RadioButton
                        Accessible.name: tile.modelData.name
                        Accessible.checked: tile.current
                    }
                }
            }
        }

        ParallelAnimation {
            id: openAnimation

            SequentialAnimation {
                NumberAnimation {
                    target: scene
                    property: "menuScale"
                    from: 0.5
                    to: 1.02
                    duration: scene.ms(200)
                    easing.type: Easing.Bezier
                    easing.bezierCurve: [0.05, 0.7, 0.1, 1, 1, 1]
                }
                NumberAnimation {
                    target: scene
                    property: "menuScale"
                    from: 1.02
                    to: 1
                    duration: scene.ms(200)
                    easing.type: Easing.Bezier
                    easing.bezierCurve: [0.3, 0, 0.33, 1, 1, 1]
                }
            }
            NumberAnimation {
                target: menu
                property: "opacity"
                from: 0
                to: 1
                duration: scene.ms(83)
            }
            NumberAnimation {
                target: scene
                property: "contentOpacity"
                from: 0
                to: 1
                duration: scene.ms(83)
            }
        }

        ParallelAnimation {
            id: closeAnimation

            NumberAnimation {
                target: scene
                property: "menuScale"
                to: 0.5
                duration: scene.ms(233)
                easing.type: Easing.Bezier
                easing.bezierCurve: [0.3, 0, 0.8, 0.15, 1, 1]
            }
            SequentialAnimation {
                PauseAnimation {
                    duration: scene.ms(150)
                }
                NumberAnimation {
                    target: menu
                    property: "opacity"
                    to: 0
                    duration: scene.ms(83)
                }
            }
            SequentialAnimation {
                PauseAnimation {
                    duration: scene.ms(150)
                }
                NumberAnimation {
                    target: scene
                    property: "contentOpacity"
                    to: 0
                    duration: scene.ms(83)
                }
            }

            onFinished: {
                if (!scene.launching && !scene.menuOpen) {
                    window.visible = false;
                }
            }
        }

        Rectangle {
            id: card

            property real startX: 0
            property real startY: 0
            property real startSize: 24
            property real progress: 0
            property real xProgress: 0
            property real fill: 0
            property real glyphOpacity: 1
            property real splash: 0
            property string path: ""
            property string splashIcon: "org.kernora.settings"

            readonly property real centreX: startX + (scene.width / 2 - startX) * xProgress
            readonly property real centreY: startY + (scene.height / 2 - startY) * progress

            visible: false
            width: startSize + (scene.width - startSize) * progress
            height: startSize + (scene.height - startSize) * progress
            x: centreX - width / 2
            y: centreY - height / 2
            radius: (startSize / 2) * (1 - progress)
            color: Qt.alpha(M3.surface, fill)
            antialiasing: true

            PathIcon {
                anchors.centerIn: parent
                size: scene.iconSize
                scale: Math.min(parent.width, parent.height) / scene.iconSize
                path: card.path
                color: M3.surfaceContent
                opacity: card.glyphOpacity
                visible: opacity > 0
            }

            Kirigami.Icon {
                anchors.centerIn: parent
                width: 128
                height: 128
                source: card.splashIcon
                opacity: card.splash
                visible: opacity > 0
                animated: false
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
                enabled: scene.launching && card.splash > 0
                onPressed: scene.reveal()
            }
        }

        ParallelAnimation {
            id: cardAnimation

            NumberAnimation {
                target: card
                property: "progress"
                from: 0
                to: 1
                duration: scene.ms(500)
                easing.type: Easing.Bezier
                easing.bezierCurve: [0.05, 0, 0.133333, 0.06, 0.166666, 0.4, 0.208333, 0.82, 0.25, 1, 1, 1]
            }
            NumberAnimation {
                target: card
                property: "xProgress"
                from: 0
                to: 1
                duration: scene.ms(500)
                easing.type: Easing.Bezier
                easing.bezierCurve: [0.1217, 0.0462, 0.15, 0.4686, 0.1667, 0.66, 0.1834, 0.8878, 0.1667, 1, 1, 1]
            }
            SequentialAnimation {
                PauseAnimation {
                    duration: scene.ms(25)
                }
                NumberAnimation {
                    target: card
                    property: "fill"
                    from: 0
                    to: 1
                    duration: scene.ms(50)
                }
            }
            SequentialAnimation {
                PauseAnimation {
                    duration: scene.ms(25)
                }
                NumberAnimation {
                    target: card
                    property: "glyphOpacity"
                    from: 1
                    to: 0
                    duration: scene.ms(50)
                }
            }

            onFinished: {
                if (scene.shown) {
                    revealTimer.restart();
                }
            }
        }

        SequentialAnimation {
            id: revealAnimation

            NumberAnimation {
                target: card
                property: "opacity"
                to: 0
                duration: scene.ms(150)
            }
            ScriptAction {
                script: scene.finishLaunch()
            }
        }

        Timer {
            id: revealTimer
            interval: 250
            onTriggered: scene.reveal()
        }

        Timer {
            id: splashTimer
            interval: 700
            onTriggered: splashFade.restart()
        }

        NumberAnimation {
            id: splashFade
            target: card
            property: "splash"
            to: 1
            duration: scene.ms(150)
        }

        Timer {
            id: fallbackTimer
            interval: 15000
            onTriggered: scene.reveal()
        }
    }
}
