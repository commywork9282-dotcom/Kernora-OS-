/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kernora.m3

Rectangle {
    id: root

    color: M3.darkScheme.surface

    readonly property bool russian: Qt.locale().name.startsWith("ru")
    function tr(en: string, ru: string): string {
        return russian ? ru : en;
    }

    property int userIndex: userModel.lastIndex >= 0 ? userModel.lastIndex : 0
    property int sessionIndex: sessionModel.lastIndex >= 0 ? sessionModel.lastIndex : 0
    property bool busy: false
    property real exit: 0
    property int said: 0
    property string guess
    property bool pending: false
    readonly property bool ready: pending && bouncer.settled
    property string lastGuess

    property bool open: false
    property bool flinging: false
    readonly property real reveal: Math.max(0, Math.min(1, revealSpring.value))
    readonly property real lift: Math.max(reveal, 0.08 * peekSpring.value)
    readonly property real lockFade: Math.max(0, 1 - lift / 0.3) * (1 - exit)
    readonly property real lockRise: Math.min(1, lift / 0.3)
    readonly property real travel: Math.max(240, height * 0.4)
    readonly property real blur: Math.max(exit, bouncer.backdropOpacity)
    property bool hinting: false

    readonly property bool restarted: lastCover.status === Image.Error
    readonly property string primaryLine: said === 1 ? tr("Wrong password. Try again.", "Неверный пароль.") : tr("Enter password", "Введите пароль")
    readonly property string secondaryLine: said === 2 ? tr("Already tried that password. Try another.", "Вы уже вводили этот пароль. Попробуйте другой.")
        : keyboard.capsLock ? tr("Caps Lock is on", "Включён Caps Lock")
        : said === 1 ? ""
        : restarted ? tr("Password required after device restarts", "После перезапуска необходимо ввести пароль") : ""

    function settle(show: bool, velocity: real): void {
        flinging = true;
        open = show;
        flinging = false;
        sweep.stop();
        revealSpring.animateTo(show ? 1 : 0, velocity);
    }

    function move(show: bool): void {
        revealSpring.stop();
        sweep.stop();
        sweep.to = show ? 1 : 0;
        sweep.duration = Math.max(1, Math.round((show ? 250 : 500) * M3.motionScale));
        sweep.start();
    }

    function endPeek(): void {
        if (!open && !swipe.dragging) {
            peekSpring.animateTo(0, 0);
        }
    }

    function peek(): void {
        hinting = true;
        hintTimer.restart();
        if (!open && !swipe.dragging && !nudge.running && revealSpring.value < 0.01) {
            nudge.start();
        }
    }

    function say(kind: int): void {
        said = kind;
        saidTimer.restart();
    }

    onOpenChanged: {
        if (!swipe.dragging && !flinging) {
            move(open);
        }
        if (open) {
            idleTimer.restart();
        }
        bouncer.focusInput();
    }

    onRevealChanged: {
        if (reveal <= 0 && !open && !swipe.dragging) {
            bouncer.reset();
        }
    }

    MSpring {
        id: revealSpring
        dampingRatio: 0.82
        response: 0.42
    }

    MSpring {
        id: peekSpring
        dampingRatio: 0.82
        response: 0.42
    }

    NumberAnimation {
        id: sweep
        target: revealSpring
        property: "value"
        easing.type: Easing.Bezier
        easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
        onFinished: revealSpring.jumpTo(to)
    }

    SequentialAnimation {
        id: nudge
        ScriptAction { script: peekSpring.animateTo(1, 0) }
        PauseAnimation { duration: 180 }
        ScriptAction { script: root.endPeek() }
    }

    Timer {
        id: hintTimer
        interval: 3000
        onTriggered: root.hinting = false
    }

    Timer {
        id: idleTimer
        interval: 15000
        onTriggered: {
            if (bouncer.text.length === 0 && !root.busy && !bouncer.menuOpen) {
                root.open = false;
            }
        }
    }

    HoverHandler {
        property point last
        onPointChanged: {
            const at = point.scenePosition;
            if (at.x === last.x && at.y === last.y) {
                return;
            }
            last = at;
            if (root.open) {
                idleTimer.restart();
            }
        }
    }

    Timer {
        id: saidTimer
        interval: 2000
        onTriggered: root.said = 0
    }

    Image {
        id: lastCover
        visible: false
        asynchronous: false
        cache: false
        sourceSize: Qt.size(1, 1)
        source: "file:///var/lib/kernora/greeter-cover/" + Screen.virtualX + "_" + Screen.virtualY + ".bmp"
    }

    readonly property var user: accounts.count > userIndex ? accounts.objectAt(userIndex) : null
    readonly property var people: {
        const list = [];
        for (let i = 0; i < accounts.count; ++i) {
            const person = accounts.objectAt(i);
            list.push({ name: person ? person.displayName : "", avatar: person ? person.picture : "" });
        }
        return list;
    }

    function submit(text: string): void {
        const user = root.user;
        if (!user || root.busy || text.length === 0) {
            return;
        }
        if (text === root.lastGuess) {
            root.say(2);
            bouncer.text = "";
            return;
        }
        root.busy = true;
        root.guess = text;
        root.pending = true;
    }

    function send(): void {
        if (!root.pending) {
            return;
        }
        root.pending = false;
        const name = root.user.userName;
        const text = root.guess;
        const session = root.sessionIndex;
        let sent = false;
        const go = () => {
            if (!sent) {
                sent = true;
                sddm.login(name, text, session);
            }
        };
        const file = "/var/lib/kernora/greeter-cover/" + Screen.virtualX + "_" + Screen.virtualY + ".bmp";
        const grabbed = wallpapers.grabToImage(result => {
            result.saveToFile(file);
            go();
        }, Qt.size(Math.ceil(width / 4), Math.ceil(height / 4)));
        if (grabbed) {
            fallback.go = go;
            fallback.restart();
        } else {
            go();
        }
    }

    onReadyChanged: {
        if (ready) {
            Qt.callLater(root.send);
        }
    }

    Timer {
        id: fallback
        property var go: null
        interval: 500
        onTriggered: {
            if (go) {
                go();
                go = null;
            }
        }
    }

    Connections {
        target: sddm
        function onLoginFailed() {
            if (!root.busy) {
                return;
            }
            root.busy = false;
            root.lastGuess = root.guess;
            root.guess = "";
            root.say(1);
            bouncer.text = "";
            bouncer.focusInput();
        }
        function onLoginSucceeded() {
            root.exit = 1;
        }
    }

    Item {
        id: wallpapers
        anchors.fill: parent

        Repeater {
            model: screenModel
            delegate: Item {
                required property rect geometry
                x: geometry.x
                y: geometry.y
                width: geometry.width
                height: geometry.height

                readonly property string wallpaper: /^org\.kernora\.[a-z]+$/.test(config.wallpaper || "") ? config.wallpaper : "org.kernora.shapes"
                readonly property bool picture: config.wallpaper === "org.kde.image" && (config.wallpaperImage || "").length > 0

                layer.enabled: root.blur > 0
                layer.effect: MultiEffect {
                    autoPaddingEnabled: false
                    blurEnabled: true
                    blur: root.blur
                    blurMax: Math.round(34 * M3.scale)
                }
                Loader {
                    id: scene
                    anchors.fill: parent
                    active: !parent.picture || backdrop.status === Image.Error
                    source: "file:///usr/share/plasma/wallpapers/" + (parent.picture ? "org.kernora.shapes" : parent.wallpaper) + "/contents/ui/Scene.qml"
                    readonly property real loop: status === Loader.Ready && item.loopSeconds > 0 ? item.loopSeconds : 180
                    readonly property real offset: (parent.x / 7919 + parent.y / 104729) % 1
                    property real phase: 0
                    function clockPhase(): real {
                        return (offset + Date.now() / 1000 / loop) % 1;
                    }
                    Timer {
                        interval: 33
                        repeat: true
                        running: config.background !== "still" && scene.status === Loader.Ready
                        onTriggered: scene.phase = scene.clockPhase()
                    }
                    onLoaded: {
                        item.intro = 1;
                        scene.phase = scene.clockPhase();
                        item.phase = Qt.binding(() => scene.phase);
                    }
                    onStatusChanged: {
                        if (status === Loader.Error && source.toString().indexOf("org.kernora.shapes") < 0) {
                            source = "file:///usr/share/plasma/wallpapers/org.kernora.shapes/contents/ui/Scene.qml";
                        }
                    }
                }
                Image {
                    id: backdrop
                    anchors.fill: parent
                    visible: parent.picture && status === Image.Ready
                    source: parent.picture ? "file://" + config.wallpaperImage : ""
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    sourceSize.width: parent.width
                }
                Rectangle {
                    anchors.fill: parent
                    color: M3.darkScheme.surface
                    opacity: 0.25 * (1 - bouncer.backdropOpacity) * (1 - root.exit)
                }
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        color: M3.scrim
        opacity: 0.32 * bouncer.backdropOpacity * (1 - root.exit)
    }

    property date now: new Date()
    Timer {
        interval: 1000
        running: true
        repeat: true
        onTriggered: root.now = new Date()
    }

    MouseArea {
        id: swipe

        property bool dragging: false
        property real pressY: 0
        property real pressReveal: 0
        property real lastY: 0
        property double lastTime: 0
        property real flick: 0

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: dragging ? Qt.ClosedHandCursor : Qt.ArrowCursor
        onPressed: mouse => {
            pressY = mouse.y;
            lastY = mouse.y;
            lastTime = Date.now();
            pressReveal = root.reveal;
            flick = 0;
            dragging = false;
        }
        onPositionChanged: mouse => {
            if (!pressed) {
                if (!root.open) {
                    root.peek();
                }
                return;
            }
            const distance = pressY - mouse.y;
            if (!dragging && Math.abs(distance) > 8) {
                dragging = true;
                nudge.stop();
                sweep.stop();
                revealSpring.stop();
                peekSpring.animateTo(0, 0);
            }
            if (dragging) {
                revealSpring.jumpTo(Math.max(0, Math.min(1, pressReveal + distance / root.travel)));
                const now = Date.now();
                flick = (lastY - mouse.y) / Math.max(1, now - lastTime) * 1000;
                lastY = mouse.y;
                lastTime = now;
            }
        }
        onReleased: {
            if (!dragging) {
                if (root.open) {
                    root.move(true);
                } else {
                    root.open = true;
                }
                return;
            }
            dragging = false;
            root.settle(flick > 600 || (flick > -600 && root.reveal > 0.4), flick / root.travel);
        }
        onCanceled: {
            dragging = false;
            root.settle(root.reveal > 0.4, 0);
        }
        onWheel: wheel => {
            if (root.open) {
                return;
            }
            const delta = wheel.pixelDelta.y !== 0 ? wheel.pixelDelta.y : wheel.angleDelta.y / 2;
            sweep.stop();
            revealSpring.jumpTo(Math.max(0, Math.min(1, root.reveal + Math.abs(delta) / root.travel)));
            wheelSettle.restart();
        }
        Timer {
            id: wheelSettle
            interval: 160
            onTriggered: root.settle(root.reveal > 0.3, 0)
        }
    }

    readonly property var clockSpec: {
        const parts = String(config.clock || "").split(":");
        const valid = (parts.length === 5 || parts.length === 6) && /^[0-6]$/.test(parts[0]) && /^[01]$/.test(parts[1])
            && /^(default|[A-Z]+)$/.test(parts[2]) && /^[0-9]{1,3}$/.test(parts[3]) && /^[01]$/.test(parts[4]);
        return valid ? { face: MClockStyle.validFace(parts[5] || "flex"), preset: Number(parts[0]), round: parts[1] === "1", colour: parts[2], tone: Math.min(100, Number(parts[3])), large: parts[4] === "1" }
                     : { face: "flex", preset: MClockStyle.defaultPreset, round: true, colour: "default", tone: MClockStyle.defaultTone, large: true };
    }
    readonly property bool clockBoard: clockSpec.face === "weather" && clockSpec.large

    readonly property real clockFade: lockFade

    MClock {
        visible: root.clockBoard && opacity > 0
        x: 28
        y: 28
        width: parent.width - 56
        height: parent.height - 28 - 48 - 56 - 24
        opacity: root.clockFade
        transform: Translate { y: -48 * root.lockRise }
        face: "weather"
        now: root.now
        ticking: false
        colourId: root.clockSpec.colour
        tone: root.clockSpec.tone
        darkBackground: true
    }

    ColumnLayout {
        visible: !root.clockBoard && opacity > 0
        readonly property real lockSpace: 48 + 56
        x: root.clockSpec.large ? (parent.width - width) / 2 : 28
        y: root.clockSpec.large ? Math.max(24, (parent.height - lockSpace - height) / 2) : 28
        spacing: 0
        opacity: root.clockFade
        transform: Translate { y: -48 * root.lockRise }
        RowLayout {
            Layout.alignment: root.clockSpec.large ? Qt.AlignHCenter : Qt.AlignLeft
            spacing: 12
            MClock {
                Layout.alignment: Qt.AlignVCenter
                now: root.now
                ticking: false
                large: root.clockSpec.large
                face: root.clockSpec.face
                preset: root.clockSpec.preset
                round: root.clockSpec.round
                colourId: root.clockSpec.colour
                tone: root.clockSpec.tone
                darkBackground: true
            }
            MClockDate {
                Layout.alignment: Qt.AlignVCenter
                visible: !root.clockSpec.large
                stacked: true
                now: root.now
                ink: M3.darkScheme.surfaceContent
            }
        }
        MClockDate {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 27
            visible: root.clockSpec.large
            now: root.now
            ink: M3.darkScheme.surfaceContent
        }
    }

    Instantiator {
        id: accounts
        model: userModel
        delegate: QtObject {
            required property string name
            required property string realName
            required property string icon
            readonly property string userName: name
            readonly property string displayName: realName.length > 0 ? realName : name
            readonly property string picture: icon.indexOf("/faces/.face.icon") >= 0 ? "" : icon.startsWith("/") ? "file://" + icon : icon
        }
    }

    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 48
        spacing: 12
        opacity: root.lockFade
        visible: opacity > 0
        transform: Translate { y: -root.travel * 0.5 * root.lift }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.tr("Swipe up or start typing", "Проведите вверх или начните вводить пароль")
            color: M3.darkScheme.surfaceContent
            font.family: "Google Sans Flex"
            font.pixelSize: 15
            font.weight: Font.Medium
            opacity: root.hinting ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 250 } }
        }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 56
            height: 56
            radius: 28
            color: Qt.alpha(M3.surfaceContainerHigh, 0.9)
            Kirigami.Icon {
                anchors.centerIn: parent
                width: 24
                height: 24
                source: Qt.resolvedUrl("icons/lock.svg")
                isMask: true
                color: M3.surfaceContent
            }
        }
    }

    MBouncer {
        id: bouncer
        anchors.fill: parent
        focus: true
        opacity: 1 - root.exit
        progress: root.reveal
        active: root.open
        userName: root.user ? root.user.displayName : ""
        avatar: root.user ? root.user.picture : ""
        users: root.people
        userIndex: root.userIndex
        primaryMessage: root.primaryLine
        secondaryMessage: root.secondaryLine
        layoutLabel: keyboard.layouts.length > 1 ? keyboard.layouts[keyboard.currentLayout].shortName : ""
        backLabel: root.tr("Back", "Назад")
        signInLabel: root.tr("Sign in", "Войти")
        showLabel: root.tr("Show password", "Показать пароль")
        hideLabel: root.tr("Hide password", "Скрыть пароль")
        onSubmitted: text => root.submit(text)
        onBack: root.open = false
        onWake: root.open = true
        onLayoutClicked: keyboard.currentLayout = (keyboard.currentLayout + 1) % keyboard.layouts.length
        onUserPicked: index => {
            root.userIndex = index;
            root.lastGuess = "";
            root.said = 0;
            bouncer.text = "";
        }
        onTextChanged: {
            if (root.open) {
                idleTimer.restart();
            }
        }
        onMenuOpenChanged: {
            if (root.open) {
                idleTimer.restart();
            }
        }
    }

    RowLayout {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 24
        spacing: 8
        opacity: bouncer.contentOpacity * (1 - root.exit)
        visible: opacity > 0
        enabled: root.open

        Text {
            text: sddm.hostName
            color: M3.surfaceVariantContent
            font.family: "Google Sans Flex"
            font.pixelSize: 14
            Layout.rightMargin: 8
        }
        Chip {
            visible: sessionModel.rowCount() > 1
            icon: "icons/session.svg"
            label: sessionNames.count > 0 && sessionNames.objectAt(root.sessionIndex) ? sessionNames.objectAt(root.sessionIndex).label : ""
            onClicked: root.sessionIndex = (root.sessionIndex + 1) % sessionModel.rowCount()
        }
        Instantiator {
            id: sessionNames
            model: sessionModel
            delegate: QtObject {
                required property string name
                readonly property string label: name.replace("Plasma (Wayland)", "Kernora").replace(/\bPlasma\b/, "Kernora")
            }
        }
        PowerButton { visible: sddm.canSuspend; icon: "icons/suspend.svg"; label: root.tr("Sleep", "Сон"); onClicked: sddm.suspend() }
        PowerButton { visible: sddm.canReboot; icon: "icons/reboot.svg"; label: root.tr("Restart", "Перезагрузка"); onClicked: sddm.reboot() }
        PowerButton { visible: sddm.canPowerOff; icon: "icons/shutdown.svg"; label: root.tr("Shut down", "Выключение"); onClicked: sddm.powerOff() }
    }

    component Chip: Rectangle {
        id: chip
        property string icon
        property string label
        signal clicked()
        implicitWidth: chipRow.implicitWidth + 28
        implicitHeight: 40
        radius: 20
        color: chipMouse.containsMouse ? Qt.alpha(M3.surfaceContainerHighest, 0.95) : Qt.alpha(M3.surfaceContainerHigh, 0.85)
        Accessible.role: Accessible.Button
        Accessible.name: label
        RowLayout {
            id: chipRow
            anchors.centerIn: parent
            spacing: 8
            Kirigami.Icon { source: Qt.resolvedUrl(chip.icon); isMask: true; color: M3.surfaceVariantContent; Layout.preferredWidth: 20; Layout.preferredHeight: 20 }
            Text { text: chip.label; color: M3.surfaceContent; font.family: "Google Sans Flex"; font.pixelSize: 14 }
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
        color: powerMouse.containsMouse ? Qt.alpha(M3.surfaceContainerHighest, 0.95) : Qt.alpha(M3.surfaceContainerHigh, 0.85)
        Accessible.role: Accessible.Button
        Accessible.name: label
        Kirigami.Icon {
            anchors.centerIn: parent
            width: 24
            height: 24
            source: Qt.resolvedUrl(button.icon)
            isMask: true
            color: M3.surfaceContent
        }
        MouseArea {
            id: powerMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: button.clicked()
        }
        Rectangle {
            anchors.top: parent.bottom
            anchors.topMargin: 8
            anchors.horizontalCenter: parent.horizontalCenter
            width: tip.implicitWidth + 16
            height: 28
            radius: 4
            color: M3.inverseSurface
            opacity: powerMouse.containsMouse ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 150 } }
            Text {
                id: tip
                anchors.centerIn: parent
                text: button.label
                color: M3.inverseOnSurface
                font.family: "Google Sans Flex"
                font.pixelSize: 12
            }
        }
    }

    Component.onCompleted: {
        const colour = String(config.colour || "");
        M3.colourOverride = /^[a-z]+(-[a-z]+)*$/.test(colour) ? colour : "";
        M3.darkOverride = config.mode !== "light";
        M3.scaleOverride = 1;
        M3.reloadGeneration();
        revealSpring.jumpTo(0);
        bouncer.focusInput();
    }
}
