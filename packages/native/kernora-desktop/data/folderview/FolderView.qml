/*
    SPDX-FileCopyrightText: 2014-2015 Eike Hein <hein@kde.org>
    SPDX-FileCopyrightText: 2023 Harald Sitter <sitter@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick 2.15
import QtQuick.Layouts 1.15
import QtQml 2.15

import org.kde.plasma.plasmoid 2.0
import org.kde.kirigami 2.20 as Kirigami
import org.kde.plasma.components 3.0 as PlasmaComponents
import org.kde.kquickcontrolsaddons 2.0

import org.kde.private.desktopcontainment.folder as Folder
import org.kde.plasma.private.containmentlayoutmanager as ContainmentLayoutManager
import org.kde.plasma.plasma5support as P5Support
import org.kde.plasma.workspace.dbus as DBus
import QtQuick.Window
import org.kernora.bartint
import org.kernora.m3
import org.kernora.ui as UI
import org.kernora.system as KernoraSystem
import "code/FolderTools.js" as FolderTools
import "HomeGrid.js" as HomeGrid
import "picker" as Picker

FocusScope {
    id: main

    signal pressed()

    property QtObject model: dir
    property Item rubberBand: null

    KernoraSystem.ConfigEntry {
        id: iconShape
        file: "kernorarc"
        group: "Icons"
        key: "shape"
        defaultValue: "circle"
    }

    UI.LaunchHint {
        id: launchHint
    }

    UI.NotificationDots {
        id: homeDots
    }

    property Item launchedIcon: null

    function prepareLaunch(url: var, icon: Item): void {
        if (!KernoraSystem.AppGroups.group(String(url)).file) {
            launchHint.prepare("", url, icon);
            if (launchHint.appId("", url).length > 0 && icon && icon.visible && M3.motionScale > 0) {
                main.launchedIcon = icon;
                launchDotTimer.restart();
            }
        }
    }

    Timer {
        id: launchDotTimer
        interval: Math.max(1, Math.round(500 * M3.motionScale))
        onTriggered: main.launchedIcon = null
    }

    property alias view: gridView
    property alias isRootView: gridView.isRootView
    property alias currentIndex: gridView.currentIndex
    property alias url: dir.url
    property alias status: dir.status
    property alias perStripe: positioner.perStripe
    property QtObject positionerApplet: null
    property alias errorString: dir.errorString
    property alias dragging: dir.dragging
    property alias dragInProgressAnywhere: dir.dragInProgressAnywhere
    property alias locked: dir.locked
    property alias sortMode: dir.sortMode
    property alias filterMode: dir.filterMode
    property alias filterPattern: dir.filterPattern
    property alias filterMimeTypes: dir.filterMimeTypes
    property alias showHiddenFiles: dir.showHiddenFiles
    property alias flow: gridView.flow
    property alias layoutDirection: gridView.layoutDirection
    property alias cellWidth: gridView.cellWidth
    property alias cellHeight: gridView.cellHeight
    property alias overflowing: gridView.overflowing
    property alias scrollLeft: gridView.scrollLeft
    property alias scrollRight: gridView.scrollRight
    property alias scrollUp: gridView.scrollUp
    property alias scrollDown: gridView.scrollDown
    property alias hoveredItem: gridView.hoveredItem
    property var history: []
    property var lastPosition: null
    property bool goingBack: false
    property Item backButton: null
    property var dialog: null
    property Item editor: null

    property int previouslySelectedItemIndex: -1

    readonly property bool homeView: root.isContainment && main.isRootView
    property bool homeHeld: false
    readonly property bool holdsIcons: main.homeView && !Plasmoid.containment.corona.editMode
    property Item liftedItem: null
    property bool iconHeld: false
    property bool iconSwallowClick: false
    property bool iconDragging: false

    onDraggingChanged: {
        if (!main.dragging && main.iconDragging) {
            main.iconDragging = false;
            dir.clearSelection();
            spring.finish();
            main.stopGroupHover();
            groupFolder.endExternal();
            dropFolder.endExternal();
        }
    }
    onHoldsIconsChanged: {
        if (!main.holdsIcons) {
            main.settleIcon(false);
            iconMenu.closeNow();
        }
    }
    property real homeScale: homeOptions.item && homeOptions.item.away ? 0.97 : 1

    Behavior on homeScale {
        NumberAnimation {
            duration: Math.max(1, Math.round(350 * (Kirigami.Units.longDuration > 1 ? Kirigami.Units.longDuration / 200 : 0)))
            easing.type: Easing.Bezier
            easing.bezierCurve: [0.215, 0.61, 0.355, 1, 1, 1]
        }
    }

    function homeArea(): rect {
        const screen = Plasmoid.containment.screenGeometry;
        const rect = root.availableScreenRect;
        return Qt.rect(screen.x + rect.x, screen.y + rect.y, rect.width, rect.height);
    }

    function canHoldForOptions(x: real, y: real): bool {
        return main.homeView && homeOptions.item !== null && !homeOptions.item.visible
            && !Plasmoid.containment.corona.editMode && !main.rubberBand && !(editor && editor.targetItem)
            && x >= 8 && y >= 8 && x <= listener.width - 8 && y <= listener.height - 8;
    }

    function showHomeOptions(x: real, y: real): void {
        if (!canHoldForOptions(x, y)) {
            return;
        }
        main.homeHeld = true;
        listener.clearPressState();
        const point = listener.mapToItem(root, x, y);
        const rect = root.availableScreenRect;
        homeOptions.item.area = main.homeArea();
        homeOptions.item.openAt(Qt.point(point.x - rect.x, point.y - rect.y));
    }

    Binding {
        target: main.homeView ? root.appletsLayout : null
        property: "editModeCondition"
        value: Plasmoid.immutable ? ContainmentLayoutManager.AppletsLayout.Locked
            : ContainmentLayoutManager.AppletsLayout.Manual
        when: target !== null
    }

    Binding {
        target: main.homeView ? root.appletsLayout : null
        property: "scale"
        value: main.homeScale * spring.pageScale * Math.min(groupFolder.workspaceScale, dropFolder.workspaceScale) * (0.88 + 0.12 * main.loginReveal)
        when: target !== null
    }

    Binding {
        target: main.homeView ? root.appletsLayout : null
        property: "opacity"
        value: main.loginReveal
        when: target !== null
    }

    property real loginReveal: 1
    property bool loginPending: false

    function splashState(): void {
        if (splashWatch.registered && loginWindow.running) {
            main.loginPending = true;
            loginEnter.stop();
            main.loginReveal = 0;
            loginFallback.restart();
        } else if (!splashWatch.registered && main.loginPending) {
            main.loginPending = false;
            loginFallback.stop();
            loginEnter.restart();
        }
    }

    DBus.DBusServiceWatcher {
        id: splashWatch
        busType: DBus.BusType.Session
        watchedService: "org.kde.KSplash"
        onRegisteredChanged: main.splashState()
        Component.onCompleted: main.splashState()
    }

    Timer {
        id: loginWindow
        interval: 20000
        running: true
    }

    Timer {
        id: loginFallback
        interval: 30000
        onTriggered: {
            main.loginPending = false;
            loginEnter.restart();
        }
    }

    SequentialAnimation {
        id: loginEnter
        PauseAnimation {
            duration: 25
        }
        NumberAnimation {
            target: main
            property: "loginReveal"
            to: 1
            duration: Math.max(1, Math.round(633 * (Kirigami.Units.longDuration > 1 ? Kirigami.Units.longDuration / 200 : 0)))
            easing.type: Easing.Bezier
            easing.bezierCurve: [0, 0, 0.2, 1, 1, 1]
        }
    }

    Translate {
        id: springShift
        y: spring.pageShift
    }

    property Item springItem: null
    property int springRow: -1
    property bool springHidden: false
    property var springRemoval: null
    property var uninstalling: null
    property var groupDrag: null
    property var groupDragged: null
    property var groupMenu: null
    property GroupFolder activeFolder: groupFolder
    readonly property GroupFolder receiver: main.groupDrag && main.activeFolder === dropFolder ? groupFolder : dropFolder
    property Item hoverGroup: null
    property bool springGroup: false
    property var pendingPlaces: []

    Binding {
        target: main.springItem
        property: "opacity"
        value: 0
        when: main.springItem !== null && (spring.holding || main.springHidden)
    }

    Timer {
        id: springReveal
        interval: 5000
        onTriggered: main.springHidden = false
    }

    Connections {
        target: dir
        function onRowsRemoved() {
            main.springHidden = false;
        }
    }

    function springBegin(item: Item, x: real, y: real): void {
        if (!main.homeView || !item || !item.iconArea || !root.appletsLayout) {
            return;
        }
        const url = String(item.itemUrl);
        const entry = main.heldEntry && main.heldEntry.url === url ? main.heldEntry : null;
        const info = entry ? entry.info : null;
        const app = info ? Boolean(info.app || info.group) : url.endsWith(".desktop");
        const removal = info && info.app && info.uninstall ? info.uninstall : null;
        const icon = item.iconArea;
        const press = listener.mapToItem(spring, x, y);
        const spot = icon.parent.mapToItem(item, icon.x, icon.y);
        const mapped = icon.mapToItem(spring, 0, 0, icon.width, icon.height);
        const iconRect = url.endsWith(".desktop")
            ? Qt.rect(press.x + Math.floor(item.x + spot.x) - x, press.y + Math.floor(item.y + spot.y) - y, icon.width, icon.height)
            : Qt.rect(mapped.x + (mapped.width - icon.width) / 2, mapped.y + (mapped.height - icon.height) / 2,
                      icon.width, icon.height);
        root.appletsLayout.transform = [springShift];
        main.springItem = item;
        main.springGroup = item.groupItem;
        main.springHidden = false;
        main.springRow = positioner.map(item.index);
        main.springRemoval = removal;
        spring.begin(url,
                     app ? i18ndc("kernora-ui", "drop target that takes a widget off the home screen", "Remove") : i18nd("kernora-ui", "Move to trash"),
                     app ? "window-close" : "user-trash",
                     app ? i18nd("kernora-ui", "Item removed.") : i18nd("kernora-ui", "Item moved to trash."),
                     icon.source, iconRect, press, removal !== null);
        if (item.groupItem) {
            icon.grabToImage(result => {
                if (spring.url === url) {
                    spring.iconSource = result.image;
                }
            });
        }
    }

    function groupDragStart(folder: GroupFolder, drag: var): void {
        if (!main.homeView || !root.appletsLayout) {
            return;
        }
        main.activeFolder = folder;
        main.groupDrag = drag;
        main.groupDragged = drag;
        const press = folder.mapToItem(spring, drag.press.x, drag.press.y);
        const rect = folder.mapToItem(spring, drag.icon.x, drag.icon.y, drag.icon.width, drag.icon.height);
        root.appletsLayout.transform = [springShift];
        main.springItem = null;
        main.springGroup = false;
        main.springRow = -1;
        main.springHidden = false;
        main.springRemoval = null;
        spring.begin(drag.url,
                     i18ndc("kernora-ui", "drop target that takes a widget off the home screen", "Remove"),
                     "window-close", i18nd("kernora-ui", "Item removed."),
                     drag.image, rect, press, false);
        main.requestEntry(drag.url);
    }

    function groupDragEnd(): void {
        if (!main.groupDrag) {
            return;
        }
        if (spring.flying) {
            main.activeFolder.dragTaken = true;
        }
        main.groupDrag = null;
        spring.finish();
        groupCreate.cancel();
        main.stopGroupHover();
        groupFolder.endExternal();
        dropFolder.endExternal();
    }

    function stopGroupHover(): void {
        groupOpen.stop();
        main.hoverGroup = null;
    }

    function hoverOpens(item: Item): bool {
        if (!item || main.receiver.shown || !item.groupItem) {
            return false;
        }
        return main.groupDrag !== null || (main.springItem !== null && !main.springGroup);
    }

    function openHoveredGroup(): void {
        const item = main.hoverGroup;
        main.hoverGroup = null;
        if (!spring.armed || !item || groupCreate.target !== item || !main.hoverOpens(item)) {
            return;
        }
        const drag = main.groupDrag;
        const skip = drag && KernoraSystem.AppGroups.group(String(item.itemUrl || "")).file === drag.file ? String(drag.app) : "";
        const lift = Qt.point(spring.grab.x + spring.iconSize.width / 2, spring.grab.y + spring.iconSize.height / 2);
        groupCreate.cancel();
        spring.mark(null);
        main.receiver.openExternal(item, skip, lift, spring.iconSource);
    }

    function dropIntoGroup(drop: var): bool {
        const drag = main.groupDrag;
        const ids = () => (KernoraSystem.AppGroups.group(drop.file).apps || []).map(app => String(app.id));
        const before = ids();
        let added = [];
        if (drag && drag.file === drop.file) {
            added = [String(drag.app)];
        } else if (drag) {
            const home = positioner.indexForUrl(drag.group);
            const result = KernoraSystem.AppGroups.pull(drag.file, drag.app, drop.file);
            if (!result.file) {
                return false;
            }
            main.activeFolder.dragTaken = true;
            main.placeLast(result, home);
        } else {
            if (!KernoraSystem.AppGroups.drop(drop.file, drop.urls)) {
                return false;
            }
            main.springHidden = true;
            springReveal.restart();
        }
        const after = ids();
        if (added.length === 0) {
            added = after.filter(id => !before.includes(id));
        }
        const order = after.filter(id => !added.includes(id));
        order.splice(Math.max(0, Math.min(order.length, drop.rank)), 0, ...added);
        KernoraSystem.AppGroups.reorder(drop.file, order);
        return true;
    }

    function groupCell(x: real, y: real): var {
        if (!spring.armed || !root.appletsLayout || gridView.effectiveLayoutDirection === Qt.RightToLeft) {
            return null;
        }
        const cursor = main.mapToItem(spring, x, y);
        const centre = spring.mapToItem(gridView.contentItem, cursor.x + spring.grab.x + spring.iconSize.width / 2,
                                        cursor.y + spring.grab.y + spring.iconSize.height / 2);
        const rows = gridView.flow === GridView.FlowLeftToRight;
        const perStripe = Math.floor(rows ? gridView.width / gridView.cellWidth : gridView.height / gridView.cellHeight);
        const col = Math.floor(centre.x / gridView.cellWidth);
        const row = Math.floor(centre.y / gridView.cellHeight);
        if (col < 0 || row < 0 || (rows ? col : row) >= perStripe
                || (col + 1) * gridView.cellWidth > gridView.width + 0.5
                || (row + 1) * gridView.cellHeight > gridView.height + 0.5) {
            return null;
        }
        const origin = gridView.contentItem.mapToItem(root.appletsLayout, col * gridView.cellWidth, row * gridView.cellHeight);
        const corner = gridView.contentItem.mapToItem(root.appletsLayout, (col + 1) * gridView.cellWidth, (row + 1) * gridView.cellHeight);
        return {
            index: (rows ? row : col) * perStripe + (rows ? col : row),
            rect: Qt.rect(origin.x, origin.y, corner.x - origin.x, corner.y - origin.y)
        };
    }

    function groupDropAt(pos): void {
        const drag = main.groupDrag;
        const item = spring.armed ? groupCreate.target : null;
        const home = positioner.indexForUrl(drag.group);
        if (item) {
            const targetUrl = String(item.itemUrl || "");
            const from = main.springImage(pos.x, pos.y);
            const own = KernoraSystem.AppGroups.group(targetUrl);
            if (own.file === drag.file) {
                groupCreate.land(item, spring.iconSource, from, false, Math.max(2, (own.apps || []).length));
                return;
            }
            const fresh = !main.isGroup(item);
            const result = KernoraSystem.AppGroups.pull(drag.file, drag.app, targetUrl);
            if (!result.file) {
                groupCreate.cancel();
                return;
            }
            main.activeFolder.dragTaken = true;
            groupCreate.land(item, spring.iconSource, from, fresh,
                             Math.max(2, (KernoraSystem.AppGroups.group(targetUrl).apps || []).length));
            main.placeLast(result, home);
            return;
        }
        groupCreate.cancel();
        const cell = main.groupCell(pos.x, pos.y);
        const result = KernoraSystem.AppGroups.pull(drag.file, drag.app, "");
        if (!result.file) {
            return;
        }
        main.activeFolder.dragTaken = true;
        if (cell) {
            main.place(String(result.file), cell.index, false);
        }
        main.placeLast(result, home);
    }

    function placeLast(result: var, home: int): void {
        if (result.last && home >= 0) {
            main.place(String(result.last), home, true);
        }
    }

    function place(path: string, index: int, wait: bool): void {
        if (index < 0 || path.length === 0) {
            return;
        }
        const name = path.substring(path.lastIndexOf("/") + 1);
        main.pendingPlaces = main.pendingPlaces.concat([{
            urls: ["desktop:/" + name, "file://" + path],
            to: index,
            wait: wait,
            until: Date.now() + 5000
        }]);
        Qt.callLater(main.applyPlaces);
    }

    function applyPlaces(): void {
        const now = Date.now();
        const keep = [];
        const moves = [];
        for (const place of main.pendingPlaces) {
            if (place.until < now) {
                continue;
            }
            let from = -1;
            for (const url of place.urls) {
                from = from >= 0 ? from : positioner.indexForUrl(url);
            }
            if (from < 0 || (place.wait && from !== place.to && !positioner.isBlank(place.to))) {
                keep.push(place);
                continue;
            }
            if (from !== place.to) {
                moves.push(from, place.to);
            }
        }
        main.pendingPlaces = keep;
        if (moves.length > 0) {
            positioner.move(moves);
            iconLayout.remember();
            gridView.forceLayout();
        }
    }

    Timer {
        interval: 100
        repeat: true
        running: main.pendingPlaces.length > 0
        onTriggered: main.applyPlaces()
    }

    function discardGrouped(drag: var, message: string): void {
        const home = positioner.indexForUrl(drag.group);
        const result = KernoraSystem.AppGroups.discard(drag.file, drag.app);
        if (!result.trash) {
            return;
        }
        main.placeLast(result, home);
        if (message.length > 0) {
            homeSnackbar.show(message, i18nd("kernora-ui", "Undo"),
                              () => KernoraSystem.AppGroups.restore(drag.file, drag.app, String(result.trash), Number(result.index)));
        }
    }

    function openGroupMenu(): void {
        const app = main.groupMenu;
        main.groupMenu = null;
        const info = main.heldEntry && main.heldEntry.url === app.url ? main.heldEntry.info : null;
        if (!info || !info.app) {
            return;
        }
        const system = [];
        const deep = [];
        const launcher = LauncherState.launcher;
        const tasks = launcher ? launcher.taskManager() : null;
        const id = String(info.id || "");
        if (tasks && id.length > 0) {
            const launcherUrl = "applications:" + id;
            system.push(tasks.hasLauncher(launcherUrl)
                ? { icon: "window-unpin", text: i18nd("kernora-ui", "Remove from taskbar"), collapsible: true,
                    action: () => tasks.removeLauncher(launcherUrl) }
                : { icon: "window-pin", text: i18nd("kernora-ui", "Add to taskbar"), collapsible: true,
                    action: () => tasks.addLauncher(launcherUrl) });
        }
        if (launcher && id.length > 0) {
            system.push({ icon: "dialog-information", text: i18nd("kernora-ui", "App info"), collapsible: true,
                          action: () => launcher.showAppInfo(id) });
        }
        system.push({ icon: "window-close", text: i18ndc("kernora-ui", "menu item that takes an app off the home screen", "Remove"),
                      action: () => {
                          main.discardGrouped({ file: app.file, app: app.id, group: app.group, url: app.url },
                                              i18nd("kernora-ui", "Item removed."));
                          main.activeFolder.close();
                      } });
        for (const action of info.actions || []) {
            const named = String(action.icon || "").length > 0;
            deep.push({ deep: true, themed: named, icon: named ? action.icon : app.icon, text: String(action.name || action.id),
                        action: () => {
                            launcherHelper.connectSource("/usr/libexec/kernora-home-entry run " + main.quoted(app.url) + " " + main.quoted(action.id));
                            main.activeFolder.close();
                        } });
        }
        main.activeFolder.openMenu(system, deep);
    }

    function springCell(x: real, y: real): var {
        if (main.groupDrag) {
            const cell = main.groupCell(x, y);
            return cell && positioner.isBlank(cell.index) ? cell.rect : null;
        }
        if (!spring.armed || main.springRow < 0 || !root.appletsLayout
                || gridView.effectiveLayoutDirection === Qt.RightToLeft) {
            return null;
        }
        const dropPos = main.mapToItem(gridView.contentItem, x, y);
        const over = main.dropItemAt(dropPos);
        if (over !== -1 && over !== main.springRow) {
            return null;
        }
        const offset = main.dragOffset(main.springRow);
        if (offset.x === -1) {
            return null;
        }
        const rows = gridView.flow === GridView.FlowLeftToRight;
        const perStripe = Math.floor(rows ? gridView.width / gridView.cellWidth : gridView.height / gridView.cellHeight);
        const itemX = dropPos.x + offset.x + (listener.dragX % gridView.cellWidth) + (gridView.cellWidth / 2);
        const itemY = dropPos.y + offset.y + (listener.dragY % gridView.cellHeight) + gridView.verticalDropHitscanOffset;
        const col = Math.floor(itemX / gridView.cellWidth);
        const row = Math.floor(itemY / gridView.cellHeight);
        if (col < 0 || row < 0 || (rows ? col : row) >= perStripe
                || (col + 1) * gridView.cellWidth > gridView.width + 0.5
                || (row + 1) * gridView.cellHeight > gridView.height + 0.5) {
            return null;
        }
        const origin = gridView.contentItem.mapToItem(root.appletsLayout, col * gridView.cellWidth, row * gridView.cellHeight);
        const corner = gridView.contentItem.mapToItem(root.appletsLayout, (col + 1) * gridView.cellWidth, (row + 1) * gridView.cellHeight);
        return Qt.rect(origin.x, origin.y, corner.x - origin.x, corner.y - origin.y);
    }

    function followSpring(event): void {
        if (!spring.armed || !root.fullRepresentationItem) {
            return;
        }
        const point = root.fullRepresentationItem.mapToItem(main, event.x, event.y);
        const target = main.groupTarget(point.x, point.y);
        if (!main.hoverOpens(target)) {
            main.stopGroupHover();
        } else if (main.hoverGroup !== target) {
            main.hoverGroup = target;
            groupOpen.restart();
        }
        groupCreate.follow(target);
        groupCreate.hover(target ? main.springImage(point.x, point.y) : null, spring.iconSource);
        spring.mark(target ? null : main.springCell(point.x, point.y));
    }

    function springImage(x: real, y: real): rect {
        const cursor = main.mapToItem(spring, x, y);
        return spring.mapToItem(gridView.contentItem, cursor.x + spring.grab.x, cursor.y + spring.grab.y,
                                spring.iconSize.width, spring.iconSize.height);
    }

    function isGroup(item: Item): bool {
        const url = item && !item.blank && !item.isDir ? String(item.itemUrl || "") : "";
        return url.endsWith(".desktop") && Boolean(KernoraSystem.AppGroups.group(url).file);
    }

    function openGroup(item: Item): bool {
        if (!main.homeView || !main.isGroup(item)) {
            return false;
        }
        dir.clearSelection();
        return groupFolder.open(item);
    }

    function groupTarget(x: real, y: real): Item {
        if (!main.keepsLaunchers || !spring.armed || !String(spring.url).endsWith(".desktop") || main.springGroup
                || gridView.effectiveLayoutDirection === Qt.RightToLeft) {
            return null;
        }
        const cursor = main.mapToItem(spring, x, y);
        const centre = spring.mapToItem(gridView.contentItem, cursor.x + spring.grab.x + spring.iconSize.width / 2,
                                        cursor.y + spring.grab.y + spring.iconSize.height / 2);
        const item = gridView.itemAt(centre.x, centre.y);
        if (!item || item.blank || item.isDir || item === main.springItem || !item.iconArea) {
            return null;
        }
        const url = String(item.itemUrl || "");
        if (!url.endsWith(".desktop") || url === String(spring.url)) {
            return null;
        }
        const icon = item.iconArea;
        const middle = icon.mapToItem(gridView.contentItem, icon.width / 2, icon.height / 2);
        const reorder = Math.min(middle.x - item.x, item.x + item.width - middle.x,
                                 middle.y - item.y, item.y + item.height - middle.y);
        const radius = (reorder + 0.92 * gridView.iconSize / 2) / 2;
        return Math.hypot(centre.x - middle.x, centre.y - middle.y) <= radius ? item : null;
    }

    function askUninstall(url: string): void {
        const removal = main.springRemoval;
        if (!removal || main.uninstalling) {
            return;
        }
        main.springHidden = true;
        springReveal.stop();
        main.uninstalling = { url: url, removal: removal };
        uninstallDialog.open(String(removal.name || ""), spring.iconSource,
                             Array.isArray(removal.also) ? removal.also.map(String) : []);
    }

    function uninstallAnswered(accepted: bool): void {
        const job = main.uninstalling;
        if (!job) {
            return;
        }
        if (main.homeView) {
            scrollArea.forceActiveFocus();
        }
        if (!accepted) {
            main.uninstalling = null;
            main.springHidden = false;
            return;
        }
        const removal = job.removal;
        const command = "/usr/libexec/kernora-uninstall " + [removal.kind, removal.target, removal.name || ""].map(main.quoted).join(" ");
        uninstallHelper.connectSource(command);
    }

    function uninstallFinished(code: int): void {
        const job = main.uninstalling;
        main.uninstalling = null;
        if (!job) {
            return;
        }
        if (code !== 0) {
            main.springHidden = false;
            return;
        }
        appToast.show(i18nd("kernora-ui", "Uninstalled %1", String(job.removal.name || "")));
        if (main.groupDragged && main.groupDragged.url === job.url) {
            main.discardGrouped(main.groupDragged, "");
        }
        const launchers = Array.isArray(job.removal.launchers) ? job.removal.launchers : [];
        if (launchers.length > 0) {
            launcherHelper.connectSource("/usr/libexec/kernora-home-entry prune " + launchers.map(main.quoted).join(" "));
        }
        springReveal.restart();
    }

    function removeSprung(url: string, message: string): void {
        if (main.groupDragged && main.groupDragged.url === url) {
            main.discardGrouped(main.groupDragged, message);
            return;
        }
        main.springHidden = true;
        springReveal.restart();
        if (!main.trashHomeItem(url, message)) {
            main.springHidden = false;
        }
    }

    readonly property rect homeRect: root.availableScreenRect ? root.availableScreenRect : Qt.rect(0, 0, 0, 0)
    readonly property real iconCellWidth: Math.max(gridView.iconSize + 2 * Kirigami.Units.gridUnit + 2 * Kirigami.Units.smallSpacing,
                                                  Kirigami.Units.iconSizes.small * ((Plasmoid.configuration.labelWidth * 2) + 4) + Kirigami.Units.gridUnit / 2)
    readonly property real iconCellHeight: gridView.iconSize + Kirigami.Units.gridUnit + Kirigami.Units.smallSpacing * 3
    readonly property int homeColumns: Math.max(4, Math.min(Math.round(homeRect.width / 144), Math.floor(homeRect.width / iconCellWidth)))
    readonly property int homeRows: Math.max(4, Math.min(Math.round(homeRect.height / 100), Math.floor(homeRect.height / iconCellHeight)))
    readonly property real homeCellWidth: homeRect.width > 0 ? Math.floor(homeRect.width / homeColumns) : 144
    readonly property real homeCellHeight: homeRect.height > 0 ? Math.floor(homeRect.height / homeRows) : 100
    readonly property int homeGap: 8
    property string pendingAdd: ""
    property string pendingEntry: ""
    property var entrySpans: ({})
    property bool pickerDragging: false
    property string dropEntry: ""
    property var dropCell: null

    readonly property Item homePlaceHolder: root.appletsLayout ? root.appletsLayout.placeHolder : null

    function dressPlaceHolder(): void {
        if (!main.homePlaceHolder) {
            return;
        }
        for (const child of main.homePlaceHolder.children) {
            child.visible = !main.homeView;
        }
    }

    onHomePlaceHolderChanged: dressPlaceHolder()
    onHomeViewChanged: dressPlaceHolder()

    HomeDrop {
        id: pickerDrop
        layout: main.homeView ? root.appletsLayout : null
        accent: BarTint.darkInk(Screen.name, "left") ? M3.accent1_900 : M3.accent1_100
    }

    function followPicker(x: real, y: real): void {
        if (!main.pickerDragging || !pickerDrop.layout) {
            return;
        }
        if (!pickerDrop.active) {
            const span = HomeGrid.span(main.dropEntry);
            pickerDrop.start(null, span[0], span[1]);
        }
        pickerDrop.update(x, y);
    }

    Connections {
        target: main.homeView ? root.fullRepresentationItem : null
        ignoreUnknownSignals: true
        function onDragEnter(event): void {
            main.followPicker(event.x, event.y);
            main.followSpring(event);
        }
        function onDragMove(event): void {
            main.followPicker(event.x, event.y);
            main.followSpring(event);
        }
        function onDragLeave(event): void {
            pickerDrop.cancel();
            spring.mark(null);
            groupCreate.cancel();
            main.stopGroupHover();
        }
        function onDrop(event): void {
            spring.mark(null);
            groupCreate.cancel();
            main.stopGroupHover();
            if (main.pickerDragging && pickerDrop.active) {
                main.dropCell = pickerDrop.finish();
            }
        }
    }

    function claimEntry(): void {
        const layout = root.appletsLayout;
        if (!main.homeView || !layout || main.pendingEntry.length === 0) {
            return;
        }
        const plugin = HomeGrid.plugin(main.pendingEntry);
        for (const child of layout.children) {
            if (child.applet === undefined || !child.applet || !child.applet.plasmoid) {
                continue;
            }
            const plasmoid = child.applet.plasmoid;
            if (String(plasmoid.pluginName) !== plugin || !plasmoid.configuration || plasmoid.configuration.placed !== false
                    || main.entrySpans[plasmoid.id] !== undefined) {
                continue;
            }
            const config = HomeGrid.config(main.pendingEntry);
            for (const key in config) {
                plasmoid.configuration[key] = config[key];
            }
            const spans = Object.assign({}, main.entrySpans);
            spans[plasmoid.id] = HomeGrid.span(main.pendingEntry);
            main.entrySpans = spans;
            main.pendingEntry = "";
            return;
        }
    }

    function firstFreeCell(layout: Item, columns: int, rows: int): point {
        for (let row = 0; row + rows <= main.homeRows; ++row) {
            for (let column = 0; column + columns <= main.homeColumns; ++column) {
                const x = column * layout.cellWidth;
                const y = row * layout.cellHeight;
                if (layout.isRectAvailable(x, y, columns * layout.cellWidth, rows * layout.cellHeight)) {
                    return Qt.point(x, y);
                }
            }
        }
        return Qt.point(-1, -1);
    }

    function insetCard(child: Item): void {
        const card = child.background;
        const gap = main.homeGap;
        const margins = card && card.margins ? card.margins : null;
        const left = gap + (margins ? margins.left : 0);
        const top = gap + (margins ? margins.top : 0);
        const right = gap + (margins ? margins.right : 0);
        const bottom = gap + (margins ? margins.bottom : 0);
        if (child.leftPadding !== left || child.topPadding !== top || child.rightPadding !== right || child.bottomPadding !== bottom) {
            child.leftPadding = left;
            child.topPadding = top;
            child.rightPadding = right;
            child.bottomPadding = bottom;
        }
        if (card && (card.anchors.fill !== child || card.anchors.margins !== gap || card.x !== gap || card.y !== gap)) {
            card.anchors.fill = undefined;
            card.anchors.fill = child;
            card.anchors.margins = gap;
        }
        if (card) {
            for (const shadow of card.children) {
                if (shadow.spread !== undefined && shadow.samples !== undefined && shadow.source !== undefined) {
                    shadow.anchors.leftMargin = left - gap;
                    shadow.anchors.topMargin = top - gap;
                    shadow.anchors.rightMargin = right - gap;
                    shadow.anchors.bottomMargin = bottom - gap;
                }
            }
        }
    }

    function nearestFreeCell(layout: Item, columns: int, rows: int, x: real, y: real): point {
        let best = Qt.point(-1, -1);
        let distance = Infinity;
        for (let row = 0; row + rows <= main.homeRows; ++row) {
            for (let column = 0; column + columns <= main.homeColumns; ++column) {
                const cx = column * layout.cellWidth;
                const cy = row * layout.cellHeight;
                const d = Math.abs(cx - x) + Math.abs(cy - y);
                if (d < distance && layout.isRectAvailable(cx, cy, columns * layout.cellWidth, rows * layout.cellHeight)) {
                    best = Qt.point(cx, cy);
                    distance = d;
                }
            }
        }
        return best;
    }

    onHomeCellWidthChanged: widgetTidy.restart()
    onHomeCellHeightChanged: widgetTidy.restart()

    property bool homeSteady: false

    KernoraSystem.ConfigEntry {
        id: oneGrid
        file: "kernorarc"
        group: "Home"
        key: "oneGrid"
        defaultValue: false
    }

    property var gridLegacy: null

    function readGridLegacy(): var {
        const data = Plasmoid.configuration.positions;
        const text = Array.isArray(data) ? data.join(",") : String(data || "");
        if (text.length === 0) {
            return null;
        }
        try {
            return JSON.parse(text);
        } catch (error) {
            return null;
        }
    }

    function migrateGrid(): void {
        if (oneGrid.value === true || String(oneGrid.value) === "true" || !main.homeView || !main.homeSteady
                || dir.status !== Folder.FolderModel.Ready || positioner.rowCount() === 0 || main.homeCellWidth <= 0) {
            return;
        }
        oneGrid.value = true;
        const legacy = main.gridLegacy;
        main.gridLegacy = null;
        const screen = Plasmoid.containment.screenGeometry;
        const entry = legacy ? legacy[Math.round(screen.width) + "x" + Math.round(screen.height)] : null;
        if (!Array.isArray(entry) || entry.length < 5 || gridView.flow !== GridView.FlowLeftToRight
                || gridView.effectiveLayoutDirection === Qt.RightToLeft || sortMode !== -1) {
            return;
        }
        const columns = main.homeColumns;
        const rows = main.homeRows;
        const oldColumns = Number(entry[1]);
        const oldHeight = main.homeRect.height - 20;
        const oldIcon = gridView.iconSize + Kirigami.Units.gridUnit * Plasmoid.configuration.textLines + Kirigami.Units.smallSpacing * 3;
        const oldRows = Math.max(1, Math.floor(oldHeight / oldIcon));
        const oldCellWidth = oldColumns > 0 ? Math.floor(main.homeRect.width / oldColumns) : main.homeCellWidth;
        const oldCellHeight = oldIcon + Math.floor((oldHeight - oldRows * oldIcon) / oldRows);
        const taken = new Set();
        const wanted = [];
        for (let i = 2; i + 2 < entry.length; i += 3) {
            const from = positioner.indexForUrl(String(entry[i]));
            if (from < 0) {
                continue;
            }
            const x = (Number(entry[i + 2]) + 0.5) * oldCellWidth;
            const y = 20 + (Number(entry[i + 1]) + 0.5) * oldCellHeight;
            const column = Math.max(0, Math.min(columns - 1, Math.floor(x / main.homeCellWidth)));
            const row = Math.max(0, Math.min(rows - 1, Math.floor(y / main.homeCellHeight)));
            let best = -1;
            let distance = Infinity;
            for (let r = 0; r < rows; ++r) {
                for (let c = 0; c < columns; ++c) {
                    const index = r * columns + c;
                    const d = Math.abs(r - row) + Math.abs(c - column);
                    if (!taken.has(index) && d < distance) {
                        best = index;
                        distance = d;
                    }
                }
            }
            if (best < 0) {
                continue;
            }
            taken.add(best);
            wanted.push({ url: String(entry[i]), to: best });
        }
        if (wanted.length === 0) {
            return;
        }
        const park = Math.max(positioner.rowCount(), rows * columns) + columns;
        const first = [];
        wanted.forEach((place, k) => first.push(positioner.indexForUrl(place.url), park + k));
        positioner.move(first);
        const second = [];
        wanted.forEach(place => {
            const from = positioner.indexForUrl(place.url);
            if (from >= 0 && from !== place.to) {
                second.push(from, place.to);
            }
        });
        if (second.length > 0) {
            positioner.move(second);
        }
        dir.clearSelection();
        iconLayout.remember();
        gridView.forceLayout();
    }

    onHomeSteadyChanged: Qt.callLater(main.migrateGrid)

    Connections {
        target: dir
        function onListingCompleted() {
            Qt.callLater(main.migrateGrid);
        }
    }

    onHomeRectChanged: {
        main.homeSteady = false;
        homeSteadyTimer.restart();
    }

    Timer {
        id: homeSteadyTimer
        interval: 1200
        running: true
        onTriggered: {
            main.homeSteady = true;
            widgetTidy.restart();
        }
    }

    Binding {
        target: main.homeView ? root.appletsLayout : null
        property: "relayoutLock"
        value: true
        when: target !== null && !main.homeSteady
    }

    Binding {
        target: main.homeView ? root.appletsLayout : null
        property: "cellWidth"
        value: main.homeCellWidth
        when: target !== null
    }

    Binding {
        target: main.homeView ? root.appletsLayout : null
        property: "cellHeight"
        value: main.homeCellHeight
        when: target !== null
    }

    Binding {
        target: main.homeView ? root.appletsLayout : null
        property: "defaultItemWidth"
        value: main.homeCellWidth * 2
        when: target !== null
    }

    Binding {
        target: main.homeView ? root.appletsLayout : null
        property: "defaultItemHeight"
        value: main.homeCellHeight * 2
        when: target !== null
    }

    function tidyWidgets(): void {
        const layout = root.appletsLayout;
        if (!main.homeView || !main.homeSteady || !layout || layout.width <= 0 || layout.height <= 0) {
            return;
        }
        main.claimEntry();
        const cellWidth = layout.cellWidth;
        const cellHeight = layout.cellHeight;
        for (const child of layout.children) {
            if (child.applet === undefined || child.layout === undefined || child.editMode || !child.applet || !child.applet.plasmoid) {
                continue;
            }
            const plugin = String(child.applet.plasmoid.pluginName);
            const kernora = plugin.startsWith(HomeGrid.prefix);
            const fresh = kernora && !!child.applet.plasmoid.configuration && child.applet.plasmoid.configuration.placed === false;
            const span = main.entrySpans[child.applet.plasmoid.id] || HomeGrid.span(plugin);
            if (kernora) {
                child.leftPadding = main.homeGap;
                child.topPadding = main.homeGap;
                child.rightPadding = main.homeGap;
                child.bottomPadding = main.homeGap;
            } else {
                main.insetCard(child);
            }
            const columns = Math.max(1, Math.min(main.homeColumns, fresh ? span[0] : Math.round(child.width / cellWidth)));
            const rows = Math.max(1, Math.min(main.homeRows, fresh ? span[1] : Math.round(child.height / cellHeight)));
            let x = Math.round(child.x / cellWidth) * cellWidth;
            let y = Math.round(child.y / cellHeight) * cellHeight;
            const inside = Qt.point(Math.max(0, Math.min(x, (main.homeColumns - columns) * cellWidth)),
                                    Math.max(0, Math.min(y, (main.homeRows - rows) * cellHeight)));
            const outside = inside.x !== x || inside.y !== y;
            x = inside.x;
            y = inside.y;
            const placeFirst = fresh && plugin === main.pendingAdd;
            const placeDropped = fresh && !placeFirst && main.dropCell !== null && plugin === HomeGrid.plugin(main.dropEntry);
            if (!placeFirst && !placeDropped && child.width === columns * cellWidth && child.height === rows * cellHeight
                    && child.x === x && child.y === y) {
                continue;
            }
            layout.releaseSpace(child);
            if (placeDropped) {
                const cell = main.dropCell;
                main.dropCell = null;
                main.dropEntry = "";
                if (layout.isRectAvailable(cell.x * cellWidth, cell.y * cellHeight, columns * cellWidth, rows * cellHeight)) {
                    x = cell.x * cellWidth;
                    y = cell.y * cellHeight;
                } else {
                    const free = main.firstFreeCell(layout, columns, rows);
                    if (free.x >= 0) {
                        x = free.x;
                        y = free.y;
                    }
                }
            } else if (placeFirst) {
                main.pendingAdd = "";
                const free = main.firstFreeCell(layout, columns, rows);
                if (free.x >= 0) {
                    x = free.x;
                    y = free.y;
                }
            } else if (outside && !layout.isRectAvailable(x, y, columns * cellWidth, rows * cellHeight)) {
                const free = main.nearestFreeCell(layout, columns, rows, x, y);
                if (free.x >= 0) {
                    x = free.x;
                    y = free.y;
                }
            }
            child.x = x;
            child.y = y;
            child.width = columns * cellWidth;
            child.height = rows * cellHeight;
            main.settling = main.settling.concat([child]);
            widgetSettle.restart();
        }
    }

    property var settling: []

    Timer {
        id: widgetSettle
        interval: 300
        onTriggered: {
            const items = main.settling;
            main.settling = [];
            for (const item of items) {
                if (item && item.layout) {
                    item.layout.positionItem(item);
                }
            }
        }
    }

    Timer {
        id: widgetTidy
        interval: 400
        onTriggered: main.tidyWidgets()
    }

    Connections {
        target: main.homeView ? root.appletsLayout : null
        function onChildrenChanged(): void {
            main.claimEntry();
            widgetTidy.restart();
        }
    }

    Instantiator {
        model: main.homeView && root.appletsLayout ? root.appletsLayout.children : []
        delegate: Connections {
            required property var modelData
            target: modelData
            ignoreUnknownSignals: true
            function onWidthChanged(): void {
                if (modelData.applet) {
                    widgetTidy.restart();
                }
            }
            function onHeightChanged(): void {
                if (modelData.applet) {
                    widgetTidy.restart();
                }
            }
        }
    }

    Loader {
        id: homeOptions
        active: main.homeView
        sourceComponent: HomeOptions {
            onWidgetsRequested: main.openWidgetPicker()
        }
    }

    Loader {
        id: widgetPicker
        active: main.homeView
        sourceComponent: Picker.WidgetPicker {
            onAdding: entry => {
                main.pendingAdd = HomeGrid.plugin(entry);
                main.pendingEntry = entry;
            }
            onPicked: entry => {
                main.pendingEntry = entry;
                main.dropEntry = entry;
                main.dropCell = null;
                main.pickerDragging = true;
            }
            onDragEnded: {
                main.pickerDragging = false;
                pickerDrop.cancel();
            }
        }
    }

    Loader {
        id: appWidgets
        active: false
        sourceComponent: Picker.AppWidgets {
            onApplied: entry => main.applyVariant(entry)
            onAdding: entry => {
                main.pendingAdd = HomeGrid.plugin(entry);
                main.pendingEntry = entry;
            }
        }
    }

    property QtObject variantTarget: null

    function openAppWidgets(container: Item): void {
        if (!main.homeView || !container || !container.applet || !container.applet.plasmoid) {
            return;
        }
        const plasmoid = container.applet.plasmoid;
        const name = String(plasmoid.pluginName);
        const app = HomeGrid.appOf(name);
        if (!app || app.plugins.length < 2) {
            return;
        }
        appWidgets.active = true;
        const sheet = appWidgets.item;
        if (!sheet) {
            return;
        }
        main.variantTarget = plasmoid;
        sheet.area = main.homeArea();
        sheet.containment = Plasmoid;
        sheet.cellWidth = main.homeCellWidth;
        sheet.cellHeight = main.homeCellHeight;
        sheet.app = app.id;
        sheet.entries = app.plugins;
        sheet.current = HomeGrid.entryOf(name, plasmoid.configuration);
        const corner = container.mapToGlobal(0, 0);
        sheet.avoid = Qt.rect(corner.x, corner.y, container.width, container.height);
        sheet.open();
    }

    function closeAppWidgets(): void {
        if (appWidgets.item) {
            appWidgets.item.close();
        }
    }

    function applyVariant(entry: string): void {
        const plasmoid = main.variantTarget;
        if (!plasmoid || String(plasmoid.pluginName) !== HomeGrid.plugin(entry)) {
            return;
        }
        const config = HomeGrid.config(entry);
        for (const key in config) {
            plasmoid.configuration[key] = config[key];
        }
        if (appWidgets.item) {
            appWidgets.item.current = entry;
        }
    }

    function openWidgetPicker(): void {
        if (!widgetPicker.item) {
            return;
        }
        widgetPicker.item.area = main.homeArea();
        widgetPicker.item.containment = Plasmoid;
        widgetPicker.item.cellWidth = main.homeCellWidth;
        widgetPicker.item.cellHeight = main.homeCellHeight;
        widgetPicker.item.open();
    }

    function positionViewAtBeginning() {
        gridView.positionViewAtBeginning();
    }

    function rename() {
        if (gridView.currentIndex !== -1) {
            var renameAction = folderView.model.action("rename");
            if (renameAction && !renameAction.enabled) {
                return;
            }

            if (!editor) {
                editor = editorComponent.createObject(listener);
            }

            editor.targetItem = gridView.currentItem;
        }
    }

    function cancelRename() {
        if (editor) {
            editor.targetItem = null;
        }
    }

    function linkHere(sourceUrl) {
        dir.linkHere(sourceUrl);
    }

    function handleDragMove(x, y) {
        var child = childAt(x, y);

        if (child !== null && child === backButton) {
            hoveredItem = null;
            backButton.handleDragMove();
        } else {
            if (backButton && backButton.containsDrag) {
                backButton.endDragMove();
            }

            var pos = mapToItem(gridView.contentItem, x, y);
            var item = gridView.itemAt(pos.x, pos.y);

            if (item && item.isDir) {
                hoveredItem = item;
            } else {
                hoveredItem = null;
            }
        }
    }

    function endDragMove() {
        if (backButton && backButton.active) {
            backButton.endDragMove();
        } else if (hoveredItem && !hoveredItem.popupDialog) {
            hoveredItem = null;
        }
    }

    function dropItemAt(pos) {
        var item = gridView.itemAt(pos.x, pos.y);

        if (item) {
            if (item.blank) {
                return -1;
            }

            var hOffset = Math.abs(Math.min(gridView.contentX, gridView.originX));
            var hPos = mapToItem(item.hoverArea, pos.x + hOffset, pos.y);

            if ((hPos.x < 0 || hPos.y < 0 || hPos.x > item.hoverArea.width || hPos.y > item.hoverArea.height)) {
                return -1;
            } else {
                return positioner.map(item.index);
            }
        }

        return -1;
    }

    readonly property bool keepsLaunchers: root.isContainment && Plasmoid.configuration.url === "desktop:/"

    function onlyLaunchers(mimeData) {
        const urls = mimeData && mimeData.urls ? Array.from(mimeData.urls) : [];
        return urls.length > 0 && urls.every(url => /^file:\/\/.*\/applications\/[^\/]+\.desktop$/.test(String(url)));
    }

    function quoted(text) {
        return "'" + String(text).replace(/'/g, "'\\''") + "'";
    }

    function groupDrop(item, mimeData) {
        const targetUrl = item && !item.isDir ? String(item.itemUrl || "") : "";
        const urls = mimeData && mimeData.urls ? Array.from(mimeData.urls).map(String) : [];
        if (!main.keepsLaunchers || !targetUrl.endsWith(".desktop") || urls.length === 0
                || !urls.every(url => url.endsWith(".desktop")) || urls.includes(targetUrl)) {
            return false;
        }
        launcherHelper.connectSource("/usr/bin/kernora-appgroup drop " + [targetUrl].concat(urls).map(main.quoted).join(" "));
        return true;
    }

    function springGroupDrop(event, pos): bool {
        const item = groupCreate.target;
        if (!spring.armed || !item) {
            return false;
        }
        const targetUrl = String(item.itemUrl || "");
        const urls = event.mimeData && event.mimeData.urls ? Array.from(event.mimeData.urls).map(String) : [];
        const fresh = !main.isGroup(item);
        if (urls.length === 0 || !urls.every(url => url.endsWith(".desktop")) || urls.includes(targetUrl)
                || !KernoraSystem.AppGroups.drop(targetUrl, urls)) {
            groupCreate.cancel();
            return true;
        }
        const total = (KernoraSystem.AppGroups.group(targetUrl).apps || []).length;
        const from = main.springImage(pos.x, pos.y);
        main.springHidden = true;
        springReveal.restart();
        groupCreate.land(item, spring.iconSource, from, fresh, Math.max(2, total));
        return true;
    }

    function drop(target, event, pos) {
        const urls = event.mimeData && event.mimeData.urls ? Array.from(event.mimeData.urls).map(String) : [];
        for (const folder of [groupFolder, dropFolder]) {
            if (folder.shown && folder.takeDrop(main.mapToItem(folder, pos.x, pos.y), urls)) {
                return;
            }
        }
        if (main.groupDrag) {
            main.groupDropAt(pos);
            return;
        }
        if (main.springGroupDrop(event, pos)) {
            return;
        }
        var dropPos = mapToItem(gridView.contentItem, pos.x, pos.y);
        var dropIndex = gridView.indexAt(dropPos.x, dropPos.y);
        var dragPos = mapToItem(gridView.contentItem, listener.dragX, listener.dragY);
        var dragIndex = gridView.indexAt(dragPos.x, dragPos.y);

        if (listener.dragX === -1 || dragIndex !== dropIndex) {
            var row = dropItemAt(dropPos);
            if (row !== -1 && spring.armed && main.keepsLaunchers && String(spring.url).endsWith(".desktop")
                    && String(gridView.itemAt(dropPos.x, dropPos.y).itemUrl || "").endsWith(".desktop")) {
                return;
            }
            if (row !== -1 && main.groupDrop(gridView.itemAt(dropPos.x, dropPos.y), event.mimeData)) {
                return;
            }
            if (main.keepsLaunchers && row === -1 && main.onlyLaunchers(event.mimeData)) {
                launcherDrop.mimeData = event.mimeData;
                launcherDrop.x = spring.armed ? pos.x : event.x;
                launcherDrop.y = spring.armed ? pos.y : event.y;
                launcherDrop.buttons = event.buttons;
                dir.drop(target, launcherDrop, -1, false);
                launcherTidy.restart();
                return;
            }
            if (spring.armed && row === -1) {
                springDrop.mimeData = event.mimeData;
                springDrop.x = pos.x;
                springDrop.y = pos.y;
                dir.drop(target, springDrop, row, root.isContainment && !Plasmoid.immutable);
                return;
            }
            dir.drop(target, event, row, root.isContainment && !Plasmoid.immutable);
        }
    }

    QtObject {
        id: springDrop
        property QtObject mimeData: null
        property int x: 0
        property int y: 0
        property int buttons: Qt.LeftButton
        property int modifiers: Qt.NoModifier
        property int proposedAction: Qt.MoveAction
        property int possibleActions: Qt.CopyAction | Qt.MoveAction | Qt.LinkAction
    }

    QtObject {
        id: launcherDrop
        property QtObject mimeData: null
        property int x: 0
        property int y: 0
        property int buttons: Qt.LeftButton
        property int modifiers: Qt.ControlModifier
        property int proposedAction: Qt.CopyAction
        property int possibleActions: Qt.CopyAction
    }

    P5Support.DataSource {
        id: launcherHelper
        engine: "executable"
        onNewData: sourceName => disconnectSource(sourceName)
    }

    P5Support.DataSource {
        id: uninstallHelper
        engine: "executable"
        onNewData: (sourceName, data) => {
            disconnectSource(sourceName);
            const code = data["exit code"];
            main.uninstallFinished(code === undefined ? 1 : Number(code));
        }
    }

    Timer {
        id: launcherTidy
        interval: 1000
        onTriggered: launcherHelper.connectSource("/usr/libexec/kernora-desktop-launchers")
    }

    Connections {
        target: dir
        enabled: main.keepsLaunchers
        function onRowsInserted() {
            launcherTidy.restart();
        }
    }

    property var heldEntry: null
    property Item labelItem: null
    property Item frameItem: null
    property real iconLabelAlpha: 1

    function motionMs(value: real): int {
        return Math.max(1, Math.round(value * M3.motionScale));
    }

    P5Support.DataSource {
        id: entryHelper
        engine: "executable"
        property var pending: ({})
        onNewData: (sourceName, data) => {
            const url = entryHelper.pending[sourceName];
            delete entryHelper.pending[sourceName];
            disconnectSource(sourceName);
            if (url === undefined) {
                return;
            }
            let info = null;
            try {
                info = JSON.parse(String(data.stdout || ""));
            } catch (error) {
                info = null;
            }
            main.heldEntry = { url: url, info: info && typeof info === "object" ? info : null };
            if (spring.armed && spring.url === url && main.heldEntry.info) {
                const held = main.heldEntry.info;
                main.springRemoval = held.app && held.uninstall ? held.uninstall : null;
                spring.uninstallable = main.springRemoval !== null;
            }
            if (main.iconHeld && main.liftedItem && String(main.liftedItem.itemUrl) === url && !iconMenu.shown) {
                main.openIconMenu(main.liftedItem);
            }
            if (main.groupMenu && main.groupMenu.url === url) {
                main.openGroupMenu();
            }
        }
    }

    function requestEntry(url: string): void {
        main.heldEntry = null;
        if (!url.endsWith(".desktop")) {
            main.heldEntry = { url: url, info: null };
            return;
        }
        const command = "/usr/libexec/kernora-home-entry info " + main.quoted(url);
        entryHelper.pending[command] = url;
        entryHelper.connectSource(command);
    }

    function findHomeItem(url: string): Item {
        for (let i = 0; i < gridView.count; ++i) {
            const delegate = gridView.itemAtIndex(i);
            if (delegate && !delegate.blank && String(delegate.itemUrl) === url) {
                return delegate;
            }
        }
        return null;
    }

    function selectHomeItem(url: string): Item {
        const delegate = main.findHomeItem(url);
        if (delegate) {
            dir.clearSelection();
            dir.setSelected(positioner.map(delegate.index));
            gridView.currentIndex = delegate.index;
        }
        return delegate;
    }

    function trashHomeItem(url: string, message: string): bool {
        if (!main.selectHomeItem(url)) {
            return false;
        }
        dir.updateActions();
        const action = dir.action("trash");
        if (!action || !action.enabled) {
            return false;
        }
        action.trigger();
        homeSnackbar.show(message, i18nd("kernora-ui", "Undo"), () => dir.undo());
        return true;
    }

    function openHomeItem(url: string): void {
        const delegate = main.selectHomeItem(url);
        if (delegate && main.openGroup(delegate)) {
            return;
        }
        if (delegate) {
            main.prepareLaunch(url, delegate.iconArea);
            dir.run(positioner.map(delegate.index));
        }
    }

    function runEntryAction(url: string, action: string): void {
        const delegate = main.findHomeItem(url);
        if (delegate) {
            main.prepareLaunch(url, delegate.iconArea);
        }
        launcherHelper.connectSource("/usr/libexec/kernora-home-entry run " + main.quoted(url) + " " + main.quoted(action));
    }

    function holdIcon(item: Item): void {
        if (!item || item.blank || !item.iconArea || !main.holdsIcons) {
            return;
        }
        main.iconHeld = true;
        if (item.toolTip) {
            item.toolTip.hideToolTip();
        }
        dir.clearSelection();
        dir.setSelected(positioner.map(item.index));
        gridView.currentIndex = item.index;
        main.frameItem = item;
        main.liftIcon(item);
        main.openIconMenu(item);
    }

    function liftIcon(item: Item): void {
        settleAnimation.stop();
        if (main.liftedItem && main.liftedItem !== item) {
            main.dropLift();
        }
        main.liftedItem = item;
        item.z = 1;
        const icon = item.iconArea;
        liftShift.x = 0;
        liftShift.y = 0;
        icon.transform = [liftShift];
        liftScale.target = icon;
        liftScale.from = icon.scale;
        liftScale.to = icon.height > 0 ? (icon.height + 6) / icon.height : 1;
        liftScale.duration = main.motionMs(150);
        liftScale.restart();
    }

    function dropLift(): void {
        liftScale.stop();
        settleAnimation.stop();
        const item = main.liftedItem;
        if (item) {
            item.z = 0;
            if (item.iconArea) {
                item.iconArea.scale = 1;
                item.iconArea.transform = [];
            }
        }
        liftShift.x = 0;
        liftShift.y = 0;
        main.liftedItem = null;
    }

    function releaseFrame(): void {
        if (main.frameItem) {
            main.frameItem = null;
            dir.clearSelection();
        }
    }

    function settleIcon(animated: bool): void {
        main.iconHeld = false;
        if (!iconMenu.shown) {
            main.releaseFrame();
        }
        const item = main.liftedItem;
        if (!animated || !item || !item.iconArea) {
            main.dropLift();
            return;
        }
        liftScale.stop();
        const distance = Math.hypot(liftShift.x, liftShift.y);
        let duration = 500;
        if (distance < 800) {
            duration *= 1 - Math.pow(1 - distance / 800, 3);
        }
        duration = main.motionMs(Math.max(duration, 100));
        settleScale.target = item.iconArea;
        settleScale.duration = duration;
        settleX.duration = duration;
        settleY.duration = duration;
        settleAnimation.restart();
    }

    function openIconMenu(item: Item): void {
        if (!item || !item.iconArea || !main.holdsIcons) {
            return;
        }
        const url = String(item.itemUrl);
        const entry = main.heldEntry && main.heldEntry.url === url ? main.heldEntry : null;
        if (!entry) {
            return;
        }
        const info = entry.info;
        if (info && info.group) {
            return;
        }
        const system = [];
        const deep = [];
        if (info && info.app) {
            const launcher = LauncherState.launcher;
            const tasks = launcher ? launcher.taskManager() : null;
            const id = String(info.id || "");
            if (tasks && id.length > 0) {
                const launcherUrl = "applications:" + id;
                system.push(tasks.hasLauncher(launcherUrl)
                    ? { icon: "window-unpin", text: i18nd("kernora-ui", "Remove from taskbar"), collapsible: true,
                        action: () => tasks.removeLauncher(launcherUrl) }
                    : { icon: "window-pin", text: i18nd("kernora-ui", "Add to taskbar"), collapsible: true,
                        action: () => tasks.addLauncher(launcherUrl) });
            }
            if (launcher && id.length > 0) {
                system.push({ icon: "dialog-information", text: i18nd("kernora-ui", "App info"), collapsible: true,
                              action: () => launcher.showAppInfo(id) });
            }
            system.push({ icon: "window-close", text: i18ndc("kernora-ui", "menu item that takes an app off the home screen", "Remove"),
                          action: () => main.trashHomeItem(url, i18nd("kernora-ui", "Item removed.")) });
            for (const action of info.actions || []) {
                const named = String(action.icon || "").length > 0;
                deep.push({ deep: true, themed: named, icon: named ? action.icon : item.iconArea.source,
                            text: String(action.name || action.id), action: () => main.runEntryAction(url, action.id) });
            }
        } else {
            system.push({ icon: "window-new", text: i18nd("kernora-ui", "Open"), action: () => main.openHomeItem(url) });
            system.push({ icon: "kernora-file-copy", text: i18nd("kernora-ui", "Copy"), action: () => {
                if (main.selectHomeItem(url)) {
                    dir.copy();
                }
            } });
            system.push({ icon: "kernora-rename", text: i18nd("kernora-ui", "Rename"), action: () => {
                if (main.selectHomeItem(url)) {
                    main.rename();
                }
            } });
            system.push({ icon: "user-trash", text: i18nd("kernora-ui", "Move to trash"),
                          action: () => main.trashHomeItem(url, i18nd("kernora-ui", "Item moved to trash.")) });
        }
        if (iconMenu.shown) {
            iconMenu.closeNow();
        }
        const icon = item.iconArea;
        const iconRect = icon.parent.mapToItem(iconMenu, icon.x, icon.y, icon.width, icon.height);
        const cell = item.mapToItem(iconMenu, 0, 0, item.width, item.height);
        if (!iconMenu.openShortcuts(item, Qt.rect(cell.x, iconRect.y, cell.width, iconRect.height), system, deep)) {
            return;
        }
        labelReturn.stop();
        if (iconMenu.above) {
            main.labelItem = null;
            main.iconLabelAlpha = 1;
        } else {
            main.iconLabelAlpha = 0;
            main.labelItem = item;
        }
    }

    Translate {
        id: liftShift
    }

    NumberAnimation {
        id: liftScale
        property: "scale"
        easing.type: Easing.InOutSine
    }

    ParallelAnimation {
        id: settleAnimation
        NumberAnimation {
            id: settleScale
            property: "scale"
            to: 1
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            id: settleX
            target: liftShift
            property: "x"
            to: 0
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            id: settleY
            target: liftShift
            property: "y"
            to: 0
            easing.type: Easing.OutCubic
        }
        onFinished: main.dropLift()
    }

    NumberAnimation {
        id: labelReturn
        target: main
        property: "iconLabelAlpha"
        to: 1
        duration: main.motionMs(233)
        onFinished: main.labelItem = null
    }

    Binding {
        target: main.labelItem ? main.labelItem.label : null
        property: "opacity"
        value: main.iconLabelAlpha
        when: main.labelItem !== null
    }

    Binding {
        target: main.frameItem && main.frameItem.frame ? main.frameItem.frame.item : null
        property: "opacity"
        value: 0
        when: main.frameItem !== null
    }

    Item {
        parent: root
        visible: main.homeView
        enabled: main.homeView
        x: main.homeRect.x
        y: main.homeRect.y
        width: main.homeRect.width
        height: main.homeRect.height
        z: 1000

        readonly property bool windowActive: Window.active

        onWindowActiveChanged: {
            if (!windowActive) {
                iconMenu.close();
            }
        }

        SpringLoaded {
            id: spring

            readonly property bool lightWallpaper: BarTint.darkInk(Screen.name, "left")

            anchors.fill: parent
            page: main.homeView ? root.appletsLayout : null
            stage: main.homeView ? root : null
            accent: lightWallpaper ? M3.accent1_900 : M3.accent1_100
            hoverFill: lightWallpaper ? M3.accent1_700 : M3.accent1_100
            hoverInk: lightWallpaper ? M3.accent1_100 : M3.accent1_900
            surface: M3.accent1_100
            scrimColor: M3.neutral1_900
            uninstallLabel: i18ndc("kernora-ui", "drop target that uninstalls an app", "Uninstall")
            onRemoved: (url, message) => main.removeSprung(url, message)
            onUninstall: url => main.askUninstall(url)
        }

        UninstallDialog {
            id: uninstallDialog
            stage: main.homeView ? root : null
            onConfirmed: main.uninstallAnswered(true)
            onCancelled: main.uninstallAnswered(false)
        }

        MShortcutPopup {
            id: iconMenu
            anchors.fill: parent
            onClosed: {
                main.releaseFrame();
                if (main.labelItem) {
                    labelReturn.restart();
                }
                if (main.homeView) {
                    scrollArea.forceActiveFocus();
                }
            }
        }

        UI.Snackbar {
            id: homeSnackbar
        }

        AppToast {
            id: appToast
        }
    }

    GroupFolder {
        id: groupFolder
        parent: root
        anchors.fill: parent
        z: 1001
        page: main.homeView ? root.appletsLayout : null
        bounds: main.homeRect
        iconSize: gridView.iconSize
        shape: String(iconShape.value)
        hint: launchHint
        dots: homeDots
        dropHandler: drop => main.dropIntoGroup(drop)
        onClosedAnimated: item => {
            if (item && item.groupItem) {
                item.popDot();
            }
        }
        onDragStarted: drag => main.groupDragStart(groupFolder, drag)
        onDragEnded: main.groupDragEnd()
        onMenuRequested: app => {
            main.activeFolder = groupFolder;
            main.groupMenu = app;
            main.requestEntry(app.url);
        }
        onClosed: {
            if (main.homeView) {
                scrollArea.forceActiveFocus();
            }
        }
    }

    GroupFolder {
        id: dropFolder
        parent: root
        anchors.fill: parent
        z: 1001
        page: main.homeView ? root.appletsLayout : null
        bounds: main.homeRect
        iconSize: gridView.iconSize
        shape: String(iconShape.value)
        hint: launchHint
        dots: homeDots
        dropHandler: drop => main.dropIntoGroup(drop)
        onClosedAnimated: item => {
            if (item && item.groupItem) {
                item.popDot();
            }
        }
        onDragStarted: drag => main.groupDragStart(dropFolder, drag)
        onDragEnded: main.groupDragEnd()
        onMenuRequested: app => {
            main.activeFolder = dropFolder;
            main.groupMenu = app;
            main.requestEntry(app.url);
        }
        onClosed: {
            if (main.homeView) {
                scrollArea.forceActiveFocus();
            }
        }
    }

    Timer {
        id: groupOpen
        interval: 800
        onTriggered: main.openHoveredGroup()
    }

    GroupCreate {
        id: groupCreate
        layer: main.homeView ? gridView.contentItem : null
        shape: String(iconShape.value)
    }

    property var dragInsets: ({})

    function dragOffset(row: int): point {
        const offset = dir.dragCursorOffset(row);
        const inset = main.dragInsets[row];
        if (offset.x === -1 || !inset) {
            return offset;
        }
        return Qt.point(offset.x - inset.x, offset.y - inset.y);
    }

    function grabIconOnly(item: Item): void {
        const icon = item.iconArea;
        const row = positioner.map(item.index);
        const spot = icon.parent.mapToItem(item, icon.x, icon.y);
        const x = Math.floor(item.x + spot.x);
        const y = Math.floor(item.y + spot.y);
        const insets = main.dragInsets;
        insets[row] = Qt.point(x - Math.floor(item.x), y - Math.floor(item.y));
        icon.grabToImage(result => dir.addItemDragImage(row, x, y, icon.width, icon.height, result.image));
    }

    function generateDragImage() {
        main.dragInsets = {};
        for (var i = 0; i < gridView.count; i++) {
            var item = gridView.itemAtIndex(i);
            if (!item) {
                continue;
            }
            if (main.homeView && item.selected && !item.blank && item.iconArea && String(item.itemUrl).endsWith(".desktop")) {
                main.grabIconOnly(item);
            } else {
                item.updateDragImage();
            }
        }
    }

    Connections {
        target: dir
        function onPopupMenuAboutToShow(dropJob, mimeData, x, y) {
            if (root.isContainment && !Plasmoid.immutable) {
                root.processMimeData(mimeData, x, y, dropJob);
            }
        }




        function onSelectionDone() {
            main.generateDragImage();
        }
    }

    Connections {
        target: root
        function onExpandedChanged() {
            if (root.expanded && dir.status === Folder.FolderModel.Ready && !gridView.model) {
                gridView.model = positioner;
            }
        }
    }

    Binding {
        target: Plasmoid
        property: "busy"
        value: !gridView.model && dir.status === Folder.FolderModel.Listing
        restoreMode: Binding.RestoreBinding
    }

    function makeBackButton() {
        return Qt.createQmlObject("BackButtonItem {}", main);
    }

    function doCd(row) {
        history.push({ url: url, index: gridView.currentIndex, yPosition: gridView.visibleArea.yPosition});
        updateHistory();
        dir.cd(row);
        gridView.currentIndex = -1;
    }

    function doBack() {
        goingBack = true;
        gridView.currentIndex = -1;
        lastPosition = history.pop();
        url = lastPosition.url;
        updateHistory();
    }


    function updateHistory() {
        history = history;
    }

    Connections {
        target: root

        function onIsPopupChanged() {
            if (backButton === null && root.useListViewMode) {
                backButton = makeBackButton();
            } else if (backButton !== null) {
                backButton.destroy();
            }
        }
    }

    Folder.EventGenerator {
        id: eventGenerator
    }

    MouseEventListener {
        id: listener

        anchors {
            topMargin: backButton !== null ? backButton.height : undefined
            fill: parent
        }

        property alias hoveredItem: gridView.hoveredItem

        property Item pressedItem: null
        property int pressX: -1
        property int pressY: -1
        property int dragX: -1
        property int dragY: -1
        property var cPress: null
        property bool doubleClickInProgress: false
        property bool renameByLabelClickInitiated: false
        property real zoomPending: 0
        property real holdX: -1
        property real holdY: -1

        Timer {
            id: homeHold
            interval: 400
            onTriggered: main.showHomeOptions(listener.holdX, listener.holdY)
        }

        property bool iconPress: false

        Timer {
            id: iconHold
            interval: 300
            onTriggered: main.holdIcon(listener.pressedItem)
        }

        onWheelMoved: wheel => {
            if (!(wheel.modifiers & Qt.ControlModifier) || root.useListViewMode) {
                return;
            }
            zoomPending += wheel.delta;
            let size = Plasmoid.configuration.iconSize;
            while (Math.abs(zoomPending) >= 120) {
                size = Math.max(0, Math.min(6, size + (zoomPending > 0 ? 1 : -1)));
                zoomPending -= zoomPending > 0 ? 120 : -120;
            }
            if (size !== Plasmoid.configuration.iconSize) {
                Plasmoid.configuration.iconSize = size;
            }
        }

        acceptedButtons: {
            if (hoveredItem === null && main.isRootView) {
                return root.isPopup ? (Qt.LeftButton | Qt.MiddleButton | Qt.BackButton)
                    : main.homeView ? (Qt.LeftButton | Qt.RightButton) : Qt.LeftButton;
            }

            return root.isPopup ? (Qt.LeftButton | Qt.MiddleButton | Qt.RightButton | Qt.BackButton)
                : (Qt.LeftButton | Qt.RightButton);
        }

        hoverEnabled: true

        onPressXChanged: {
            cPress = mapToItem(gridView.contentItem, pressX, pressY);
        }

        onPressYChanged: {
            cPress = mapToItem(gridView.contentItem, pressX, pressY);
        }

        onPressed: mouse => {
            homeHold.stop();
            iconHold.stop();
            iconPress = false;
            main.homeHeld = false;
            main.iconSwallowClick = false;
            if (main.iconHeld) {
                main.settleIcon(false);
            }

            if (!scrollArea.viewport.contains(Qt.point(mouse.x, mouse.y))) {
                return;
            }



            if (editor && childAt(mouse.x, mouse.y) === editor) {
                return;
            }

            scrollArea.focus = true;

            if (mouse.buttons & Qt.BackButton) {
                if (root.isPopup && dir.resolvedUrl !== dir.resolve(Plasmoid.configuration.url)) {
                    doBack();
                    mouse.accepted = true;
                }

                return;
            }

            if (editor && childAt(mouse.x, mouse.y) !== editor) {
                editor.commit();
            }

            const mappedPos = mapToItem(gridView.contentItem, mouse.x, mouse.y)
            var index = gridView.indexAt(mappedPos.x, mappedPos.y);
            var indexItem = gridView.itemAtIndex(index);

            if (indexItem && indexItem.iconArea) {
                gridView.currentIndex = index;
                hoveredItem = indexItem;
            } else {
                gridView.currentIndex = -1
                hoveredItem = null;
            }

            if (mouse.source === Qt.MouseEventSynthesizedByQt) {
                if (gridView.hoveredItem && gridView.hoveredItem.toolTip.active) {
                    gridView.hoveredItem.toolTip.hideToolTip();
                }
            }

            pressX = mouse.x;
            pressY = mouse.y;

            if (!hoveredItem || hoveredItem.blank) {
                if (!gridView.ctrlPressed) {
                    gridView.currentIndex = -1;
                    previouslySelectedItemIndex = -1;
                    dir.clearSelection();
                }

                if (mouse.buttons & Qt.RightButton) {
                    clearPressState();

                    if (dir.usedByContainment && main.canHoldForOptions(mouse.x, mouse.y)) {
                        main.showHomeOptions(mouse.x, mouse.y);
                        mouse.accepted = true;
                    } else if (!dir.usedByContainment) {
                        dir.openContextMenu(main, mouse.modifiers);
                        mouse.accepted = true;
                    }
                } else if ((mouse.buttons & Qt.LeftButton) && main.canHoldForOptions(mouse.x, mouse.y)) {
                    holdX = mouse.x;
                    holdY = mouse.y;
                    homeHold.restart();
                }
            } else {
                pressedItem = hoveredItem;

                var pos = mapToItem(hoveredItem.actionsOverlay, mouse.x, mouse.y);

                if (!(pos.x <= hoveredItem.actionsOverlay.width && pos.y <= hoveredItem.actionsOverlay.height)) {
                    if (gridView.shiftPressed && gridView.currentIndex !== -1) {
                        positioner.setRangeSelected(gridView.anchorIndex, hoveredItem.index);
                    } else {

                        if (!gridView.ctrlPressed && !dir.isSelected(positioner.map(hoveredItem.index))) {
                            previouslySelectedItemIndex = -1;
                            dir.clearSelection();
                        }

                        if (gridView.ctrlPressed) {
                            dir.toggleSelected(positioner.map(hoveredItem.index));
                        } else {
                            dir.setSelected(positioner.map(hoveredItem.index));
                        }
                    }

                    gridView.currentIndex = hoveredItem.index;

                    if (mouse.buttons & Qt.RightButton) {
                        if (pressedItem.toolTip && pressedItem.toolTip.active) {
                            pressedItem.toolTip.hideToolTip();
                        }

                        clearPressState();

                        dir.openContextMenu(hoveredItem, mouse.modifiers);
                        mouse.accepted = true;
                    } else if ((mouse.buttons & Qt.LeftButton) && main.holdsIcons
                               && !gridView.ctrlPressed && !gridView.shiftPressed) {
                        iconPress = true;
                        main.requestEntry(String(pressedItem.itemUrl));
                        iconHold.restart();
                    }
                }
            }

            main.pressed();
        }

        onCanceled: pressCanceled()

        onReleased: mouse => {
            homeHold.stop();
            iconHold.stop();
            if (main.homeHeld) {
                pressCanceled();
                return;
            }
            if (main.iconHeld) {
                main.iconSwallowClick = true;
                main.settleIcon(true);
                pressCanceled();
                return;
            }

            if (!gridView.cachedRectangleSelection && hoveredItem && !hoveredItem.blank && mouse.button !== Qt.RightButton) {
                var pos = mapToItem(hoveredItem.actionsOverlay, mouse.x, mouse.y);
                if (!(pos.x <= hoveredItem.actionsOverlay.width && pos.y <= hoveredItem.actionsOverlay.height)
                    && (!(gridView.shiftPressed && gridView.currentIndex !== -1) && !gridView.ctrlPressed)) {
                        dir.clearSelection();
                        dir.setSelected(positioner.map(hoveredItem.index));
                }
            }
            pressCanceled();
        }

        onPressAndHold: mouse => {
            if (main.holdsIcons) {
                return;
            }
            if (mouse.source === Qt.MouseEventSynthesizedByQt) {
                if (pressedItem) {
                    if (pressedItem.toolTip && pressedItem.toolTip.active) {
                        pressedItem.toolTip.hideToolTip();
                    }
                }
                clearPressState();
                if (hoveredItem) {
                    dir.openContextMenu(hoveredItem, mouse.modifiers);
                }
            }
        }

        onClicked: mouse => {
            clearPressState();

            if (main.iconSwallowClick) {
                main.iconSwallowClick = false;
                return;
            }

            if (main.homeHeld) {
                main.homeHeld = false;
                return;
            }

            if (mouse.button === Qt.RightButton ||
                (editor && childAt(mouse.x, mouse.y) === editor)) {
                return;
            }

            if (!hoveredItem || hoveredItem.blank || gridView.currentIndex === -1 || gridView.ctrlPressed || gridView.shiftPressed) {

                eventGenerator.sendMouseEvent(root, Folder.EventGenerator.MouseButtonPress, mouse.x, mouse.y, mouse.button, mouse.buttons, mouse.modifiers);
                return;
            }

            var pos = mapToItem(hoveredItem, mouse.x, mouse.y);






            if (pos.x < 0 || pos.x > hoveredItem.width || pos.y < 0 || pos.y > hoveredItem.height) {
                hoveredItem = null;
                previouslySelectedItemIndex = -1;
                dir.clearSelection();

                return;


            } else if (hoveredItem.popupDialog) {
                hoveredItem.closePopup();

                return;
            }

            pos = mapToItem(hoveredItem.actionsOverlay, mouse.x, mouse.y);

            if (!(pos.x <= hoveredItem.actionsOverlay.width && pos.y <= hoveredItem.actionsOverlay.height)) {

                if (mouse.button === Qt.LeftButton && main.homeView && main.isGroup(hoveredItem)) {
                    const group = hoveredItem;
                    doubleClickInProgress = false;
                    doubleClickTimer.stop();
                    renameByLabelClickInitiated = false;
                    previouslySelectedItemIndex = -1;
                    hoveredItem = null;
                    main.openGroup(group);
                    return;
                }

                renameByLabelClickInitiated = (pos.x > hoveredItem.labelArea.x
                    && pos.x <= hoveredItem.labelArea.x + hoveredItem.labelArea.width
                    && pos.y > hoveredItem.labelArea.y
                    && pos.y <= hoveredItem.labelArea.y + hoveredItem.labelArea.height
                    && previouslySelectedItemIndex === gridView.currentIndex
                    && gridView.currentIndex !== -1
                    && !Qt.styleHints.singleClickActivation
                    && Plasmoid.configuration.renameInline
                )



                if (Qt.styleHints.singleClickActivation || doubleClickInProgress || mouse.source === Qt.MouseEventSynthesizedByQt) {
                    doubleClickInProgress = false
                    var enter = root.useListViewMode && mouse.button === Qt.LeftButton && hoveredItem.isDir;
                    var func = enter ? doCd : dir.run;

                    if (!enter) {
                        main.prepareLaunch(hoveredItem.itemUrl, hoveredItem.iconArea);
                    }
                    func(positioner.map(gridView.currentIndex));
                    previouslySelectedItemIndex = gridView.currentIndex;
                    hoveredItem = null;
                } else {

                    doubleClickInProgress = true;
                    doubleClickTimer.interval = Qt.styleHints.mouseDoubleClickInterval;
                    doubleClickTimer.start();
                    previouslySelectedItemIndex = gridView.currentIndex;
                }
            }
        }

        onPositionChanged: mouse => {
            if (homeHold.running && Math.hypot(mouse.x - holdX, mouse.y - holdY) > 16) {
                homeHold.stop();
            }
            if (main.homeHeld) {
                return;
            }
            if (main.iconHeld) {
                if (pressX === -1) {
                    return;
                }
                liftShift.x = mouse.x - pressX;
                liftShift.y = mouse.y - pressY;
                if (Math.hypot(liftShift.x, liftShift.y) > 16 && pressedItem !== null
                        && dir.isSelected(positioner.map(pressedItem.index))) {
                    main.frameItem = null;
                    main.iconDragging = true;
                    iconMenu.closeNow();
                    main.settleIcon(false);
                    pressedItem.toolTip.hideToolTip();
                    dragX = mouse.x;
                    dragY = mouse.y;
                    gridView.verticalDropHitscanOffset = pressedItem.iconArea.y + (pressedItem.iconArea.height / 2);
                    main.springBegin(pressedItem, mouse.x, mouse.y);
                    dir.dragSelected(mouse.x, mouse.y);
                    dragX = -1;
                    dragY = -1;
                    clearPressState();
                }
                return;
            }
            if (iconPress) {
                if (iconHold.running) {
                    const held = pressedItem ? mapToItem(pressedItem, mouse.x, mouse.y) : null;
                    if (!held || held.x < -8 || held.y < -8 || held.x > pressedItem.width + 8 || held.y > pressedItem.height + 8) {
                        iconHold.stop();
                        main.iconSwallowClick = true;
                    }
                }
                return;
            }
            gridView.ctrlPressed = (mouse.modifiers & Qt.ControlModifier);
            gridView.shiftPressed = (mouse.modifiers & Qt.ShiftModifier);

            const mappedPos = mapToItem(gridView.contentItem, mouse.x, mouse.y)
            var item = gridView.itemAt(mappedPos.x, mappedPos.y);
            var leftEdge = Math.min(gridView.contentX, gridView.originX);

            if (!item || item.blank) {
                if (gridView.hoveredItem && !root.containsDrag && (!dialog || !dialog.containsDrag) && !gridView.hoveredItem.popupDialog) {
                    gridView.hoveredItem = null;
                }
            } else {
                var fPos = mapToItem(item.frame, mouse.x, mouse.y);

                if (fPos.x < 0 || fPos.y < 0 || fPos.x > item.frame.width || fPos.y > item.frame.height) {
                    gridView.hoveredItem = null;
                }
            }


            if (pressX !== -1) {
                gridView.scrollLeft = (mouse.x <= 0 && gridView.contentX > leftEdge);
                gridView.scrollRight = (mouse.x >= gridView.width
                    && gridView.contentX < gridView.contentItem.width - gridView.width);
                gridView.scrollUp = (mouse.y <= 0 && gridView.contentY > 0);
                gridView.scrollDown = (mouse.y >= gridView.height
                    && gridView.contentY < gridView.contentItem.height - gridView.height);
            }


            if (main.rubberBand) {
                var rB = main.rubberBand;
                var cPos = mapToItem(gridView.contentItem, mouse.x, mouse.y);

                if (cPos.x < cPress.x) {
                    rB.x = Math.max(leftEdge, cPos.x);
                    rB.width = Math.abs(rB.x - cPress.x);
                } else {
                    rB.x = cPress.x;
                    var ceil = Math.max(gridView.width, gridView.contentItem.width) + leftEdge;
                    rB.width = Math.min(ceil - rB.x, Math.abs(rB.x - cPos.x));
                }

                if (cPos.y < cPress.y) {
                    rB.y = Math.max(0, cPos.y);
                    rB.height = Math.abs(rB.y - cPress.y);
                } else {
                    rB.y = cPress.y;
                    var ceil = Math.max(gridView.height, gridView.contentItem.height);
                    rB.height = Math.min(ceil - rB.y, Math.abs(rB.y - cPos.y));
                }



                rB.width = Math.max(1, rB.width);
                rB.height = Math.max(1, rB.height);

                Qt.callLater(gridView.rectangleSelect, rB.x, rB.y, rB.width, rB.height, main.rubberBand);

                return;
            }


            if (pressX !== -1 && root.isDrag(pressX, pressY, mouse.x, mouse.y)) {
                if (pressedItem !== null && dir.isSelected(positioner.map(pressedItem.index))) {
                    pressedItem.toolTip.hideToolTip();
                    dragX = mouse.x;
                    dragY = mouse.y;
                    gridView.verticalDropHitscanOffset = pressedItem.iconArea.y + (pressedItem.iconArea.height / 2);
                    dir.dragSelected(mouse.x, mouse.y);
                    dragX = -1;
                    dragY = -1;
                    clearPressState();
                } else {

                    if (root.useListViewMode || (editor && editor.targetItem)) {
                        return;
                    }

                    dir.pinSelection();
                    main.rubberBand = rubberBandObject.createObject(gridView.contentItem, {x: cPress.x, y: cPress.y});
                    gridView.interactive = false;
                }
            }
        }

        Component {
            id: rubberBandObject

            Folder.RubberBand {
                id: rubberBand

                width: 0
                height: 0
                z: 99999

                function close() {
                    opacityAnimation.restart();
                }

                OpacityAnimator {
                    id: opacityAnimation
                    target: rubberBand
                    to: 0
                    from: 1
                    duration: Kirigami.Units.shortDuration





                    easing {
                        bezierCurve: [0.4, 0.0, 1, 1]
                        type: Easing.Bezier
                    }

                    onFinished: {
                        rubberBand.visible = false;
                        rubberBand.enabled = false;


                        main.generateDragImage();
                        rubberBand.destroy();
                    }
                }
            }
        }

        onContainsMouseChanged: {
            if (!containsMouse && !main.rubberBand) {
                clearPressState();
            }
        }

        onHoveredItemChanged: {
            doubleClickInProgress = false;

            if (!hoveredItem) {
                hoverActivateTimer.stop();
            }
        }

        function pressCanceled() {
            homeHold.stop();
            iconHold.stop();
            if (main.iconHeld) {
                main.settleIcon(true);
            }
            if (main.rubberBand) {
                main.rubberBand.close();
                main.rubberBand = null;

                gridView.interactive = true;
                gridView.cachedRectangleSelection = null;
                dir.unpinSelection();
            }

            clearPressState();
            gridView.cancelAutoscroll();
        }

        function clearPressState() {
            iconHold.stop();
            iconPress = false;
            pressedItem = null;
            pressX = -1;
            pressY = -1;
        }

        Timer {
            id: doubleClickTimer

            onTriggered: {
                if (listener.renameByLabelClickInitiated && listener.doubleClickInProgress) {
                    main.rename()
                }
                listener.renameByLabelClickInitiated = false
                listener.doubleClickInProgress = false;
            }
        }

        Timer {
            id: hoverActivateTimer

            interval: root.hoverActivateDelay

            onTriggered: {
                if (!hoveredItem) {
                    return;
                }

                if (root.useListViewMode) {
                    doCd(index);
                } else if (Plasmoid.configuration.popups) {
                    hoveredItem.openPopup();
                }
            }
        }

        FocusScope {
            id: scrollArea

            anchors.fill: parent

            focus: true

            property bool ready: false
            readonly property int viewportWidth: scrollArea.ready && viewport ? Math.ceil(viewport.width) : 0
            readonly property int viewportHeight: scrollArea.ready && viewport ? Math.ceil(viewport.height) : 0
            readonly property Flickable viewport: gridView

            Component.onCompleted: {
                scrollArea.ready = true;
            }

            GridView {
                id: gridView
                clip: true
                anchors.fill: parent

                WheelHandler {
                    property real travel: 0
                    target: null
                    acceptedDevices: PointerDevice.TouchPad
                    enabled: root.isContainment && main.isRootView
                    onWheel: event => {
                        const delta = event.pixelDelta.y !== 0 ? event.pixelDelta.y : event.angleDelta.y / 8;
                        const up = event.inverted ? delta < 0 : delta > 0;
                        if (up && Math.abs(delta) > Math.abs(event.pixelDelta.x)) {
                            travel += Math.abs(delta);
                            if (travel > 80) {
                                travel = 0;
                                LauncherState.requestOpen(Screen.name);
                            }
                        } else {
                            travel = 0;
                        }
                    }
                }

                property bool isRootView: false

                property int iconSize: makeIconSize()
                property int verticalDropHitscanOffset: 0

                property Item hoveredItem: null

                property int anchorIndex: 0
                property bool ctrlPressed: false
                property bool shiftPressed: false

                property bool overflowing: {


                    let widthOverflow =  visibleArea.widthRatio > 0.0 && visibleArea.widthRatio < 1.0
                    let heightOverflow = visibleArea.heightRatio > 0.0 && visibleArea.heightRatio < 1.0
                    return widthOverflow || heightOverflow
                }

                property bool scrollLeft: false
                property bool scrollRight: false
                property bool scrollUp: false
                property bool scrollDown: false

                property var cachedRectangleSelection: null

                currentIndex: -1

                keyNavigationWraps: false
                boundsBehavior: Flickable.StopAtBounds
                focus: true

                PlasmaComponents.ScrollBar.vertical: PlasmaComponents.ScrollBar {
                    id: verticalScrollBar
                }
                PlasmaComponents.ScrollBar.horizontal: PlasmaComponents.ScrollBar {}

                function calcExtraSpacing(cellSize, containerSize) {
                    var availableColumns = Math.floor(containerSize / cellSize);
                    var extraSpacing = 0;
                    if (availableColumns > 0) {
                        var allColumnSize = availableColumns * cellSize;
                        var extraSpace = Math.max(containerSize - allColumnSize, 0);
                        extraSpacing = extraSpace / availableColumns;
                    }
                    return Math.floor(extraSpacing);
                }

                cellWidth: {
                    if (main.homeView && !root.useListViewMode && main.homeRect.width > 0) {
                        return main.homeCellWidth;
                    }
                    if (root.useListViewMode) {
                        return gridView.width - (verticalScrollBar.visible ? verticalScrollBar.width : 0);
                    } else {
                        var iconWidth = iconSize + (2 * Kirigami.Units.gridUnit) + (2 * Kirigami.Units.smallSpacing);
                        if (root.isContainment && isRootView && scrollArea.viewportWidth > 0) {
                            var minIconWidth = Math.max(iconWidth, Kirigami.Units.iconSizes.small * ((Plasmoid.configuration.labelWidth * 2) + 4) + Kirigami.Units.gridUnit / 2);
                            var extraWidth = calcExtraSpacing(minIconWidth, scrollArea.viewportWidth);
                            return minIconWidth + extraWidth;
                        } else {
                            return iconWidth;
                        }
                    }
                }

                cellHeight: {
                    if (main.homeView && !root.useListViewMode && main.homeRect.height > 0) {
                        return main.homeCellHeight;
                    }
                    if (root.useListViewMode) {
                        return Math.ceil((Math.max(Kirigami.Units.iconSizes.sizeForLabels, iconSize)
                            + Math.max(highlightItemSvg.margins.top + highlightItemSvg.margins.bottom,
                            listItemSvg.margins.top + listItemSvg.margins.bottom)) / 2) * 2;
                    } else {

                        var iconHeight = iconSize + (Kirigami.Units.gridUnit * Plasmoid.configuration.textLines) + (Kirigami.Units.smallSpacing * 3);
                        if (root.isContainment && isRootView && scrollArea.viewportHeight > 0) {
                            var extraHeight = calcExtraSpacing(iconHeight, scrollArea.viewportHeight);
                            return iconHeight + extraHeight;
                        } else {
                            return iconHeight;
                        }
                    }
                }

                delegate: FolderItemDelegate {
                    id: cell

                    readonly property string itemUrl: model.blank ? "" : String(model.url)
                    readonly property var itemIcon: model.blank ? null : model.decoration
                    property var groupApps: []
                    property int groupHidden: -1
                    property bool groupLanding: false
                    readonly property bool groupItem: groupApps.length > 0
                    property var groupEntries: []
                    readonly property bool dotted: groupItem ? groupEntries.some(entry => homeDots.has(entry))
                                                             : homeDots.has(homeDots.entryOf(itemUrl))

                    function popDot(): void {
                        cellDot.popIn();
                    }

                    function readGroup(): void {
                        const url = cell.itemUrl;
                        const data = url.endsWith(".desktop") ? KernoraSystem.AppGroups.group(url) : null;
                        const list = data && data.file && data.apps ? data.apps : [];
                        cell.groupApps = list.map(app => String(app.icon || ""));
                        cell.groupEntries = list.map(app => homeDots.entryOf(String(app.id || "")));
                    }

                    width: gridView.cellWidth
                    height: gridView.cellHeight
                    Accessible.name: homeDots.label(homeDots.entryOf(itemUrl), name)

                    Binding {
                        target: cell.label
                        property: "maximumLineCount"
                        value: 1
                        when: main.homeView && cell.label !== null
                        restoreMode: Binding.RestoreBindingOrValue
                    }

                    onItemUrlChanged: cell.readGroup()
                    onItemIconChanged: cell.readGroup()
                    Component.onCompleted: cell.readGroup()

                    Binding {
                        target: cell.iconArea
                        property: "source"
                        value: ""
                        when: cell.groupItem && cell.iconArea !== null
                        restoreMode: Binding.RestoreBinding
                    }

                    Binding {
                        target: cell.frame ? cell.frame.iconShadow : null
                        property: "visible"
                        value: false
                        when: cell.groupItem || cell.groupLanding
                        restoreMode: Binding.RestoreBindingOrValue
                    }

                    GroupIcon {
                        parent: cell.iconArea
                        width: parent ? parent.width : 0
                        height: parent ? parent.height : 0
                        visible: cell.groupItem && parent !== null
                        apps: cell.groupApps
                        shape: String(iconShape.value)
                        hidden: cell.groupHidden
                    }

                    MNotificationDot {
                        id: cellDot
                        parent: cell.iconArea
                        anchors.fill: parent
                        z: 1
                        iconSize: !parent ? 0 : cell.groupItem ? Math.min(parent.width, parent.height)
                                                               : Math.min(parent.paintedWidth, parent.paintedHeight)
                        shape: homeDots.shape
                        dotted: cell.dotted
                        accept: cell.groupItem && groupCreate.placed === cell ? groupCreate.grow : 0
                        suppressed: main.liftedItem === cell || (iconMenu.shown && main.frameItem === cell)
                                    || (dir.dragging && cell.selected) || main.launchedIcon === cell.iconArea
                    }
                }

                onContentXChanged: {
                    if (hoveredItem) {
                        hoverActivateTimer.stop();
                    }

                    cancelRename();

                    dir.setDragHotSpotScrollOffset(contentX, contentY);

                    if (contentX === 0) {
                        scrollLeft = false;
                    }

                    if (contentX === contentItem.width - width) {
                        scrollRight = false;
                    }


                    if (main.rubberBand) {
                        var rB = main.rubberBand;

                        if (scrollLeft) {
                            rB.x = Math.min(gridView.contentX, gridView.originX);
                            rB.width = listener.cPress.x;
                        }

                        if (scrollRight) {
                            var lastCol = gridView.contentX + gridView.width;
                            rB.width = lastCol - rB.x;
                        }

                        Qt.callLater(gridView.rectangleSelect, rB.x, rB.y, rB.width, rB.height, main.rubberBand);
                    }
                }

                onContentYChanged: {
                    if (hoveredItem) {
                        hoverActivateTimer.stop();
                    }

                    cancelRename();

                    dir.setDragHotSpotScrollOffset(contentX, contentY);

                    if (contentY === 0) {
                        scrollUp = false;
                    }

                    if (contentY === contentItem.height - height) {
                        scrollDown = false;
                    }


                    if (main.rubberBand) {
                        var rB = main.rubberBand;

                        if (scrollUp) {
                            rB.y = 0;
                            rB.height = listener.cPress.y;
                        }

                        if (scrollDown) {
                            var lastRow = gridView.contentY + gridView.height;
                            rB.height = lastRow - rB.y;
                        }

                        Qt.callLater(gridView.rectangleSelect, rB.x, rB.y, rB.width, rB.height, main.rubberBand);
                    }
                }

                onScrollLeftChanged: {
                    if (scrollLeft && gridView.visibleArea.widthRatio < 1.0) {
                        smoothX.enabled = true;
                        contentX = (gridView.flow === GridView.FlowLeftToRight) ? gridView.contentX : gridView.originX;
                    } else {
                        contentX = contentX;
                        smoothX.enabled = false;
                    }
                }

                onScrollRightChanged: {
                    if (scrollRight && gridView.visibleArea.widthRatio < 1.0) {
                        smoothX.enabled = true;
                        contentX = ((gridView.flow === GridView.FlowLeftToRight) ? gridView.contentX : gridView.originX)
                            + (contentItem.width - width);
                    } else {
                        contentX = contentX;
                        smoothX.enabled = false;
                    }
                }

                onScrollUpChanged: {
                    if (scrollUp && gridView.visibleArea.heightRatio < 1.0) {
                        smoothY.enabled = true;
                        contentY = 0;
                    } else {
                        contentY = contentY;
                        smoothY.enabled = false;
                    }
                }

                onScrollDownChanged: {
                    if (scrollDown && gridView.visibleArea.heightRatio < 1.0) {
                        smoothY.enabled = true;
                        contentY = contentItem.height - height;
                    } else {
                        contentY = contentY;
                        smoothY.enabled = false;
                    }
                }

                onCurrentIndexChanged: {
                    positionViewAtIndex(currentIndex, GridView.Contain);
                }

                onCachedRectangleSelectionChanged: {
                    if (cachedRectangleSelection === null) {
                        return;
                    }

                    if (cachedRectangleSelection.length) {


                        currentIndex = cachedRectangleSelection[0];
                    }

                    dir.updateSelection(cachedRectangleSelection.map(row => positioner.map(row)),
                        gridView.ctrlPressed);
                }

                function makeIconSize() {
                    if (root.useListViewMode) {
                        return Kirigami.Units.iconSizes.small;
                    }

                    return FolderTools.iconSizeFromTheme(Plasmoid.configuration.iconSize);
                }

                function updateSelection(modifier) {
                    if (modifier & Qt.ShiftModifier) {
                        positioner.setRangeSelected(anchorIndex, currentIndex);
                    } else {
                        dir.clearSelection();
                        dir.setSelected(positioner.map(currentIndex));
                        if (currentIndex === -1) {
                            previouslySelectedItemIndex = -1;
                        }
                        previouslySelectedItemIndex = currentIndex;
                    }
                }

                function cancelAutoscroll() {
                    scrollLeft = false;
                    scrollRight = false;
                    scrollUp = false;
                    scrollDown = false;
                }

                function rectangleSelect(x, y, width, height, rubberBand) {
                    var rows = (gridView.flow === GridView.FlowLeftToRight);
                    var axis = rows ? gridView.width : gridView.height;
                    var step = rows ? cellWidth : cellHeight;
                    var perStripe = Math.floor(axis / step);
                    var stripes = Math.ceil(gridView.count / perStripe);
                    var cWidth = gridView.cellWidth - (2 * Kirigami.Units.smallSpacing);
                    var cHeight = gridView.cellHeight - (2 * Kirigami.Units.smallSpacing);
                    var midWidth = gridView.cellWidth / 2;
                    var midHeight = gridView.cellHeight / 2;
                    var indices = [];

                    for (var s = 0; s < stripes; s++) {
                        for (var i = 0; i < perStripe; i++) {
                            var index = (s * perStripe) + i;

                            if (index >= gridView.count) {
                                break;
                            }

                            if (positioner.isBlank(index)) {
                                continue;
                            }

                            var itemX = ((rows ? i : s) * gridView.cellWidth);
                            var itemY = ((rows ? s : i) * gridView.cellHeight);

                            if (gridView.effectiveLayoutDirection === Qt.RightToLeft) {
                                itemX -= (rows ? gridView.contentX : gridView.originX);
                                itemX += cWidth;
                                itemX = (rows ? gridView.width : gridView.contentItem.width) - itemX;
                            }



                            if (rubberBand.intersects(Qt.rect(itemX + Kirigami.Units.smallSpacing, itemY + Kirigami.Units.smallSpacing,
                                cWidth, cHeight))) {
                                var item = gridView.contentItem.childAt(itemX + midWidth, itemY + midHeight);



                                if (item && item.iconArea) {
                                    var iconRect = Qt.rect(itemX + item.iconArea.x, itemY + item.iconArea.y,
                                        item.iconArea.width, item.iconArea.height);

                                    if (rubberBand.intersects(iconRect)) {
                                        indices.push(index);
                                        continue;
                                    }

                                    var labelRect = Qt.rect(itemX + item.labelArea.x, itemY + item.labelArea.y,
                                        item.labelArea.width, item.labelArea.height);

                                    if (rubberBand.intersects(labelRect)) {
                                        indices.push(index);
                                        continue;
                                    }
                                } else {

                                    indices.push(index);
                                }
                            }
                        }
                    }

                    gridView.cachedRectangleSelection = indices;
                }

                function runOrCdSelected() {
                    if (currentIndex !== -1 && dir.hasSelection()) {
                        if (root.useListViewMode && currentItem.isDir) {
                            doCd(positioner.map(currentIndex));
                        } else if (currentItem && main.openGroup(currentItem)) {
                            return;
                        } else {
                            if (currentItem) {
                                main.prepareLaunch(currentItem.itemUrl, currentItem.iconArea);
                            }
                            dir.runSelected();
                        }
                    }
                }

                Behavior on contentX { id: smoothX; enabled: false; SmoothedAnimation { velocity: 700 } }
                Behavior on contentY { id: smoothY; enabled: false; SmoothedAnimation { velocity: 700 } }

                Keys.onReturnPressed: event => {
                    if (event.modifiers === Qt.AltModifier) {
                        dir.openPropertiesDialog();
                    } else {
                        runOrCdSelected();
                    }
                }

                Keys.onEnterPressed: event => Keys.returnPressed(event)

                Keys.onMenuPressed: event => {
                    if (currentIndex !== -1 && dir.hasSelection() && currentItem) {
                        dir.setSelected(positioner.map(currentIndex));
                        dir.openContextMenu(currentItem.frame, event.modifiers);
                    } else {

                        event.accepted = false;
                    }
                }

                Keys.onEscapePressed: event => {
                    if (!editor || !editor.targetItem) {
                        previouslySelectedItemIndex = -1;
                        dir.clearSelection();
                        event.accepted = false;
                    }
                }

                Folder.ShortCut {
                    Component.onCompleted: {
                        installAsEventFilterFor(gridView);
                    }

                    onDeleteFile: {
                        dir.deleteSelected();
                    }

                    onRenameFile: {
                        rename();
                    }

                    onMoveToTrash: {
                        const action = dir.action("trash");
                        if (action && action.enabled) {
                            action.trigger();
                        }
                    }

                    onCreateFolder: {
                        model.createFolder();
                    }
                }

                Keys.onPressed: event => {
                    event.accepted = true;

                    if (event.key === Qt.Key_Control) {
                        ctrlPressed = true;
                    } else if (event.key === Qt.Key_Shift) {
                        shiftPressed = true;

                        if (currentIndex !== -1) {
                            anchorIndex = currentIndex;
                        }
                    } else if (event.key === Qt.Key_Home) {
                        currentIndex = 0;
                        updateSelection(event.modifiers);
                    } else if (event.key === Qt.Key_End) {
                        currentIndex = count - 1;
                        updateSelection(event.modifiers);
                    } else if (event.matches(StandardKey.Copy)) {
                        dir.copy();
                    } else if (event.matches(StandardKey.Paste)) {
                        dir.paste();
                    } else if (event.matches(StandardKey.Cut)) {
                        dir.cut();
                    } else if (event.matches(StandardKey.Undo)) {
                        dir.undo();
                    } else if (event.matches(StandardKey.Refresh)) {
                        dir.refresh();
                    } else if (event.matches(StandardKey.SelectAll)) {
                        positioner.setRangeSelected(0, count - 1);
                    } else {
                        event.accepted = false;
                    }
                }

                Keys.onReleased: event => {
                    if (event.key === Qt.Key_Control) {
                        ctrlPressed = false;
                    } else if (event.key === Qt.Key_Shift) {
                        shiftPressed = false;
                        anchorIndex = 0;
                    }
                }

                Keys.onLeftPressed: event => {
                    if (root.isPopup && root.useListViewMode) {
                        if (dir.resolvedUrl !== dir.resolve(Plasmoid.configuration.url)) {
                            doBack();
                        }
                    } else if (positioner.enabled) {
                        var newIndex = positioner.nearestItem(currentIndex,
                            FolderTools.effectiveNavDirection(gridView.flow, gridView.effectiveLayoutDirection, Qt.LeftArrow));

                        if (newIndex !== -1) {
                            currentIndex = newIndex;
                            updateSelection(event.modifiers);
                        }
                    } else {
                        var oldIndex = currentIndex;

                        moveCurrentIndexLeft();

                        if (oldIndex === currentIndex) {
                            return;
                        }

                        updateSelection(event.modifiers);
                    }
                }

                Keys.onRightPressed: event => {
                    if (root.isPopup && root.useListViewMode) {
                        if (currentIndex !== -1 && dir.hasSelection() && currentItem.isDir) {
                            doCd(positioner.map(currentIndex));
                        }
                    } else if (positioner.enabled) {
                        var newIndex = positioner.nearestItem(currentIndex,
                            FolderTools.effectiveNavDirection(gridView.flow, gridView.effectiveLayoutDirection, Qt.RightArrow));

                        if (newIndex !== -1) {
                            currentIndex = newIndex;
                            updateSelection(event.modifiers);
                        }
                    } else {
                        var oldIndex = currentIndex;

                        moveCurrentIndexRight();

                        if (oldIndex === currentIndex) {
                            return;
                        }

                        updateSelection(event.modifiers);
                    }
                }

                Keys.onUpPressed: event => {
                    if (positioner.enabled) {
                        var newIndex = positioner.nearestItem(currentIndex,
                            FolderTools.effectiveNavDirection(gridView.flow, gridView.effectiveLayoutDirection, Qt.UpArrow));

                        if (newIndex !== -1) {
                            currentIndex = newIndex;
                            updateSelection(event.modifiers);
                        }
                    } else {
                        var oldIndex = currentIndex;

                        moveCurrentIndexUp();

                        if (oldIndex === currentIndex) {
                            return;
                        }

                        updateSelection(event.modifiers);
                    }
                }

                Keys.onDownPressed: event => {
                    if (positioner.enabled) {
                        var newIndex = positioner.nearestItem(currentIndex,
                            FolderTools.effectiveNavDirection(gridView.flow, gridView.effectiveLayoutDirection, Qt.DownArrow));

                        if (newIndex !== -1) {
                            currentIndex = newIndex;
                            updateSelection(event.modifiers);
                        }
                    } else {
                        var oldIndex = currentIndex;

                        moveCurrentIndexDown();

                        if (oldIndex === currentIndex) {
                            return;
                        }

                        updateSelection(event.modifiers);
                    }
                }

                Keys.onBackPressed: event => {
                    if (root.isPopup && dir.resolvedUrl !== dir.resolve(Plasmoid.configuration.url)) {
                        doBack();
                    }
                }

                Connections {
                    target: Plasmoid.configuration

                    function onIconSizeChanged() {
                        gridView.iconSize = gridView.makeIconSize();
                    }

                    function onViewModeChanged() {
                        gridView.iconSize = gridView.makeIconSize();
                    }

                    function onUrlChanged() {
                        history = [];
                        updateHistory();
                    }
                }
            }

            Kirigami.InlineMessage {
                width: parent.width / 2.0
                anchors.horizontalCenter: parent.horizontalCenter
                type: Kirigami.MessageType.Warning
                text: i18nc("@info",
                    "There are a lot of files and folders on the desktop. This can cause bugs and performance issues. Please consider moving some of them elsewhere.")

                visible: isRootView && gridView.count > 2048
            }
        }

        Folder.WheelInterceptor {
            anchors.fill: parent

            enabled: root.isContainment && !gridView.overflowing
            destination: root
        }

        Folder.FolderModel {
            id: dir

            usedByContainment: root.isContainment && main.isRootView
            sortDesc: Plasmoid.configuration.sortDesc
            sortDirsFirst: Plasmoid.configuration.sortDirsFirst
            parseDesktopFiles: (Plasmoid.configuration.url === "desktop:/")
            previews: Plasmoid.configuration.previews
            previewPlugins: Plasmoid.configuration.previewPlugins
            applet: Plasmoid

            onListingCompleted: {
                if (!gridView.model && root.expanded) {
                    gridView.model = positioner;
                    gridView.currentIndex = isPopup ? 0 : -1;
                } else if (goingBack) {
                    goingBack = false;
                    gridView.currentIndex = Math.min(lastPosition.index, gridView.count - 1);
                    setSelected(positioner.map(gridView.currentIndex));
                    gridView.contentY = lastPosition.yPosition * gridView.contentHeight;
                }
            }

            onMove: (x, y, urls) => {
                var rows = (gridView.flow === GridView.FlowLeftToRight);
                var axis = rows ? gridView.width : gridView.height;
                var step = rows ? cellWidth : cellHeight;
                var perStripe = Math.floor(axis / step);
                var dropPos = mapToItem(gridView.contentItem, x, y);
                var leftEdge = Math.min(gridView.contentX, gridView.originX);

                var moves = []
                var itemX = -1;
                var itemY = -1;
                var col = -1;
                var row = -1;
                var from = -1;
                var to = -1;

                for (var i = 0; i < urls.length; i++) {
                    from = positioner.indexForUrl(urls[i]);
                    to = -1;

                    if (from === -1) {
                        continue;
                    }

                    var offset = main.dragOffset(positioner.map(from));

                    if (offset.x === -1) {
                        continue;
                    }

                    itemX = dropPos.x + offset.x + (listener.dragX % cellWidth) + (cellWidth / 2);
                    itemY = dropPos.y + offset.y + (listener.dragY % cellHeight) + gridView.verticalDropHitscanOffset;

                    if (gridView.effectiveLayoutDirection === Qt.RightToLeft) {
                        itemX -= (rows ? gridView.contentX : gridView.originX);
                        itemX = (rows ? gridView.width : gridView.contentItem.width) - itemX;
                    }

                    col = Math.floor(itemX / gridView.cellWidth);
                    row = Math.floor(itemY / gridView.cellHeight);

                    if ((rows ? col : row) < perStripe) {
                        to = ((rows ? row : col) * perStripe) + (rows ? col : row);

                        if (to < 0) {
                            return;
                        }
                    }

                    if (from !== to) {
                        moves.push(from);
                        moves.push(to);
                    }
                }

                if (moves.length) {


                    gridView.currentIndex = positioner.move(moves);
                    iconLayout.remember();
                    gridView.forceLayout();
                }

                previouslySelectedItemIndex = -1;
            }
        }

        KernoraIconLayout {
            id: iconLayout
            appletsLayout: isContainment && main.isRootView ? root.appletsLayout : null
            grid: gridView
            positioner: positioner
            directory: dir
            sorted: main.sortMode !== -1
        }

        Folder.Positioner {
            id: positioner

            enabled: isContainment && (sortMode === -1 || iconLayout.active)
            applet: sortMode === -1 ? main.positionerApplet : null

            folderModel: dir

            perStripe: Math.floor((gridView.flow === GridView.FlowLeftToRight)
                ? (gridView.width / gridView.cellWidth)
                : (gridView.height / gridView.cellHeight))
        }

        Folder.ItemViewAdapter {
            id: viewAdapter

            adapterView: gridView
            adapterModel: positioner
            adapterIconSize: gridView.iconSize * 2
            adapterVisibleArea: Qt.rect(gridView.contentX, gridView.contentY, gridView.contentWidth, gridView.contentHeight)

            Component.onCompleted: {
                gridView.movementStarted.connect(viewAdapter.viewScrolled);
                dir.viewAdapter = viewAdapter;
            }
        }

        Component {
            id: editorComponent

            RenameEditor {
                id: editor

                visible: false

                onCommit: {
                    if (targetItem) {
                        dir.rename(positioner.map(targetItem.index), text);
                        targetItem = null;
                        gridView.forceActiveFocus();
                    }
                }

                onVisibleChanged: {
                    if (root.visible) {
                        focus = true;
                    } else {
                        scrollArea.focus = true;
                    }
                }
            }
        }

        Component.onCompleted: {
            dir.requestRename.connect(rename);
        }
    }

    StatusBarProbe {
        active: root.isContainment && main.isRootView
        wallpaper: root.wallpaper ?? null
        desktop: root
        strip: root.availableScreenRect ? root.availableScreenRect.y : 0
    }

    Component.onCompleted: {
        if (backButton === null && root.useListViewMode) {
            backButton = makeBackButton();
        }
        if (main.keepsLaunchers) {
            launcherTidy.restart();
        }
        if (main.homeView) {
            widgetTidy.restart();
        }
        if (oneGrid.value !== true && String(oneGrid.value) !== "true") {
            main.gridLegacy = main.readGridLegacy();
        }
    }
}
