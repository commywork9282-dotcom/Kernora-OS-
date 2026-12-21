/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Window
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import org.kernora.bartint
import "m3"

PlasmaCore.Dialog {
    id: root

    required property QtObject controller
    required property QtObject backend
    property string screenName: ""

    readonly property var containment: Plasmoid.containment
    readonly property rect screenRect: containment ? containment.screenGeometry : Qt.rect(0, 0, 1280, 800)
    readonly property rect availableRect: containment && containment.availableScreenRect ? containment.availableScreenRect : Qt.rect(0, 0, screenRect.width, screenRect.height)
    readonly property int edgeGap: 8
    readonly property bool opening: controller.opening

    type: PlasmaCore.Dialog.AppletPopup
    location: PlasmaCore.Types.Floating
    backgroundHints: PlasmaCore.Dialog.NoBackground
    hideOnWindowDeactivate: false
    flags: Qt.WindowStaysOnTopHint
    visible: controller.shown || sheet.floating || volume.shown

    x: screenRect.x
    y: screenRect.y

    property double openedAt: 0
    property QtObject blur: null
    readonly property bool frosted: blur !== null && blur.available
    readonly property real dim: 0.32 * sheet.progress * (1 - sheet.mirror)
    property string registered: ""
    property bool refreshingBlur: false
    readonly property color themeMark: M3.surface
    onThemeMarkChanged: {
        blurAgain.left = 8;
        blurAgain.restart();
    }

    function register(): void {
        if (registered === screenName) {
            return;
        }
        if (registered.length > 0) {
            ShadeState.unregister(registered);
        }
        registered = screenName;
        ShadeState.register(screenName);
    }

    function publish(): void {
        if (controller.shown) {
            ShadeState.screen = screenName;
            ShadeState.shown = true;
            ShadeState.opening = controller.opening;
            ShadeState.quick = controller.expanding;
        } else if (ShadeState.screen === screenName) {
            ShadeState.shown = false;
            ShadeState.opening = false;
            ShadeState.quick = false;
        }
    }

    onScreenNameChanged: register()

    Component.onCompleted: {
        register();
        try {
            blur = Qt.createQmlObject("import org.kernora.shell\nWindowBlur {}", root, "ShadeBlur");
        } catch (error) {
            blur = null;
        }
        if (blur) {
            blur.window = root;
            blur.radius = 32;
            blur.rect = Qt.binding(() => Qt.rect(sheet.x, sheet.y - 40, sheet.width, sheet.visibleHeight + 40));
            if (blur.strength !== undefined) {
                blur.extent = Qt.binding(() => sheet.height);
                blur.strength = Qt.binding(() => sheet.progress * (1 - sheet.mirror));
            }
            blur.enabled = Qt.binding(() => root.visible && !root.refreshingBlur && sheet.visibleHeight > 1 && sheet.mirror < 1);
        }
    }
    Component.onDestruction: ShadeState.unregister(registered)

    onOpeningChanged: {
        if (opening) {
            openedAt = Date.now();
            volume.hide();
            if (sheet.floating) {
                sheet.dismissDetail();
            }
        }
        publish();
    }

    onVisibleChanged: {
        publish();
        if (visible) {
            backend.refresh();
            requestActivate();
            sheet.forceActiveFocus();
        }
    }

    onWindowDeactivated: {
        if (sheet.floating) {
            sheet.dismissDetail();
        }
        volume.hide();
        if (!controller.dragging && controller.opening) {
            controller.close();
        }
    }

    mainItem: Item {
        id: stage

        width: root.screenRect.width
        height: root.screenRect.height

        Connections {
            target: root.controller
            function onExpandingChanged(): void {
                root.publish();
            }
        }

        Connections {
            target: ShadeState
            function onToggleRequested(screen: string): void {
                if (screen !== root.screenName) {
                    return;
                }
                if (root.controller.opening) {
                    root.controller.close();
                } else {
                    root.controller.openTo(false);
                }
            }
            function onOpenRequested(screen: string): void {
                if (screen === root.screenName) {
                    root.controller.openTo(false);
                }
            }
            function onVolumeRequested(screen: string): void {
                if (screen === root.screenName) {
                    volume.show();
                }
            }
            function onCloseRequested(): void {
                if (root.controller.opening) {
                    root.controller.close();
                }
            }
        }

        Keys.onEscapePressed: root.back()
        Keys.onPressed: event => {
            const modifierOnly = event.key === Qt.Key_Meta || event.key === Qt.Key_Super_L
                || event.key === Qt.Key_Super_R;
            const settling = Date.now() - root.openedAt < 400;
            if ((event.modifiers & Qt.MetaModifier) && !modifierOnly
                    && !event.isAutoRepeat && !settling) {
                if (sheet.floating) {
                    sheet.dismissDetail();
                }
                volume.hide();
                root.controller.close();
                event.accepted = true;
            }
        }

        Timer {
            id: blurAgain
            property int left: 0
            interval: 300
            repeat: true
            onTriggered: {
                root.refreshingBlur = true;
                root.refreshingBlur = false;
                if (--left <= 0) {
                    stop();
                }
            }
        }

        Rectangle {
            anchors.fill: parent
            color: M3.scrim
            opacity: root.dim
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: root.controller.close()
        }

        VolumeSheet {
            id: volume
            anchors.fill: parent
            backend: root.backend
            columnX: sheet.x
            columnWidth: sheet.width
            onOutputRequested: source => sheet.floatSound(source)
            onShownChanged: {
                if (shown) {
                    root.requestActivate();
                    volume.forceActiveFocus();
                }
            }
        }

        PhoneShade {
            id: sheet
            backend: root.backend
            controller: root.controller
            screenName: root.screenName
            frosted: root.frosted
            dim: root.dim
            width: Math.min(412, stage.width - 2 * root.edgeGap)
            height: Math.min(923, root.availableRect.y + root.availableRect.height - root.edgeGap)
            x: stage.width - width - root.edgeGap
            onRequestClose: {
                volume.hide();
                root.controller.close();
            }
            onHeightChanged: root.controller.travel = height
            Component.onCompleted: root.controller.travel = height
            Keys.onEscapePressed: root.back()
        }
    }

    function back(): void {
        if (sheet.editing) {
            sheet.editing = false;
        } else if (sheet.detail.length > 0) {
            sheet.backFromDetail();
        } else if (volume.open) {
            volume.hide();
        } else {
            controller.close();
        }
    }
}
