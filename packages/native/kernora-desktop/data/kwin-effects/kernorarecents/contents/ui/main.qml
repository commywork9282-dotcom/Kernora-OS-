/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2024 The Android Open Source Project
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Effects
import QtQml.Models
import org.kde.kwin as KWinComponents
import org.kde.kirigami as Kirigami
import org.kernora.m3
import org.kernora.windows

KWinComponents.SceneEffect {
    id: effect

    property QtObject splitStart: null
    property var used: ({})
    property int uses: 0
    property int exiting: 0

    signal backRequested()

    function unlisted(window): bool {
        return window.skipTaskbar && window.skipSwitcher && window.skipPager;
    }

    function toggle(): void {
        if (effect.visible) {
            effect.backRequested();
        } else {
            effect.visible = true;
        }
    }

    function exited(): void {
        effect.exiting = Math.max(0, effect.exiting - 1);
        if (effect.exiting === 0) {
            effect.visible = false;
        }
    }

    function splitWith(window): void {
        if (!window || effect.visible) {
            return;
        }
        effect.splitStart = window;
        effect.visible = true;
    }

    onVisibleChanged: {
        if (!visible) {
            splitStart = null;
            exiting = 0;
        }
    }

    Connections {
        target: KWinComponents.Workspace
        function onWindowActivated(window) {
            if (window) {
                effect.uses += 1;
                effect.used[String(window.internalId)] = effect.uses;
            }
        }
        function onWindowRemoved(window) {
            delete effect.used[String(window.internalId)];
        }
    }

    component Ring: Rectangle {
        id: ring

        property bool lit: false
        property real gap: 2
        property real stroke: 3
        property real corner: 30
        property real raw: 0
        readonly property real progress: curve(raw)
        readonly property real line: stroke * progress

        function curve(u: real): real {
            if (u <= 0 || u >= 1) {
                return Math.min(Math.max(u, 0), 1);
            }
            let t = u;
            for (let i = 0; i < 8; ++i) {
                const x = 3 * (1 - t) * (1 - t) * t * 0.05 + 3 * (1 - t) * t * t * 0.1 + t * t * t - u;
                const d = 3 * (1 - t) * (1 - t) * 0.05 + 6 * (1 - t) * t * 0.05 + 3 * t * t * 0.9;
                if (Math.abs(x) < 1e-5 || d < 1e-6) {
                    break;
                }
                t = Math.min(Math.max(t - x / d, 0), 1);
            }
            return 3 * (1 - t) * (1 - t) * t * 0.7 + 3 * (1 - t) * t * t + t * t * t;
        }

        function fadeTo(on: bool): void {
            fade.stop();
            fade.to = on ? 1 : 0;
            fade.duration = Math.max(1, Math.round((on ? 300 : 133) * M3.motionScale));
            fade.start();
        }

        onLitChanged: fadeTo(lit)
        Component.onCompleted: if (lit) fadeTo(true)

        anchors.fill: parent
        anchors.margins: -(gap + line)
        radius: corner + line
        color: "transparent"
        border.width: line
        opacity: progress
        visible: progress > 0

        NumberAnimation {
            id: fade
            target: ring
            property: "raw"
            easing.type: Easing.InOutSine
        }
    }

    delegate: M3.classic ? phoneScene : desktopScene

    Component {
        id: desktopScene

        DesktopOverview {
            recents: effect
        }
    }

    Component {
        id: phoneScene

        Item {
            id: scene

            readonly property QtObject targetScreen: KWinComponents.SceneView.screen
            readonly property real cardHeight: Math.round(height * 0.62)
            readonly property real cardWidth: Math.round(cardHeight * width / Math.max(1, height))
            readonly property real cardTop: Math.round((height - cardHeight - 24 - 48) / 2)
            readonly property color pill: M3.dark ? M3.withAlpha(M3.surfaceContainerHighest, 0.72) : M3.withAlpha("#ffffff", 0.62)
            property real shown: 0
            property bool leaving: false
            property QtObject launch: null
            property rect launchFrom: Qt.rect(0, 0, 1, 1)
            property real travel: 0
            property QtObject startWindow: null
            property real launchEdge: 12
            readonly property rect launchTo: launch ? frameRect(launch) : Qt.rect(0, 0, 1, 1)
            readonly property real launchX: launchFrom.x + (launchTo.x - launchFrom.x) * travel
            readonly property real launchY: launchFrom.y + (launchTo.y - launchFrom.y) * travel
            readonly property real launchKx: launch ? (launchFrom.width + (launchTo.width - launchFrom.width) * travel) / launchFrom.width : 1
            readonly property real launchKy: launch ? (launchFrom.height + (launchTo.height - launchFrom.height) * travel) / launchFrom.height : 1
            readonly property real launchSharp: launch ? Math.max(1, launchTo.width / launchFrom.width, launchTo.height / launchFrom.height) : 1
            readonly property real launchCorner: 28 + (launchEdge - 28) * travel
            readonly property real launchRest: launch ? Math.max(0, 1 - travel * 2) : 1
            property QtObject splitFirst: null
            property Item menuCard: null
            property real dismissScale: 1
            property int busy: 0
            property var springs: []
            property bool springRush: false
            property bool stepping: false
            property var gesture: null
            property var scroller: null
            property var pad: null
            property int nextIndex: -1
            property real wheelRest: 0
            property real wheelTime: 0
            property real fineTime: 0
            property var edgeLeft: ({ state: 0, distance: 0, pull: 0, velocity: 0 })
            property var edgeRight: ({ state: 0, distance: 0, pull: 0, velocity: 0 })
            property real overShift: 0
            property bool atClear: false
            readonly property bool borders: shown === 1 && !leaving && !splitFirst && !menuCard
            property bool keyFocus: false
            property bool focusClear: false
            property QtObject focusWindow: null
            readonly property real clearWidth: clearMeasure.implicitWidth + 32
            readonly property real clearAlpha: cards.headerItem && cards.headerItem.visible ? cards.headerItem.alpha : 0
            readonly property var spline: buildSpline()
            readonly property real physical: 9.80665 * 39.37 * 160 * 0.84
            readonly property real decelerationRate: Math.log(0.78) / Math.log(0.9)

            focus: true
            Component.onCompleted: {
                startWindow = KWinComponents.Workspace.activeWindow;
                sortByUse();
                cards.model = visual;
                const start = effect.splitStart;
                if (start && (!start.output || start.output === targetScreen)) {
                    effect.splitStart = null;
                    const frame = start.frameGeometry;
                    const area = targetScreen.geometry;
                    startSplit(start, Qt.rect(frame.x - area.x, frame.y - area.y, frame.width, frame.height));
                }
                shown = 1;
                cards.positionViewAtEnd();
                cards.currentIndex = cards.count - 1;
                forceActiveFocus();
                Qt.callLater(scene.enterFromWindow);
            }
            Behavior on shown {
                NumberAnimation {
                    duration: Math.max(1, Math.round(350 * M3.motionScale))
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingEmphasizedDecelerate
                }
            }

            function leave(window): void {
                if (leaving) {
                    return;
                }
                if (!stepping) {
                    finishSprings();
                }
                freezeScroll();
                leaving = true;
                enter.stop();
                launch = null;
                travel = 0;
                if (window && !splitFirst) {
                    startLaunch(window);
                }
                if (window) {
                    KWinComponents.Workspace.activeWindow = window;
                }
                ++effect.exiting;
                exit.start();
            }

            function back(): void {
                if (leaving) {
                    return;
                }
                if (menuCard) {
                    closeMenu();
                }
                if (splitFirst) {
                    cancelSplit();
                    return;
                }
                const card = startWindow && !startWindow.minimized ? cardFor(startWindow) : null;
                if (card) {
                    const r = card.mapToItem(scene, 0, 0, card.width, card.height);
                    if (r.x >= -1 && r.x + r.width <= scene.width + 1) {
                        leave(startWindow);
                        return;
                    }
                }
                leave(null);
            }

            function frameRect(window): rect {
                const f = window.frameGeometry;
                const area = targetScreen.geometry;
                return Qt.rect(f.x - area.x, f.y - area.y, f.width, f.height);
            }

            function cardFor(window): Item {
                for (let i = 0; i < cards.count; ++i) {
                    const item = cards.itemAtIndex(i);
                    if (item && item.window === window && !item.closing) {
                        return item;
                    }
                }
                return null;
            }

            function startLaunch(window): bool {
                if (window.output !== targetScreen) {
                    return false;
                }
                const card = cardFor(window);
                if (!card) {
                    return false;
                }
                const area = KWinComponents.Workspace.clientArea(KWinComponents.Workspace.MaximizeArea, window);
                const frame = window.frameGeometry;
                const filled = frame.x <= area.x + 1 && frame.y <= area.y + 1
                    && frame.x + frame.width >= area.x + area.width - 1
                    && frame.y + frame.height >= area.y + area.height - 1;
                launchEdge = window.fullScreen || filled ? 0 : 12;
                launch = window;
                launchFrom = card.frameIn(scene);
                if (launchFrom.width < 1 || launchFrom.height < 1) {
                    launch = null;
                    return false;
                }
                return true;
            }

            function enterFromWindow(): void {
                const window = startWindow;
                if (leaving || !window || window.minimized || splitFirst) {
                    return;
                }
                if (!startLaunch(window)) {
                    return;
                }
                travel = 1;
                enter.start();
            }

            function sortByUse(): void {
                const g = visual.items;
                const rank = i => {
                    const w = g.get(i).model.window;
                    return w ? [effect.used[String(w.internalId)] || 0, w.stackingOrder] : [0, 0];
                };
                for (let i = 1; i < g.count; ++i) {
                    const r = rank(i);
                    let j = i;
                    while (j > 0) {
                        const q = rank(j - 1);
                        if (q[0] < r[0] || (q[0] === r[0] && q[1] <= r[1])) {
                            break;
                        }
                        --j;
                    }
                    if (j !== i) {
                        g.move(i, j, 1);
                    }
                }
            }

            function closeMenu(): void {
                if (menuCard) {
                    menuCard.menuOpen = false;
                    menuCard = null;
                }
            }

            function isLarge(window): bool {
                if (!window) {
                    return false;
                }
                if (window.fullScreen) {
                    return true;
                }
                const screen = scene.targetScreen.geometry;
                return window.width >= screen.width - 2 && window.height >= screen.height * 0.85;
            }

            function makeFreeform(window): void {
                if (window.fullScreen) {
                    window.fullScreen = false;
                } else {
                    window.setMaximize(false, false);
                }
                leave(window);
            }

            function ms(value: real): int {
                return Math.max(1, Math.round(value * M3.motionScale));
            }

            function addSpring(spec): var {
                const s = {
                    x: spec.x || 0,
                    v: spec.v || 0,
                    target: spec.target || 0,
                    k: springRush ? 100000 : spec.k,
                    z: springRush ? 1 : spec.z,
                    follow: spec.follow || null,
                    apply: spec.apply || null,
                    update: spec.update || null,
                    group: spec.group || null,
                    skip: false,
                    done: false
                };
                if (s.group) {
                    ++s.group.count;
                }
                springs.push(s);
                springFrames.start();
                return s;
            }

            function integrate(s, dt: real): void {
                const c = 2 * s.z * Math.sqrt(s.k);
                const stable = Math.min(0.004, 0.25 / Math.sqrt(s.k), 0.5 / Math.max(c, 1));
                const steps = Math.min(400, Math.max(1, Math.ceil(dt / stable)));
                const h = dt / steps;
                let x = s.x;
                let v = s.v;
                for (let i = 0; i < steps; ++i) {
                    v += (-s.k * (x - s.target) - c * v) * h;
                    x += v * h;
                }
                s.x = x;
                s.v = v;
            }

            function stepSprings(dt: real): void {
                const wasStepping = stepping;
                stepping = true;
                const list = springs.slice();
                for (const s of list) {
                    if (s.done) {
                        continue;
                    }
                    if (s.follow) {
                        s.target = s.follow.x;
                    }
                    integrate(s, dt);
                    const resting = Math.abs(s.x - s.target) < 0.75 && Math.abs(s.v) < 46.875 && (!s.follow || s.follow.done);
                    if (resting) {
                        s.x = s.target;
                        s.v = 0;
                    }
                    if (s.apply) {
                        s.apply(s.x);
                    }
                    if (s.update) {
                        s.update(s);
                    }
                    if (resting || s.skip) {
                        s.done = true;
                        if (s.group && --s.group.count === 0 && s.group.end) {
                            s.group.end();
                        }
                    }
                }
                springs = springs.filter(s => !s.done);
                if (springs.length === 0) {
                    springFrames.stop();
                }
                stepping = wasStepping;
            }

            function finishSprings(): void {
                if (springs.length === 0) {
                    return;
                }
                springRush = true;
                for (const s of springs) {
                    s.k = 100000;
                    s.z = 1;
                }
                for (let i = 0; i < 300 && springs.length > 0; ++i) {
                    stepSprings(1 / 60);
                }
                springRush = false;
            }

            FrameAnimation {
                id: springFrames
                onTriggered: {
                    if (M3.motionScale <= 0) {
                        scene.finishSprings();
                        return;
                    }
                    scene.stepSprings(Math.min(frameTime, 1 / 30) / Math.max(M3.motionScale, 0.05));
                }
            }

            function recentsScale(fraction: real): real {
                if (fraction <= 0) {
                    return 1;
                }
                if (fraction < 0.2) {
                    return 1 + (0.9875 - 1) * fraction / 0.2;
                }
                if (fraction < 0.5) {
                    return 0.9875;
                }
                if (fraction < 0.575) {
                    return 0.9875 + (0.975 - 0.9875) * (fraction - 0.5) / 0.075;
                }
                return 0.975;
            }

            function gestureOutput(g): real {
                return (g.detached ? g.total : 0.35 * g.total) + g.offset;
            }

            function grabCard(card, y: real): void {
                finishSprings();
                const bottom = card.mapToItem(scene, 0, card.height).y;
                const g = {
                    card: card,
                    startY: y,
                    from: card.lift,
                    length: Math.ceil(bottom / 0.975),
                    total: card.lift,
                    detached: card.lift < -72,
                    offset: 0,
                    offsetV: 0,
                    samples: [{ t: Date.now(), y: y }]
                };
                g.offset = card.lift - (g.detached ? g.total : 0.35 * g.total);
                gesture = g;
                gestureFrames.start();
            }

            function dragCard(card, y: real): void {
                const g = gesture;
                if (!g || g.card !== card) {
                    return;
                }
                const now = Date.now();
                g.samples.push({ t: now, y: y });
                while (g.samples.length > 2 && now - g.samples[0].t > 100) {
                    g.samples.shift();
                }
                const displacement = y - g.startY;
                const current = displacement + g.from;
                const bounded = Math.min(Math.abs(current), g.length);
                const t = bounded / g.length;
                g.total = current < 0 ? -bounded : 25 * (1 - (1 - t) * (1 - t));
                const detached = g.total < -72;
                if (detached !== g.detached) {
                    g.detached = detached;
                    g.offset = card.lift - (detached ? g.total : 0.35 * g.total);
                }
                dismissScale = recentsScale(-displacement / g.length);
                card.lift = gestureOutput(g);
            }

            FrameAnimation {
                id: gestureFrames
                onTriggered: {
                    const g = scene.gesture;
                    if (!g) {
                        stop();
                        return;
                    }
                    const s = { x: g.offset, v: g.offsetV, target: 0, k: 800, z: 0.95 };
                    scene.integrate(s, Math.min(frameTime, 1 / 30) / Math.max(M3.motionScale, 0.05));
                    g.offset = s.x;
                    g.offsetV = s.v;
                    g.card.lift = scene.gestureOutput(g);
                }
            }

            function releaseVelocity(samples): real {
                const last = samples[samples.length - 1];
                if (samples.length < 2 || Date.now() - last.t > 40) {
                    return 0;
                }
                let n = 0;
                let st = 0;
                let sy = 0;
                let stt = 0;
                let sty = 0;
                for (const p of samples) {
                    const t = p.t - last.t;
                    ++n;
                    st += t;
                    sy += p.y;
                    stt += t * t;
                    sty += t * p.y;
                }
                const d = n * stt - st * st;
                return d > 0 ? (n * sty - st * sy) / d : 0;
            }

            function releaseCard(card): void {
                const g = gesture;
                if (!g || g.card !== card) {
                    return;
                }
                gesture = null;
                gestureFrames.stop();
                const velocity = releaseVelocity(g.samples);
                const fling = Math.abs(velocity) > 1;
                const up = velocity < 0;
                const beyond = Math.abs(card.lift) > 0.5 * g.length;
                const dismissing = (fling && up) || (beyond && !(fling && !up));
                const start = Math.max(Math.abs(velocity), card.height) * Math.sign(velocity);
                settleCard(card, dismissing, start, dismissing ? -g.length : 0, g.length);
                addSpring({
                    x: dismissScale * 1000,
                    target: 1000,
                    k: 200,
                    z: 0.75,
                    apply: x => scene.dismissScale = x / 1000
                });
            }

            function dismissCard(card): void {
                if (card.closing || leaving) {
                    return;
                }
                finishSprings();
                finishScroll();
                if (menuCard === card) {
                    closeMenu();
                }
                const length = Math.ceil(card.mapToItem(scene, 0, card.height).y);
                settleCard(card, true, card.height, -length, length);
            }

            function neighbours(card): var {
                const k = card.DelegateModel.shownIndex;
                const list = [];
                for (let i = 0; i < cards.count; ++i) {
                    const item = cards.itemAtIndex(i);
                    if (i !== k && item) {
                        list.push({ item: item, distance: Math.abs(i - k), side: i < k ? -1 : 1 });
                    }
                }
                return list;
            }

            function reflowPlan(card): var {
                const k = card.DelegateModel.shownIndex;
                const n = cards.count;
                if (n < 2) {
                    return null;
                }
                const c = Math.max(0, Math.min(cards.currentIndex, n - 1));
                const next = atClear ? (k < n - 1 ? k + 1 : k - 1) : k !== c ? c : (k > 0 ? k - 1 : 1);
                const target = cards.itemAtIndex(next);
                if (!target) {
                    return null;
                }
                const gap = card.width + cards.spacing;
                const moved = (i, item) => i < k ? item.x : item.x - gap;
                const contentX = atClear ? cards.contentX : moved(next, target) + target.width / 2 - cards.width / 2;
                const list = neighbours(card);
                for (const m of list) {
                    const i = k + m.side * m.distance;
                    m.shift = (moved(i, m.item) - contentX) - (m.item.x - cards.contentX);
                }
                return {
                    window: card.window,
                    target: target,
                    current: next > k ? next - 1 : next,
                    header: cards.contentX - contentX,
                    headerDistance: k + 1,
                    list: list
                };
            }

            function chain(list, driver, group, k: real, z: real, damping: real, put): void {
                for (const side of [-1, 1]) {
                    let leader = driver;
                    const row = list.filter(m => m.side === side).sort((a, b) => a.distance - b.distance);
                    for (const m of row) {
                        leader = addSpring({
                            k: k,
                            z: z + damping * m.distance,
                            follow: leader,
                            group: group,
                            apply: x => put(m, x)
                        });
                    }
                }
            }

            function bump(list, velocity: real, least: real, group, vertical: bool): void {
                if (list.length === 0) {
                    return;
                }
                const driver = addSpring({
                    v: Math.max(Math.abs(velocity), Math.abs(least)) * Math.sign(velocity),
                    k: 850,
                    z: 0.65,
                    group: group
                });
                chain(list, driver, group, 850, 0.65, 0.15, (m, x) => {
                    if (vertical) {
                        m.item.lift = x;
                    } else {
                        m.item.shift = x;
                    }
                });
            }

            function reflow(plan, velocity: real, group): void {
                if (!plan) {
                    return;
                }
                const moving = plan.list.filter(m => Math.abs(m.shift) >= 0.5);
                const still = plan.list.filter(m => Math.abs(m.shift) < 0.5);
                if (Math.abs(plan.header) >= 0.5 && cards.headerItem) {
                    moving.push({ header: true, distance: plan.headerDistance, side: -1, shift: plan.header });
                }
                if (moving.length === 0) {
                    return;
                }
                moving.sort((a, b) => a.distance - b.distance);
                const gap = moving[0].shift;
                let last = 0;
                let fired = false;
                const driver = addSpring({
                    v: velocity,
                    target: gap,
                    k: 2800,
                    z: 0.8,
                    group: group,
                    update: s => {
                        if (!fired && ((last < gap && s.x >= gap) || (last > gap && s.x <= gap))) {
                            fired = true;
                            scene.bump(still, s.v, 0, group, false);
                        }
                        last = s.x;
                    }
                });
                chain(moving, driver, group, 2800, 0.8, 0, (m, x) => {
                    if (m.header) {
                        cards.headerShift = x * m.shift / gap;
                    } else {
                        m.item.shift = x * m.shift / gap;
                    }
                });
            }

            function settleCard(card, dismissing: bool, velocity: real, goal: real, length: real): void {
                card.closing = dismissing;
                const plan = dismissing ? reflowPlan(card) : null;
                const window = card.window;
                const threshold = dismissing ? -card.height * dismissScale : 0;
                const group = { count: 0, end: null };
                ++busy;
                group.end = () => {
                    --scene.busy;
                    if (dismissing) {
                        scene.snapAfterDismiss(window, plan);
                    }
                };
                let last = 0;
                let triggered = false;
                addSpring({
                    x: card.lift,
                    v: velocity,
                    target: goal,
                    k: 850,
                    z: 0.65,
                    group: group,
                    apply: x => card.lift = x,
                    update: s => {
                        if (!triggered && ((last < threshold && s.x >= threshold) || (last > threshold && s.x <= threshold))) {
                            triggered = true;
                            if (dismissing) {
                                scene.reflow(plan, s.v, group);
                            } else {
                                scene.bump(scene.neighbours(card), s.v, velocity, group, true);
                            }
                        }
                        last = s.x;
                        if (dismissing && Math.abs(s.x) >= length) {
                            s.x = goal;
                            s.v = 0;
                            s.skip = true;
                            card.lift = goal;
                        }
                    }
                });
            }

            function snapAfterDismiss(window, plan): void {
                const target = plan ? plan.target : null;
                const place = target ? target.x + target.shift - cards.contentX : 0;
                cards.snapping = true;
                cards.rangeHeld = true;
                for (let i = 0; i < visual.items.count; ++i) {
                    const entry = visual.items.get(i);
                    if (entry.model.window === window) {
                        entry.inShown = false;
                        break;
                    }
                }
                cards.forceLayout();
                for (let i = 0; i < cards.count; ++i) {
                    const item = cards.itemAtIndex(i);
                    if (item) {
                        item.shift = 0;
                    }
                }
                cards.headerShift = 0;
                if (target) {
                    cards.contentX = target.x - place;
                    cards.currentIndex = plan.current;
                    if (keyFocus && !focusClear && (!focusWindow || focusWindow === window)) {
                        focusWindow = target.window;
                    }
                }
                cards.seenCount = cards.count;
                cards.seenX = cards.contentX;
                cards.snapping = false;
                Qt.callLater(() => cards.rangeHeld = false);
                window.closeWindow();
            }

            function dismissAll(): void {
                if (leaving) {
                    return;
                }
                finishSprings();
                finishScroll();
                closeMenu();
                const windows = [];
                for (let i = 0; i < visual.items.count; ++i) {
                    const window = visual.items.get(i).model.window;
                    if (!effect.unlisted(window)) {
                        windows.push(window);
                    }
                }
                const group = { count: 0, end: null };
                group.end = () => {
                    for (const window of windows) {
                        window.closeWindow();
                    }
                    scene.leave(null);
                };
                ++busy;
                for (let i = 0; i < cards.count; ++i) {
                    const item = cards.itemAtIndex(i);
                    if (!item) {
                        continue;
                    }
                    item.closing = true;
                    const length = Math.ceil(item.mapToItem(scene, 0, item.height).y);
                    addSpring({
                        x: item.lift,
                        v: item.height,
                        target: -length,
                        k: 850,
                        z: 0.65,
                        group: group,
                        apply: x => item.lift = x,
                        update: s => {
                            if (Math.abs(s.x) >= length) {
                                s.x = -length;
                                s.v = 0;
                                s.skip = true;
                                item.lift = -length;
                            }
                        }
                    });
                }
                if (group.count === 0) {
                    group.end();
                }
            }

            function startSplit(window, from: rect): void {
                if (leaving || splitFirst) {
                    return;
                }
                finishScroll();
                closeMenu();
                atClear = false;
                staged.from = from;
                splitFirst = window;
                for (let i = 0; i < visual.items.count; ++i) {
                    const entry = visual.items.get(i);
                    if (entry.model.window === window) {
                        cards.holdRange();
                        entry.inShown = false;
                        break;
                    }
                }
                splitEnter.restart();
            }

            function inHalf(window, right: bool): bool {
                const tile = window.tile;
                if (!tile) {
                    return false;
                }
                const part = tile.relativeGeometry;
                return Math.abs(part.x - (right ? 0.5 : 0)) < 0.01 && Math.abs(part.y) < 0.01
                    && Math.abs(part.width - 0.5) < 0.01 && Math.abs(part.height - 1) < 0.01;
            }

            function finishSplit(second): void {
                if (leaving || !splitFirst || second === splitFirst) {
                    return;
                }
                if (!inHalf(splitFirst, true)) {
                    KWinComponents.Workspace.activeWindow = splitFirst;
                    KWinComponents.Workspace.slotWindowQuickTileRight();
                }
                if (!inHalf(second, false)) {
                    KWinComponents.Workspace.activeWindow = second;
                    KWinComponents.Workspace.slotWindowQuickTileLeft();
                }
                leave(second);
            }

            function cancelSplit(): void {
                if (leaving || !splitFirst) {
                    return;
                }
                splitAway.restart();
                leave(null);
            }

            function openStaged(): void {
                if (leaving || !splitFirst) {
                    return;
                }
                leave(splitFirst);
            }

            function bounceHint(): void {
                if (boing.running || hintBounce.running) {
                    return;
                }
                boing.start();
            }

            function screenshot(card): void {
                closeMenu();
                card.flash();
                const window = card.window;
                later.callback = () => {
                    Qt.openUrlExternally("kernora-screenshot:window/" + String(window.internalId).replace(/[{}]/g, ""));
                    leave(null);
                };
                later.restart();
            }

            function select(card): void {
                closeMenu();
                const window = card.window;
                Qt.openUrlExternally("kernora-screenshot:select/" + String(window.internalId).replace(/[{}]/g, ""));
                leave(null);
            }

            function cardWidthFor(window): real {
                return Math.round(cardHeight * Math.min(2.2, Math.max(0.45, window.width / Math.max(1, window.height))));
            }

            function buildSpline(): var {
                const position = [];
                const time = [];
                let xMin = 0;
                let yMin = 0;
                for (let i = 0; i < 100; ++i) {
                    const alpha = i / 100;
                    let xMax = 1;
                    let x = 0;
                    let coef = 0;
                    while (true) {
                        x = xMin + (xMax - xMin) / 2;
                        coef = 3 * x * (1 - x);
                        const tx = coef * ((1 - x) * 0.175 + x * 0.35) + x * x * x;
                        if (Math.abs(tx - alpha) < 1e-5) {
                            break;
                        }
                        if (tx > alpha) {
                            xMax = x;
                        } else {
                            xMin = x;
                        }
                    }
                    position.push(coef * ((1 - x) * 0.5 + x) + x * x * x);
                    let yMax = 1;
                    let y = 0;
                    while (true) {
                        y = yMin + (yMax - yMin) / 2;
                        coef = 3 * y * (1 - y);
                        const dy = coef * ((1 - y) * 0.5 + y) + y * y * y;
                        if (Math.abs(dy - alpha) < 1e-5) {
                            break;
                        }
                        if (dy > alpha) {
                            yMax = y;
                        } else {
                            yMin = y;
                        }
                    }
                    time.push(coef * ((1 - y) * 0.175 + y * 0.35) + y * y * y);
                }
                position.push(1);
                time.push(1);
                return { position: position, time: time };
            }

            function canScroll(): bool {
                return cards.count > 0 && !menuCard && busy === 0 && !leaving && !gapClose.running && !gesture;
            }

            function widthAt(i: int): real {
                const item = cards.itemAtIndex(i);
                if (item) {
                    return item.width;
                }
                const entry = shownGroup.get(i);
                return entry && entry.model.window ? cardWidthFor(entry.model.window) : cardWidth;
            }

            function stopList(): var {
                const n = cards.count;
                const list = [];
                let k = -1;
                let ref = null;
                for (let j = 0; j < n && !ref; ++j) {
                    ref = cards.itemAtIndex(j);
                    k = j;
                }
                if (!ref) {
                    for (let j = 0; j < n; ++j) {
                        list.push(cards.contentX);
                    }
                    return list;
                }
                const widths = [];
                for (let j = 0; j < n; ++j) {
                    widths.push(widthAt(j));
                }
                const lefts = [];
                lefts[k] = ref.x;
                for (let j = k + 1; j < n; ++j) {
                    lefts[j] = lefts[j - 1] + widths[j - 1] + cards.spacing;
                }
                for (let j = k - 1; j >= 0; --j) {
                    lefts[j] = lefts[j + 1] - widths[j] - cards.spacing;
                }
                for (let j = 0; j < n; ++j) {
                    list.push(lefts[j] + widths[j] / 2 - cards.width / 2);
                }
                return list;
            }

            function hasClear(): bool {
                return cards.count > 0 && !splitFirst;
            }

            function clearStop(list): real {
                return list[0] - widthAt(0) / 2 + cardWidth / 2 - cards.spacing - clearWidth;
            }

            function stopAt(i: int, list): real {
                return i < 0 ? clearStop(list) : list[i];
            }

            function lowStop(list): real {
                return hasClear() ? clearStop(list) : list[0];
            }

            function nearest(pos: real, list): int {
                let best = list.length - 1;
                for (let j = list.length - 2; j >= 0; --j) {
                    if (Math.abs(list[j] - pos) < Math.abs(list[best] - pos)) {
                        best = j;
                    }
                }
                if (hasClear() && Math.abs(clearStop(list) - pos) < Math.abs(list[best] - pos)) {
                    best = -1;
                }
                return best;
            }

            function holdScroll(): void {
                cards.scrollHeld = true;
            }

            function releaseScroll(): void {
                if (!scroller && !pad) {
                    cards.scrollHeld = false;
                }
            }

            function settleIndex(i: int): void {
                atClear = i < 0 && hasClear();
                if (i >= 0 && i < cards.count) {
                    cards.currentIndex = i;
                }
                Qt.callLater(releaseScroll);
            }

            function resetEdges(): void {
                edgeLeft = { state: 0, distance: 0, pull: 0, velocity: 0 };
                edgeRight = { state: 0, distance: 0, pull: 0, velocity: 0 };
                overShift = 0;
            }

            function freezeScroll(): void {
                scroller = null;
                pad = null;
                padIdle.stop();
                padStop.stop();
                scrollFrames.stop();
            }

            function finishScroll(): void {
                const s = scroller;
                const g = pad;
                freezeScroll();
                resetEdges();
                if (s) {
                    cards.contentX = s.to;
                    settleIndex(nextIndex);
                } else if (g) {
                    const list = stopList();
                    const i = nearest(cards.contentX, list);
                    cards.contentX = stopAt(i, list);
                    settleIndex(i);
                }
            }

            function splineDistance(velocity: real): real {
                const l = Math.log(0.35 * Math.abs(velocity) / (0.015 * physical));
                return 0.015 * physical * Math.exp(decelerationRate / (decelerationRate - 1) * l);
            }

            function splineDuration(velocity: real): int {
                const l = Math.log(0.35 * Math.abs(velocity) / (0.015 * physical));
                return Math.floor(1000 * Math.exp(l / (decelerationRate - 1)));
            }

            function adjustDuration(s, limit: real): void {
                const x = Math.abs((limit - s.start) / (s.to - s.start));
                const index = Math.floor(100 * x);
                if (index < 100) {
                    const t = spline.time;
                    const coef = t[index] + (x - index / 100) * 100 * (t[index + 1] - t[index]);
                    s.duration = Math.floor(s.duration * coef);
                }
            }

            function fling(start: real, velocity: real, min: real, max: real): var {
                const s = { fling: true, start: start, to: start, distance: 0, duration: 0, total: 0, elapsed: 0 };
                if (velocity !== 0) {
                    s.duration = s.total = splineDuration(velocity);
                    s.distance = Math.trunc(splineDistance(velocity) * Math.sign(velocity));
                }
                s.to = start + s.distance;
                if (s.to < min) {
                    adjustDuration(s, min);
                    s.to = min;
                }
                if (s.to > max) {
                    adjustDuration(s, max);
                    s.to = max;
                }
                return s;
            }

            function splineAt(s, elapsed: real): var {
                const t = elapsed / s.total;
                const index = Math.floor(100 * t);
                let distance = 1;
                let velocity = 0;
                if (index < 100) {
                    const p = spline.position;
                    velocity = (p[index + 1] - p[index]) * 100;
                    distance = p[index] + (t - index / 100) * velocity;
                }
                return {
                    position: s.start + Math.round(distance * s.distance),
                    velocity: velocity * s.distance / s.total * 1000
                };
            }

            function snapTo(index: int, duration: int): void {
                holdScroll();
                nextIndex = index;
                const list = stopList();
                scroller = { fling: false, start: cards.contentX, to: stopAt(index, list), duration: duration, total: duration, elapsed: 0 };
                scrollFrames.start();
            }

            function page(): int {
                return atClear ? -1 : cards.currentIndex;
            }

            function wheelPage(amount: real, now: real): void {
                if (now - wheelTime > 300 || Math.sign(amount) !== Math.sign(wheelRest)) {
                    wheelRest = 0;
                }
                wheelTime = now;
                wheelRest += amount;
                if (Math.abs(wheelRest) < 15) {
                    return;
                }
                const forward = wheelRest > 0;
                wheelRest = wheelRest % 15;
                const from = scroller ? nextIndex : page();
                const to = from + (forward ? -1 : 1);
                if (to < (hasClear() ? -1 : 0) || to > cards.count - 1) {
                    return;
                }
                snapTo(to, 550);
            }

            function keyStep(step: int): void {
                if (pad || !canScroll()) {
                    return;
                }
                if (scroller) {
                    const s = scroller;
                    scroller = null;
                    cards.contentX = s.to;
                    atClear = nextIndex < 0 && hasClear();
                    if (nextIndex >= 0) {
                        cards.currentIndex = nextIndex;
                    }
                }
                const low = hasClear() ? -1 : 0;
                const m = cards.count - low;
                const to = ((page() - low + step) % m + m) % m + low;
                snapTo(to, 550);
                keyFocus = true;
                focusClear = to < 0;
                focusWindow = to < 0 ? null : shownGroup.get(to).model.window;
            }

            function focusedCard(): Item {
                if (keyFocus && focusWindow) {
                    for (let i = 0; i < cards.count; ++i) {
                        const item = cards.itemAtIndex(i);
                        if (item && item.window === focusWindow) {
                            return item;
                        }
                    }
                }
                return null;
            }

            function wheel(event): void {
                const now = Date.now();
                const x = event.angleDelta.x;
                const y = event.angleDelta.y;
                const fine = x % 15 !== 0 || y % 15 !== 0 || (x === 0 && y === 0);
                const fineBefore = now - fineTime < 200;
                if (fine) {
                    fineTime = now;
                }
                if (x === 0 && y === 0) {
                    if (pad) {
                        if (!padStop.running) {
                            pad.lift = now;
                        }
                        padStop.restart();
                    }
                    return;
                }
                if (pad) {
                    if (x !== 0) {
                        padStop.stop();
                        padMove(-x, now);
                    }
                    return;
                }
                if (!canScroll()) {
                    return;
                }
                const shift = (event.modifiers & Qt.ShiftModifier) !== 0;
                if (fine || fineBefore) {
                    if (!shift && x !== 0) {
                        padStart(now);
                        padMove(-x, now);
                    }
                    return;
                }
                const forward = shift ? y > 0 : x < 0 || y < 0;
                const amount = Math.max(Math.abs(x), Math.abs(y));
                wheelPage(forward ? amount : -amount, now);
            }

            function edgePull(e, delta: real): real {
                const goal = Math.max(0, delta + e.distance);
                const applied = goal - e.distance;
                if (applied === 0 && e.distance === 0) {
                    return 0;
                }
                if (e.state !== 1) {
                    e.pull = e.distance;
                }
                e.state = 1;
                e.pull = Math.min(1, e.pull + applied);
                e.distance = Math.max(0, e.pull);
                e.velocity = 0;
                return applied;
            }

            function edgeRelease(e): void {
                e.pull = 0;
                if (e.state !== 1) {
                    return;
                }
                e.state = 2;
                e.velocity = 0;
            }

            function edgeAbsorb(e, velocity: real): void {
                e.state = 2;
                e.velocity = velocity * 13;
            }

            function edgeStep(e, dt: real): void {
                if (e.state !== 2) {
                    return;
                }
                const size = cards.width;
                if (dt >= 0.001) {
                    if (Math.abs(e.velocity) <= 200 && Math.abs(e.distance * size) < 8 && Math.sign(e.velocity) === -Math.sign(e.distance)) {
                        e.velocity = Math.sign(e.velocity) * 200;
                        const goal = e.distance + e.velocity * dt / size;
                        if (Math.sign(goal) !== Math.sign(e.distance)) {
                            e.distance = 0;
                            e.velocity = 0;
                        } else {
                            e.distance = goal;
                        }
                    } else {
                        const w = 24.657;
                        const z = 0.98;
                        const wd = w * Math.sqrt(1 - z * z);
                        const c = e.distance * size;
                        const sn = (z * w * c + e.velocity) / wd;
                        const decay = Math.exp(-z * w * dt);
                        const d = decay * (c * Math.cos(wd * dt) + sn * Math.sin(wd * dt));
                        const v = d * -w * z + decay * (-wd * c * Math.sin(wd * dt) + wd * sn * Math.cos(wd * dt));
                        e.distance = d / size;
                        e.velocity = v;
                        if (e.distance > 1) {
                            e.distance = 1;
                            e.velocity = 0;
                        }
                        if (d < 0 || (Math.abs(v) < 0.01 && d < 0.001)) {
                            e.distance = 0;
                            e.velocity = 0;
                        }
                    }
                }
                if (e.distance === 0 && e.velocity === 0) {
                    e.state = 0;
                }
            }

            function dampedScroll(amount: real, max: real): real {
                if (amount === 0 || max <= 0) {
                    return 0;
                }
                let f = amount / max;
                const a = Math.abs(f) - 1;
                f = Math.sign(f) * (a * a * a + 1);
                if (Math.abs(f) >= 1) {
                    f = Math.sign(f);
                }
                return Math.round(0.07 * f * max);
            }

            function updateShift(): void {
                overShift = dampedScroll((edgeLeft.distance - edgeRight.distance) * cards.width, Math.round(cards.width));
                if (edgeLeft.state === 2 || edgeRight.state === 2) {
                    scrollFrames.start();
                }
            }

            function stepScroll(seconds: real): void {
                if (M3.motionScale <= 0) {
                    finishScroll();
                    return;
                }
                const dt = seconds * 1000 / Math.max(M3.motionScale, 0.05);
                const s = scroller;
                if (s) {
                    s.elapsed += dt;
                    if (s.elapsed > s.duration) {
                        if (s.fling && s.duration < s.total) {
                            const edge = splineAt(s, s.duration).velocity;
                            edgeAbsorb(edge < 0 ? edgeLeft : edgeRight, Math.trunc(Math.abs(edge)));
                        }
                        scroller = null;
                        cards.contentX = s.to;
                        settleIndex(nextIndex);
                    } else if (s.fling) {
                        cards.contentX = splineAt(s, s.elapsed).position;
                    } else {
                        const t = s.elapsed / s.duration - 1;
                        cards.contentX = s.start + Math.round((t * t * t * t * t + 1) * (s.to - s.start));
                    }
                }
                edgeStep(edgeLeft, dt / 1000);
                edgeStep(edgeRight, dt / 1000);
                updateShift();
                if (!scroller && edgeLeft.state !== 2 && edgeRight.state !== 2) {
                    scrollFrames.stop();
                }
            }

            function padStart(now: real): void {
                const s = scroller;
                let dragging = false;
                if (s) {
                    dragging = Math.abs(s.to - cards.contentX) >= 16 / 3;
                    scroller = null;
                    scrollFrames.stop();
                }
                if (!dragging) {
                    dragging = edgeLeft.state !== 0 || edgeRight.state !== 0;
                }
                if (edgeLeft.state !== 0) {
                    edgePull(edgeLeft, 0);
                }
                if (edgeRight.state !== 0) {
                    edgePull(edgeRight, 0);
                }
                holdScroll();
                pad = {
                    samples: [],
                    p: 0,
                    motion: 0,
                    total: 0,
                    moved: now,
                    lift: now,
                    dragging: dragging,
                    caught: s,
                    stops: stopList()
                };
                padIdle.restart();
            }

            function padMove(move: real, now: real): void {
                const g = pad;
                g.moved = now;
                padIdle.restart();
                g.p += move;
                g.samples.push({ t: now, p: g.p });
                while (g.samples.length > 20 || (g.samples.length > 1 && now - g.samples[0].t > 100)) {
                    g.samples.shift();
                }
                if (!g.dragging) {
                    if (Math.abs(g.p - g.motion) > 8) {
                        g.dragging = true;
                        g.total += Math.abs(g.motion - g.p);
                        g.motion = g.p;
                    }
                    return;
                }
                let delta = g.motion - g.p;
                g.motion = g.p;
                g.total += Math.abs(delta);
                const size = cards.width;
                let consumed = 0;
                if (delta < 0 && edgeRight.distance !== 0) {
                    consumed = Math.round(size * edgePull(edgeRight, delta / size));
                } else if (delta > 0 && edgeLeft.distance !== 0) {
                    consumed = Math.round(-size * edgePull(edgeLeft, -delta / size));
                }
                delta -= consumed;
                if (delta !== 0) {
                    const min = lowStop(g.stops);
                    const max = g.stops[g.stops.length - 1];
                    const pulled = cards.contentX + delta;
                    cards.contentX = Math.max(min, Math.min(max, pulled));
                    if (pulled < min) {
                        edgePull(edgeLeft, -delta / size);
                        edgeRelease(edgeRight);
                    } else if (pulled > max) {
                        edgePull(edgeRight, delta / size);
                        edgeRelease(edgeLeft);
                    }
                }
                updateShift();
            }

            function lsq2(samples): real {
                const n = samples.length;
                if (n < 2) {
                    return 0;
                }
                const last = samples[n - 1];
                const first = samples[0];
                const linear = last.t > first.t ? (last.p - first.p) * 1000 / (last.t - first.t) : 0;
                if (n < 3) {
                    return linear;
                }
                let sx = 0;
                let sxx = 0;
                let sxxx = 0;
                let sxxxx = 0;
                let sy = 0;
                let sxy = 0;
                let sxxy = 0;
                for (const s of samples) {
                    const x = (s.t - last.t) / 1000;
                    sx += x;
                    sxx += x * x;
                    sxxx += x * x * x;
                    sxxxx += x * x * x * x;
                    sy += s.p;
                    sxy += x * s.p;
                    sxxy += x * x * s.p;
                }
                const vxx = sxx - sx * sx / n;
                const vxy = sxy - sx * sy / n;
                const vxx2 = sxxx - sx * sxx / n;
                const vx2y = sxxy - sxx * sy / n;
                const vx2x2 = sxxxx - sxx * sxx / n;
                const d = vxx * vx2x2 - vxx2 * vxx2;
                return Math.abs(d) > 1e-12 ? (vxy * vx2x2 - vx2y * vxx2) / d : linear;
            }

            function catchScroll(): bool {
                if (pad || !scroller || Math.abs(scroller.to - cards.contentX) < 16 / 3) {
                    return false;
                }
                padStart(Date.now());
                padIdle.stop();
                return true;
            }

            function padRelease(lift: real): void {
                padIdle.stop();
                padStop.stop();
                const g = pad;
                if (!g) {
                    return;
                }
                pad = null;
                const list = g.stops;
                if (!g.dragging) {
                    edgeRelease(edgeLeft);
                    edgeRelease(edgeRight);
                    if (g.caught) {
                        cards.contentX = g.caught.to;
                    }
                    settleIndex(g.caught ? nextIndex : page());
                    updateShift();
                    return;
                }
                const raw = lift - g.moved > 40 ? 0 : lsq2(g.samples);
                const velocity = Math.trunc(Math.max(-8000, Math.min(8000, raw)));
                const passedSlop = g.total > 16;
                const isFling = passedSlop && Math.abs(velocity) > 500;
                const velocityLeft = velocity > 0;
                const min = lowStop(list);
                const max = list[list.length - 1];
                const initial = cards.contentX;
                if ((initial >= max && (velocityLeft || !isFling)) || (initial <= min && (!velocityLeft || !isFling))) {
                    nextIndex = nearest(initial, list);
                    settleIndex(nextIndex);
                } else {
                    const s = fling(initial, -velocity, min, max);
                    nextIndex = nearest(s.to, list);
                    if (s.to > min && s.to < max) {
                        s.to = stopAt(nextIndex, list);
                        s.distance = s.to - s.start;
                        const extra = 270 - s.duration;
                        if (extra > 0) {
                            s.duration = s.total = extra;
                        }
                    }
                    scroller = s;
                    scrollFrames.start();
                }
                edgeRelease(edgeLeft);
                edgeRelease(edgeRight);
                updateShift();
            }

            FrameAnimation {
                id: scrollFrames
                onTriggered: scene.stepScroll(frameTime)
            }

            Timer {
                id: padStop
                interval: 60
                onTriggered: scene.padRelease(scene.pad ? scene.pad.lift : Date.now())
            }

            Timer {
                id: padIdle
                interval: 300
                onTriggered: scene.padRelease(Date.now())
            }

            Timer {
                id: later
                property var callback: null
                interval: 320
                onTriggered: if (callback) callback()
            }

            SequentialAnimation {
                id: exit
                readonly property int span: Math.max(1, Math.round((scene.launch ? 336 : 200) * M3.motionScale))
                readonly property var curve: scene.launch ? [0.3, 0, 0.1, 1, 1, 1] : M3.easingEmphasizedAccelerate
                ParallelAnimation {
                    NumberAnimation {
                        target: scene
                        property: "shown"
                        to: 0
                        duration: exit.span
                        easing.type: Easing.Bezier
                        easing.bezierCurve: exit.curve
                    }
                    NumberAnimation {
                        target: scene
                        property: "travel"
                        to: scene.launch ? 1 : 0
                        duration: exit.span
                        easing.type: Easing.Bezier
                        easing.bezierCurve: exit.curve
                    }
                }
                ScriptAction { script: effect.exited() }
            }

            SequentialAnimation {
                id: enter
                NumberAnimation {
                    target: scene
                    property: "travel"
                    to: 0
                    duration: Math.max(1, Math.round(350 * M3.motionScale))
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingEmphasizedDecelerate
                }
                ScriptAction { script: scene.launch = null }
            }

            Connections {
                target: effect
                function onBackRequested() {
                    scene.back();
                }
            }

            Keys.onEscapePressed: {
                if (menuCard) {
                    closeMenu();
                } else {
                    back();
                }
            }
            Keys.onLeftPressed: keyStep(-1)
            Keys.onRightPressed: keyStep(1)
            Keys.onReturnPressed: {
                finishScroll();
                const focused = focusedCard();
                if (keyFocus ? focusClear : atClear) {
                    dismissAll();
                } else if (focused) {
                    focused.open();
                } else if (cards.currentItem && !atClear) {
                    cards.currentItem.open();
                }
            }
            Keys.onDeletePressed: {
                finishScroll();
                const focused = focusedCard();
                if (focused) {
                    focused.dismiss();
                } else if (!atClear && !focusClear && cards.currentItem) {
                    cards.currentItem.dismiss();
                }
            }

            KWinComponents.DesktopBackground {
                id: wallpaper
                anchors.fill: parent
                activity: KWinComponents.Workspace.currentActivity
                desktop: KWinComponents.Workspace.currentDesktop
                outputName: scene.targetScreen.name
                visible: false
                layer.enabled: true
            }
            MultiEffect {
                anchors.fill: parent
                source: wallpaper
                blurEnabled: true
                blurMax: 64
                blur: scene.shown
                autoPaddingEnabled: false
            }
            Rectangle {
                anchors.fill: parent
                color: M3.dark ? "#000000" : "#ffffff"
                opacity: 0.5 * scene.shown
            }
            Item {
                anchors.fill: parent
                clip: true
                opacity: scene.launch ? Math.max(0, scene.travel * 2 - 1) : 1 - scene.shown
                visible: opacity > 0
                layer.enabled: opacity < 1

                Repeater {
                    model: KWinComponents.WindowFilterModel {
                        activity: KWinComponents.Workspace.currentActivity
                        desktop: KWinComponents.Workspace.currentDesktop
                        screenName: scene.targetScreen.name
                        windowModel: stack
                        minimizedWindows: false
                    }
                    delegate: KWinComponents.WindowThumbnail {
                        required property QtObject window
                        wId: window.internalId
                        x: window.x - scene.targetScreen.geometry.x
                        y: window.y - scene.targetScreen.geometry.y
                        width: window.width
                        height: window.height
                        z: window.stackingOrder
                        visible: !window.hidden && !window.desktopWindow && window !== scene.launch
                    }
                }
            }

            TapHandler {
                property bool caught: false
                onPressedChanged: {
                    if (pressed) {
                        caught = scene.catchScroll();
                    } else if (caught) {
                        scene.padRelease(Date.now());
                    }
                }
                onTapped: {
                    if (caught) {
                        return;
                    }
                    if (scene.menuCard) {
                        scene.closeMenu();
                    } else if (scene.splitFirst) {
                        scene.bounceHint();
                    } else {
                        scene.leave(null);
                    }
                }
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.NoButton
                onWheel: wheel => scene.wheel(wheel)
            }

            KWinComponents.WindowModel {
                id: stack
            }

            DelegateModel {
                id: visual
                model: KWinComponents.WindowFilterModel {
                    activity: KWinComponents.Workspace.currentActivity
                    windowModel: stack
                    minimizedWindows: true
                    windowType: ~KWinComponents.WindowFilterModel.Dock
                        & ~KWinComponents.WindowFilterModel.Desktop
                        & ~KWinComponents.WindowFilterModel.Notification
                        & ~KWinComponents.WindowFilterModel.CriticalNotification
                }
                groups: DelegateModelGroup {
                    id: shownGroup
                    name: "shown"
                    includeByDefault: true
                }
                filterOnGroup: "shown"
                items.onChanged: (removed, inserted) => {
                    for (let k = 0; k < inserted.length; ++k) {
                        for (let i = inserted[k].index; i < inserted[k].index + inserted[k].count; ++i) {
                            const entry = visual.items.get(i);
                            if (entry.inShown && entry.model.window && effect.unlisted(entry.model.window)) {
                                entry.inShown = false;
                            }
                        }
                    }
                }

                delegate: Item {
                    id: card

                    required property QtObject window
                    required property int index
                    readonly property string appName: card.window
                        ? AppNames.name(card.window.resourceName, card.window.resourceClass, card.window.desktopFileName, card.window.caption)
                        : ""
                    property bool closing: false
                    property bool menuOpen: false
                    property real lift: 0
                    property real shift: 0

                    readonly property bool launching: scene.launch !== null && scene.launch === card.window
                    readonly property real sharp: launching ? scene.launchSharp : 1

                    width: scene.cardWidthFor(card.window)
                    height: scene.cardHeight
                    z: launching ? 20 : (menuOpen ? 10 : (lift < 0 ? 1 : 0))
                    opacity: launching ? 1 : scene.launchRest
                    transform: Translate { x: card.shift }

                    function frameIn(target: Item): rect {
                        const f = card.window.frameGeometry;
                        const k = Math.min(width / Math.max(1, f.width), height / Math.max(1, f.height));
                        const w = f.width * k;
                        const h = f.height * k;
                        return body.mapToItem(target, (width - w) / 2, (height - h) / 2, w, h);
                    }

                    function dismiss(): void {
                        scene.dismissCard(card);
                    }

                    function open(): void {
                        if (scene.splitFirst) {
                            scene.finishSplit(card.window);
                            return;
                        }
                        scene.leave(card.window);
                    }

                    function flash(): void {
                        flashAnimation.restart();
                    }

                    function toggleMenu(): void {
                        scene.finishScroll();
                        if (menuOpen) {
                            scene.closeMenu();
                            return;
                        }
                        scene.closeMenu();
                        cards.currentIndex = card.DelegateModel.shownIndex;
                        menuOpen = true;
                        scene.menuCard = card;
                    }

                    readonly property var menuItems: {
                        const items = [
                            { icon: "kernora-app-info", text: i18nd("kernora-ui", "App info"), run: () => { Qt.openUrlExternally("kernora-settings:apps"); scene.leave(null); } },
                            { icon: "osd-sbs-left", text: i18nd("kernora-ui", "Split screen"), run: () => scene.startSplit(card.window, card.mapToItem(scene, 0, 0, card.width, card.height)) },
                            { icon: "pin", text: card.window.keepAbove ? i18nd("kernora-ui", "Unpin") : i18nd("kernora-ui", "Pin"), run: () => { card.window.keepAbove = !card.window.keepAbove; scene.closeMenu(); } }
                        ];
                        if (scene.isLarge(card.window)) {
                            items.push({ icon: "kernora-select-window", text: i18nd("kernora-ui", "Freeform"), run: () => scene.makeFreeform(card.window) });
                        }
                        items.push({ icon: "kernora-recents-screenshot", text: i18nd("kernora-ui", "Screenshot"), run: () => scene.screenshot(card) });
                        items.push({ icon: "kernora-recents-select", text: i18nd("kernora-ui", "Select"), run: () => scene.select(card) });
                        items.push({ icon: "window-close", text: i18nd("kernora-ui", "Close"), run: () => card.dismiss() });
                        return items;
                    }

                    Item {
                        id: body
                        y: card.lift
                        width: parent.width
                        height: parent.height

                        Ring {
                            border.color: M3.outline
                            lit: scene.borders && scene.keyFocus && !scene.focusClear && scene.focusWindow === card.window && !card.closing
                        }
                        Ring {
                            border.color: M3.primary
                            lit: scene.borders && cardHover.hovered && !drag.pressed && !scene.pad && !card.closing
                        }

                        Item {
                            id: picture
                            width: parent.width * card.sharp
                            height: parent.height * card.sharp
                            scale: 1 / card.sharp
                            transformOrigin: Item.TopLeft
                            layer.enabled: true
                            layer.effect: MultiEffect {
                                maskEnabled: true
                                maskSource: shape
                                maskThresholdMin: 0.5
                                maskSpreadAtMin: 1.0
                            }

                            Rectangle {
                                anchors.fill: parent
                                color: M3.surfaceContainer
                            }
                            KWinComponents.WindowThumbnail {
                                anchors.fill: parent
                                wId: card.window.internalId
                            }
                            Rectangle {
                                anchors.fill: parent
                                color: "#ffffff"
                                opacity: 0
                                SequentialAnimation on opacity {
                                    id: flashAnimation
                                    running: false
                                    NumberAnimation { to: 0.85; duration: 60 }
                                    NumberAnimation { to: 0; duration: 260 }
                                }
                            }
                        }
                        Rectangle {
                            id: shape
                            width: picture.width
                            height: picture.height
                            radius: card.launching ? scene.launchCorner * card.sharp / scene.launchKx : 28
                            visible: false
                            layer.enabled: true
                        }

                        Rectangle {
                            id: dismissButton
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 12
                            width: 24
                            height: 24
                            radius: 12
                            color: M3.primary
                            visible: cardHover.hovered && !card.closing && !card.menuOpen && !scene.splitFirst && !scene.leaving && !scene.launch
                            MIcon {
                                anchors.centerIn: parent
                                size: 16
                                source: "window-close"
                                color: M3.primaryContent
                            }
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -4
                                onClicked: card.dismiss()
                            }
                        }
                    }

                    HoverHandler {
                        id: cardHover
                    }
                    MouseArea {
                        id: drag
                        anchors.fill: parent
                        z: -1
                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                        preventStealing: dragging
                        property point press
                        property bool dragging: false
                        property bool moved: false
                        property bool caught: false

                        function point(mouse): point {
                            return mapToItem(scene, mouse.x, mouse.y);
                        }

                        onPressed: mouse => {
                            press = point(mouse);
                            dragging = false;
                            caught = scene.catchScroll();
                            moved = caught;
                        }
                        onPositionChanged: mouse => {
                            const at = point(mouse);
                            const dx = at.x - press.x;
                            const dy = at.y - press.y;
                            const slop = Qt.styleHints.startDragDistance;
                            if (!moved && Math.max(Math.abs(dx), Math.abs(dy)) > slop) {
                                moved = true;
                                if (pressedButtons & Qt.LeftButton && Math.abs(dy) > Math.abs(dx)
                                        && !card.menuOpen && !scene.splitFirst && !card.closing
                                        && !scene.scroller && !scene.pad) {
                                    dragging = true;
                                    scene.grabCard(card, at.y);
                                }
                            }
                            if (dragging) {
                                scene.dragCard(card, at.y);
                            }
                        }
                        onReleased: {
                            if (caught) {
                                caught = false;
                                scene.padRelease(Date.now());
                            }
                            if (dragging) {
                                dragging = false;
                                scene.releaseCard(card);
                            }
                        }
                        onCanceled: {
                            if (caught) {
                                caught = false;
                                scene.padRelease(Date.now());
                            }
                            if (dragging) {
                                dragging = false;
                                scene.releaseCard(card);
                            }
                        }
                        onClicked: mouse => {
                            if (moved) {
                                return;
                            }
                            if (mouse.button === Qt.MiddleButton) {
                                card.dismiss();
                            } else if (!card.menuOpen) {
                                card.open();
                            }
                        }
                    }

                    Item {
                        id: chipArea
                        x: 8
                        y: 8 + body.y
                        opacity: scene.launchRest
                        width: chip.width
                        height: chip.height + (card.menuOpen ? 2 + menuBox.height : 0)

                        Rectangle {
                            id: chip
                            readonly property real progress: card.menuOpen ? 1 : 0
                            property real morph: progress
                            Behavior on morph {
                                NumberAnimation { duration: Math.max(1, Math.round(300 * M3.motionScale)); easing.type: Easing.Bezier; easing.bezierCurve: M3.easingEmphasizedDecelerate }
                            }
                            readonly property real collapsedWidth: Math.min(156, 6 + chipRow.implicitWidth + 8 + 24 + 8)
                            width: Math.round(collapsedWidth + (216 - collapsedWidth) * morph)
                            height: Math.round(36 + 16 * morph)
                            radius: height / 2
                            color: M3.surfaceBright

                            Row {
                                id: chipRow
                                x: 6 + 4 * chip.morph
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 8
                                Kirigami.Icon {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Math.round(24 + 8 * chip.morph)
                                    height: width
                                    source: card.window.icon
                                }
                                MText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Math.min(implicitWidth, card.menuOpen ? 118 : 86)
                                    role: "titleSmall"
                                    color: M3.surfaceContent
                                    elide: Text.ElideRight
                                    text: card.appName
                                }
                            }
                            MIcon {
                                anchors.right: parent.right
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                size: 24
                                source: card.menuOpen ? "arrow-up" : "arrow-down"
                                color: M3.surfaceContent
                            }
                            MStateLayer {
                                radius: chip.radius
                                color: M3.surfaceContent
                                hovered: chipMouse.containsMouse
                                pressed: chipMouse.pressed
                                pressPoint: Qt.point(chipMouse.mouseX, chipMouse.mouseY)
                            }
                            MouseArea {
                                id: chipMouse
                                anchors.fill: parent
                                enabled: !scene.splitFirst
                                hoverEnabled: true
                                onClicked: card.toggleMenu()
                            }
                        }

                        Rectangle {
                            id: menuBox
                            y: chip.height + 2
                            width: 216
                            height: menuColumn.implicitHeight
                            radius: 26
                            color: M3.surfaceBright
                            visible: card.menuOpen || opacity > 0
                            opacity: card.menuOpen ? 1 : 0
                            scale: card.menuOpen ? 1 : 0.9
                            transformOrigin: Item.Top
                            clip: true
                            Behavior on opacity { NumberAnimation { duration: Math.max(1, Math.round(150 * M3.motionScale)) } }
                            Behavior on scale { NumberAnimation { duration: Math.max(1, Math.round(300 * M3.motionScale)); easing.type: Easing.Bezier; easing.bezierCurve: M3.easingEmphasizedDecelerate } }

                            Column {
                                id: menuColumn
                                width: parent.width
                                Repeater {
                                    model: card.menuOpen ? card.menuItems : []
                                    delegate: Item {
                                        id: option
                                        required property var modelData
                                        required property int index
                                        width: menuColumn.width
                                        height: 52

                                        MStateLayer {
                                            radius: 0
                                            topLeftRadius: option.index === 0 ? 26 : 0
                                            topRightRadius: option.index === 0 ? 26 : 0
                                            bottomLeftRadius: option.index === card.menuItems.length - 1 ? 26 : 0
                                            bottomRightRadius: option.index === card.menuItems.length - 1 ? 26 : 0
                                            color: M3.surfaceContent
                                            hovered: optionMouse.containsMouse
                                            pressed: optionMouse.pressed
                                            pressPoint: Qt.point(optionMouse.mouseX, optionMouse.mouseY)
                                        }
                                        MIcon {
                                            id: optionIcon
                                            x: 16
                                            anchors.verticalCenter: parent.verticalCenter
                                            size: 20
                                            source: option.modelData.icon
                                            color: M3.surfaceContent
                                        }
                                        MText {
                                            anchors.left: optionIcon.right
                                            anchors.leftMargin: 18
                                            anchors.right: parent.right
                                            anchors.rightMargin: 16
                                            anchors.verticalCenter: parent.verticalCenter
                                            role: "bodyLarge"
                                            color: M3.surfaceContent
                                            elide: Text.ElideRight
                                            text: option.modelData.text
                                        }
                                        MouseArea {
                                            id: optionMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            onClicked: option.modelData.run()
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            ListView {
                id: cards
                x: 0
                y: scene.cardTop
                width: parent.width
                height: scene.cardHeight
                orientation: ListView.Horizontal
                spacing: 16
                opacity: scene.launch ? 1 : scene.shown
                scale: (scene.launch ? 1 : 0.92 + 0.08 * scene.shown) * scene.dismissScale
                highlightRangeMode: rangeHeld || scrollHeld || scene.atClear || gapClose.running ? ListView.NoHighlightRange : ListView.StrictlyEnforceRange
                readonly property real currentWidth: currentItem ? currentItem.width : scene.cardWidth
                preferredHighlightBegin: (width - currentWidth) / 2
                preferredHighlightEnd: (width + currentWidth) / 2
                highlightMoveDuration: Math.max(1, Math.round(300 * M3.motionScale))
                boundsBehavior: Flickable.StopAtBounds
                keyNavigationEnabled: false
                cacheBuffer: 2000
                displayMarginBeginning: width
                displayMarginEnd: width
                interactive: false
                transform: [
                    Translate { x: scene.overShift },
                    Scale {
                        xScale: scene.launchKx
                        yScale: scene.launchKy
                    },
                    Translate {
                        x: scene.launch ? scene.launchX - cards.x - (scene.launchFrom.x - cards.x) * scene.launchKx : 0
                        y: scene.launch ? scene.launchY - cards.y - (scene.launchFrom.y - cards.y) * scene.launchKy : 0
                    }
                ]

                property int seenCount: 0
                property real seenX: 0
                property bool rangeHeld: false
                property bool scrollHeld: false
                property bool snapping: false
                property real headerShift: 0

                function holdRange(): void {
                    rangeHeld = true;
                    rangeRelease.restart();
                }

                Timer {
                    id: rangeRelease
                    interval: 2000
                    onTriggered: cards.rangeHeld = false
                }

                onContentXChanged: {
                    if (count === seenCount) {
                        seenX = contentX;
                    }
                }
                onCountChanged: {
                    if (snapping) {
                        seenCount = count;
                        if (count === 0) {
                            scene.atClear = false;
                        }
                        return;
                    }
                    if (scene.scroller || scene.pad) {
                        scene.freezeScroll();
                        scene.resetEdges();
                        scrollHeld = false;
                    }
                    const removed = count < seenCount;
                    const from = seenX;
                    seenCount = count;
                    if (removed || count === 0) {
                        scene.atClear = false;
                    }
                    if (removed && count > 0 && !scene.leaving) {
                        closeGap(from);
                    }
                    seenX = contentX;
                }

                function closeGap(from: real): void {
                    const index = Math.max(0, Math.min(currentIndex, count - 1));
                    const item = itemAtIndex(index);
                    if (!item) {
                        return;
                    }
                    let left = 0;
                    for (let i = 0; i < index; ++i) {
                        const before = itemAtIndex(i);
                        left += (before ? before.width : scene.cardWidth) + spacing;
                    }
                    const to = left - (width - item.width) / 2;
                    gapClose.stop();
                    contentX = from;
                    gapHold.from = from;
                    gapHold.to = from;
                    gapScroll.from = from;
                    gapScroll.to = to;
                    gapClose.start();
                    rangeHeld = false;
                }

                SequentialAnimation {
                    id: gapClose
                    NumberAnimation {
                        id: gapHold
                        target: cards
                        property: "contentX"
                        duration: scene.ms(67)
                    }
                    NumberAnimation {
                        id: gapScroll
                        target: cards
                        property: "contentX"
                        duration: scene.ms(500)
                        easing.type: Easing.BezierSpline
                        easing.bezierCurve: [0.05, 0, 0.133333, 0.06, 0.166666, 0.4, 0.208333, 0.82, 0.25, 1, 1, 1]
                    }
                }

                removeDisplaced: Transition {
                    enabled: !cards.snapping
                    SequentialAnimation {
                        PauseAnimation { duration: scene.ms(67) }
                        NumberAnimation {
                            property: "x"
                            duration: scene.ms(500)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: [0.05, 0, 0.133333, 0.06, 0.166666, 0.4, 0.208333, 0.82, 0.25, 1, 1, 1]
                        }
                    }
                }

                header: Item {
                    id: head
                    width: cards.width / 2 + scene.clearWidth + cards.spacing
                    height: cards.height
                    visible: cards.count > 0 && !scene.splitFirst
                    opacity: scene.launchRest
                    readonly property real side: (cards.width - scene.cardWidth) / 2
                    readonly property real away: cards.contentX - (x + width - cards.spacing - scene.clearWidth - side)
                    readonly property real alpha: Math.min(Math.max((cards.spacing - away) / cards.spacing, 0), 1)
                    transform: Translate { x: cards.headerShift + Math.min(Math.max(head.away, 0), scene.clearWidth) - head.side / 2 }

                    Rectangle {
                        id: clearAll
                        x: head.width - cards.spacing - width
                        anchors.verticalCenter: parent.verticalCenter
                        width: scene.clearWidth
                        height: 48
                        radius: 24
                        color: scene.pill
                        opacity: head.alpha

                        Ring {
                            stroke: 5
                            corner: 24
                            border.color: M3.outline
                            lit: scene.borders && scene.keyFocus && scene.focusClear
                        }
                        MText {
                            anchors.centerIn: parent
                            role: "labelLargeEmphasized"
                            color: M3.surfaceContent
                            text: i18nd("kernora-ui", "Clear all")
                        }
                        MStateLayer {
                            radius: parent.radius
                            color: M3.surfaceContent
                            hovered: clearMouse.containsMouse
                            pressed: clearMouse.pressed
                            pressPoint: Qt.point(clearMouse.mouseX, clearMouse.mouseY)
                        }
                        MouseArea {
                            id: clearMouse
                            anchors.fill: parent
                            enabled: clearAll.opacity >= 1
                            hoverEnabled: true
                            property bool caught: false
                            onPressed: caught = scene.catchScroll()
                            onReleased: if (caught) scene.padRelease(Date.now())
                            onCanceled: if (caught) scene.padRelease(Date.now())
                            onClicked: if (!caught) scene.dismissAll()
                        }
                    }
                }
                footer: Item {
                    width: Math.max(0, (cards.width - scene.cardWidth) / 2)
                    height: cards.height
                }
            }

            MText {
                anchors.centerIn: parent
                visible: cards.count === 0 && !scene.splitFirst
                role: "titleMedium"
                color: M3.surfaceContent
                opacity: scene.shown
                text: i18nd("kernora-ui", "No recent items")
            }

            MText {
                id: clearMeasure
                visible: false
                role: "labelLargeEmphasized"
                text: i18nd("kernora-ui", "Clear all")
            }

            Row {
                id: actions
                anchors.horizontalCenter: parent.horizontalCenter
                y: cards.y + cards.height + 24
                spacing: 16
                visible: cards.count > 0 && !scene.splitFirst
                opacity: scene.shown * (1 - scene.clearAlpha)

                Repeater {
                    model: [
                        { icon: "kernora-recents-screenshot", text: i18nd("kernora-ui", "Screenshot"), run: () => { scene.finishScroll(); if (!scene.atClear && cards.currentItem) scene.screenshot(cards.currentItem); } },
                        { icon: "kernora-recents-select", text: i18nd("kernora-ui", "Select"), run: () => { scene.finishScroll(); if (!scene.atClear && cards.currentItem) scene.select(cards.currentItem); } }
                    ]
                    delegate: Rectangle {
                        id: action
                        required property var modelData
                        width: actionRow.implicitWidth + 32
                        height: 48
                        radius: 24
                        color: scene.pill

                        Row {
                            id: actionRow
                            anchors.centerIn: parent
                            spacing: 8
                            MIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                size: 20
                                source: action.modelData.icon
                                color: M3.surfaceContent
                            }
                            MText {
                                anchors.verticalCenter: parent.verticalCenter
                                role: "labelLargeEmphasized"
                                color: M3.surfaceContent
                                text: action.modelData.text
                            }
                        }
                        MStateLayer {
                            radius: action.radius
                            color: M3.surfaceContent
                            hovered: actionMouse.containsMouse
                            pressed: actionMouse.pressed
                            pressPoint: Qt.point(actionMouse.mouseX, actionMouse.mouseY)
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

            ParallelAnimation {
                id: splitEnter
                NumberAnimation { target: staged; property: "travel"; from: 0; to: 1; duration: scene.ms(417) }
                NumberAnimation { target: staged; property: "fade"; from: 0; to: 1; duration: scene.ms(133) }
                SequentialAnimation {
                    PropertyAction { target: staged; property: "iconAlpha"; value: 0 }
                    PauseAnimation { duration: scene.ms(167) }
                    NumberAnimation { target: staged; property: "iconAlpha"; to: 1; duration: scene.ms(83) }
                }
                SequentialAnimation {
                    PropertyAction { target: hint; property: "alpha"; value: 0 }
                    PauseAnimation { duration: scene.ms(167) }
                    NumberAnimation { target: hint; property: "alpha"; to: 1; duration: scene.ms(83) }
                }
                SequentialAnimation {
                    PropertyAction { target: hint; property: "textAlpha"; value: 0 }
                    PauseAnimation { duration: scene.ms(217) }
                    NumberAnimation { target: hint; property: "textAlpha"; to: 1; duration: scene.ms(83) }
                }
                SequentialAnimation {
                    PropertyAction { target: hint; property: "unfold"; value: 0.1 }
                    PauseAnimation { duration: scene.ms(167) }
                    NumberAnimation {
                        target: hint
                        property: "unfold"
                        to: 1
                        duration: scene.ms(333)
                        easing.type: Easing.Bezier
                        easing.bezierCurve: M3.easingEmphasizedDecelerate
                    }
                }
            }

            NumberAnimation {
                id: splitAway
                target: staged
                property: "away"
                to: 1
                duration: scene.ms(200)
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingEmphasizedAccelerate
            }

            Item {
                id: staged

                property rect from: Qt.rect(0, 0, 0, 0)
                property real travel: 0
                property real fade: 0
                property real iconAlpha: 0
                property real away: 0
                readonly property real inset: 16
                readonly property real strip: 72
                readonly property rect to: Qt.rect(scene.width - strip, inset,
                                                   Math.round(scene.width / 2 * (scene.height - 2 * inset) / Math.max(1, scene.height)),
                                                   scene.height - 2 * inset)
                readonly property real eased: 1 - Math.pow(1 - travel, 4)
                readonly property real centreX: from.x + from.width / 2 + (to.x + to.width / 2 - from.x - from.width / 2) * eased
                readonly property real centreY: from.y + from.height / 2 + (to.y + to.height / 2 - from.y - from.height / 2) * eased
                readonly property real onScreen: Math.min(scene.width, x + width) - x

                z: 5
                visible: !!scene.splitFirst
                width: from.width + (to.width - from.width) * eased
                height: from.height + (to.height - from.height) * eased
                x: centreX - width / 2 + away * strip
                y: centreY - height / 2
                opacity: scene.leaving ? scene.shown : 1

                Rectangle {
                    anchors.fill: parent
                    radius: 28
                    color: M3.surfaceContainer
                    opacity: staged.fade
                }
                Item {
                    anchors.fill: parent
                    opacity: 1 - staged.fade
                    visible: opacity > 0
                    layer.enabled: visible
                    layer.effect: MultiEffect {
                        maskEnabled: true
                        maskSource: stagedShape
                        maskThresholdMin: 0.5
                        maskSpreadAtMin: 1.0
                    }
                    KWinComponents.WindowThumbnail {
                        anchors.fill: parent
                        wId: scene.splitFirst ? scene.splitFirst.internalId : ""
                    }
                }
                Rectangle {
                    id: stagedShape
                    anchors.fill: parent
                    radius: 28
                    visible: false
                    layer.enabled: true
                }
                Kirigami.Icon {
                    x: Math.round(staged.onScreen / 2 - width / 2)
                    y: Math.round(staged.height / 2 - height / 2)
                    width: 44
                    height: 44
                    source: scene.splitFirst ? scene.splitFirst.icon : ""
                    opacity: staged.iconAlpha
                }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.AllButtons
                    onClicked: scene.openStaged()
                }
            }

            MSpring {
                id: hintBounce
                dampingRatio: 0.5
                response: 2 * Math.PI / Math.sqrt(200)
            }

            SequentialAnimation {
                id: boing
                NumberAnimation {
                    target: hintBounce
                    property: "value"
                    from: 0
                    to: -20
                    duration: scene.ms(250)
                    easing.type: Easing.Bezier
                    easing.bezierCurve: M3.easingStandard
                }
                ScriptAction { script: hintBounce.animateTo(0, 0) }
            }

            Kirigami.ShadowedRectangle {
                id: hint

                property real alpha: 0
                property real textAlpha: 0
                property real unfold: 0.1

                z: 5
                visible: !!scene.splitFirst
                anchors.horizontalCenter: parent.horizontalCenter
                y: Math.round(cards.y + cards.height + 24 + (48 - height) / 2)
                width: hintRow.implicitWidth + 48
                height: hintRow.implicitHeight + 24
                radius: 22
                color: M3.accent1_100
                shadow.size: 2
                shadow.yOffset: 1
                shadow.color: Qt.rgba(0, 0, 0, 0.2)
                opacity: alpha * (scene.leaving ? scene.shown : 1)
                transform: [
                    Scale {
                        origin.y: hint.height
                        yScale: hint.unfold
                    },
                    Translate {
                        y: hintBounce.value
                    }
                ]

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.AllButtons
                }

                Row {
                    id: hintRow
                    anchors.centerIn: parent
                    spacing: 8
                    opacity: hint.textAlpha

                    MText {
                        anchors.verticalCenter: parent.verticalCenter
                        role: "bodyMedium"
                        color: M3.accent1_800
                        text: i18nd("kernora-ui", "Choose another app to use split screen")
                    }
                    MText {
                        anchors.verticalCenter: parent.verticalCenter
                        role: "bodyMedium"
                        font: Qt.font({ family: M3.bodyMedium.family, pixelSize: M3.bodyMedium.pixelSize, weight: Font.Bold })
                        color: M3.accent1_800
                        text: i18nd("kernora-ui", "Cancel")

                        MouseArea {
                            anchors.centerIn: parent
                            width: Math.max(48, parent.width + 16)
                            height: 48
                            cursorShape: Qt.PointingHandCursor
                            onClicked: scene.cancelSplit()
                        }
                    }
                }
            }
        }
    }

    KWinComponents.ShortcutHandler {
        name: "Kernora Recents Split"
        text: i18nd("kernora-ui", "Split screen with another app")
        sequence: ""
        onActivated: effect.splitWith(KWinComponents.Workspace.activeWindow)
    }

    KWinComponents.ShortcutHandler {
        name: "Kernora Recents"
        text: i18nd("kernora-ui", "Recents")
        sequence: "Meta+W"
        onActivated: effect.toggle()
    }
}
