/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

import "components" as Components

QtObject {
    id: entry

    property var notificationId
    property var created
    property string appKey
    property bool critical: false

    property int modelTimeout: -1
    property int defaultTimeout: 5000
    property int dismissTimeout: 0
    readonly property int effectiveTimeout: {
        if (dismissTimeout > 0) {
            return dismissTimeout;
        }
        if (critical) {
            return modelTimeout > 0 ? modelTimeout : 0;
        }
        return modelTimeout === 0 ? 60000 : defaultTimeout;
    }

    property var defaultActionFallbackWindowIdx
    property bool fallbackAction: false

    property real postTime: 0
    property real earliestRemoval: 0
    property real arrival: 0
    property real pausedAt: 0
    property bool removed: false

    property Components.ModelInterface modelInterface: Components.ModelInterface {
        maximumLineCount: 8
        closable: true
    }

    signal expired
    signal hoverEntered
    signal admitted(bool peek)

    property bool gated: false
    property Timer gateTimer: Timer {
        interval: 400
        onTriggered: entry.decide()
    }
    property Connections gateWatch: Connections {
        target: entry.modelInterface
        enabled: entry.gated
        function onAndroidLoaded() {
            entry.decide();
        }
    }

    function start() {
        if (!modelInterface.android || modelInterface.androidReady) {
            decide();
            return;
        }
        gated = true;
        gateTimer.start();
    }

    function decide() {
        gated = false;
        gateTimer.stop();
        const data = modelInterface.android ? modelInterface.androidData : null;
        admitted(!data || data.peek === true);
    }
}
