/*
    SPDX-FileCopyrightText: 2017-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Effects

import org.kde.notificationmanager as NotificationManager

import org.kernora.m3

import "../global"

Item {
    id: guts

    property ModelInterface modelInterface
    readonly property real line: M3.bodyMediumLineHeight * (M3.classic ? 1 : 0.925)
    property real topRadius: M3.cornerCard
    property real bottomRadius: M3.cornerCard

    property bool open: false
    property bool pendingApply: false
    property bool pendingDismiss: false
    property real revealRadius: 0
    property real cover: 0
    readonly property real coverHeight: Math.max(implicitHeight, cover)
    property point center: Qt.point(0, 0)

    readonly property bool animating: openAnim.running || closeAnim.running
    readonly property bool shown: open || closeAnim.running

    readonly property string desktopEntry: modelInterface ? modelInterface.desktopEntry : ""
    readonly property string notifyRcName: modelInterface ? modelInterface.notifyRcName : ""
    readonly property var android: modelInterface && modelInterface.android && modelInterface.androidData ? modelInterface.androidData : null
    readonly property bool blockable: android ? android.blockable !== false : desktopEntry !== "" || notifyRcName !== ""
    readonly property bool conversationGuts: !!android && android.conversationGuts === true
    property bool savedSilent: false
    property bool chosenSilent: false
    property int savedMode: 0
    property int chosenMode: 0
    readonly property bool changed: conversationGuts ? chosenMode !== savedMode : chosenSilent !== savedSilent

    readonly property string alertPath: "M18 17v-6c0-3.07-1.63-5.64-4.5-6.32V4c0-0.83-0.67-1.5-1.5-1.5s-1.5 0.67 -1.5 1.5v0.68C7.64 5.36 6 7.92 6 11v6H4v2h16v-2h-2zm-2 0H8v-6c0-2.48 1.51-4.5 4-4.5s4 2.02 4 4.5v6zm-6 3h4c0 1.1-0.9 2-2 2s-2-0.9-2-2zm12-9h-2c0-2.74-1.23-5.19-3.16-6.84l1.41-1.41C20.54 4.77 22 7.71 22 11zM5.75 2.75l1.41 1.41C5.23 5.81 4 8.26 4 11H2c0-3.29 1.46-6.23 3.75-8.25z"
    readonly property string priorityPath: "M15,19L3,19l4.5,-7L3,5h12c0.65,0 1.26,0.31 1.63,0.84L21,12l-4.37,6.16c-0.37,0.52 -0.98,0.84 -1.63,0.84zM6.5,17L15,17l3.5,-5L15,7L6.5,7l3.5,5 -3.5,5z"
    readonly property string silencePath: "M12 22c1.1 0 2-0.9 2-2h-4c0 1.1 0.9 2 2 2zm4-6L2.81 2.81 1.39 4.22l4.85 4.85C6.09 9.68 6 10.33 6 11v6H4v2h12.17l3.61 3.61 1.41-1.41L16 16zm-8 1l0.01-6.16L14.17 17H8zm4-10.5c2.49 0 4 2.02 4 4.5v2.17l2 2V11c0-3.07-1.63-5.64-4.5-6.32V4c0-0.83-0.67-1.5-1.5-1.5s-1.5 0.67 -1.5 1.5v0.68c-0.78 0.18 -1.45 0.52 -2.04 0.95 L9.93 7.1c0.58-0.37 1.27-0.6 2.07-0.6z"
    readonly property string settingsPath: "M13.85,22.25h-3.7c-0.74,0 -1.36,-0.54 -1.45,-1.27l-0.27,-1.89c-0.27,-0.14 -0.53,-0.29 -0.79,-0.46l-1.8,0.72c-0.7,0.26 -1.47,-0.03 -1.81,-0.65L2.2,15.53c-0.35,-0.66 -0.2,-1.44 0.36,-1.88l1.53,-1.19c-0.01,-0.15 -0.02,-0.3 -0.02,-0.46c0,-0.15 0.01,-0.31 0.02,-0.46l-1.52,-1.19C1.98,9.9 1.83,9.09 2.2,8.47l1.85,-3.19c0.34,-0.62 1.11,-0.9 1.79,-0.63l1.81,0.73c0.26,-0.17 0.52,-0.32 0.78,-0.46l0.27,-1.91c0.09,-0.7 0.71,-1.25 1.44,-1.25h3.7c0.74,0 1.36,0.54 1.45,1.27l0.27,1.89c0.27,0.14 0.53,0.29 0.79,0.46l1.8,-0.72c0.71,-0.26 1.48,0.03 1.82,0.65l1.84,3.18c0.36,0.66 0.2,1.44 -0.36,1.88l-1.52,1.19c0.01,0.15 0.02,0.3 0.02,0.46s-0.01,0.31 -0.02,0.46l1.52,1.19c0.56,0.45 0.72,1.23 0.37,1.86l-1.86,3.22c-0.34,0.62 -1.11,0.9 -1.8,0.63l-1.8,-0.72c-0.26,0.17 -0.52,0.32 -0.78,0.46l-0.27,1.91C15.21,21.71 14.59,22.25 13.85,22.25zM10.62,20.25h2.76l0.37,-2.55l0.53,-0.22c0.44,-0.18 0.88,-0.44 1.34,-0.78l0.45,-0.34l2.38,0.96l1.38,-2.4l-2.03,-1.58l0.07,-0.56c0.03,-0.26 0.06,-0.51 0.06,-0.78c0,-0.27 -0.03,-0.53 -0.06,-0.78l-0.07,-0.56l2.03,-1.58l-1.39,-2.4l-2.39,0.96l-0.45,-0.35c-0.42,-0.32 -0.87,-0.58 -1.33,-0.77L13.75,6.3l-0.37,-2.55h-2.76L10.25,6.3L9.72,6.51C9.28,6.7 8.84,6.95 8.38,7.3L7.93,7.63L5.55,6.68L4.16,9.07l2.03,1.58l-0.07,0.56C6.09,11.47 6.06,11.74 6.06,12c0,0.26 0.02,0.53 0.06,0.78l0.07,0.56l-2.03,1.58l1.38,2.4l2.39,-0.96l0.45,0.35c0.43,0.33 0.86,0.58 1.33,0.77l0.53,0.22L10.62,20.25z M12,12m-3.5,0a3.5,3.5 0,1 1,7 0a3.5,3.5 0,1 1,-7 0"

    visible: shown
    implicitHeight: bottomRow.y + bottomRow.height

    function behavior() {
        const settings = Globals.notificationSettings;
        return desktopEntry !== "" ? settings.applicationBehavior(desktopEntry) : settings.serviceBehavior(notifyRcName);
    }

    function setBehavior(value) {
        const settings = Globals.notificationSettings;
        if (desktopEntry !== "") {
            settings.setApplicationBehavior(desktopEntry, value);
        } else {
            settings.setServiceBehavior(notifyRcName, value);
        }
        settings.save();
    }

    function radiusFrom(point) {
        return Math.hypot(Math.max(width - point.x, point.x), Math.max(coverHeight - point.y, point.y));
    }

    function show(x, y) {
        if (Globals.activeGuts && Globals.activeGuts !== guts) {
            Globals.activeGuts.hide(null);
        }
        Globals.activeGuts = guts;
        savedSilent = blockable && (android ? Number(android.importance) < 3 : !(behavior() & NotificationManager.Settings.ShowPopups));
        chosenSilent = savedSilent;
        const channelImportance = android ? Number(android.channelImportance) : 0;
        savedMode = channelImportance > -1000 && channelImportance <= 2 ? 4 : android && android.importantConversation === true ? 2 : 0;
        chosenMode = savedMode;
        pendingApply = false;
        pendingDismiss = false;
        center = Qt.point(x, y);
        closeAnim.stop();
        open = true;
        openAnim.from = 0;
        openAnim.to = radiusFrom(center);
        openAnim.restart();
    }

    function hide(button) {
        if (!open) {
            return;
        }
        if (button) {
            const point = button.mapToItem(guts, button.width / 2, button.height / 2);
            center = Qt.point(point.x, point.y);
        } else {
            center = Qt.point(width / 2, coverHeight / 2);
        }
        openAnim.stop();
        closeAnim.from = radiusFrom(center);
        closeAnim.to = 0;
        closeAnim.restart();
        open = false;
        if (Globals.blocker.guts === guts) {
            Globals.blocker.close();
        }
        if (Globals.activeGuts === guts) {
            Globals.activeGuts = null;
        }
    }

    function openSettings() {
        hide(null);
        if (android) {
            modelInterface.androidCommand("settings", 0, "", 0);
            if (Globals.plasmoidItem) {
                Globals.plasmoidItem.closeShade();
            }
        } else {
            modelInterface.configureClicked();
        }
    }

    function finishClose() {
        if (pendingApply) {
            pendingApply = false;
            if (conversationGuts) {
                if (chosenMode !== savedMode) {
                    modelInterface.androidCommand("conversation", 0, "", chosenMode);
                }
            } else if (blockable && chosenSilent !== savedSilent && android) {
                modelInterface.androidCommand("importance", 0, "", chosenSilent ? 2 : 3);
            } else if (blockable && chosenSilent !== savedSilent) {
                const current = behavior();
                setBehavior(chosenSilent ? (current & ~NotificationManager.Settings.ShowPopups)
                                         : (current | NotificationManager.Settings.ShowPopups));
            }
        }
        if (pendingDismiss) {
            pendingDismiss = false;
            guts.modelInterface.closeClicked();
        }
    }

    Component.onDestruction: {
        if (Globals.activeGuts === guts) {
            Globals.activeGuts = null;
        }
        if (Globals.blocker.guts === guts) {
            Globals.blocker.close();
        }
    }

    NumberAnimation {
        id: openAnim
        target: guts
        property: "revealRadius"
        duration: Math.round(360 * M3.motionScale)
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0, 0, 0.2, 1, 1, 1]
    }

    NumberAnimation {
        id: closeAnim
        target: guts
        property: "revealRadius"
        duration: Math.round(360 * M3.motionScale)
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.4, 0, 1, 1, 1, 1]
        onFinished: guts.finishClose()
    }

    Item {
        id: revealMask
        width: guts.width
        height: guts.coverHeight
        visible: false
        layer.enabled: guts.animating

        Rectangle {
            x: guts.center.x - guts.revealRadius
            y: guts.center.y - guts.revealRadius
            width: guts.revealRadius * 2
            height: width
            radius: guts.revealRadius
            antialiasing: true
            color: "white"
        }
    }

    Item {
        id: frame
        width: guts.width
        height: guts.coverHeight
        layer.enabled: guts.animating
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: revealMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }

        Rectangle {
            anchors.fill: parent
            color: M3.surfaceContainerHigh
            topLeftRadius: guts.topRadius
            topRightRadius: guts.topRadius
            bottomLeftRadius: guts.bottomRadius
            bottomRightRadius: guts.bottomRadius
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            onWheel: wheel => wheel.accepted = false
        }

        AppBadge {
            x: 16
            y: 16
            visible: !guts.conversationGuts
            modelInterface: guts.modelInterface
        }

        Loader {
            x: 16
            y: 16
            width: 40
            height: 40
            active: guts.conversationGuts
            sourceComponent: ConversationIcon {
                modelInterface: guts.modelInterface
                important: guts.chosenMode === 2
            }
        }

        MText {
            x: 72
            y: 16
            width: guts.width - 72 - 56
            height: 20
            visible: guts.conversationGuts
            role: "titleSmallEmphasized"
            color: M3.surfaceContent
            maximumLineCount: 1
            verticalAlignment: Text.AlignTop
            text: guts.android ? String(guts.android.conversationName || "") : ""
        }

        MText {
            x: 72
            y: guts.conversationGuts ? 36 : 16
            width: guts.width - 72 - 56
            role: "bodyMedium"
            color: M3.surfaceContent
            maximumLineCount: 1
            verticalAlignment: Text.AlignTop
            text: guts.modelInterface ? guts.modelInterface.applicationName : ""
        }

        Item {
            id: gear
            x: guts.width - 56
            y: 0
            width: 56
            height: 56
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: i18nd("kernora-notifications", "More settings")
            Accessible.onPressAction: guts.openSettings()

            Item {
                anchors.centerIn: parent
                width: 40
                height: 40

                MStateLayer {
                    radius: 20
                    color: M3.primary
                    hovered: gearMouse.containsMouse
                    pressed: gearMouse.pressed
                    focused: gear.activeFocus
                    pressPoint: Qt.point(gearMouse.mouseX - 8, gearMouse.mouseY - 8)
                }
            }

            AospGlyph {
                x: 16
                y: 16
                size: 24
                viewport: 24
                color: M3.primary
                path: guts.settingsPath
            }

            MouseArea {
                id: gearMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: guts.openSettings()
            }
        }

        Item {
            id: controls
            x: 16
            y: 72
            width: guts.width - 32
            height: guts.conversationGuts ? muteButton.y + muteButton.height : guts.blockable ? silenceButton.y + silenceButton.height : unblockable.implicitHeight

            MText {
                id: unblockable
                width: parent.width
                visible: !guts.blockable && !guts.conversationGuts
                role: "bodyMedium"
                lineHeight: guts.line
                color: M3.classic ? M3.surfaceVariantContent : M3.surfaceContent
                wrapMode: Text.Wrap
                elide: Text.ElideNone
                verticalAlignment: Text.AlignTop
                text: i18nd("kernora-notifications", "These notifications can't be modified.")
            }

            ModeButton {
                id: priorityButton
                y: 0
                width: parent.width
                animate: guts.open
                visible: guts.conversationGuts
                selected: guts.chosenMode === 2
                glyph: guts.priorityPath
                label: i18nd("kernora-notifications", "Priority")
                summary: i18nd("kernora-notifications", "Shows at the top of conversation notifications and as a profile picture on lock screen")
                onPicked: guts.chosenMode = 2
            }

            ModeButton {
                id: defaultButton
                y: priorityButton.height + 8
                width: parent.width
                animate: guts.open
                visible: guts.conversationGuts
                selected: guts.chosenMode === 0
                glyph: guts.alertPath
                label: i18nd("kernora-notifications", "Default")
                summary: i18nd("kernora-notifications", "May ring or vibrate based on device settings")
                onPicked: guts.chosenMode = 0
            }

            ModeButton {
                id: muteButton
                y: defaultButton.y + defaultButton.height + 8
                width: parent.width
                animate: guts.open
                visible: guts.conversationGuts
                selected: guts.chosenMode === 4
                glyph: guts.silencePath
                label: i18nd("kernora-notifications", "Silent")
                summary: i18nd("kernora-notifications", "No sound or vibration but still appears in the conversation section")
                onPicked: guts.chosenMode = 4
            }

            ModeButton {
                id: alertButton
                y: 0
                width: parent.width
                animate: guts.open
                visible: guts.blockable && !guts.conversationGuts
                selected: !guts.chosenSilent
                glyph: guts.alertPath
                label: i18nd("kernora-notifications", "Default")
                summary: i18nd("kernora-notifications", "May ring or vibrate based on device settings")
                onPicked: guts.chosenSilent = false
            }

            ModeButton {
                id: silenceButton
                y: alertButton.height + 8
                width: parent.width
                animate: guts.open
                visible: guts.blockable && !guts.conversationGuts
                selected: guts.chosenSilent
                glyph: guts.silencePath
                label: i18nd("kernora-notifications", "Silent")
                summary: i18nd("kernora-notifications", "No sound or vibration")
                onPicked: guts.chosenSilent = true
            }
        }

        Item {
            id: bottomRow
            x: 16
            y: controls.y + controls.height + 16
            width: guts.width - 32
            height: 56

            GutsButton {
                id: dismissButton
                x: 0
                visible: !!guts.modelInterface && guts.modelInterface.closable
                text: i18nd("kernora-notifications", "Dismiss")
                onClicked: {
                    guts.pendingDismiss = true;
                    guts.hide(dismissButton);
                }
            }

            GutsButton {
                id: turnOffButton
                x: dismissButton.visible ? dismissButton.width + 8 : 0
                visible: guts.blockable && !guts.conversationGuts
                text: i18nd("kernora-notifications", "Turn off")
                onClicked: Globals.showBlocker(guts)
            }

            GutsButton {
                id: doneButton
                x: parent.width - width
                filled: true
                text: guts.changed ? i18nd("kernora-notifications", "Apply")
                                                              : i18nd("kernora-notifications", "Done")
                onClicked: {
                    guts.pendingApply = true;
                    guts.hide(doneButton);
                }
            }
        }
    }

    component ModeButton: Item {
        id: mode

        property bool selected: false
        property bool animate: false
        property string glyph
        property string label
        property string summary

        signal picked

        height: Math.max(M3.classic ? 0 : 48, 12 + labelText.height + (selected ? summaryText.implicitHeight : 0) + 12)
        activeFocusOnTab: true
        Accessible.role: Accessible.RadioButton
        Accessible.name: label
        Accessible.description: summary
        Accessible.checked: selected
        Accessible.onPressAction: picked()
        Keys.onSpacePressed: picked()

        Behavior on height {
            enabled: mode.animate
            NumberAnimation {
                duration: Math.round(350 * M3.motionScale)
                easing.type: Easing.BezierSpline
                easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
            }
        }

        Rectangle {
            anchors.fill: parent
            radius: mode.selected ? 28 : 16
            color: mode.selected ? M3.secondaryContainer : "transparent"
            border.width: 1
            border.color: mode.selected ? M3.outline : M3.outlineVariant
        }

        AospGlyph {
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            size: 24
            viewport: 24
            color: M3.surfaceContent
            path: mode.glyph
        }

        Item {
            x: 56
            width: parent.width - 72
            height: labelText.height + summaryText.implicitHeight * summaryText.opacity
            anchors.verticalCenter: parent.verticalCenter

            MText {
                id: labelText
                width: parent.width
                height: M3.classic ? 20 : 19
                role: "titleSmallEmphasized"
                color: M3.surfaceContent
                maximumLineCount: 1
                text: mode.label
            }

            MText {
                id: summaryText
                y: labelText.height
                width: parent.width
                role: "bodyMedium"
                lineHeight: guts.line
                color: M3.surfaceContent
                wrapMode: Text.Wrap
                maximumLineCount: 4
                verticalAlignment: Text.AlignTop
                text: mode.summary
                opacity: mode.selected ? 1 : 0
                visible: opacity > 0

                Behavior on opacity {
                    enabled: mode.animate
                    SequentialAnimation {
                        PauseAnimation {
                            duration: summaryText.opacity < 0.5 ? Math.round(150 * M3.motionScale) : 0
                        }
                        NumberAnimation {
                            duration: Math.round(350 * M3.motionScale)
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                        }
                    }
                }
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: mode.picked()
        }
    }
}
