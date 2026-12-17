/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Effects
import QtQuick.Shapes

Item {
    id: tip

    required property Item anchor
    property string text
    property bool wanted: false
    property bool above: true
    property bool ready: false
    property real caretX: width / 2

    readonly property real gap: 4
    readonly property real corner: 16
    readonly property color fill: M3.lightScheme.tertiaryContainer
    readonly property color ink: M3.lightScheme.accent3_800

    signal gone()

    function begin(): void {
        ready = true;
    }

    function settle(): void {
        if (!parent || !anchor) {
            return;
        }
        const at = anchor.mapToItem(parent, 0, 0);
        let left = at.x + (anchor.width - width) / 2;
        if (left < 0) {
            left = at.x;
        } else if (left + width > parent.width) {
            left = at.x + anchor.width - width;
        }
        above = at.y - height - gap >= 0;
        x = Math.round(left);
        y = Math.round(above ? at.y - height - gap : at.y + anchor.height + gap);
        caretX = Math.max(corner + 8, Math.min(width - corner - 8, at.x + anchor.width / 2 - left));
    }

    parent: anchor.Window.window ? anchor.Window.window.contentItem : null
    z: 1000
    enabled: false
    width: Math.max(40, Math.min(320, label.implicitWidth + 32))
    height: label.implicitHeight + 32

    onWantedChanged: if (wanted) settle()
    onWidthChanged: settle()
    onParentChanged: settle()
    Component.onCompleted: {
        settle();
        Qt.callLater(begin);
    }

    MMorph {
        id: grow
        active: tip.wanted && tip.ready
        dampingRatio: M3.springExpressiveFastDamping
        response: M3.springExpressiveFastResponse
    }
    MMorph {
        id: show
        active: tip.wanted && tip.ready
        dampingRatio: M3.springEffectsFastDamping
        response: M3.springEffectsFastResponse
        onSettled: {
            if (!active) {
                tip.gone();
            }
        }
    }

    Item {
        anchors.fill: parent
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
