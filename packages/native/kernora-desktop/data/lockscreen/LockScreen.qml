/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2014 Aleix Pol Gonzalez <aleixpol@blue-systems.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtCore
import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import org.kde.plasma.private.sessions 2.0
import org.kde.plasma.private.keyboardindicator as KeyboardIndicator
import org.kde.plasma.workspace.components 2.0 as PW
import org.kde.plasma.workspace.dbus as DBus
import org.kernora.m3

Item {
    id: root

    property bool debug: false
    property string notification
    signal clearPassword()
    signal notificationRepeated()
    property bool viewVisible: false
    property bool suspendToRamSupported: false
    property bool suspendToDiskSupported: false
    signal suspendToDisk()
    signal suspendToRam()

    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    implicitWidth: 800
    implicitHeight: 600

    function tr(text: string): string {
        return i18nd("plasma_shell_org.kde.plasma.desktop", text).replace("&", "");
    }

    function handleMessage(message: string): void {
        if (!message) {
            return;
        }
        if (!root.notification) {
            root.notification = message;
        } else if (root.notification.includes(message)) {
            root.notificationRepeated();
        } else {
            root.notification += "\n" + message;
        }
    }

    property bool passwordless: false
    property real exit: 0

    function unlock(): void {
        if (!leave.running) {
            leave.start();
        }
    }

    NumberAnimation {
        id: leave
        target: root
        property: "exit"
        to: 1
        duration: 220
        easing.type: Easing.Bezier
        easing.bezierCurve: [0.3, 0.0, 0.8, 0.15, 1.0, 1.0]
        onFinished: Qt.quit()
    }

    Connections {
        target: authenticator
        function onFailed(kind) {
            if (kind != 0) {
                return;
            }
            root.handleMessage(root.tr("Unlocking failed"));
            graceLockTimer.restart();
            notificationRemoveTimer.restart();
            shake.restart();
            echo.shake();
        }
        function onSucceeded() {
            if (authenticator.hadPrompt) {
                root.unlock();
            } else {
                root.passwordless = true;
                unlockButton.forceActiveFocus();
            }
        }
        function onInfoMessageChanged() {
            root.handleMessage(authenticator.infoMessage);
        }
        function onErrorMessageChanged() {
            root.handleMessage(authenticator.errorMessage);
        }
        function onPromptChanged(msg) {
            root.handleMessage(authenticator.prompt);
        }
        function onPromptForSecretChanged(msg) {
            password.forceActiveFocus();
        }
    }

    onClearPassword: {
        password.text = "";
        password.forceActiveFocus();
    }

    SessionManagement {
        id: sessionManagement
    }
    Connections {
        target: sessionManagement
        function onAboutToSuspend() {
            root.clearPassword();
        }
    }

    KeyboardIndicator.KeyState {
        id: capsLock
        key: Qt.Key_CapsLock
    }

    Timer {
        id: notificationRemoveTimer
        interval: 3000
        onTriggered: root.notification = ""
    }
    Timer {
        id: graceLockTimer
        interval: 3000
        onTriggered: {
            root.clearPassword();
            authenticator.startAuthenticating();
        }
    }

    readonly property bool ownBackground: typeof wallpaper === "undefined" || !wallpaper

    Rectangle {
        anchors.fill: parent
        color: M3.darkScheme.surface
        visible: root.ownBackground
    }
    Loader {
        id: scene
        anchors.fill: parent
        active: root.ownBackground
        source: "file:///usr/share/plasma/wallpapers/org.kernora.shapes/contents/ui/Scene.qml"
        property real phase: 0.4
        NumberAnimation on phase {
            from: 0.4
            to: 1.4
            duration: 420000
            loops: Animation.Infinite
        }
        onLoaded: {
            item.intro = 1;
            item.phase = Qt.binding(() => scene.phase % 1);
        }
    }
    MultiEffect {
        anchors.fill: parent
        source: root.ownBackground ? scene : (typeof wallpaper !== "undefined" ? wallpaper : null)
        visible: source !== null && lockScreen.reveal > 0.01
        autoPaddingEnabled: false
        blurEnabled: true
        blurMax: 64
        blur: lockScreen.reveal
    }
    Rectangle {
        anchors.fill: parent
        color: M3.darkScheme.surface
        opacity: (0.3 + 0.25 * lockScreen.reveal) * (1 - root.exit)
    }

    MouseArea {
        id: lockScreen

        property bool uiVisible: false
        readonly property color wallpaperInk: M3.darkScheme.surfaceContent
        readonly property bool blockUI: password.text.length > 0 || root.passwordless
        readonly property real reveal: Math.max(0, Math.min(1, revealSpring.value))
        readonly property real travel: Math.max(240, height * 0.4)
        property bool dragging: false
        property bool hinting: false
        property string shortcutMessage: ""
        property real pressY: 0
        property real pressReveal: 0
        property real lastY: 0
        property double lastTime: 0
        property real flick: 0

        function settle(open: bool, velocity: real): void {
            if (open !== uiVisible) {
                uiVisible = open;
            }
            revealSpring.animateTo(open ? 1 : 0, velocity);
            if (open && root.passwordless) {
                root.unlock();
            }
        }

        function endPeek(): void {
            if (!uiVisible && !dragging) {
                revealSpring.animateTo(0, 0);
            }
        }

        function peek(): void {
            hinting = true;
            hintTimer.restart();
            if (!uiVisible && !dragging && !nudge.running && revealSpring.value < 0.01) {
                nudge.start();
            }
        }

        MSpring {
            id: revealSpring
            dampingRatio: 0.82
            response: 0.42
        }

        SequentialAnimation {
            id: nudge
            ScriptAction { script: revealSpring.animateTo(0.08, 0) }
            PauseAnimation { duration: 180 }
            ScriptAction { script: lockScreen.endPeek() }
        }

        Timer {
            id: hintTimer
            interval: 3000
            onTriggered: {
                lockScreen.hinting = false;
                lockScreen.shortcutMessage = "";
            }
        }

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: dragging ? Qt.ClosedHandCursor : uiVisible || hinting ? Qt.ArrowCursor : Qt.BlankCursor
        opacity: 1 - root.exit
        transform: Translate { y: -72 * root.exit }
        onPressed: mouse => {
            pressY = mouse.y;
            lastY = mouse.y;
            lastTime = Date.now();
            pressReveal = reveal;
            flick = 0;
            dragging = false;
        }
        onPositionChanged: mouse => {
            if (!pressed) {
                if (!uiVisible) {
                    peek();
                }
                return;
            }
            const distance = pressY - mouse.y;
            if (!dragging && Math.abs(distance) > 8) {
                dragging = true;
                nudge.stop();
            }
            if (dragging) {
                revealSpring.jumpTo(Math.max(0, Math.min(1, pressReveal + distance / travel)));
                const now = Date.now();
                flick = (lastY - mouse.y) / Math.max(1, now - lastTime) * 1000;
                lastY = mouse.y;
                lastTime = now;
            }
        }
        onReleased: {
            if (!dragging) {
                settle(true, 0);
                return;
            }
            dragging = false;
            settle(flick > 600 || (flick > -600 && reveal > 0.4), flick / travel);
        }
        onCanceled: {
            dragging = false;
            settle(reveal > 0.4, 0);
        }
        onWheel: wheel => {
            if (uiVisible) {
                return;
            }
            const delta = wheel.pixelDelta.y !== 0 ? wheel.pixelDelta.y : wheel.angleDelta.y / 2;
            revealSpring.jumpTo(Math.max(0, Math.min(1, reveal + Math.abs(delta) / travel)));
            wheelSettle.restart();
        }
        Timer {
            id: wheelSettle
            interval: 160
            onTriggered: lockScreen.settle(lockScreen.reveal > 0.3, 0)
        }
        Component.onCompleted: {
            revealSpring.jumpTo(uiVisible ? 1 : 0);
            password.forceActiveFocus();
        }
        onUiVisibleChanged: {
            if (blockUI) {
                fadeoutTimer.running = false;
            } else if (uiVisible) {
                fadeoutTimer.restart();
            }
            if (!dragging) {
                revealSpring.animateTo(uiVisible ? 1 : 0);
            }
            password.forceActiveFocus();
            authenticator.startAuthenticating();
        }
        onBlockUIChanged: {
            if (blockUI) {
                fadeoutTimer.running = false;
                uiVisible = true;
            } else {
                fadeoutTimer.restart();
            }
        }
        Keys.onEscapePressed: {
            if (uiVisible) {
                uiVisible = false;
                root.clearPassword();
            }
        }
        Keys.onPressed: event => {
            uiVisible = true;
            event.accepted = false;
        }
        Timer {
            id: fadeoutTimer
            interval: 10000
            onTriggered: {
                if (!lockScreen.blockUI) {
                    lockScreen.uiVisible = false;
                }
            }
        }

        property date now: new Date()
        Timer {
            interval: 1000
            running: true
            repeat: true
            onTriggered: lockScreen.now = new Date()
        }
        Settings {
            id: clockStore
            location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/kernorarc"
            category: "LockClock"
            property string style: "flex"
            property int preset: MClockStyle.defaultPreset
            property bool round: true
            property string colour: "default"
            property int tone: MClockStyle.defaultTone
            property bool large: true
        }
        Settings {
            id: weatherStore
            location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/kernorarc"
            category: "Weather"
            property var nowTemperature
            property var nowCode
            property var nowDay
            property var nowTime
        }
        Settings {
            id: noteStore
            location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/kernorarc"
            category: "LockNotifications"
            property bool show: true
            property bool compact: false
            property bool seen: true
            property bool silent: false
            property bool sensitive: true
        }
        property var notes: []
        property string notesJson: "[]"
        readonly property var shownNotes: noteStore.show ? notes.filter(n => (noteStore.seen || !n.read) && (noteStore.silent || !n.silent)) : []
        readonly property bool listMode: !noteStore.compact && shownNotes.length > 0
        readonly property bool shelfMode: noteStore.compact && shownNotes.length > 0
        property real split: listMode ? 1 : 0
        Behavior on split {
            NumberAnimation {
                duration: M3.durationLong2
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingEmphasizedDecelerate
            }
        }
        Timer {
            interval: 3000
            running: shortcutService.registered && noteStore.show
            repeat: true
            triggeredOnStart: true
            onTriggered: {
                const reply = DBus.SessionBus.asyncCall({
                    service: "org.kernora.LockScreen",
                    path: "/LockScreen",
                    iface: "org.kernora.LockScreen",
                    member: "Notifications",
                    arguments: []
                });
                reply.finished.connect(() => {
                    if (reply.isError) {
                        return;
                    }
                    const value = reply.value;
                    const json = String(value !== null && typeof value === "object" ? value.value : value);
                    if (json === lockScreen.notesJson) {
                        return;
                    }
                    try {
                        const rows = JSON.parse(json);
                        lockScreen.notesJson = json;
                        lockScreen.notes = Array.isArray(rows) ? rows : [];
                    } catch (error) {
                        lockScreen.notes = [];
                    }
                });
            }
        }
        function noteTime(stamp: real): string {
            const minutes = Math.floor((lockScreen.now.getTime() - stamp) / 60000);
            if (minutes < 1) {
                return i18nd("kernora-ui", "now");
            }
            if (minutes < 60) {
                return i18nd("kernora-ui", "%1 min", minutes);
            }
            if (minutes < 24 * 60) {
                return i18nd("kernora-ui", "%1 h", Math.floor(minutes / 60));
            }
            return new Date(stamp).toLocaleDateString(Qt.locale(), "d MMM");
        }

        readonly property string clockFace: MClockStyle.validFace(clockStore.style)
        readonly property bool clockBoard: clockFace === "weather" && clockStore.large
        readonly property var skyNow: MClockStyle.weather(weatherStore.nowTemperature, weatherStore.nowCode, weatherStore.nowDay, weatherStore.nowTime)
        readonly property real clockFade: Math.max(0, 1 - 2 * reveal)
        MClock {
            visible: lockScreen.clockBoard && opacity > 0
            x: 28
            y: 28
            width: parent.width * (1 - lockScreen.split / 2) - 56
            height: parent.height - 28 - 48 - 56 - 24
            opacity: lockScreen.clockFade
            face: "weather"
            now: lockScreen.now
            ticking: false
            colourId: clockStore.colour
            tone: clockStore.tone
            weather: lockScreen.skyNow
            darkBackground: true
        }
        ColumnLayout {
            id: clock
            visible: !lockScreen.clockBoard && opacity > 0
            readonly property real lockSpace: 48 + 56
            x: clockStore.large ? (parent.width * (1 - lockScreen.split / 2) - width) / 2 : 28
            y: clockStore.large ? Math.max(24, (parent.height - lockSpace - height) / 2) : 28
            spacing: 0
            opacity: lockScreen.clockFade
            scale: 1 - 0.08 * lockScreen.reveal
            transformOrigin: clockStore.large ? Item.Center : Item.TopLeft
            RowLayout {
                Layout.alignment: clockStore.large ? Qt.AlignHCenter : Qt.AlignLeft
                spacing: 12
                MClock {
                    Layout.alignment: Qt.AlignVCenter
                    now: lockScreen.now
                    ticking: false
                    large: clockStore.large
                    face: lockScreen.clockFace
                    weather: lockScreen.skyNow
                    preset: clockStore.preset
                    round: clockStore.round
                    colourId: clockStore.colour
                    tone: clockStore.tone
                    darkBackground: true
                }
                MClockDate {
                    Layout.alignment: Qt.AlignVCenter
                    visible: !clockStore.large
                    stacked: true
                    now: lockScreen.now
                    weather: lockScreen.skyNow
                    ink: lockScreen.wallpaperInk
                }
            }
            MClockDate {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 27
                visible: clockStore.large
                now: lockScreen.now
                weather: lockScreen.skyNow
                ink: lockScreen.wallpaperInk
            }
            NoteShelf {
                Layout.alignment: clockStore.large ? Qt.AlignHCenter : Qt.AlignLeft
                Layout.topMargin: 16
                visible: lockScreen.shelfMode
                notes: lockScreen.shownNotes
                ink: lockScreen.wallpaperInk
            }
        }
        NoteShelf {
            x: 34
            y: parent.height - 120
            visible: lockScreen.shelfMode && lockScreen.clockBoard
            opacity: lockScreen.clockFade
            notes: lockScreen.shownNotes
            ink: lockScreen.wallpaperInk
        }

        Settings {
            id: shortcutStore
            location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/kernorarc"
            category: "LockShortcuts"
            property string start: "dnd"
            property string end: "mute"
        }
        DBus.DBusServiceWatcher {
            id: shortcutService
            busType: DBus.BusType.Session
            watchedService: "org.kernora.LockScreen"
        }

        component NoteIcon: Item {
            id: noteIcon

            property string icon
            property color ink

            width: 20
            height: 20

            MIcon {
                id: picture
                anchors.fill: parent
                size: 20
                isMask: false
                source: noteIcon.icon
                visible: noteIcon.icon !== "" && valid
            }
            MIcon {
                anchors.fill: parent
                size: 20
                source: "preferences-desktop-notification"
                color: noteIcon.ink
                visible: !picture.visible
            }
        }

        component NoteShelf: Row {
            id: shelf

            property var notes: []
            property color ink

            spacing: 8

            Repeater {
                model: shelf.notes.slice(0, 6)

                delegate: NoteIcon {
                    required property var modelData
                    anchors.verticalCenter: parent.verticalCenter
                    icon: modelData.icon || ""
                    ink: shelf.ink
                }
            }
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 6
                height: 6
                radius: 3
                color: shelf.ink
                visible: shelf.notes.length > 6
            }
        }

        component Shortcut: Item {
            id: shortcut

            property string kind
            property bool active: false
            property bool held: false
            property real shake: 0
            property real fade: 1
            property bool available: false
            readonly property bool known: kind === "dnd" || kind === "mute"

            signal tooShort()

            function call(member: string, apply: bool): void {
                const reply = DBus.SessionBus.asyncCall({
                    service: "org.kernora.LockScreen",
                    path: "/LockScreen",
                    iface: "org.kernora.LockScreen",
                    member: member,
                    arguments: [new DBus.string(shortcut.kind)],
                    signature: "(s)"
                });
                reply.finished.connect(() => {
                    if (!reply.isError) {
                        const value = reply.value;
                        shortcut.active = (value !== null && typeof value === "object" ? value.value : value) === true;
                    }
                });
            }

            Component.onCompleted: if (known) call("IsActive", false)
            onKindChanged: if (known) call("IsActive", false)

            width: 48
            height: 48
            visible: known && available && opacity > 0
            opacity: fade
            Accessible.role: Accessible.Button
            Accessible.name: kind === "dnd" ? i18nd("kernora-ui", "Do Not Disturb") : i18nd("kernora-ui", "Mute")
            Accessible.onPressAction: call("Toggle", true)

            Rectangle {
                id: face
                anchors.fill: parent
                radius: width / 2
                color: shortcut.active ? M3.primaryFixed : M3.surfaceContainerHigh
                transform: Translate { x: shortcut.shake }

                Behavior on color {
                    ColorAnimation { duration: M3.durationShort4 }
                }

                MIcon {
                    anchors.centerIn: parent
                    size: 24
                    source: shortcut.kind === "dnd" ? "do-not-disturb" : "audio-volume-muted"
                    color: shortcut.active ? M3.primaryFixedContent : M3.surfaceContent
                }
            }

            NumberAnimation {
                id: grow
                target: face
                property: "scale"
                to: 1.5
                duration: 400
                easing.type: Easing.Linear
            }
            NumberAnimation {
                id: settle
                target: face
                property: "scale"
                to: 1
                duration: M3.durationShort4
                easing.type: Easing.Bezier
                easing.bezierCurve: M3.easingStandard
            }
            SequentialAnimation {
                id: shakeAnimation
                loops: 3
                NumberAnimation { target: shortcut; property: "shake"; to: -4; duration: 24 }
                NumberAnimation { target: shortcut; property: "shake"; to: 4; duration: 47 }
                NumberAnimation { target: shortcut; property: "shake"; to: 0; duration: 24 }
            }

            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                pressAndHoldInterval: 400
                onPressed: {
                    shortcut.held = false;
                    settle.stop();
                    grow.restart();
                }
                onPressAndHold: {
                    shortcut.held = true;
                    grow.stop();
                    settle.restart();
                    shortcut.call("Toggle", true);
                }
                onReleased: {
                    if (!shortcut.held) {
                        grow.stop();
                        settle.restart();
                        shakeAnimation.restart();
                        shortcut.tooShort();
                    }
                }
                onCanceled: {
                    grow.stop();
                    settle.restart();
                }
            }
        }

        function shortcutHint(): void {
            shortcutMessage = i18nd("kernora-ui", "Touch & hold shortcut");
            hinting = true;
            hintTimer.restart();
        }

        Shortcut {
            x: 16
            y: parent.height - 32 - height
            kind: shortcutStore.start
            available: shortcutService.registered
            fade: Math.max(0, 1 - 2.5 * lockScreen.reveal)
            onTooShort: lockScreen.shortcutHint()
        }
        Shortcut {
            x: parent.width - 16 - width
            y: parent.height - 32 - height
            kind: shortcutStore.end
            available: shortcutService.registered
            fade: Math.max(0, 1 - 2.5 * lockScreen.reveal)
            onTooShort: lockScreen.shortcutHint()
        }

        Item {
            id: noteStack
            readonly property real floor: media.active ? Math.min(parent.height - 104, media.y - 24) : parent.height - 104
            readonly property int cardHeight: 72
            readonly property int fit: Math.max(1, Math.floor((height + 2) / (cardHeight + 2)))
            readonly property int count: lockScreen.shownNotes.length > fit
                ? Math.max(1, Math.floor((height - 48 + 2) / (cardHeight + 2))) : lockScreen.shownNotes.length
            readonly property var cards: lockScreen.listMode ? lockScreen.shownNotes.slice(0, count) : []
            readonly property var rest: lockScreen.listMode ? lockScreen.shownNotes.slice(count) : []
            width: Math.min(592, parent.width / 2 - 48)
            x: parent.width / 2 + (parent.width / 2 - width) / 2
            y: 72
            height: Math.max(0, floor - y)
            opacity: lockScreen.split * Math.max(0, 1 - 2.5 * lockScreen.reveal)
            visible: opacity > 0

            Column {
                id: noteColumn
                width: parent.width
                spacing: 2

                Repeater {
                    model: noteStack.cards

                    delegate: Rectangle {
                        id: note

                        required property var modelData
                        required property int index
                        readonly property bool first: index === 0
                        readonly property bool last: index === noteStack.cards.length - 1
                        readonly property bool open: noteStore.sensitive

                        width: noteColumn.width
                        height: noteStack.cardHeight
                        topLeftRadius: first ? 28 : 4
                        topRightRadius: first ? 28 : 4
                        bottomLeftRadius: last ? 28 : 4
                        bottomRightRadius: last ? 28 : 4
                        color: Qt.alpha(M3.surfaceContainer, 0.94)

                        Rectangle {
                            x: 16
                            y: 16
                            width: 40
                            height: 40
                            radius: 20
                            color: M3.primaryContainer
                            visible: !appIcon.visible

                            MIcon {
                                anchors.centerIn: parent
                                size: 24
                                source: "preferences-desktop-notification"
                                color: M3.primaryContainerContent
                            }
                        }
                        MIcon {
                            id: appIcon
                            x: 16
                            y: 16
                            size: 40
                            isMask: false
                            source: note.modelData.icon || ""
                            visible: source !== "" && valid
                        }

                        RowLayout {
                            x: 72
                            y: 16
                            width: parent.width - 72 - 16
                            spacing: 0

                            Text {
                                Layout.fillWidth: implicitWidth > parent.width - stamp.implicitWidth
                                text: note.open && note.modelData.summary ? note.modelData.summary : note.modelData.app
                                color: M3.surfaceContent
                                font.family: M3.typeface
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                maximumLineCount: 1
                                renderType: Text.QtRendering
                            }
                            Text {
                                id: stamp
                                text: " · " + lockScreen.noteTime(note.modelData.time)
                                color: M3.surfaceVariantContent
                                font.family: M3.typeface
                                font.pixelSize: 12
                                renderType: Text.QtRendering
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                        }
                        Text {
                            x: 72
                            y: 38
                            width: parent.width - 72 - 16
                            text: note.open ? (note.modelData.body || note.modelData.app) : i18nd("kernora-ui", "New notification")
                            color: M3.surfaceVariantContent
                            font.family: M3.typeface
                            font.pixelSize: 14
                            elide: Text.ElideRight
                            maximumLineCount: 1
                            renderType: Text.QtRendering
                        }
                    }
                }
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                y: noteColumn.height
                height: 48
                spacing: 8
                visible: noteStack.rest.length > 0

                Repeater {
                    model: noteStack.rest.slice(0, 8)

                    delegate: NoteIcon {
                        required property var modelData
                        anchors.verticalCenter: parent.verticalCenter
                        icon: modelData.icon || ""
                        ink: lockScreen.wallpaperInk
                    }
                }
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 6
                    height: 6
                    radius: 3
                    color: lockScreen.wallpaperInk
                    visible: noteStack.rest.length > 8
                }
            }
        }

        KernoraMediaControls {
            id: media
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 24
            opacity: active ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: M3.durationMedium4 } }
        }

        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: media.active ? 24 + media.height + 24 : 48
            spacing: 12
            opacity: Math.max(0, 1 - 2.5 * lockScreen.reveal)
            visible: opacity > 0
            transform: Translate { y: -lockScreen.travel * 0.5 * lockScreen.reveal }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: lockScreen.shortcutMessage.length > 0 ? lockScreen.shortcutMessage : i18nd("kernora-ui", "Swipe up or start typing")
                color: lockScreen.wallpaperInk
                font.family: M3.typeface
                font.pixelSize: 15
                font.weight: Font.Medium
                opacity: lockScreen.hinting ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: M3.durationMedium2 } }
            }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 56
                height: 56
                radius: 28
                color: Qt.alpha(M3.surfaceContainerHigh, 0.9)
                MIcon {
                    anchors.centerIn: parent
                    size: 24
                    source: "system-lock-screen"
                    color: M3.surfaceContent
                }
            }
        }

        Rectangle {
            id: card
            readonly property bool shown: lockScreen.reveal > 0.5
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height * 0.5 - height * 0.25 + (1 - lockScreen.reveal) * lockScreen.travel * 0.6
            width: 400
            height: cardColumn.implicitHeight + 64
            radius: M3.classic ? M3.cornerDialog : 36
            color: Qt.alpha(M3.surfaceContainer, 0.94)
            opacity: Math.max(0, Math.min(1, (lockScreen.reveal - 0.25) / 0.55))

            SequentialAnimation {
                id: shake
                NumberAnimation { target: card; property: "anchors.horizontalCenterOffset"; to: -14; duration: 50 }
                NumberAnimation { target: card; property: "anchors.horizontalCenterOffset"; to: 14; duration: 80 }
                NumberAnimation { target: card; property: "anchors.horizontalCenterOffset"; to: -8; duration: 70 }
                NumberAnimation { target: card; property: "anchors.horizontalCenterOffset"; to: 0; duration: 60 }
            }

            ColumnLayout {
                id: cardColumn
                anchors.centerIn: parent
                width: parent.width - 64
                spacing: 14

                Item {
                    Layout.alignment: Qt.AlignHCenter
                    implicitWidth: 104
                    implicitHeight: 104
                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        color: M3.primaryContainer
                        Text {
                            anchors.centerIn: parent
                            visible: face.status !== Image.Ready
                            text: kscreenlocker_userName.charAt(0).toUpperCase()
                            color: M3.primaryContainerContent
                            font.family: M3.typeface
                            font.pixelSize: 44
                            font.weight: Font.Medium
                        }
                    }
                    Image {
                        id: face
                        anchors.fill: parent
                        source: kscreenlocker_userImage !== ""
                            ? "file://" + kscreenlocker_userImage.split("/").map(encodeURIComponent).join("/") : ""
                        sourceSize: Qt.size(208, 208)
                        fillMode: Image.PreserveAspectCrop
                        visible: false
                    }
                    Rectangle {
                        id: faceMask
                        anchors.fill: parent
                        radius: width / 2
                        visible: false
                        layer.enabled: true
                    }
                    MultiEffect {
                        anchors.fill: parent
                        source: face
                        visible: face.status === Image.Ready
                        maskEnabled: true
                        maskSource: faceMask
                        maskThresholdMin: 0.5
                        maskSpreadAtMin: 1.0
                    }
                }

                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: kscreenlocker_userName
                    color: M3.surfaceContent
                    font.family: M3.typeface
                    font.pixelSize: 24
                    elide: Text.ElideRight
                    renderType: Text.QtRendering
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    spacing: 10
                    visible: !root.passwordless

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 56
                        radius: M3.radius("field", 56)
                        color: M3.surfaceContainerHighest
                        border.width: password.activeFocus ? 2 : 0
                        border.color: root.notification.length > 0 ? M3.error : M3.primary

                        TextInput {
                            id: password
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 24
                            anchors.rightMargin: 20
                            anchors.verticalCenter: parent.verticalCenter
                            echoMode: TextInput.NoEcho
                            cursorDelegate: Item {}
                            focus: true
                            enabled: !authenticator.graceLocked && !graceLockTimer.running
                            color: M3.surfaceContent
                            selectionColor: M3.primaryContainer
                            font.family: M3.typeface
                            font.pixelSize: 18
                            renderType: Text.QtRendering
                            clip: true
                            onAccepted: authenticator.respond(text)
                            onTextChanged: notificationRemoveTimer.restart()

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                visible: password.text.length === 0
                                text: root.tr("Password")
                                color: M3.surfaceVariantContent
                                font: password.font
                            }
                        }
                        MShapeEcho {
                            id: echo
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 20
                            anchors.rightMargin: 16
                            anchors.verticalCenter: parent.verticalCenter
                            count: password.text.length
                            color: M3.primary
                            size: 24
                            spacing: 9
                        }
                    }
                    Rectangle {
                        implicitWidth: 56
                        implicitHeight: 56
                        radius: 28 - 12 * loginMorph.value
                        color: M3.primary
                        opacity: password.enabled ? 1 : 0.5
                        MMorph { id: loginMorph; active: loginMouse.pressed && !M3.classic }
                        MIcon {
                            anchors.centerIn: parent
                            size: 26
                            source: "go-next"
                            color: M3.primaryContent
                        }
                        MouseArea {
                            id: loginMouse
                            anchors.fill: parent
                            enabled: card.shown
                            cursorShape: Qt.PointingHandCursor
                            onClicked: password.accepted()
                        }
                    }
                }

                Rectangle {
                    id: unlockButton
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.passwordless
                    implicitWidth: unlockLabel.implicitWidth + 48
                    implicitHeight: 48
                    radius: M3.radius("button", 48)
                    color: M3.primary
                    activeFocusOnTab: true
                    Keys.onReturnPressed: root.unlock()
                    Keys.onEnterPressed: root.unlock()
                    Text {
                        id: unlockLabel
                        anchors.centerIn: parent
                        text: root.tr("Unlock")
                        color: M3.primaryContent
                        font.family: M3.typeface
                        font.pixelSize: 15
                        font.weight: Font.Medium
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: card.shown
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.unlock()
                    }
                }

                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    visible: text.length > 0
                    text: {
                        const parts = [];
                        if (capsLock.locked) {
                            parts.push(root.tr("Caps Lock is on"));
                        }
                        if (root.notification) {
                            parts.push(root.notification);
                        }
                        return parts.join(" • ");
                    }
                    color: root.notification.length > 0 ? M3.error : M3.surfaceVariantContent
                    font.family: M3.typeface
                    font.pixelSize: 14
                    wrapMode: Text.Wrap
                }
            }
        }

        RowLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 24
            spacing: 8
            opacity: Math.max(0, Math.min(1, (lockScreen.reveal - 0.4) / 0.6))
            visible: opacity > 0

            PW.KeyboardLayoutSwitcher {
                id: keyboardLayouts
                acceptedButtons: Qt.NoButton
                visible: false
            }
            Chip {
                visible: keyboardLayouts.hasMultipleKeyboardLayouts
                icon: "input-keyboard"
                label: keyboardLayouts.layoutNames.shortName ? keyboardLayouts.layoutNames.shortName.toUpperCase() : ""
                onClicked: {
                    keyboardLayouts.keyboardLayout.switchToNextLayout();
                    password.forceActiveFocus();
                }
            }
            Item { Layout.fillWidth: true }
            PowerButton {
                visible: root.suspendToRamSupported
                icon: "system-suspend"
                label: root.tr("Slee&p")
                onClicked: root.suspendToRam()
            }
            PowerButton {
                visible: root.suspendToDiskSupported
                icon: "system-suspend-hibernate"
                label: root.tr("&Hibernate")
                onClicked: root.suspendToDisk()
            }
            PowerButton {
                visible: sessionManagement.canSwitchUser
                icon: "system-switch-user"
                label: root.tr("Switch &User")
                onClicked: sessionManagement.switchUser()
            }
        }
    }

    component Chip: Rectangle {
        id: chip
        property string icon
        property string label
        signal clicked()
        implicitWidth: chipRow.implicitWidth + 28
        implicitHeight: 40
        radius: 20
        color: chipMouse.containsMouse ? Qt.alpha(M3.surfaceContainerHigh, 0.95) : Qt.alpha(M3.surfaceContainer, 0.85)
        RowLayout {
            id: chipRow
            anchors.centerIn: parent
            spacing: 8
            MIcon { size: 20; source: chip.icon; color: M3.surfaceVariantContent }
            Text { text: chip.label; color: M3.surfaceContent; font.family: M3.typeface; font.pixelSize: 14 }
        }
        MouseArea {
            id: chipMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: chip.clicked()
        }
    }

    component PowerButton: Rectangle {
        id: button
        property string icon
        property string label
        signal clicked()
        implicitWidth: 48
        implicitHeight: 48
        radius: 24
        color: buttonMouse.containsMouse ? Qt.alpha(M3.surfaceContainerHighest, 0.95) : Qt.alpha(M3.surfaceContainerHigh, 0.85)
        Accessible.role: Accessible.Button
        Accessible.name: label
        MIcon {
            anchors.centerIn: parent
            size: 22
            source: button.icon
            color: M3.surfaceContent
        }
        MouseArea {
            id: buttonMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: button.clicked()
        }
        Rectangle {
            anchors.bottom: parent.top
            anchors.bottomMargin: 8
            anchors.horizontalCenter: parent.horizontalCenter
            width: tipText.implicitWidth + 16
            height: 28
            radius: 4
            color: M3.inverseSurface
            opacity: buttonMouse.containsMouse ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: M3.durationShort3 } }
            Text {
                id: tipText
                anchors.centerIn: parent
                text: button.label
                color: M3.inverseOnSurface
                font.family: M3.typeface
                font.pixelSize: 12
            }
        }
    }
}
