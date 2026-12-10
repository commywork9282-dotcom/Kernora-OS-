/*
    SPDX-FileCopyrightText: 2014-2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick

import org.kernora.m3

Item {
    id: line

    property real value: 0
    property bool indeterminate: false
    property color trackColor: Qt.alpha(M3.surfaceContent, 0.26)
    property real phase: 0

    readonly property var firstLeft: [-0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.992, -0.991, -0.99, -0.988, -0.986, -0.982, -0.977, -0.972, -0.966, -0.958, -0.95, -0.94, -0.929, -0.917, -0.904, -0.889, -0.873, -0.857, -0.842, -0.827, -0.812, -0.795, -0.778, -0.76, -0.741, -0.721, -0.7, -0.679, -0.656, -0.633, -0.608, -0.584, -0.558, -0.533, -0.507, -0.481, -0.456, -0.43, -0.404, -0.379, -0.354, -0.327, -0.298, -0.268, -0.236, -0.202, -0.167, -0.129, -0.089, -0.046, -0.001, 0.048, 0.099, 0.152, 0.207, 0.262, 0.316, 0.369, 0.42, 0.469, 0.515, 0.56, 0.602, 0.642, 0.68, 0.715, 0.748, 0.78, 0.809, 0.836, 0.861, 0.884, 0.906, 0.925, 0.943, 0.959, 0.973, 0.986, 0.997, 1.006, 1.014]
    readonly property var firstRight: [-0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.912, -0.911, -0.91, -0.908, -0.906, -0.902, -0.897, -0.892, -0.886, -0.878, -0.87, -0.86, -0.849, -0.837, -0.824, -0.809, -0.793, -0.774, -0.751, -0.725, -0.697, -0.666, -0.633, -0.598, -0.561, -0.522, -0.481, -0.439, -0.394, -0.349, -0.302, -0.254, -0.206, -0.157, -0.107, -0.058, -0.008, 0.041, 0.089, 0.137, 0.185, 0.234, 0.283, 0.332, 0.382, 0.431, 0.48, 0.527, 0.572, 0.614, 0.653, 0.689, 0.721, 0.75, 0.776, 0.799, 0.822, 0.843, 0.864, 0.884, 0.904, 0.923, 0.942, 0.96, 0.976, 0.992, 1.007, 1.021, 1.033, 1.045, 1.055, 1.064, 1.072, 1.079, 1.085, 1.089, 1.092, 1.095, 1.096, 1.096, 1.094]
    readonly property var secondLeft: [-0.089, -0.088, -0.084, -0.078, -0.071, -0.063, -0.054, -0.045, -0.035, -0.026, -0.015, -0.005, 0.005, 0.016, 0.026, 0.037, 0.048, 0.059, 0.07, 0.081, 0.092, 0.102, 0.113, 0.124, 0.135, 0.146, 0.157, 0.168, 0.179, 0.19, 0.2, 0.211, 0.224, 0.237, 0.25, 0.262, 0.275, 0.288, 0.302, 0.315, 0.329, 0.343, 0.357, 0.372, 0.388, 0.404, 0.421, 0.439, 0.458, 0.479, 0.501, 0.523, 0.544, 0.566, 0.588, 0.61, 0.635, 0.668, 0.7, 0.732, 0.762, 0.792, 0.821, 0.849, 0.876, 0.902, 0.926, 0.949, 0.972, 0.997, 1.023, 1.052, 1.083, 1.115, 1.149, 1.181, 1.213, 1.244, 1.273, 1.301, 1.327, 1.352, 1.376, 1.398, 1.419, 1.439, 1.458, 1.476, 1.492, 1.508, 1.523, 1.537, 1.551, 1.563, 1.575, 1.586, 1.597, 1.607, 1.617, 1.625, 1.634]
    readonly property var secondRight: [-0.009, -0.004, 0.006, 0.018, 0.033, 0.05, 0.067, 0.086, 0.106, 0.126, 0.148, 0.169, 0.192, 0.214, 0.237, 0.261, 0.284, 0.309, 0.333, 0.357, 0.382, 0.407, 0.432, 0.458, 0.483, 0.509, 0.535, 0.561, 0.587, 0.613, 0.639, 0.665, 0.69, 0.715, 0.74, 0.765, 0.79, 0.816, 0.842, 0.867, 0.893, 0.92, 0.946, 0.973, 1, 1.027, 1.055, 1.084, 1.114, 1.146, 1.178, 1.209, 1.24, 1.271, 1.302, 1.332, 1.359, 1.377, 1.396, 1.415, 1.434, 1.454, 1.474, 1.494, 1.514, 1.535, 1.557, 1.579, 1.6, 1.618, 1.633, 1.645, 1.653, 1.659, 1.663, 1.666, 1.668, 1.671, 1.673, 1.676, 1.678, 1.681, 1.684, 1.687, 1.69, 1.693, 1.695, 1.698, 1.7, 1.702, 1.704, 1.706, 1.708, 1.709, 1.71, 1.711, 1.712, 1.713, 1.713, 1.714, 1.714]

    implicitHeight: 4

    function edge(table: var, t: real): real {
        const p = Math.max(0, Math.min(1, t)) * (table.length - 1);
        const i = Math.min(table.length - 2, Math.floor(p));
        return table[i] + (table[i + 1] - table[i]) * (p - i);
    }

    Rectangle {
        id: track
        width: line.width
        height: line.indeterminate ? 3 : 4
        anchors.verticalCenter: line.verticalCenter
        radius: line.indeterminate ? 0 : height / 2
        color: line.indeterminate ? Qt.alpha(M3.primary, 0.3) : line.trackColor
        clip: line.indeterminate

        Rectangle {
            visible: !line.indeterminate && line.value > 0
            width: Math.max(height, track.width * Math.min(1, line.value))
            height: track.height
            radius: height / 2
            color: M3.primary
        }

        Repeater {
            model: line.indeterminate ? [[line.firstLeft, line.firstRight], [line.secondLeft, line.secondRight]] : []

            Rectangle {
                required property var modelData
                readonly property real leftEdge: line.edge(modelData[0], line.phase) * track.width
                readonly property real rightEdge: line.edge(modelData[1], line.phase) * track.width
                x: leftEdge
                width: Math.max(0, rightEdge - leftEdge)
                height: track.height
                color: M3.primary
            }
        }
    }

    NumberAnimation on phase {
        running: line.indeterminate && line.visible
        from: 0
        to: 1
        duration: 2000
        loops: Animation.Infinite
    }
}
