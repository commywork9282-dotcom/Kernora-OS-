/*
    SPDX-FileCopyrightText: 2020-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick
import QtQuick.Shapes

import org.kde.kirigami as Kirigami

import org.kernora.m3

Item {
    id: root

    property ModelInterface modelInterface
    property color ringColor: M3.surfaceContainerHigh
    property bool badged: true
    property bool important: !!modelInterface && !!modelInterface.androidData && modelInterface.androidData.importantConversation === true
    property QtObject appIcon: null

    property string personName: ""
    property var personIcon: undefined
    readonly property string name: personName !== "" ? personName : modelInterface ? (modelInterface.summary || modelInterface.applicationName || "") : ""
    readonly property string symbol: symbolFor(name)

    function symbolFor(text) {
        const pure = String(text || "").replace(/[\s\u0000-\u001f\u007f-\u00a0\u2000-\u200f\u2028-\u202f\u3000\ufeff]/g, "");
        if (pure.length === 0) {
            return "";
        }
        const code = pure.codePointAt(0);
        const first = String.fromCodePoint(code);
        return /^[0-9]$/.test(first) || /[!@#$%&*()_+=|<>?{}\[\]~-]/.test(first) ? "" : first;
    }
    readonly property string iconName: {
        const icon = modelInterface ? modelInterface.iconName : "";
        return icon.length === 0 || icon.startsWith("/") || icon.includes(":") ? "" : icon;
    }
    readonly property bool hasPicture: picture.valid
    readonly property bool showsAppIcon: appIcon !== null && appIcon.valid
    readonly property bool showsThemeIcon: !showsAppIcon && themeIcon.valid && !(appIcon !== null && !appIcon.ready)

    function javaHash(text) {
        let hash = 0;
        for (let i = 0; i < text.length; ++i) {
            hash = (Math.imul(31, hash) + text.charCodeAt(i)) | 0;
        }
        return hash;
    }

    function channel(value) {
        return value <= 0.04045 ? value / 12.92 : Math.pow((value + 0.055) / 1.055, 2.4);
    }

    function unchannel(value) {
        const v = value <= 0.0031308 ? value * 12.92 : 1.055 * Math.pow(value, 1 / 2.4) - 0.055;
        return Math.max(0, Math.min(1, v));
    }

    function luminance(color) {
        return 0.2126 * channel(color.r) + 0.7152 * channel(color.g) + 0.0722 * channel(color.b);
    }

    function labF(t) {
        return t > 216 / 24389 ? Math.cbrt(t) : (841 / 108) * t + 4 / 29;
    }

    function labInv(t) {
        return t > 6 / 29 ? t * t * t : (108 / 841) * (t - 4 / 29);
    }

    function shifted(color, amount) {
        const r = channel(color.r), g = channel(color.g), b = channel(color.b);
        const x = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047;
        const y = 0.2126 * r + 0.7152 * g + 0.0722 * b;
        const z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883;
        let l = 116 * labF(y) - 16;
        const a = 500 * (labF(x) - labF(y));
        const bb = 200 * (labF(y) - labF(z));
        l = l >= 4 ? Math.max(0, l - amount) : Math.min(100, l + amount);
        const fy = (l + 16) / 116;
        const nx = labInv(fy + a / 500) * 0.95047;
        const ny = labInv(fy);
        const nz = labInv(fy - bb / 200) * 1.08883;
        return Qt.rgba(unchannel(3.2406 * nx - 1.5372 * ny - 0.4986 * nz),
                       unchannel(-0.9689 * nx + 1.8758 * ny + 0.0415 * nz),
                       unchannel(0.0557 * nx - 0.2040 * ny + 1.0570 * nz), 1);
    }

    function colorFor(text) {
        const base = M3.primary;
        const lum = luminance(base);
        let shift = Math.abs(javaHash(String(text || ""))) % 5 / 4 - 0.5;
        shift += Math.max(0.3 - lum, 0);
        shift -= Math.max(0.3 - (1 - lum), 0);
        return shifted(base, Math.trunc(shift * 60));
    }

    readonly property color avatarColor: colorFor(name)
    readonly property var pile: {
        const data = personName === "" && modelInterface ? modelInterface.androidData : null;
        if (!data || !data.groupConversation || data.conversationIcon || data.largeIcon) {
            return [];
        }
        const keys = [];
        const out = [];
        const messages = data.messages || [];
        for (let i = messages.length - 1; i >= 0 && out.length < 2; --i) {
            const sender = messages[i].sender || {};
            const key = sender.key || sender.name || "";
            if (!sender.name || keys.indexOf(key) >= 0) {
                continue;
            }
            keys.push(key);
            out.push({ name: sender.name, icon: modelInterface.androidImage(sender.icon || "") });
        }
        if (out.length === 0) {
            return [];
        }
        if (out.length === 1) {
            out.push({ name: "", icon: "" });
        }
        return out;
    }
    readonly property bool facePile: pile.length === 2
    readonly property bool darkText: luminance(avatarColor) > 0.5

    implicitWidth: 40
    implicitHeight: 40

    Repeater {
        model: root.facePile ? [1, 0] : []

        Item {
            id: face

            required property int modelData
            readonly property var person: root.pile[modelData]
            readonly property color tint: root.colorFor(person.name)

            x: modelData === 0 ? 0 : 16
            y: modelData === 0 ? 16 : 0
            width: 24
            height: 24

            Rectangle {
                x: -2
                y: -2
                width: 28
                height: 28
                radius: width / 2
                visible: face.modelData === 0
                color: root.ringColor
            }

            Rectangle {
                anchors.fill: parent
                radius: width / 2
                visible: !facePicture.valid
                color: face.tint

                Text {
                    anchors.fill: parent
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    font.family: M3.bodyMedium.family
                    font.pixelSize: 12
                    renderType: Text.QtRendering
                    color: root.luminance(face.tint) > 0.5 ? "black" : "white"
                    text: root.symbolFor(face.person.name)
                }
            }

            Picture {
                id: facePicture
                anchors.fill: parent
                radius: width / 2
                source: face.person.icon || null
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        visible: !root.hasPicture && !root.facePile
        color: root.symbol === "" ? Qt.alpha(root.avatarColor, 0.125) : root.avatarColor

        Text {
            anchors.fill: parent
            visible: root.symbol !== ""
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.family: M3.bodyMedium.family
            font.pixelSize: 20
            renderType: Text.QtRendering
            color: root.darkText ? "black" : "white"
            text: root.symbol
        }

        Shape {
            width: 192
            height: 192
            visible: root.symbol === ""
            preferredRendererType: Shape.CurveRenderer
            scale: parent.width / 192
            transformOrigin: Item.TopLeft

            ShapePath {
                strokeWidth: -1
                fillColor: root.avatarColor
                PathSvg {
                    path: "M96,85.09c13.28,0 24,-10.72 24,-24c0,-13.28 -10.72,-24 -24,-24s-24,10.72 -24,24C72,74.37 82.72,85.09 96,85.09z M96,99.27c-29.33,0 -52.36,14.18 -52.36,27.27c11.09,17.06 30.51,28.36 52.36,28.36s41.27,-11.3 52.36,-28.36C148.36,113.45 125.33,99.27 96,99.27z"
                }
            }
        }
    }

    Picture {
        id: picture
        anchors.fill: parent
        radius: width / 2
        source: root.personIcon !== undefined ? root.personIcon : root.modelInterface ? root.modelInterface.icon : null
    }

    Item {
        id: badge
        x: 22
        y: 22
        width: 20
        height: 20
        visible: root.badged

        Rectangle {
            x: -1
            y: -1
            width: 22
            height: 22
            radius: width / 2
            color: root.ringColor
        }

        Rectangle {
            z: 1
            width: 20
            height: 20
            radius: 10
            visible: root.important
            color: "transparent"
            border.width: 2
            border.color: "#f9ab00"
        }

        Item {
            id: appIconHost
            x: 2
            y: 2
            width: 16
            height: 16
        }

        Kirigami.Icon {
            id: themeIcon
            x: 2
            y: 2
            width: 16
            height: 16
            source: root.modelInterface ? (root.modelInterface.applicationIconSource || "") : ""
            visible: root.showsThemeIcon
        }

        Rectangle {
            x: 2
            y: 2
            width: 16
            height: 16
            radius: width / 2
            visible: !root.showsAppIcon && !root.showsThemeIcon
            color: M3.primary

            Kirigami.Icon {
                id: glyph
                anchors.centerIn: parent
                width: 12
                height: 12
                isMask: true
                visible: valid
                source: (root.modelInterface ? PixelGlyphs.find(root.modelInterface.iconName, root.modelInterface.notifyRcName, String(root.modelInterface.applicationIconSource || "")) : "")
                    || root.iconName || (root.modelInterface ? root.modelInterface.applicationIconSource : "") || PixelGlyphs.bell
                color: root.ringColor
            }

            Kirigami.Icon {
                anchors.centerIn: parent
                width: 12
                height: 12
                isMask: true
                visible: !glyph.valid
                source: PixelGlyphs.bell
                color: root.ringColor
            }
        }
    }

    Component.onCompleted: {
        try {
            const icon = Qt.createQmlObject("import org.kernora.shell\nNotificationAppIcon { anchors.fill: parent }", appIconHost, "NotificationAppIcon");
            icon.desktopEntry = Qt.binding(() => root.modelInterface ? root.modelInterface.desktopEntry : "");
            if ("iconName" in icon) {
                icon.iconName = Qt.binding(() => root.modelInterface ? root.modelInterface.androidAppIcon : "");
            }
            appIcon = icon;
        } catch (error) {
            appIcon = null;
        }
    }
}
