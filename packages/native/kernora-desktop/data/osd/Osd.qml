/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-FileCopyrightText: 2014 Martin Klapetek <mklapetek@kde.org>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.plasma.core as PlasmaCore
import org.kernora.bartint
import org.kernora.m3

QtObject {
    id: root

    property bool visible: false

    property alias timeout: osd.timeout
    property alias osdValue: osd.osdValue
    property alias osdMaxValue: osd.osdMaxValue
    property alias osdAdditionalText: osd.osdAdditionalText
    property alias icon: osd.icon
    property alias showingProgress: osd.showingProgress

    property bool muffled: false

    function quiet(): bool {
        return icon.startsWith("audio-volume") && Date.now() < ShadeState.quietUntil;
    }

    onVisibleChanged: {
        muffled = visible && quiet();
        if (muffled) {
            return;
        }
        if (visible) {
            dialog.visible = true;
        }
        osd.requested = visible;
    }
    onOsdValueChanged: {
        if (muffled && !quiet()) {
            muffled = false;
            dialog.visible = true;
            osd.requested = true;
        }
    }

    property PlasmaCore.Dialog dialog: PlasmaCore.Dialog {
        id: dialog

        location: PlasmaCore.Types.Floating
        type: PlasmaCore.Dialog.CriticalNotification
        backgroundHints: PlasmaCore.Dialog.NoBackground
        outputOnly: !osd.volumeKind
        visible: false

        x: osd.wantedX
        y: osd.wantedY

        property QtObject blur: null
        property QtObject inputMask: null

        Component.onCompleted: {
            try {
                blur = Qt.createQmlObject("import org.kernora.shell\nWindowBlur {}", dialog, "OsdBlur");
                blur.window = dialog;
                blur.radius = 30;
                blur.rect = Qt.binding(() => osd.plate);
                blur.enabled = Qt.binding(() => dialog.visible && osd.blurred && osd.panelShown && osd.active);
                osd.blurred = Qt.binding(() => !M3.classic && dialog.blur.available);
                inputMask = Qt.createQmlObject("import org.kernora.shell\nWindowInputMask {}", dialog, "OsdInputMask");
                inputMask.window = dialog;
                inputMask.rect = Qt.binding(() => osd.panelShown && !M3.classic ? osd.plate : Qt.rect(0, 0, dialog.width, dialog.height));
            } catch (error) {
                inputMask = null;
            }
        }

        mainItem: KernoraOsdItem {
            id: osd
            onDismissed: dialog.visible = false
        }
    }
}
