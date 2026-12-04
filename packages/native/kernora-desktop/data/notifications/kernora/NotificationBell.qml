/*
    SPDX-FileCopyrightText: 2026 The Android Open Source Project
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: Apache-2.0
*/

import QtQuick

Item {
    id: root

    property bool unread: false
    property color color: "#ffffff"
    property bool tintDot: false
    property real iconHeight: 16

    readonly property real bodyWidth: 12.21
    readonly property real viewportWidth: unread ? 13.23 : bodyWidth
    readonly property real viewportHeight: 16.23

    readonly property string bellPath: "M0.834,13.708C0.598,13.708 0.396,13.632 0.229,13.479C0.077,13.313 0,13.118 0,12.896C0,12.66 0.077,12.465 0.229,12.313C0.396,12.146 0.591,12.063 0.813,12.063H0.959V7.167C0.959,5.931 1.334,4.847 2.084,3.917C2.848,2.972 3.834,2.382 5.042,2.146V1.062C5.042,0.771 5.146,0.521 5.354,0.312C5.563,0.104 5.813,-0 6.104,-0C6.396,-0 6.646,0.104 6.854,0.312C7.063,0.521 7.167,0.771 7.167,1.062V2.146C8.375,2.382 9.354,2.972 10.104,3.917C10.868,4.847 11.25,5.931 11.25,7.167V12.063H11.396C11.618,12.063 11.806,12.146 11.959,12.313C12.125,12.465 12.209,12.653 12.209,12.875C12.209,13.111 12.125,13.313 11.959,13.479C11.806,13.632 11.618,13.708 11.396,13.708H0.834ZM6.104,16.229C5.674,16.229 5.306,16.083 5,15.792C4.709,15.486 4.563,15.125 4.563,14.708H7.646C7.646,15.139 7.493,15.5 7.188,15.792C6.882,16.083 6.521,16.229 6.104,16.229Z"
    readonly property string basePath: "M6.104,16.229C5.674,16.229 5.306,16.083 5,15.792C4.708,15.486 4.563,15.125 4.563,14.708H7.646C7.646,15.139 7.493,15.5 7.188,15.792C6.882,16.083 6.521,16.229 6.104,16.229ZM0.833,13.708C0.597,13.708 0.396,13.632 0.229,13.479C0.076,13.313 0,13.118 0,12.896C0,12.66 0.076,12.465 0.229,12.313C0.396,12.146 0.59,12.063 0.813,12.063H0.958V7.167C0.958,5.931 1.333,4.847 2.083,3.917C2.847,2.972 3.833,2.382 5.042,2.146V1.063C5.042,0.771 5.146,0.521 5.354,0.313C5.563,0.104 5.813,0 6.104,0C6.382,0 6.618,0.097 6.813,0.292C7.021,0.472 7.132,0.701 7.146,0.979V1.5C6.979,1.806 6.84,2.139 6.729,2.5C6.632,2.861 6.583,3.229 6.583,3.604C6.597,4.563 6.889,5.403 7.458,6.125C8.042,6.833 8.778,7.299 9.667,7.521C9.917,7.59 10.174,7.632 10.438,7.646C10.715,7.66 10.986,7.646 11.25,7.604V12.063H11.396C11.618,12.063 11.806,12.146 11.958,12.313C12.125,12.465 12.208,12.653 12.208,12.875C12.208,13.111 12.125,13.313 11.958,13.479C11.806,13.632 11.618,13.708 11.396,13.708H0.833Z"
    readonly property string dotPath: "M10.646,6.146C9.937,6.146 9.333,5.896 8.833,5.396C8.333,4.896 8.083,4.284 8.083,3.562C8.083,2.854 8.333,2.25 8.833,1.75C9.333,1.25 9.937,1 10.646,1C11.368,1 11.979,1.25 12.479,1.75C12.979,2.25 13.229,2.854 13.229,3.562C13.229,4.284 12.979,4.896 12.479,5.396C11.979,5.896 11.368,6.146 10.646,6.146Z"

    implicitHeight: Math.round(iconHeight)
    implicitWidth: Math.round(implicitHeight * viewportWidth / viewportHeight)

    onUnreadChanged: canvas.requestPaint()
    onColorChanged: canvas.requestPaint()
    onTintDotChanged: canvas.requestPaint()
    onIconHeightChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            const s = root.iconHeight / root.viewportHeight;
            ctx.save();
            ctx.translate(width / 2 - root.bodyWidth * s / 2, height / 2 - root.iconHeight / 2);
            ctx.scale(s, s);
            ctx.fillStyle = root.color;
            ctx.path = root.unread ? root.basePath : root.bellPath;
            ctx.fill();
            if (root.unread) {
                ctx.fillStyle = root.tintDot ? root.color : "#e6d490";
                ctx.path = root.dotPath;
                ctx.fill();
            }
            ctx.restore();
        }
    }
}
