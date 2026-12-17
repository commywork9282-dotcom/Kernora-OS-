/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.kirigami as Kirigami
import org.kernora.ui as UI
import org.kde.plasma.private.kicker as Kicker
import "m3"

FocusScope {
    id: sheet

    property QtObject launcher: null
    property var appsModel: null
    property real reveal: 1
    property bool frosted: false

    readonly property alias query: input.text
    readonly property string trimmedQuery: query.trim()
    readonly property bool searching: trimmedQuery.length > 0
    readonly property bool pixel: !M3.classic
    readonly property int columns: 6
    readonly property int sidePadding: pixel ? 24 : 16
    readonly property real cellWidth: pixel ? (width - sidePadding * 2) / columns : Math.floor((width - sidePadding * 2) / columns)
    readonly property int cellHeight: pixel ? 156 : 96
    readonly property int suggestionCount: pixel ? Math.min(columns, suggestedModel.count) : 0

    property var letters: []
    property var sections: []
    property bool dragging: false

    Timer {
        id: settle
        interval: 450
    }

    UI.LaunchHint {
        id: hint
    }

    UI.NotificationDots {
        id: appDots
    }

    signal requestClose()
    signal dragStarted()
    signal dragFinished()

    Kicker.RecentUsageModel {
        id: suggestedModel
        ordering: 1
        shownItems: Kicker.RecentUsageModel.OnlyApps
    }

    function prepare(byKey: bool): void {
        settle.restart();
        menu.closeNow();
        input.clear();
        grid.currentIndex = -1;
        fastScroller.halt();
        grid.positionViewAtBeginning();
        fastScroller.reattach();
        results.currentIndex = 0;
        if (byKey) {
            input.forceActiveFocus();
        } else {
            grid.forceActiveFocus();
        }
    }

    function dropDrag(): void {
        dragging = false;
    }

    function launch(model: var, index: int): void {
        const tile = model === grid.model && index >= 0 ? grid.itemAtIndex(index) : null;
        if (tile) {
            hint.prepare(tile.model.favoriteId, tile.model.url, tile.iconItem);
            tile.markLaunching();
        }
        if (model && index >= 0 && model.trigger(index, "", null)) {
            sheet.requestClose();
        }
    }

    function forwardToSearch(event: var): bool {
        if (event.text.length > 0 && event.text.trim().length > 0
                && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) {
            input.forceActiveFocus();
            input.insert(input.cursorPosition, event.text);
            return true;
        }
        return false;
    }

    function rebuildLetters(): void {
        const list = [];
        const model = sheet.appsModel;
        const count = model ? model.count : 0;
        for (let i = 0; i < count; ++i) {
            const name = String(model.data(model.index(i, 0), Qt.DisplayRole) || "");
            list.push(name.length > 0 ? name.charAt(0).toLocaleUpperCase() : "");
        }
        letters = list;
        const starts = [];
        for (let i = 0; i < list.length; ++i) {
            const first = list[i];
            const name = first === "Ё" ? "Е" : /\d/.test(first) ? "#" : first.toLowerCase() === first ? "∙" : first;
            if (starts.length === 0 || starts[starts.length - 1].name !== name) {
                starts.push({ name: name, index: i });
            }
        }
        if (starts.length > 0) {
            starts.push({ name: starts[starts.length - 1].name, index: -1 });
        }
        sections = starts;
    }

    function letterAt(fraction: real): string {
        if (letters.length === 0) {
            return "";
        }
        const index = grid.indexAt(grid.cellWidth / 2, grid.contentY + grid.cellHeight / 2);
        return index >= 0 ? letters[Math.min(letters.length - 1, index)] || "" : "";
    }

    onAppsModelChanged: rebuildLetters()
    Connections {
        target: sheet.appsModel
        ignoreUnknownSignals: true
        function onCountChanged(): void {
            sheet.rebuildLetters();
        }
        function onModelReset(): void {
            sheet.rebuildLetters();
        }
    }

    function showMenu(tile: Item, model: var, index: int, storageId: string, url: string, actions: var): void {
        const deep = [];
        let desktopAction = null;
        for (const action of actions || []) {
            if (action.actionId === "_kicker_jumpListAction") {
                const named = !!action.icon && String(action.icon).length > 0;
                deep.push({ deep: true, themed: named, icon: named ? action.icon : tile.iconSource, text: action.text,
                            action: () => sheet.launchAction(model, index, action) });
            } else if (action.actionId === "addToDesktop") {
                desktopAction = action;
            }
        }
        const system = [];
        const tasks = sheet.launcher ? sheet.launcher.taskManager() : null;
        const launcherUrl = storageId.length > 0 ? "applications:" + storageId : url;
        if (tasks && launcherUrl.length > 0) {
            const pinned = tasks.hasLauncher(launcherUrl) || (url.length > 0 && tasks.hasLauncher(url));
            system.push(pinned
                ? { icon: "window-unpin", text: i18n("Remove from taskbar"), collapsible: true, action: () => {
                        tasks.removeLauncher(launcherUrl);
                        if (url.length > 0) {
                            tasks.removeLauncher(url);
                        }
                    } }
                : { icon: "window-pin", text: i18n("Add to taskbar"), collapsible: true,
                    action: () => tasks.addLauncher(launcherUrl) });
        }
        if (storageId.length > 0 && sheet.launcher) {
            system.push({ icon: "dialog-information", text: i18n("App info"), collapsible: true, action: () => {
                sheet.launcher.showAppInfo(storageId);
                sheet.requestClose();
            } });
        }
        if (desktopAction) {
            system.push({ icon: "list-add", text: i18n("Add to Home screen"),
                          action: () => model.trigger(index, desktopAction.actionId, desktopAction.actionArgument) });
        }
        const icon = tile.iconItem.mapToItem(menu, 0, 0, tile.iconItem.width, tile.iconItem.height);
        const cell = tile.mapToItem(menu, 4, 0, tile.width - 8, tile.height);
        menu.openShortcuts(tile, Qt.rect(cell.x, icon.y, cell.width, icon.height), system, deep);
    }

    function launchAction(model: var, index: int, action: var): void {
        if (model.trigger(index, action.actionId, action.actionArgument)) {
            sheet.requestClose();
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }

    Kirigami.ShadowedRectangle {
        anchors.fill: parent
        radius: 28
        corners.topLeftRadius: 28
        corners.topRightRadius: 28
        corners.bottomLeftRadius: sheet.pixel ? 0 : 28
        corners.bottomRightRadius: sheet.pixel ? 0 : 28
        color: sheet.pixel ? M3.withAlpha(M3.surfaceContainerLow, sheet.frosted ? 0.8 : 1)
             : sheet.frosted ? M3.withAlpha(M3.surfaceContainerHigh, M3.dark ? 0.72 : 0.62) : M3.surfaceContainerHighest
        border.width: sheet.frosted && !sheet.pixel ? 1 : 0
        border.color: M3.withAlpha(M3.surfaceContainerLowest, 0.45)
        shadow.size: sheet.frosted || sheet.pixel ? 0 : 28
        shadow.yOffset: 8
        shadow.color: Qt.rgba(0, 0, 0, M3.dark ? 0.4 : 0.2)
    }

    Rectangle {
        visible: sheet.pixel
        anchors.horizontalCenter: parent.horizontalCenter
        y: 16
        width: 32
        height: 4
        radius: 2
        color: M3.surfaceContent
    }

    Rectangle {
        id: searchPill
        x: sheet.pixel ? 0 : 28
        y: sheet.pixel ? 43 : 40
        width: sheet.pixel ? parent.width : parent.width - 56
        height: 48
        radius: 24
        color: sheet.pixel ? "transparent" : M3.dark ? M3.surfaceContainer : M3.withAlpha(M3.surfaceContainerLowest, sheet.frosted ? 0.9 : 1)

        Kirigami.Icon {
            id: browserIcon
            x: sheet.pixel ? 60 : 14
            anchors.verticalCenter: parent.verticalCenter
            width: 24
            height: 24
            source: "librewolf"
            animated: false
        }

        TextInput {
            id: input
            anchors.left: browserIcon.right
            anchors.leftMargin: sheet.pixel ? 25 : 14
            anchors.right: clearButton.visible ? clearButton.left : parent.right
            anchors.rightMargin: clearButton.visible ? 4 : sheet.pixel ? 60 : 20
            anchors.verticalCenter: parent.verticalCenter
            font.family: M3.bodyLarge.family
            font.pixelSize: sheet.pixel ? Math.round(20 * M3.scale) : M3.bodyLarge.pixelSize
            color: M3.surfaceContent
            selectionColor: M3.primary
            selectedTextColor: M3.primaryContent
            clip: true
            selectByMouse: true
            renderType: Text.QtRendering

            Keys.onDownPressed: {
                if (sheet.searching) {
                    results.move(1);
                } else {
                    grid.forceActiveFocus();
                    grid.currentIndex = 0;
                }
            }
            Keys.onUpPressed: {
                if (sheet.searching) {
                    results.move(-1);
                }
            }
            Keys.onTabPressed: {
                if (sheet.searching) {
                    results.move(1);
                }
            }
            Keys.onBacktabPressed: {
                if (sheet.searching) {
                    results.move(-1);
                }
            }
            Keys.onReturnPressed: sheet.activateCurrent()
            Keys.onEnterPressed: sheet.activateCurrent()
            Keys.onEscapePressed: event => {
                if (text.length > 0) {
                    clear();
                } else {
                    sheet.requestClose();
                }
            }

            MText {
                anchors.verticalCenter: parent.verticalCenter
                role: "bodyLarge"
                font.pixelSize: input.font.pixelSize
                text: i18n("Search web and more")
                color: M3.surfaceVariantContent
                visible: input.text.length === 0 && !input.preeditText
            }
        }

        MIconButton {
            id: clearButton
            anchors.right: parent.right
            anchors.rightMargin: sheet.pixel ? 44 : 4
            anchors.verticalCenter: parent.verticalCenter
            icon: "edit-clear"
            text: i18n("Clear search")
            visible: input.text.length > 0
            activeFocusOnTab: false
            onClicked: {
                input.clear();
                input.forceActiveFocus();
            }
        }

        MouseArea {
            anchors.fill: parent
            anchors.rightMargin: clearButton.visible ? clearButton.width + 4 : 0
            cursorShape: Qt.IBeamCursor
            onPressed: event => {
                input.forceActiveFocus();
                event.accepted = false;
            }
        }
    }

    function scrollGrid(dy: real): void {
        fastScroller.halt();
        const top = grid.originY - grid.topMargin;
        const bottom = Math.max(top, grid.originY + grid.contentHeight + grid.bottomMargin - grid.height);
        grid.contentY = Math.max(top, Math.min(bottom, grid.contentY + dy));
    }

    function activateCurrent(): void {
        if (searching) {
            results.activate(results.currentIndex);
        } else if (grid.count > 0) {
            launch(grid.model, Math.max(0, grid.currentIndex));
        }
    }

    Item {
        id: body
        anchors.top: searchPill.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: sheet.pixel ? 0 : 16
        clip: true

        GridView {
            id: grid

            anchors.fill: parent
            anchors.leftMargin: sheet.sidePadding
            anchors.rightMargin: sheet.sidePadding
            anchors.topMargin: sheet.pixel ? 15 : 0
            topMargin: sheet.pixel ? 0 : 20
            bottomMargin: sheet.pixel ? 16 : 4
            visible: opacity > 0
            opacity: sheet.searching ? 0 : 1
            Behavior on opacity {
                NumberAnimation {
                    duration: M3.durationShort4
                }
            }

            model: sheet.appsModel
            header: Item {
                width: grid.width
                height: sheet.suggestionCount > 0 ? 151 : 0
                visible: height > 0

                Row {
                    Repeater {
                        id: suggestions
                        model: sheet.pixel ? suggestedModel : null

                        delegate: DrawerTile {
                            id: suggestion
                            required property int index
                            required property var model
                            visible: index < sheet.columns
                            width: visible ? sheet.cellWidth : 0
                            height: 104
                            name: model.display ?? ""
                            iconSource: model.decoration ?? ""
                            url: model.url ?? ""
                            onClicked: sheet.launch(suggestedModel, index)
                            labelShown: !(menu.shown && menu.target === suggestion && !menu.above)
                            onMenuRequested: (x, y, held) => {
                                const id = String(model.favoriteId ?? "");
                                sheet.showMenu(suggestion, suggestedModel, index, id.startsWith("applications:") ? id.slice(13) : id,
                                               String(model.url ?? ""), model.actionList ?? []);
                            }
                            onDragStarted: {
                                menu.close();
                                sheet.dragging = true;
                                sheet.dragStarted();
                            }
                            onDragFinished: dropped => {
                                sheet.dragging = false;
                                sheet.dragFinished();
                            }
                        }
                    }
                }

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 121
                    width: 128
                    height: 2
                    color: M3.surfaceContent
                }
            }
            cellWidth: sheet.cellWidth
            cellHeight: sheet.cellHeight
            currentIndex: -1
            keyNavigationWraps: false
            highlightFollowsCurrentItem: false
            boundsBehavior: Flickable.StopAtBounds
            reuseItems: false
            interactive: false
            onCurrentIndexChanged: {
                if (currentIndex >= 0) {
                    positionViewAtIndex(currentIndex, GridView.Contain);
                }
            }

            delegate: DrawerTile {
                id: tile
                required property int index
                required property var model
                width: grid.cellWidth
                height: grid.cellHeight
                name: model.display ?? ""
                iconSource: model.decoration ?? ""
                url: model.url ?? ""
                current: GridView.isCurrentItem && grid.activeFocus
                spotlight: fastScroller.spotlight === index
                onClicked: sheet.launch(grid.model, index)
                labelShown: !(menu.shown && menu.target === tile && !menu.above)
                dots: appDots
                dotShape: "circle"
                dotSuppressed: menu.shown && menu.target === tile
                onMenuRequested: (x, y, held) => sheet.showMenu(tile, grid.model, index, model.favoriteId ?? "",
                                                                String(model.url ?? ""), model.actionList ?? [])
                onDragStarted: {
                    menu.close();
                    sheet.dragging = true;
                    sheet.dragStarted();
                }
                onDragFinished: dropped => {
                    sheet.dragging = false;
                    sheet.dragFinished();
                }
            }

            Keys.onUpPressed: event => {
                if (currentIndex < sheet.columns) {
                    currentIndex = -1;
                    input.forceActiveFocus();
                } else {
                    moveCurrentIndexUp();
                }
            }
            Keys.onReturnPressed: sheet.launch(model, currentIndex)
            Keys.onEnterPressed: sheet.launch(model, currentIndex)
            Keys.onEscapePressed: sheet.requestClose()
            Keys.onPressed: event => {
                event.accepted = sheet.forwardToSearch(event);
            }

            WheelHandler {
                property real travel: 0
                target: null
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: event => {
                    event.accepted = true;
                    if (settle.running) {
                        return;
                    }
                    const smooth = event.pixelDelta.y !== 0;
                    const delta = smooth ? event.pixelDelta.y : event.angleDelta.y / 120 * sheet.cellHeight * 0.75;
                    if (smooth && grid.atYBeginning && delta > 0) {
                        travel += delta;
                        if (travel > 120) {
                            travel = 0;
                            sheet.requestClose();
                        }
                        return;
                    }
                    travel = 0;
                    sheet.scrollGrid(-delta);
                }
            }

            DragHandler {
                property real startY: 0
                target: null
                acceptedDevices: PointerDevice.TouchScreen
                xAxis.enabled: false
                onActiveChanged: if (active) startY = grid.contentY
                onTranslationChanged: if (active) sheet.scrollGrid(startY - translation.y - grid.contentY)
            }
        }

        DrawerResults {
            id: results
            anchors.fill: parent
            visible: opacity > 0
            opacity: sheet.searching ? 1 : 0
            Behavior on opacity {
                NumberAnimation {
                    duration: M3.durationShort4
                }
            }
            launcher: sheet.launcher
            query: sheet.trimmedQuery
            columns: sheet.columns
            cellWidth: sheet.cellWidth
            cellHeight: sheet.cellHeight
            menu: menu
            dots: appDots
            onLaunched: sheet.requestClose()
            onMenuRequested: (tile, model, index) => {
                const id = String(tile.model.favoriteId ?? "");
                sheet.showMenu(tile, model, index, id.startsWith("applications:") ? id.slice(13) : id,
                               String(tile.model.url ?? ""), tile.model.actionList ?? []);
            }
            onTileDragStarted: {
                menu.close();
                sheet.dragging = true;
                sheet.dragStarted();
            }
            onTileDragFinished: {
                sheet.dragging = false;
                sheet.dragFinished();
            }
            onSearchWeb: text => {
                if (sheet.launcher) {
                    sheet.launcher.searchWeb(text);
                }
                sheet.requestClose();
            }
            onSearchStore: text => {
                if (sheet.launcher) {
                    sheet.launcher.searchStore(text);
                }
                sheet.requestClose();
            }
        }

        DrawerScroller {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: 16
            anchors.bottom: parent.bottom
            visible: !sheet.pixel && scrollable
            flickable: sheet.searching ? results : grid
            letterAt: sheet.searching ? null : sheet.letterAt
        }

        DrawerFastScroller {
            id: fastScroller
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: 27
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 4
            visible: sheet.pixel && !sheet.searching && range > 1
            view: grid
            sections: sheet.sections
            columns: sheet.columns
        }
    }

    MShortcutPopup {
        id: menu
        parent: sheet.parent
        anchors.fill: parent
        z: 100
        onClosed: {
            if (!input.activeFocus && !grid.activeFocus) {
                (sheet.searching ? input : grid).forceActiveFocus();
            }
        }
    }
}
