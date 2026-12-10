/*
    SPDX-FileCopyrightText: 2019-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Window

import org.kde.layershell as LayerShell
import org.kde.notificationmanager as NotificationManager

import org.kernora.m3

import "components" as Components

Window {
    id: dialog

    property QtObject settings: null
    property int bottomInset: 0

    property QtObject guts: null
    readonly property QtObject modelInterface: guts ? guts.modelInterface : null
    readonly property string desktopEntry: modelInterface ? modelInterface.desktopEntry : ""
    readonly property string notifyRcName: modelInterface ? modelInterface.notifyRcName : ""
    readonly property string appName: modelInterface ? modelInterface.applicationName : ""
    readonly property var android: modelInterface && modelInterface.android && modelInterface.androidData ? modelInterface.androidData : null
    readonly property bool channelShown: !!android && !!android.channel && android.channel !== "miscellaneous" && !!android.channelName

    readonly property int allFlags: NotificationManager.Settings.ShowPopups | NotificationManager.Settings.ShowInHistory | NotificationManager.Settings.ShowBadges

    property bool presented: false
    property bool savedEnabled: true
    property bool leaving: false
    property real progress: 0

    readonly property bool changed: appSwitch.checked !== savedEnabled || (channelShown && !channelSwitch.checked)

    LayerShell.Window.scope: "notification-blocker"
    LayerShell.Window.layer: LayerShell.Window.LayerOverlay
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: -1
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

    flags: Qt.FramelessWindowHint
    color: "transparent"
    title: "Kernora notification blocker"
    width: Screen.width > 0 ? Screen.width : 1920
    height: Screen.height > 0 ? Screen.height : 1080
    visible: presented

    function behavior() {
        if (!settings) {
            return 0;
        }
        return desktopEntry !== "" ? settings.applicationBehavior(desktopEntry) : settings.serviceBehavior(notifyRcName);
    }

    function setBehavior(value) {
        if (desktopEntry !== "") {
            settings.setApplicationBehavior(desktopEntry, value);
        } else {
            settings.setServiceBehavior(notifyRcName, value);
        }
        settings.save();
    }

    function present(source) {
        if (presented && !leaving) {
            return;
        }
        exitAnim.stop();
        guts = source;
        savedEnabled = android ? true : (behavior() & (NotificationManager.Settings.ShowPopups | NotificationManager.Settings.ShowInHistory)) !== 0;
        appSwitch.checked = savedEnabled;
        channelSwitch.checked = true;
        leaving = false;
        progress = 0;
        presented = true;
        enterAnim.restart();
    }

    function finish(apply) {
        if (!presented || leaving) {
            return;
        }
        if (apply && changed && android) {
            if (channelShown && !channelSwitch.checked) {
                modelInterface.androidCommand("importance", 0, "", 0);
            }
            if (!appSwitch.checked) {
                modelInterface.androidCommand("app", 0, "", 0);
            }
        } else if (apply && changed && settings && (desktopEntry !== "" || notifyRcName !== "")) {
            const current = behavior();
            setBehavior(appSwitch.checked ? (current | allFlags) : (current & ~allFlags));
        }
        const source = guts;
        leave();
        if (source) {
            source.hide(null);
        }
    }

    function close() {
        if (!presented || leaving) {
            return;
        }
        leave();
    }

    function leave() {
        leaving = true;
        enterAnim.stop();
        exitAnim.restart();
    }

    function settle() {
        presented = false;
        leaving = false;
        guts = null;
        progress = 0;
    }

    ParallelAnimation {
        id: enterAnim
        NumberAnimation {
            target: sheet
            property: "shift"
            from: 0.1
            to: 0
            duration: Math.round(200 * M3.motionScale)
            easing.type: Easing.OutQuint
        }
        NumberAnimation {
            target: sheet
            property: "opacity"
            from: 0.5
            to: 1
            duration: Math.round(200 * M3.motionScale)
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            target: dialog
            property: "progress"
            to: 1
            duration: Math.round(200 * M3.motionScale)
            easing.type: Easing.OutCubic
        }
    }

    ParallelAnimation {
        id: exitAnim
        NumberAnimation {
            target: sheet
            property: "shift"
            to: 0.08
            duration: Math.round(150 * M3.motionScale)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.4, 0, 1, 1, 1, 1]
        }
        NumberAnimation {
            target: sheet
            property: "opacity"
            to: 0
            duration: Math.round(150 * M3.motionScale)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.4, 0, 1, 1, 1, 1]
        }
        NumberAnimation {
            target: dialog
            property: "progress"
            to: 0
            duration: Math.round(150 * M3.motionScale)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.4, 0, 1, 1, 1, 1]
        }
        onFinished: dialog.settle()
    }

    Rectangle {
        anchors.fill: parent
        color: M3.scrim
        opacity: 0.6 * dialog.progress
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onPressed: mouse => {
            if (!sheet.contains(mapToItem(sheet, mouse.x, mouse.y))) {
                dialog.finish(false);
            }
        }
        onWheel: wheel => wheel.accepted = true
    }

    Item {
        id: sheet

        property real shift: 0

        width: Math.min(472, dialog.width) - 48
        height: card.height
        x: Math.round((dialog.width - width) / 2)
        y: dialog.height - Math.max(dialog.bottomInset, 24) - height + Math.round(shift * height)

        Rectangle {
            id: card
            width: parent.width
            height: appRow.height + channelRow.height + actions.height
            radius: 28
            color: M3.surfaceContainer
        }

        Item {
            id: appRow
            width: parent.width
            height: Math.max(48, title.implicitHeight + 16) + 16

            Accessible.role: Accessible.CheckBox
            Accessible.name: title.text
            Accessible.checkable: true
            Accessible.checked: appSwitch.checked
            Accessible.onPressAction: appSwitch.toggle()

            MStateLayer {
                radius: 28
                color: M3.surfaceContent
                hovered: rowMouse.containsMouse
                pressed: rowMouse.pressed
                pressPoint: Qt.point(rowMouse.mouseX, rowMouse.mouseY)
            }

            Loader {
                x: 16
                width: 32
                height: 32
                anchors.verticalCenter: parent.verticalCenter
                active: dialog.modelInterface !== null
                sourceComponent: Components.AppBadge {
                    width: 32
                    height: 32
                    modelInterface: dialog.modelInterface
                }
            }

            MText {
                id: title
                x: 56 + 8
                width: parent.width - x - 8 - (appSwitch.width + 16) - 8
                anchors.verticalCenter: parent.verticalCenter
                role: "titleMedium"
                color: M3.surfaceContent
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                text: i18nd("kernora-notifications", "All %1 notifications", dialog.appName)
            }

            MouseArea {
                id: rowMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: appSwitch.toggle()
            }

            MSwitch {
                id: appSwitch
                x: parent.width - 8 - 8 - width
                anchors.verticalCenter: parent.verticalCenter
                text: title.text
            }
        }

        Item {
            id: channelRow
            y: appRow.height
            width: parent.width
            height: visible ? Math.max(48, channelName.implicitHeight + 16) + 16 : 0
            visible: dialog.channelShown && appSwitch.checked

            Accessible.role: Accessible.CheckBox
            Accessible.name: channelName.text
            Accessible.checkable: true
            Accessible.checked: channelSwitch.checked
            Accessible.onPressAction: channelSwitch.toggle()

            MStateLayer {
                radius: 28
                color: M3.surfaceContent
                hovered: channelMouse.containsMouse
                pressed: channelMouse.pressed
                pressPoint: Qt.point(channelMouse.mouseX, channelMouse.mouseY)
            }

            MText {
                id: channelName
                x: 56 + 8
                width: parent.width - x - 8 - (channelSwitch.width + 16) - 8
                anchors.verticalCenter: parent.verticalCenter
                role: "titleMedium"
                color: M3.surfaceContent
                maximumLineCount: 1
                elide: Text.ElideRight
                text: dialog.android ? String(dialog.android.channelName || "") : ""
            }

            MouseArea {
                id: channelMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: channelSwitch.toggle()
            }

            MSwitch {
                id: channelSwitch
                x: parent.width - 8 - 8 - width
                anchors.verticalCenter: parent.verticalCenter
                text: channelName.text
            }
        }

        Item {
            id: actions
            y: appRow.height + channelRow.height
            width: parent.width
            height: 12 + 48

            Components.GutsButton {
                id: seeMore
                x: 20
                y: 12
                width: Math.min(200, implicitWidth)
                text: i18nd("kernora-notifications", "See more")
                onClicked: {
                    const source = dialog.guts;
                    dialog.finish(false);
                    if (source) {
                        source.openSettings();
                    }
                }
            }

            Components.GutsButton {
                id: done
                x: parent.width - 20 - width
                y: 12
                width: Math.min(125, implicitWidth)
                filled: true
                text: dialog.changed ? i18nd("kernora-notifications", "Apply") : i18nd("kernora-notifications", "Done")
                onClicked: dialog.finish(true)
            }
        }
    }
}
