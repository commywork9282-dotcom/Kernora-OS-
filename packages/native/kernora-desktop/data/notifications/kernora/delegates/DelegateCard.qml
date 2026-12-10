/*
    SPDX-FileCopyrightText: 2018-2019 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2024 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick
import QtQuick.Layouts

import org.kde.notificationmanager as NotificationManager

import org.kernora.m3

import "../components" as Components
import "../global"

BaseDelegate {
    id: card

    property bool headsUp: false
    property bool showIcon: true
    property bool expanded: false
    property bool single: false
    property bool morphReady: false
    property real gutsTopRadius: M3.cornerCard
    property real gutsBottomRadius: M3.cornerCard
    readonly property bool gutsOpen: guts.open
    readonly property bool gutsShown: guts.shown
    cardMenuOpen: guts.shown

    readonly property bool conversation: modelInterface.conversation
    readonly property bool timer: modelInterface.timerState !== ""
    readonly property bool emphasized: modelInterface.colorized && hasActions
    readonly property bool isJob: modelInterface.notificationType === NotificationManager.Notifications.JobType
    readonly property bool hasUrls: (modelInterface.urls || []).length > 0
    readonly property bool hasTitle: summary.text !== ""
    readonly property bool hasImage: rightIcon.visible
    readonly property bool hasFooter: footerLoader.sourceComponent !== null
    readonly property bool jobRunning: isJob && modelInterface.jobState === NotificationManager.Notifications.JobStateRunning
    readonly property bool jobPaused: isJob && modelInterface.jobState === NotificationManager.Notifications.JobStateSuspended
    readonly property bool jobActive: jobRunning || jobPaused
    readonly property var jobButtons: {
        if (!jobActive) {
            return null;
        }
        const list = [];
        if (modelInterface.suspendable) {
            list.push(jobPaused ? { actionName: "job-resume", label: i18nd("kernora-notifications", "Resume") }
                                : { actionName: "job-pause", label: i18nd("kernora-notifications", "Pause") });
        }
        if (modelInterface.killable) {
            list.push({ actionName: "job-cancel", label: i18nd("kernora-notifications", "Cancel") });
        }
        return list;
    }
    readonly property string jobText: {
        if (!isJob) {
            return "";
        }
        const details = modelInterface.jobDetails;
        if (jobPaused) {
            return i18nd("kernora-notifications", "Paused");
        }
        if (jobRunning) {
            if (details && details.totalBytes > 0) {
                return i18nd("kernora-notifications", "%1 / %2", byteSize(details.processedBytes || 0), byteSize(details.totalBytes));
            }
            return modelInterface.body;
        }
        if (modelInterface.jobError) {
            return modelInterface.body;
        }
        const done = i18nd("kernora-notifications", "Done");
        return details && details.totalBytes > 0 ? done + " \u2022 " + byteSize(details.totalBytes) : done;
    }

    function byteSize(bytes: real): string {
        return Qt.locale().formattedDataSize(bytes, 2, Locale.DataSizeSIFormat);
    }
    readonly property bool hasText: isJob ? jobText !== "" : hasBodyText
    readonly property bool jobIndeterminate: jobRunning && modelInterface.percentage < 1
                                             && !(modelInterface.jobDetails?.processedBytes > 0 && modelInterface.jobDetails?.totalBytes > 0)
                                             && !(modelInterface.jobDetails?.processedFiles > 0)
    readonly property bool hasActions: isJob ? (jobButtons || []).length > 0
                                             : !hasUrls && ((modelInterface.actionNames || []).length > 0 || modelInterface.hasReplyAction)

    readonly property real collapsedTopWidth: width - 56 - (hasImage ? 100 : 44)
    readonly property bool titleTruncated: collapsedTop.implicitWidth > collapsedTopWidth + 0.5
    readonly property bool expandable: (hasText && (collapsedText.truncated || jobRunning)) || titleTruncated || (hasActions && (!headsUp || hasTitle))
    readonly property bool effectiveExpanded: expanded && expandable && !single
    readonly property bool secondLine: hasText || hasFooter || jobRunning
    readonly property bool showActions: hasActions && !single && (headsUp || effectiveExpanded || emphasized)
    readonly property real fullOpacity: single ? 0 : 1

    readonly property real baseHeight: (hasText || jobRunning) && !timer ? 44 : 40
    readonly property real expandedTextBottom: hasText ? bodyBox.y + bodyBox.height
                                                       : hasTitle && !conversation ? summary.y + summary.height : 16
    readonly property real expandedContentBottom: jobRunning ? expandedTextBottom + 23 : expandedTextBottom
    readonly property real contentBottom: effectiveExpanded ? expandedContentBottom : (hasText ? 44 : 20)
    readonly property real footerY: contentBottom + 12
    readonly property real actionsY: emphasized ? (effectiveExpanded ? expandedContentBottom + 12 : 50)
                                                : effectiveExpanded ? expandedContentBottom : baseHeight - 4

    body: bodyLabel
    icon: rightIcon
    footer: footerLoader.item

    readonly property bool morphing: Math.abs(implicitHeight - targetHeight) > 0.5
    readonly property real targetHeight: {
        if (guts.open) {
            return guts.implicitHeight - 32;
        }
        if (single) {
            return 20;
        }
        if (showActions) {
            return actionsY + actions.implicitHeight - (emphasized ? 3 : 10);
        }
        if (hasFooter) {
            return footerY + footerLoader.height;
        }
        return effectiveExpanded ? expandedContentBottom : baseHeight;
    }
    implicitHeight: targetHeight

    component MorphFade: Behavior {
        id: fade
        enabled: card.morphReady
        SequentialAnimation {
            PauseAnimation {
                duration: fade.targetValue > 0.5 ? Math.round(180 * M3.motionScale) : 0
            }
            NumberAnimation {
                duration: Math.round(180 * M3.motionScale)
                easing.type: Easing.BezierSpline
                easing.bezierCurve: fade.targetValue > 0.5 ? [0.4, 0, 1, 1, 1, 1] : [0, 0, 0.8, 1, 1, 1]
            }
        }
    }

    component MorphMove: Behavior {
        enabled: card.morphReady
        NumberAnimation {
            duration: Math.round(360 * M3.motionScale)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
        }
    }

    MorphMove on implicitHeight {}

    Timer {
        interval: 64
        running: true
        onTriggered: card.morphReady = true
    }

    function toggleExpanded() {
        card.expanded = !card.effectiveExpanded;
    }

    function openMenu(x, y) {
        guts.show(x + 16, y + 16);
        return true;
    }

    function closeGuts() {
        guts.hide(null);
    }

    Components.AppBadge {
        id: badge
        opacity: card.showIcon && !card.conversation && !card.single ? 1 : 0
        visible: opacity > 0
        MorphFade on opacity {}
        modelInterface: card.modelInterface
    }

    Loader {
        active: card.conversation && card.showIcon
        visible: active
        sourceComponent: Components.ConversationIcon {
            modelInterface: card.modelInterface
        }
    }

    Components.TopLine {
        id: collapsedTop
        x: 56
        y: card.secondLine ? 0 : 10
        width: card.width - 56 - (card.hasImage ? 100 : card.expandable ? 44 : 0)
        opacity: card.effectiveExpanded ? 0 : card.fullOpacity
        visible: opacity > 0
        modelInterface: card.modelInterface
        title: summary.text
        MorphFade on opacity {}
    }

    MText {
        id: collapsedText
        x: 56
        y: card.timer ? 20 : 22
        width: card.width - 56 - (card.hasImage ? 100 : 0)
        height: 20
        opacity: card.effectiveExpanded || card.jobRunning ? 0 : card.fullOpacity
        visible: card.hasText && opacity > 0
        MorphFade on opacity {}
        role: "bodyMedium"
        color: card.modelInterface.contentColor
        linkColor: M3.primary
        textFormat: Text.StyledText
        wrapMode: Text.NoWrap
        maximumLineCount: 1
        verticalAlignment: Text.AlignTop
        text: ((card.isJob ? card.jobText : card.modelInterface.body) || "").replace(/<br\s*\/?>|\n/gi, " ")
    }

    Components.ProgressLine {
        id: collapsedProgress
        x: 56
        y: 20
        width: card.width - 56 - (card.hasImage ? 100 : 0)
        height: 20
        opacity: card.jobRunning && !card.effectiveExpanded ? card.fullOpacity : 0
        visible: opacity > 0
        MorphFade on opacity {}
        value: card.modelInterface.percentage / 100
        indeterminate: card.jobIndeterminate
        trackColor: Qt.alpha(card.modelInterface.contentColor, 0.26)
    }

    Components.TopLine {
        id: headerTop
        x: 56
        y: 0
        width: card.width - 56 - (card.hasImage ? 100 : 44)
        opacity: card.effectiveExpanded ? 1 : 0
        visible: opacity > 0
        MorphFade on opacity {}
        header: !card.conversation
        withApp: card.conversation
        modelInterface: card.modelInterface
        title: summary.text
    }

    Components.Summary {
        id: summary
        x: 56
        y: 22
        width: card.width - 56 - (card.hasImage ? 100 : 0)
        maximumLineCount: 2
        opacity: card.effectiveExpanded ? 1 : 0
        visible: opacity > 0 && text !== "" && !card.conversation
        MorphFade on opacity {}
        modelInterface: card.modelInterface
    }

    Item {
        id: bodyBox
        x: 56
        y: card.hasTitle && !card.conversation ? summary.y + summary.implicitHeight + (card.timer ? 0 : 8) : 22
        width: card.width - 56
        height: card.modelInterface.maximumLineCount > 0
                ? Math.min(bodyLabel.implicitHeight, 20 * card.modelInterface.maximumLineCount)
                : bodyLabel.implicitHeight
        clip: true
        opacity: card.effectiveExpanded ? 1 : 0
        visible: opacity > 0 && card.hasText
        MorphFade on opacity {}

        Components.Body {
            id: bodyLabel
            width: parent.width
            color: card.modelInterface.contentColor
            modelInterface: card.modelInterface
            content: card.isJob ? card.jobText : card.modelInterface.body
            Accessible.ignored: true
        }
    }

    Components.ProgressLine {
        x: 56
        y: card.expandedTextBottom + 8
        width: card.width - 56
        height: 15
        opacity: card.jobRunning && card.effectiveExpanded ? 1 : 0
        visible: opacity > 0
        MorphFade on opacity {}
        value: card.modelInterface.percentage / 100
        indeterminate: card.jobIndeterminate
        trackColor: Qt.alpha(card.modelInterface.contentColor, 0.26)
    }

    Components.Icon {
        id: rightIcon
        x: card.width - 84
        y: -4
        modelInterface: card.modelInterface
        suppressed: card.conversation || (card.showIcon && badge.showsPicture)
        opacity: card.fullOpacity
        MorphFade on opacity {}
    }

    Components.ExpandButton {
        anchors.right: parent.right
        y: !card.effectiveExpanded && (!card.secondLine || card.timer) ? 11 : 0
        MorphMove on y {}
        visible: card.expandable && opacity > 0
        opacity: card.fullOpacity
        MorphFade on opacity {}
        colorized: card.modelInterface.colorized
        expanded: card.effectiveExpanded
        onClicked: card.toggleExpanded()
    }

    Components.FooterLoader {
        id: footerLoader
        x: 56
        y: card.footerY
        MorphMove on y {}
        width: card.width - 56
        opacity: card.fullOpacity
        visible: opacity > 0
        MorphFade on opacity {}
        modelInterface: card.modelInterface
        iconContainerItem: rightIcon
    }

    RowLayout {
        id: singleLine
        x: 56
        width: card.width - 52
        height: 20
        spacing: 0
        opacity: card.single ? 1 : 0
        visible: opacity > 0
        MorphFade on opacity {}

        Item {
            Layout.alignment: Qt.AlignVCenter
            Layout.preferredWidth: 24
            Layout.preferredHeight: 16
            visible: card.conversation

            Components.ConversationIcon {
                width: 40
                height: 40
                scale: 0.4
                transformOrigin: Item.TopLeft
                badged: false
                modelInterface: card.modelInterface
            }
        }

        MText {
            Layout.alignment: Qt.AlignVCenter
            Layout.fillWidth: true
            Layout.maximumWidth: Math.ceil(implicitWidth)
            Layout.preferredHeight: 20
            rightPadding: 4
            visible: text !== ""
            role: "bodyMedium"
            color: card.modelInterface.contentColor
            maximumLineCount: 1
            text: card.modelInterface.summary || ""
        }

        MText {
            Layout.alignment: Qt.AlignVCenter
            Layout.fillWidth: true
            Layout.preferredHeight: 20
            rightPadding: 4
            role: "bodyMedium"
            color: card.modelInterface.contentColor
            linkColor: M3.primary
            textFormat: Text.StyledText
            wrapMode: Text.NoWrap
            maximumLineCount: 1
            text: (card.modelInterface.body || "").replace(/<br\s*\/?>|\n/gi, " ")
        }
    }

    Components.ActionContainer {
        id: actions
        x: -16
        y: card.actionsY
        MorphMove on y {}
        width: card.width + 32
        indent: 56
        replyInset: 16
        emphasized: card.emphasized
        jobButtons: card.jobButtons
        opacity: card.showActions ? 1 : 0
        visible: opacity > 0
        MorphFade on opacity {}
        modelInterface: card.modelInterface
    }

    Components.NotificationGuts {
        id: guts
        x: -16
        y: -16
        z: 10
        width: card.width + 32
        topRadius: card.gutsTopRadius
        bottomRadius: card.gutsBottomRadius
        modelInterface: card.modelInterface
    }
}
