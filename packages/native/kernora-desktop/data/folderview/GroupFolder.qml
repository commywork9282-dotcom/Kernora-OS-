/*
    SPDX-FileCopyrightText: 2017-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kernora.m3
import org.kernora.ui as UI
import org.kernora.system as KernoraSystem
import "FolderPreview.js" as FolderPreview

FocusScope {
    id: folder

    property Item page: null
    property rect bounds: Qt.rect(0, 0, width, height)
    property real iconSize: 56
    property string shape: "circle"
    property var hint: null
    property Item source: null
    property string file: ""
    property var info: ({})
    property var dots: null
    property string launchedApp: ""
    property font labelFont: Qt.font({ pixelSize: 14 })
    property bool shown: false
    property bool opening: false
    property bool launching: false
    property bool dragging: false
    property string dragApp: ""
    property var order: []
    property bool dragInside: false
    property bool dragTaken: false
    property string pending: ""
    property Item menuTile: null
    property Item menuIcon: null
    property point dragLift: Qt.point(0, 0)
    property int dropRank: -1
    property var delays: ({})
    property bool external: false
    property var dropHandler: null
    property var dropImage: ""
    property int landingRank: -1
    readonly property string slotId: "\u0001"

    readonly property var apps: info && info.apps ? info.apps : []
    readonly property int count: apps.length
    readonly property real workspaceScale: 1 - 0.025 * Math.max(0, value("ws"))
    readonly property bool windowActive: Window.active

    signal closed()
    signal closedAnimated(Item item)
    signal dragStarted(var drag)
    signal dragEnded()
    signal menuRequested(var app)

    readonly property real unit: iconSize / 56
    readonly property real cellW: Math.round(80 * unit)
    readonly property real cellH: Math.round(94 * unit)
    readonly property real gap: Math.round(16 * unit)
    readonly property real padTop: Math.round(24 * unit)
    readonly property real padSide: gap
    readonly property real footerH: Math.round(56 * unit)
    readonly property real cornerRadius: Math.round(28 * unit)
    readonly property real labelGap: Math.round(6 * unit)
    readonly property real margin: Math.round(16 * unit)
    readonly property real iconLeft: Math.round((cellW - iconSize) / 2)
    readonly property real iconTop: Math.max(0, Math.round((cellH - iconSize - labelGap - labelMetrics.height) / 2))

    readonly property var gridSize: {
        let x = 0;
        let y = 0;
        const n = folder.count;
        if (n >= 16) {
            return [4, Math.ceil(n / 4)];
        }
        let done = false;
        while (!done) {
            const oldX = x;
            const oldY = y;
            if (x * y < n) {
                if ((x <= y || y === 4) && x < 4) {
                    x++;
                } else if (y < 4) {
                    y++;
                }
                if (y === 0) {
                    y++;
                }
            } else if ((y - 1) * x >= n && y >= x) {
                y = Math.max(0, y - 1);
            } else if ((x - 1) * y >= n) {
                x = Math.max(0, x - 1);
            }
            done = x === oldX && y === oldY;
        }
        return [Math.max(1, x), Math.max(1, y)];
    }
    readonly property int columns: gridSize[0]
    readonly property int rows: gridSize[1]
    readonly property int fitRows: Math.max(1, Math.floor((bounds.height - 2 * margin - padTop - footerH + gap) / (cellH + gap)))
    readonly property int visibleRows: Math.min(rows, 4, fitRows)
    readonly property real gridHeight: visibleRows * cellH + (visibleRows - 1) * gap
    readonly property real fullGridHeight: rows * cellH + (rows - 1) * gap
    readonly property real cardWidth: 2 * padSide + columns * cellW + (columns - 1) * gap
    readonly property real cardHeight: padTop + gridHeight + footerH
    readonly property real maxScroll: Math.max(0, fullGridHeight - gridHeight)
    property real scrollY: 0

    property point cardStart: Qt.point(0, 0)
    property point cardEnd: Qt.point(0, 0)
    property rect bgStart: Qt.rect(0, 0, 0, 0)
    property real startRadius: 0
    property real startScale: 0.4
    property var starts: []

    property real now: 0
    property bool settled: true
    property var channels: ({})
    property var values: ({})

    readonly property real s: value("s")
    readonly property real reveal: Math.max(0, Math.min(1, s))
    readonly property real contentScale: startScale + (1 - startScale) * s
    readonly property real cardX: cardStart.x + (cardEnd.x - cardStart.x) * s
    readonly property real cardY: cardStart.y + (cardEnd.y - cardStart.y) * s
    readonly property rect bgRect: Qt.rect(bgStart.x * (1 - reveal), bgStart.y * (1 - reveal),
                                           bgStart.width + (cardWidth - bgStart.width) * reveal,
                                           bgStart.height + (cardHeight - bgStart.height) * reveal)
    readonly property real clipGrow: 0.125 * bgStart.width * (1 - reveal)
    readonly property color startColor: FolderPreview.previewColor(M3)
    readonly property color endColor: M3.surfaceContainer
    readonly property real tint: Math.max(0, Math.min(1, value("tint")))

    visible: shown
    enabled: shown

    function value(name: string): real {
        const v = folder.values[name];
        return v === undefined ? (folder.opening ? 1 : 0) : v;
    }

    function rankOf(id: string, index: int): int {
        const rank = folder.order.indexOf(id);
        return rank < 0 ? index : rank;
    }

    function requestDrag(tile: Item, icon: Item, area: Item, press: point): void {
        if (folder.dragging || folder.pending.length > 0 || !folder.opening || folder.launching || !tile.modelData.path) {
            return;
        }
        if (nameField.activeFocus) {
            folder.forceActiveFocus();
            return;
        }
        const app = tile.modelData;
        const point = area.mapToItem(folder, press.x, press.y);
        const rect = icon.mapToItem(folder, 0, 0, icon.width, icon.height);
        folder.pending = String(app.id);
        if (!icon.grabToImage(result => folder.beginDrag(app, point, rect, result))) {
            folder.beginDrag(app, point, rect, null);
        }
    }

    function beginDrag(app: var, point: point, rect: rect, grab: var): void {
        const id = String(app.id);
        if (folder.pending !== id || folder.dragging || !folder.opening) {
            folder.pending = "";
            return;
        }
        folder.pending = "";
        popup.closeNow();
        const url = "file://" + encodeURI(String(app.path));
        folder.order = folder.apps.map(item => String(item.id));
        folder.dragApp = id;
        folder.dropRank = folder.order.indexOf(id);
        folder.dragLift = Qt.point(rect.x + rect.width / 2 - point.x, rect.y + rect.height / 2 - point.y);
        folder.dragInside = false;
        folder.dragTaken = false;
        folder.delays = {};
        folder.dragging = true;
        dragProxy.Drag.mimeData = { "text/uri-list": url + "\r\n" };
        dragProxy.Drag.imageSource = grab ? grab.url : "";
        dragProxy.Drag.hotSpot = Qt.point(point.x - rect.x, point.y - rect.y);
        folder.dragStarted({
            file: folder.file,
            app: id,
            url: url,
            group: folder.source ? String(folder.source.itemUrl || "") : "",
            image: grab ? grab.image : String(app.icon || ""),
            icon: rect,
            press: point
        });
        dragProxy.Drag.active = true;
        dragProxy.Drag.startDrag(Qt.MoveAction | Qt.CopyAction);
        folder.endDrag();
    }

    function requestMenu(tile: Item, icon: Item): void {
        if (!folder.opening || folder.dragging || folder.launching || !tile.modelData.path) {
            return;
        }
        folder.menuTile = tile;
        folder.menuIcon = icon;
        folder.menuRequested({
            file: folder.file,
            id: String(tile.modelData.id),
            url: "file://" + encodeURI(String(tile.modelData.path)),
            icon: String(tile.modelData.icon || ""),
            group: folder.source ? String(folder.source.itemUrl || "") : ""
        });
    }

    function openMenu(system: var, deep: var): void {
        const tile = folder.menuTile;
        const icon = folder.menuIcon;
        if (!tile || !icon || !folder.opening || folder.dragging) {
            return;
        }
        const iconRect = icon.mapToItem(popup, 0, 0, icon.width, icon.height);
        const cell = tile.mapToItem(popup, 0, 0, tile.width, tile.height);
        popup.openShortcuts(tile, Qt.rect(cell.x, iconRect.y, cell.width, iconRect.height), system, deep);
    }

    function endDrag(): void {
        exitClose.stop();
        reorderTimer.stop();
        const inside = folder.dragInside;
        if (inside) {
            folder.applyReorder();
            KernoraSystem.AppGroups.reorder(folder.file, folder.order);
        }
        folder.dragging = false;
        folder.dragEnded();
        if (inside || !folder.dragTaken || !folder.shown) {
            folder.dragApp = "";
            folder.order = [];
            folder.delays = {};
        }
        if (inside) {
            Qt.callLater(folder.refresh);
        } else if (folder.dragTaken) {
            folder.close();
        }
    }

    function hover(x: real, y: real): void {
        const cx = x + folder.dragLift.x;
        const cy = y + folder.dragLift.y + folder.scrollY;
        const col = Math.max(0, Math.min(folder.columns - 1, Math.round((cx - folder.padSide - folder.cellW / 2) / (folder.cellW + folder.gap))));
        const row = Math.max(0, Math.min(folder.rows - 1, Math.round((cy - folder.padTop - folder.cellH / 2) / (folder.cellH + folder.gap))));
        const rank = Math.min(folder.count - 1, row * folder.columns + col);
        if (rank !== folder.dropRank) {
            folder.dropRank = rank;
            reorderTimer.restart();
        }
    }

    function applyReorder(): void {
        const empty = folder.order.indexOf(folder.dragApp);
        const target = folder.dropRank;
        if (empty < 0 || target < 0 || empty === target) {
            return;
        }
        const next = folder.order.slice();
        next.splice(empty, 1);
        next.splice(target, 0, folder.dragApp);
        const delays = {};
        const step = empty < target ? 1 : -1;
        let delay = 0;
        let amount = 30;
        for (let i = empty + step; i !== target + step; i += step) {
            delays[folder.order[i]] = delay;
            delay += amount;
            amount *= 0.9;
        }
        folder.delays = delays;
        folder.order = next;
    }

    function dropExternal(drop: var): void {
        exitClose.stop();
        reorderTimer.stop();
        folder.applyReorder();
        const rank = folder.order.indexOf(folder.slotId);
        const point = background.mapToItem(folder, drop.x, drop.y);
        const urls = [];
        for (const url of drop.urls || []) {
            urls.push(String(url));
        }
        const accepted = folder.dropHandler ? folder.dropHandler({ file: folder.file, rank: rank, urls: urls }) : false;
        folder.external = false;
        folder.dragging = false;
        folder.dragApp = "";
        folder.order = [];
        folder.delays = {};
        folder.refresh();
        if (accepted && folder.shown) {
            folder.land(rank, point);
        }
    }

    function takeDrop(point: point, urls: var): bool {
        const local = folder.mapToItem(background, point.x, point.y);
        if (!folder.external || !folder.opening || local.x < 0 || local.y < 0
                || local.x > background.width || local.y > background.height) {
            return false;
        }
        folder.dropExternal({ x: local.x, y: local.y, urls: urls });
        return true;
    }

    function endExternal(): void {
        if (!folder.external) {
            return;
        }
        exitClose.stop();
        reorderTimer.stop();
        folder.external = false;
        folder.dragging = false;
        folder.dragApp = "";
        folder.order = [];
        folder.delays = {};
        if (folder.shown) {
            folder.close();
        }
    }

    function land(rank: int, point: point): void {
        const size = folder.iconSize;
        const cell = folder.cellPoint(rank);
        const to = viewport.mapToItem(folder, cell.x + folder.iconLeft, cell.y + folder.iconTop, folder.iconSize, folder.iconSize);
        const fromX = point.x + folder.dragLift.x - size / 2;
        const fromY = point.y + folder.dragLift.y - size / 2;
        const dist = Math.hypot(to.x - fromX, to.y - fromY);
        const f = Math.min(1, dist / 800);
        const duration = Math.max(100, 500 * (1 - Math.pow(1 - f, 3)));
        lander.source = folder.dropImage;
        lander.x = fromX;
        lander.y = fromY;
        lander.width = size;
        lander.height = size;
        lander.visible = true;
        landX.to = to.x;
        landY.to = to.y;
        landSize.to = to.width;
        landX.duration = Math.max(1, Math.round(duration * M3.motionScale));
        landY.duration = landX.duration;
        landSize.duration = landX.duration;
        folder.landingRank = rank;
        landing.restart();
    }

    function leave(): void {
        if (!folder.dragging || !folder.opening) {
            return;
        }
        reorderTimer.stop();
        const next = folder.order.filter(id => id !== folder.dragApp);
        next.push(folder.dragApp);
        folder.delays = {};
        folder.order = next;
        folder.dropRank = next.length - 1;
        folder.close();
    }

    function cellPoint(index: int): point {
        const col = index % folder.columns;
        const row = Math.floor(index / folder.columns);
        return Qt.point(folder.padSide + col * (folder.cellW + folder.gap),
                        folder.padTop + row * (folder.cellH + folder.gap) - folder.scrollY);
    }

    function within(ancestor: Item, item: Item): bool {
        for (let it = item; it; it = it.parent) {
            if (it === ancestor) {
                return true;
            }
        }
        return false;
    }

    function measure(): bool {
        const icon = folder.source ? folder.source.iconArea : null;
        if (!icon || icon.width <= 0 || icon.height <= 0) {
            return false;
        }
        let r = icon.mapToItem(folder, 0, 0, icon.width, icon.height);
        const scale = folder.workspaceScale;
        if (folder.page && scale !== 1 && folder.within(folder.page, icon)) {
            const c = folder.page.mapToItem(folder, folder.page.width / 2, folder.page.height / 2);
            r = Qt.rect(c.x + (r.x - c.x) / scale, c.y + (r.y - c.y) / scale, r.width / scale, r.height / scale);
        }
        const k = r.width / icon.width;
        const area = FolderPreview.backgroundSide(Math.min(icon.width, icon.height));
        const bgLeft = r.x + Math.round((icon.width - area) / 2) * k;
        const bgTop = r.y + Math.round((icon.height - area) / 2) * k;
        const bgSide = area * k;
        const S = folder.iconSize;
        const n = folder.count;
        const initScale = Math.max(0.05, FolderPreview.scaleFor(Math.min(n, 4)) * bgSide / S);
        const start = Qt.point(bgLeft - folder.padSide * initScale, bgTop - folder.padTop * initScale);

        const b = folder.bounds;
        const w = folder.cardWidth;
        const h = folder.cardHeight;
        const cx = bgLeft + bgSide / 2;
        const cy = bgTop + bgSide / 2;
        const minX = b.x + folder.margin;
        const minY = b.y + folder.margin;
        const maxX = Math.max(minX, b.x + b.width - folder.margin - w);
        const maxY = Math.max(minY, b.y + b.height - folder.margin - h);
        const end = Qt.point(Math.round(Math.max(minX, Math.min(maxX, cx - w / 2))),
                             Math.round(Math.max(minY, Math.min(maxY, cy - h / 2))));

        const list = [];
        for (let i = 0; i < n; i++) {
            const p = FolderPreview.spring(i, n, folder.columns, bgSide);
            const size = p.size;
            const f = (size / S) / initScale;
            list.push({
                x: (bgLeft + p.x - start.x) / initScale - folder.iconLeft * f,
                y: (bgTop + p.y - start.y) / initScale - folder.iconTop * f,
                scale: f,
                preview: i < 4
            });
        }

        folder.startScale = initScale;
        folder.cardStart = start;
        folder.cardEnd = end;
        folder.bgStart = Qt.rect(folder.padSide * initScale, folder.padTop * initScale, bgSide, bgSide);
        folder.startRadius = FolderPreview.radius(folder.shape, bgSide);
        folder.starts = list;
        return true;
    }

    function sample(c: var, t0: real): var {
        const t = t0 - c.start - c.delay;
        if (t <= 0) {
            return { p: c.to + c.x0, v: c.v0, done: false };
        }
        if (c.linear) {
            const d = Math.min(1, t / c.duration);
            const f = Math.cos((d + 1) * Math.PI) / 2 + 0.5;
            return { p: c.to + c.x0 * (1 - f), v: 0, done: d >= 1 };
        }
        const w = Math.sqrt(c.k);
        const z = c.z;
        const wd = w * Math.sqrt(1 - z * z);
        const a = c.x0;
        const b = (c.v0 + z * w * c.x0) / wd;
        const e = Math.exp(-z * w * t);
        const cs = Math.cos(wd * t);
        const sn = Math.sin(wd * t);
        const x = e * (a * cs + b * sn);
        const v = e * (-z * w * (a * cs + b * sn) + (-a * wd * sn + b * wd * cs));
        return { p: c.to + x, v: v, done: Math.abs(x) < 0.001 && Math.abs(v) < 0.01 };
    }

    function evaluate(): bool {
        const next = {};
        let done = true;
        for (const name in folder.channels) {
            const c = folder.channels[name];
            if (folder.settled) {
                next[name] = c.to;
                continue;
            }
            const r = folder.sample(c, folder.now);
            next[name] = r.p;
            done = done && r.done;
        }
        folder.values = next;
        return done;
    }

    function retarget(open: bool): void {
        const old = folder.channels;
        const t = folder.now;
        const next = {};
        const from = open ? 0 : 1;
        const to = open ? 1 : 0;
        const add = (name, k, z, delay, linear) => {
            const c = old[name];
            let p = from;
            let v = 0;
            if (c) {
                if (folder.settled) {
                    p = c.to;
                } else {
                    const r = folder.sample(c, t);
                    p = r.p;
                    v = r.v;
                }
            }
            const resting = Math.abs(v) < 0.01 && Math.abs(p - from) < 0.001;
            next[name] = {
                to: to,
                x0: p - to,
                v0: linear ? 0 : v,
                k: k,
                z: z,
                start: t,
                delay: resting ? delay : 0,
                linear: linear,
                duration: 0.2
            };
        };
        add("s", 380, 0.8, 0, false);
        add("ws", 380, 0.98, 0, false);
        add("tint", 0, 0, 0, true);
        add("name", 1600, 0.9, open ? 0.032 : 0, false);
        const n = folder.count;
        for (let i = 0; i < n; i++) {
            const iconDelay = 0.005 * (open ? i : n - 1 - i);
            add("i" + i, 380, 0.8, iconDelay, false);
            add("l" + i, 1600, 0.9, open ? iconDelay + 0.1 : iconDelay, false);
            add("a" + i, 1600, 0.9, iconDelay, false);
        }
        folder.opening = open;
        folder.channels = next;
        folder.settled = M3.motionScale <= 0;
        folder.evaluate();
        if (folder.settled) {
            clock.stop();
            if (!open) {
                folder.finish();
            }
        } else {
            clock.start();
        }
    }

    function step(frame: real): void {
        if (M3.motionScale <= 0) {
            folder.settled = true;
        } else {
            folder.now += Math.min(0.1, Math.max(0, frame)) / M3.motionScale;
        }
        if (folder.evaluate() || folder.settled) {
            folder.settled = true;
            folder.evaluate();
            clock.stop();
            if (!folder.opening) {
                const item = folder.source;
                folder.finish();
                folder.closedAnimated(item);
            }
        }
    }

    function open(item: Item): bool {
        return folder.show(item, false, "");
    }

    function openExternal(item: Item, skip: string, lift: point, image: var): bool {
        if (!folder.show(item, true, skip)) {
            return false;
        }
        folder.order = folder.apps.map(app => String(app.id));
        folder.dragApp = folder.slotId;
        folder.dropRank = folder.count - 1;
        folder.dragLift = lift;
        folder.dragInside = false;
        folder.dragTaken = false;
        folder.dropImage = image;
        folder.external = true;
        folder.dragging = true;
        return true;
    }

    function show(item: Item, external: bool, skip: string): bool {
        const url = item ? String(item.itemUrl || "") : "";
        if (url.length === 0) {
            return false;
        }
        const data = KernoraSystem.AppGroups.group(url);
        if (!data.file || !data.apps || data.apps.length === 0) {
            return false;
        }
        if (folder.shown) {
            folder.finish();
        }
        folder.endExternal();
        folder.source = item;
        folder.file = data.file;
        folder.dragApp = "";
        folder.order = [];
        folder.delays = {};
        folder.pending = "";
        folder.info = external
            ? { file: data.file, name: data.name, apps: data.apps.filter(app => String(app.id) !== skip).concat([{ id: folder.slotId, name: "", icon: "", path: "" }]) }
            : data;
        folder.scrollY = 0;
        if (item.labelArea && item.labelArea.font) {
            folder.labelFont = item.labelArea.font;
        }
        if (!folder.measure()) {
            folder.source = null;
            return false;
        }
        folder.channels = {};
        folder.values = {};
        folder.launching = false;
        folder.shown = true;
        folder.forceActiveFocus();
        folder.retarget(true);
        return true;
    }

    function close(): void {
        if (!folder.shown || !folder.opening) {
            return;
        }
        popup.close();
        if (nameField.activeFocus) {
            nameField.commit();
        }
        if (!folder.measure()) {
            folder.finish();
            return;
        }
        folder.retarget(false);
    }

    function finish(): void {
        clock.stop();
        popup.closeNow();
        landing.stop();
        lander.visible = false;
        folder.landingRank = -1;
        launchFallback.stop();
        exitClose.stop();
        reorderTimer.stop();
        if (!folder.dragging) {
            folder.dragApp = "";
            folder.order = [];
            folder.delays = {};
        }
        folder.settled = true;
        folder.opening = false;
        folder.launching = false;
        folder.launchedApp = "";
        folder.shown = false;
        folder.channels = {};
        folder.values = {};
        folder.source = null;
        folder.closed();
    }

    function refresh(): void {
        if (folder.dragging) {
            return;
        }
        const data = KernoraSystem.AppGroups.group(folder.file);
        if (!data.file || !data.apps || data.apps.length === 0) {
            folder.finish();
            return;
        }
        const before = folder.count;
        const end = Qt.point(folder.cardEnd.x, folder.cardEnd.y);
        folder.info = data;
        folder.scrollY = Math.min(folder.scrollY, folder.maxScroll);
        if (!folder.measure()) {
            folder.finish();
            return;
        }
        if (folder.count === before && folder.opening) {
            folder.cardEnd = end;
        }
        const keep = {};
        for (const name in folder.channels) {
            keep[name] = folder.channels[name];
        }
        for (let i = 0; i < folder.count; i++) {
            for (const prefix of ["i", "l", "a"]) {
                if (!keep[prefix + i]) {
                    keep[prefix + i] = { to: 1, x0: 0, v0: 0, k: 1600, z: 0.9, start: folder.now, delay: 0, linear: false, duration: 0.2 };
                }
            }
        }
        folder.channels = keep;
        folder.evaluate();
    }

    function launch(app: var, icon: Item): void {
        if (folder.launching || !folder.opening) {
            return;
        }
        if (folder.hint) {
            folder.hint.prepare(String(app.id), "", icon);
        }
        folder.launching = true;
        folder.launchedApp = String(app.id);
        launchFallback.restart();
        KernoraSystem.AppGroups.launch(folder.file, String(app.id), ok => {
            if (!ok && folder.shown) {
                folder.launching = false;
                folder.close();
            }
        });
    }

    onWindowActiveChanged: {
        if (!folder.windowActive && folder.shown) {
            if (folder.launching) {
                folder.finish();
            } else {
                folder.close();
            }
        }
    }

    Keys.onEscapePressed: folder.close()

    FontMetrics {
        id: labelMetrics
        font: folder.labelFont
    }

    FrameAnimation {
        id: clock
        onTriggered: folder.step(frameTime)
    }

    Timer {
        id: reorderTimer
        interval: 250
        onTriggered: folder.applyReorder()
    }

    Timer {
        id: exitClose
        interval: 400
        onTriggered: folder.leave()
    }

    ParallelAnimation {
        id: landing
        NumberAnimation { id: landX; target: lander; property: "x"; easing.type: Easing.OutCubic }
        NumberAnimation { id: landY; target: lander; property: "y"; easing.type: Easing.OutCubic }
        NumberAnimation { id: landSize; target: lander; properties: "width,height"; easing.type: Easing.OutCubic }
        onFinished: {
            lander.visible = false;
            folder.landingRank = -1;
        }
    }

    Item {
        id: dragProxy
        width: folder.iconSize
        height: folder.iconSize
        Drag.dragType: Drag.None
        Drag.supportedActions: Qt.MoveAction | Qt.CopyAction
        Drag.proposedAction: Qt.MoveAction
    }

    Timer {
        id: launchFallback
        interval: 3000
        onTriggered: {
            if (folder.shown && folder.launching) {
                folder.finish();
            }
        }
    }

    Binding {
        target: folder.source ? folder.source.iconArea : null
        property: "opacity"
        value: 0
        when: folder.shown && folder.source !== null
        restoreMode: Binding.RestoreBindingOrValue
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: (M3.dark ? 0.32 : 0.2) * Math.max(0, Math.min(1, folder.value("ws")))

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
            onPressed: folder.close()
            onWheel: wheel => wheel.accepted = true
        }
    }

    Kirigami.ShadowedRectangle {
        id: background

        x: folder.cardX + folder.bgRect.x
        y: folder.cardY + folder.bgRect.y
        width: folder.bgRect.width
        height: folder.bgRect.height
        radius: folder.startRadius + (folder.cornerRadius - folder.startRadius) * folder.reveal
        color: Qt.rgba(folder.startColor.r + (folder.endColor.r - folder.startColor.r) * folder.tint,
                       folder.startColor.g + (folder.endColor.g - folder.startColor.g) * folder.tint,
                       folder.startColor.b + (folder.endColor.b - folder.startColor.b) * folder.tint,
                       folder.startColor.a + (folder.endColor.a - folder.startColor.a) * folder.tint)
        shadow.size: Math.round(12 * folder.unit)
        shadow.yOffset: Math.round(2 * folder.unit)
        shadow.color: Qt.rgba(0, 0, 0, (M3.dark ? 0.3 : 0.16) * Math.max(0, 2 * folder.tint - 1))

        DropArea {
            anchors.fill: parent
            enabled: folder.dragging && folder.opening

            onEntered: drag => {
                exitClose.stop();
                drag.accept(Qt.MoveAction);
                folder.hover(drag.x, drag.y);
            }
            onPositionChanged: drag => folder.hover(drag.x, drag.y)
            onExited: {
                reorderTimer.stop();
                if (folder.dragging) {
                    exitClose.restart();
                }
            }
            onDropped: drop => {
                drop.accept(Qt.MoveAction);
                if (folder.external) {
                    folder.dropExternal(drop);
                    return;
                }
                folder.dragInside = true;
                folder.dragTaken = true;
            }
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: nameField.focus ? folder.forceActiveFocus() : undefined
            onWheel: wheel => {
                if (folder.maxScroll > 0) {
                    const step = wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.pixelDelta.y;
                    folder.scrollY = Math.max(0, Math.min(folder.maxScroll, folder.scrollY - step / 120 * (folder.cellH + folder.gap)));
                }
                wheel.accepted = true;
            }
        }
    }

    Item {
        id: clipper

        x: folder.cardX + folder.bgRect.x - folder.clipGrow
        y: folder.cardY + folder.bgRect.y - folder.clipGrow
        width: folder.bgRect.width + 2 * folder.clipGrow
        height: folder.bgRect.height + 2 * folder.clipGrow
        clip: folder.reveal < 1

        Item {
            id: content

            x: -(folder.bgRect.x - folder.clipGrow)
            y: -(folder.bgRect.y - folder.clipGrow)
            width: folder.cardWidth
            height: folder.cardHeight
            transformOrigin: Item.TopLeft
            scale: folder.contentScale

            Item {
                id: viewport

                width: folder.cardWidth
                height: folder.padTop + folder.gridHeight
                clip: folder.maxScroll > 0

                Repeater {
                    model: folder.apps

                    delegate: Item {
                        id: tile

                        required property var modelData
                        required property int index

                        readonly property string app: String(modelData.id)
                        readonly property int rank: folder.rankOf(app, index)
                        readonly property bool lifted: folder.dragApp === app || app === folder.slotId || folder.landingRank === rank
                        readonly property var origin: folder.starts[rank] || ({ x: 0, y: 0, scale: 1, preview: true })
                        readonly property point cell: folder.cellPoint(rank)
                        readonly property real progress: folder.value("i" + rank)
                        property real slotX: cell.x
                        property real slotY: cell.y
                        property real pressX: 0
                        property real pressY: 0

                        Behavior on slotX {
                            enabled: folder.dragging
                            SequentialAnimation {
                                PauseAnimation { duration: Math.round((folder.delays[tile.app] || 0) * M3.motionScale) }
                                NumberAnimation { duration: Math.round(230 * M3.motionScale); easing.type: Easing.InOutSine }
                            }
                        }
                        Behavior on slotY {
                            enabled: folder.dragging
                            SequentialAnimation {
                                PauseAnimation { duration: Math.round((folder.delays[tile.app] || 0) * M3.motionScale) }
                                NumberAnimation { duration: Math.round(230 * M3.motionScale); easing.type: Easing.InOutSine }
                            }
                        }

                        width: folder.cellW
                        height: folder.cellH
                        transformOrigin: Item.TopLeft
                        x: origin.x + (slotX - origin.x) * progress
                        y: origin.y + (slotY - origin.y) * progress
                        scale: origin.scale + (1 - origin.scale) * progress
                        opacity: lifted ? 0 : origin.preview ? 1 : Math.max(0, Math.min(1, folder.value("a" + rank)))

                        MStateLayer {
                            radius: Math.round(16 * folder.unit)
                            color: M3.surfaceContent
                            hovered: tileMouse.containsMouse
                            pressed: tileMouse.pressed
                            pressPoint: Qt.point(tileMouse.mouseX, tileMouse.mouseY)
                            opacity: folder.reveal
                        }

                        UI.AppIcon {
                            id: tileIcon
                            x: folder.iconLeft
                            y: folder.iconTop
                            size: folder.iconSize
                            name: String(tile.modelData.icon || "")
                            scale: popup.shown && popup.target === tile ? (folder.iconSize + 6) / folder.iconSize : 1

                            Behavior on scale {
                                NumberAnimation { duration: Math.max(1, Math.round(150 * M3.motionScale)) }
                            }
                        }

                        MNotificationDot {
                            x: tileIcon.x
                            y: tileIcon.y
                            z: 1
                            width: folder.iconSize
                            height: folder.iconSize
                            shape: folder.shape
                            dotted: folder.dots !== null && folder.dots.has(folder.dots.entryOf(String(tile.modelData.id || "")))
                            suppressed: folder.launching && folder.launchedApp === String(tile.modelData.id)
                        }

                        Text {
                            x: Math.round(4 * folder.unit)
                            y: folder.iconTop + folder.iconSize + folder.labelGap
                            width: tile.width - 2 * x
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            maximumLineCount: 1
                            font: folder.labelFont
                            color: M3.surfaceContent
                            opacity: Math.max(0, Math.min(1, folder.value("l" + tile.rank)))
                            text: String(tile.modelData.name || "")
                        }

                        MouseArea {
                            id: tileMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: folder.opening && !folder.dragging && !tile.lifted
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            pressAndHoldInterval: 300
                            onPressAndHold: mouse => {
                                if (mouse.button === Qt.LeftButton) {
                                    folder.requestMenu(tile, tileIcon);
                                }
                            }
                            onPressed: mouse => {
                                tile.pressX = mouse.x;
                                tile.pressY = mouse.y;
                            }
                            onReleased: {
                                if (folder.pending === tile.app) {
                                    folder.pending = "";
                                }
                            }
                            onPositionChanged: mouse => {
                                if (!(mouse.buttons & Qt.LeftButton) || folder.dragging
                                        || Math.abs(mouse.x - tile.pressX) + Math.abs(mouse.y - tile.pressY) < Qt.styleHints.startDragDistance) {
                                    return;
                                }
                                folder.requestDrag(tile, tileIcon, tileMouse, Qt.point(mouse.x, mouse.y));
                            }
                            onClicked: mouse => {
                                if (mouse.button === Qt.RightButton) {
                                    folder.requestMenu(tile, tileIcon);
                                    return;
                                }
                                folder.launch(tile.modelData, tileIcon);
                            }
                        }
                    }
                }
            }

            Item {
                id: footer

                y: folder.padTop + folder.gridHeight
                width: folder.cardWidth
                height: folder.footerH

                Rectangle {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 2 * folder.padSide, Math.max(nameField.contentWidth + 32 * folder.unit, 120 * folder.unit))
                    height: Math.round(44 * folder.unit)
                    radius: height / 2
                    color: nameField.activeFocus ? M3.surfaceContainerHighest : "transparent"
                }

                TextInput {
                    id: nameField

                    function commit(): void {
                        const name = text.trim();
                        if (name.length > 0 && name !== String(folder.info.name || "")) {
                            KernoraSystem.AppGroups.rename(folder.file, name);
                            folder.info = KernoraSystem.AppGroups.group(folder.file);
                        }
                        text = Qt.binding(() => String(folder.info.name || ""));
                    }

                    anchors.centerIn: parent
                    width: parent.width - 2 * folder.padSide - 32 * folder.unit
                    horizontalAlignment: TextInput.AlignHCenter
                    verticalAlignment: TextInput.AlignVCenter
                    font: M3.titleLarge
                    color: M3.surfaceContent
                    selectionColor: M3.primary
                    selectedTextColor: M3.primaryContent
                    selectByMouse: true
                    clip: true
                    maximumLength: 40
                    opacity: Math.max(0, Math.min(1, folder.value("name")))
                    text: String(folder.info.name || "")
                    Accessible.name: i18ndc("kernora-appgroup", "@label", "Group name")

                    onEditingFinished: commit()
                    onAccepted: folder.forceActiveFocus()
                    Keys.onEscapePressed: event => {
                        text = Qt.binding(() => String(folder.info.name || ""));
                        folder.forceActiveFocus();
                        event.accepted = true;
                    }
                }
            }
        }
    }

    Kirigami.Icon {
        id: lander
        z: 5
        visible: false
        roundToIconSize: false
        animated: false
    }

    MShortcutPopup {
        id: popup
        anchors.fill: parent
        z: 10
        onClosed: {
            if (folder.shown && folder.opening) {
                folder.forceActiveFocus();
            }
        }
    }
}
