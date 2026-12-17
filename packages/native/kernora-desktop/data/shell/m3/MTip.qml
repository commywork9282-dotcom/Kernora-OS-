/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Effects
import QtQuick.Shapes
import QtQuick.Templates as T

T.Popup {
    id: tip

    property string text
    property bool wanted: false
    property bool above: true
    property real caretX: width / 2

    readonly property real gap: 4
    readonly property real corner: 16
    readonly property color fill: M3.lightScheme.tertiaryContainer
    readonly property color ink: M3.lightScheme.accent3_800

    signal gone()

    function settle(): void {
        const anchor = parent;
        const room = anchor ? anchor.Window.window : null;
        if (!room) {
            return;
        }
        const at = anchor.mapToItem(null, 0, 0);
        let left = at.x + (anchor.width - width) / 2;
        if (left < 0) {
            left = at.x;
        } else if (left + width > room.width) {
            left = at.x + anchor.width - width;
        }
        above = at.y - height - gap >= 0;
        x = Math.round(left - at.x);
        y = above ? -height - gap : anchor.height + gap;
        caretX = Math.max(corner + 8, Math.min(width - corner - 8, anchor.width / 2 - x));
    }

    closePolicy: T.Popup.NoAutoClose
    focus: false
    modal: false
    dim: false
    padding: 0
    margins: -1
    width: Math.max(40, Math.min(320, label.implicitWidth + 32))
    height: label.implicitHeight + 32

    onWantedChanged: {
        if (wanted) {
            settle();
            open();
        }
    }
    onWidthChanged: if (visible) settle()
    Component.onCompleted: {
        if (wanted) {
            settle();
            open();
        }
    }

    MMorph {
        id: grow
        active: tip.wanted && tip.opened
        dampingRatio: M3.springExpressiveFastDamping
        response: M3.springExpressiveFastResponse
    }
    MMorph {
        id: show
        active: tip.wanted && tip.opened
        dampingRatio: M3.springEffectsFastDamping
        response: M3.springEffectsFastResponse
        onSettled: {
            if (!active) {
                tip.close();
                tip.gone();
            }
        }
    }

    background: Item {
        opacity: Math.max(0, Math.min(1, show.value))
        scale: 0.8 + 0.2 * grow.value
        transformOrigin: tip.above ? Item.Bottom : Item.Top
        layer.enabled: true
        layer.effect: MultiEffect {
            autoPaddingEnabled: true
            shadowEnabled: true
            shadowColor: "#000000"
            shadowOpacity: 0.3
            shadowBlur: 0.15
            shadowVerticalOffset: 1
        }

        Rectangle {
            anchors.fill: parent
            radius: tip.corner
            color: tip.fill
        }
        Shape {
            x: tip.caretX - 8
            y: tip.above ? parent.height - 0.5 : -7.5
            width: 16
            height: 8
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeWidth: -1
                fillColor: tip.fill
                startX: 0
                startY: tip.above ? 0 : 8
                PathLine { x: 16; y: tip.above ? 0 : 8 }
                PathLine { x: 8; y: tip.above ? 8 : 0 }
                PathLine { x: 0; y: tip.above ? 0 : 8 }
            }
        }
        MText {
            id: label
            x: 16
            y: 16
            width: tip.width - 32
            role: "labelLarge"
            color: tip.ink
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: tip.text
        }
    }
}
