import QtQuick
import QtQml.Models
import org.kde.private.desktopcontainment.folder as Folder
import "IconPlacement.js" as Placement

Item {
    id: control

    required property var appletsLayout
    required property var grid
    required property var positioner
    required property var directory
    required property bool sorted
    property var obstacles: []
    property var home: ({})
    property bool applying: false
    property bool commit: false
    readonly property bool active: appletsLayout !== null && obstacles.length > 0

    function schedule() {
        if (!applying && !settle.running) {
            relayout.restart();
        }
    }

    function unsettle() {
        relayout.stop();
        settle.restart();
    }

    function remember() {
        const places = {};
        const count = positioner.rowCount();
        for (let i = 0; i < count; ++i) {
            const source = positioner.map(i);
            if (source >= 0) {
                places[source] = i;
            }
        }
        home = places;
    }

    function updateObstacles() {
        const rectangles = [];
        if (appletsLayout && grid) {
            for (const item of appletsLayout.children) {
                if (!item.applet || !item.visible || item.width <= 0 || item.height <= 0) {
                    continue;
                }
                const point = item.mapToItem(grid, 0, 0);
                rectangles.push({x: point.x - 4, y: point.y - 4,
                                 width: item.width + 8, height: item.height + 8});
            }
        }
        obstacles = rectangles;
    }

    function resync() {
        if (directory.dragging || !grid.model || grid.count <= positioner.rowCount()) {
            return;
        }
        const currentSource = grid.currentIndex >= 0 ? positioner.map(grid.currentIndex) : -1;
        const model = grid.model;
        grid.model = null;
        grid.model = model;
        restoreCurrent(currentSource);
    }

    function restoreCurrent(source) {
        grid.currentIndex = -1;
        if (source < 0) {
            return;
        }
        const count = positioner.rowCount();
        for (let i = 0; i < count; ++i) {
            if (positioner.map(i) === source) {
                grid.currentIndex = i;
                return;
            }
        }
    }

    function arrange() {
        updateObstacles();
        if (!appletsLayout || !grid.model || !positioner.enabled || directory.status !== Folder.FolderModel.Ready
                || directory.dragging || grid.cellWidth <= 0 || grid.cellHeight <= 0) {
            return;
        }
        const save = commit && !sorted;
        commit = false;
        const count = positioner.rowCount();
        const current = {};
        const selected = [];
        let first = -1;
        for (let i = 0; i < count; ++i) {
            if (positioner.isBlank(i)) {
                continue;
            }
            const source = positioner.map(i);
            if (source < 0) {
                continue;
            }
            current[source] = i;
            if (first < 0) {
                first = i;
            }
            if (directory.isSelected(source)) {
                selected.push(source);
            }
        }
        if (first < 0) {
            return;
        }
        const items = [];
        const taken = new Set();
        const strays = [];
        for (const key in current) {
            const source = Number(key);
            const origin = sorted ? current[source] : home[source];
            if (origin === undefined || taken.has(origin)) {
                strays.push(source);
                continue;
            }
            taken.add(origin);
            items.push({index: origin, source: source});
        }
        let spare = count;
        for (const source of strays) {
            let origin = current[source];
            if (taken.has(origin)) {
                while (taken.has(spare)) {
                    ++spare;
                }
                origin = spare;
            }
            taken.add(origin);
            items.push({index: origin, source: source});
        }
        const positions = Placement.arrange(items, obstacles, grid.width, grid.height,
                                            grid.cellWidth, grid.cellHeight,
                                            grid.flow === GridView.FlowLeftToRight,
                                            grid.effectiveLayoutDirection === Qt.RightToLeft, sorted);
        const moves = [];
        for (const item of positions) {
            const from = current[item.source];
            if (from !== item.to) {
                moves.push(from, item.to);
            }
        }
        if (moves.length === 0 && !save) {
            resync();
            return;
        }
        const currentSource = grid.currentIndex >= 0 ? positioner.map(grid.currentIndex) : -1;
        applying = true;
        positioner.move(moves.length > 0 ? moves : [first, first], save);
        directory.updateSelection(selected, false);
        restoreCurrent(currentSource);
        grid.forceLayout();
        if (save) {
            remember();
        }
        applying = false;
        resync();
    }

    onSortedChanged: schedule()
    onAppletsLayoutChanged: schedule()
    onActiveChanged: schedule()

    Timer {
        id: relayout
        interval: 0
        onTriggered: control.arrange()
    }

    Timer {
        id: settle
        interval: 400
        onTriggered: control.arrange()
    }

    Instantiator {
        model: control.appletsLayout ? control.appletsLayout.children : []
        delegate: Connections {
            required property var modelData
            target: modelData
            ignoreUnknownSignals: true
            function onXChanged() { control.schedule(); }
            function onYChanged() { control.schedule(); }
            function onWidthChanged() { control.schedule(); }
            function onHeightChanged() { control.schedule(); }
            function onVisibleChanged() { control.schedule(); }
            function onAppletChanged() { control.schedule(); }
            function onEditModeChanged() {
                if (!modelData.editMode) {
                    control.commit = true;
                    control.schedule();
                }
            }
        }
        onObjectAdded: control.schedule()
        onObjectRemoved: control.schedule()
    }

    Connections {
        target: control.grid
        function onWidthChanged() { control.unsettle(); }
        function onHeightChanged() { control.unsettle(); }
        function onCellWidthChanged() { control.unsettle(); }
        function onCellHeightChanged() { control.unsettle(); }
        function onFlowChanged() { control.unsettle(); }
        function onEffectiveLayoutDirectionChanged() { control.unsettle(); }
        function onCountChanged() { control.schedule(); }
        function onModelChanged() { control.schedule(); }
    }

    Connections {
        target: control.positioner
        function onDataChanged() { control.schedule(); }
        function onModelReset() {
            if (!control.applying) {
                control.remember();
            }
            control.schedule();
        }
        function onLayoutChanged() {
            if (!control.applying) {
                control.remember();
            }
            control.schedule();
        }
        function onRowsInserted() {
            if (!control.applying) {
                control.remember();
            }
            control.schedule();
        }
        function onRowsRemoved() {
            if (!control.applying) {
                control.remember();
            }
            control.schedule();
        }
        function onEnabledChanged() { control.schedule(); }
    }

    Connections {
        target: control.directory
        function onDraggingChanged() { control.schedule(); }
        function onListingCompleted() {
            control.remember();
            control.schedule();
        }
    }

    Component.onCompleted: unsettle()
}
