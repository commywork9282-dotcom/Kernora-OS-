/*
    SPDX-FileCopyrightText: 2026 Kernora Developers

    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick

import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.extras as PlasmaExtras

import org.kde.taskmanager as TaskManager
import org.kde.plasma.private.mpris as Mpris
import org.kde.plasma.private.taskmanager as TaskManagerApplet

import org.kernora.bartint
import org.kernora.m3

Item {
    id: menu

    required property TaskManagerApplet.Backend backend
    required property Mpris.Mpris2Model mpris2Source
    required property /*QModelIndex*/var modelIndex
    required property Item visualParent

    property bool showAllPlaces: false

    readonly property var atm: TaskManager.AbstractTasksModel
    readonly property int status: popup.shown ? PlasmaExtras.Menu.Open : PlasmaExtras.Menu.Closed
    property bool opened: false
    property bool finished: false

    visible: false

    function get(modelProp: int): var {
        return tasksModel.data(modelIndex, modelProp);
    }

    function storageId(): string {
        const url = String(get(atm.LauncherUrlWithoutIcon) || "");
        if (url.startsWith("applications:")) {
            return url.substring("applications:".length);
        }
        if (url.endsWith(".desktop")) {
            return url.substring(url.lastIndexOf("/") + 1);
        }
        return String(get(atm.AppId) || "");
    }

    function pinned(): bool {
        if (get(atm.IsLauncher)) {
            return true;
        }
        const url = get(atm.LauncherUrlWithoutIcon);
        if (String(url || "") === "") {
            return false;
        }
        return tasksModel.launcherActivities(url)
            .some(activity => activity === activityInfo.currentActivity || activity === activityInfo.nullUuid);
    }

    function systemItems(): var {
        const items = [];
        const launcherUrl = String(get(atm.LauncherUrlWithoutIcon) || "");
        if (!get(atm.IsStartup) && launcherUrl !== "" && Plasmoid.immutability !== PlasmaCore.Types.SystemImmutable) {
            items.push(pinned()
                ? { icon: "window-unpin", text: i18nd("kernora-ui", "Remove from taskbar"), collapsible: true,
                    action: () => tasksModel.requestRemoveLauncher(get(atm.LauncherUrlWithoutIcon)) }
                : { icon: "window-pin", text: i18nd("kernora-ui", "Add to taskbar"), collapsible: true,
                    action: () => tasksModel.requestAddLauncher(get(atm.LauncherUrl)) });
        }
        const id = storageId();
        const launcher = LauncherState.launcher;
        if (launcher && id !== "") {
            items.push({ icon: "dialog-information", text: i18nd("kernora-ui", "App info"), collapsible: true,
                         action: () => launcher.showAppInfo(id) });
        }
        const running = !get(atm.IsLauncher) && !get(atm.IsStartup);
        if (running && get(atm.CanLaunchNewInstance)) {
            items.push({ icon: "kernora-new-window", text: i18nd("kernora-ui", "New Window"), collapsible: true,
                         action: () => tasksModel.requestNewInstance(modelIndex) });
            items.push({ icon: "kernora-select-window", text: i18nd("kernora-ui", "Manage Windows"), collapsible: true,
                         action: () => menu.visualParent.showManageWindows() });
        }
        if (running && get(atm.IsClosable)) {
            items.push({ icon: "window-close", text: i18nd("kernora-ui", "Close"), collapsible: true,
                         action: () => {
                             if (tasks.groupDialog !== null && tasks.groupDialog.visualParent === menu.visualParent) {
                                 tasks.groupDialog.visible = false;
                             }
                             tasksModel.requestClose(modelIndex);
                         } });
        }
        return items;
    }

    function deepItems(): var {
        const items = [];
        const actions = backend.jumpListActions(get(atm.LauncherUrlWithoutIcon), menu);
        for (const action of actions) {
            if (!action || action.separator || String(action.text || "") === "") {
                continue;
            }
            const themed = !String(action.icon).includes("QIcon(null)");
            items.push({ deep: true, themed: themed, icon: themed ? action.icon : get(Qt.DecorationRole),
                         text: String(action.text).replace(/&(?!&)/g, ""), action: () => action.trigger() });
            if (items.length === 4) {
                break;
            }
        }
        return items;
    }

    function show(): void {
        const screenRect = Plasmoid.containment ? Plasmoid.containment.screenGeometry : Qt.rect(0, 0, 1280, 800);
        window.area = screenRect;
        const task = backend.globalRect(visualParent);
        const icon = backend.globalRect(visualParent.iconItem);
        proxy.x = task.x - screenRect.x;
        proxy.y = task.y - screenRect.y;
        proxy.width = task.width;
        proxy.height = task.height;
        window.visible = true;
        window.requestActivate();
        const anchor = Qt.rect(icon.x - screenRect.x, icon.y - screenRect.y, icon.width, icon.height);
        if (!popup.openShortcuts(proxy, anchor, systemItems(), deepItems())) {
            finish();
            return;
        }
        opened = true;
    }

    function finish(): void {
        if (finished) {
            return;
        }
        finished = true;
        window.visible = false;
        menu.destroy();
    }

    function settle(): void {
        if (opened && !popup.shown && !popup.visible && !proxy.pressed) {
            finish();
        }
    }

    PlasmaCore.Dialog {
        id: window

        property rect area: Qt.rect(0, 0, 1280, 800)

        type: PlasmaCore.Dialog.AppletPopup
        location: PlasmaCore.Types.Floating
        backgroundHints: PlasmaCore.Dialog.NoBackground
        hideOnWindowDeactivate: popup.shown
        flags: Qt.WindowStaysOnTopHint | Qt.FramelessWindowHint
        visible: false

        x: area.x
        y: area.y

        onVisibleChanged: {
            if (!visible && menu.opened) {
                popup.closeNow();
                menu.finish();
            }
        }

        mainItem: Item {
            width: window.area.width
            height: window.area.height

            MouseArea {
                id: proxy

                acceptedButtons: Qt.LeftButton
                onClicked: mouse => menu.visualParent.activateFromMenu(mouse.modifiers)
                onPressedChanged: {
                    if (!pressed) {
                        Qt.callLater(menu.settle);
                    }
                }
            }

            MShortcutPopup {
                id: popup

                anchors.fill: parent

                onVisibleChanged: {
                    if (!visible) {
                        Qt.callLater(menu.settle);
                    }
                }
            }
        }
    }
}
