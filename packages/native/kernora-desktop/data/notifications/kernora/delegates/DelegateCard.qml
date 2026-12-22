/*
    SPDX-FileCopyrightText: 2018-2019 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2024 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick

import org.kde.notificationmanager as NotificationManager

import org.kernora.m3
import org.kernora.ui

import "../components" as Components
import "../global"

BaseDelegate {
    id: card

    property bool headsUp: false
    property bool showIcon: true
    property bool expanded: false
    property bool single: false
    property bool cramped: false
    property bool morphReady: false
    property real contentTop: 16
    property real gutsTopRadius: M3.cornerCard
    property real gutsBottomRadius: M3.cornerCard
    readonly property bool gutsOpen: guts.open
    readonly property bool gutsShown: guts.shown
    cardMenuOpen: guts.shown

    readonly property bool conversation: modelInterface.conversation
    readonly property var android: modelInterface.androidData
    readonly property bool androidChat: !!android && (modelInterface.androidMessages.length > 0 || (android.pending || []).length > 0)
    readonly property bool androidPicture: !!android && !!android.picture && !androidChat
    readonly property bool androidProgress: !!android && !androidChat
                                            && ((android.progressMax || 0) > 0 || !!android.progressIndeterminate)
    readonly property real androidProgressValue: androidProgress && (android.progressMax || 0) > 0
                                                 ? Math.max(0, Math.min(1, (android.progress || 0) / android.progressMax)) : 0
    readonly property bool callStyle: {
        const roles = android ? (android.roles || {}) : {};
        return Object.keys(roles).some(name => roles[name] === "answer" || roles[name] === "decline");
    }
    readonly property bool pills: emphasized || callStyle
    readonly property bool barRunning: jobRunning || androidProgress
    readonly property bool barIndeterminate: jobRunning ? jobIndeterminate : androidProgress && !!android.progressIndeterminate
    readonly property real barValue: jobRunning ? modelInterface.percentage / 100 : androidProgressValue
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

    readonly property bool expandable: hasTitle || (hasText && (collapsedText.truncated || barRunning)) || (hasActions && !headsUp)
                                       || androidPicture || (androidChat && messages.implicitHeight > 20)
    readonly property bool effectiveExpanded: expanded && expandable && !single
    readonly property bool secondLine: hasText || hasFooter || barRunning
    readonly property bool showActions: actionsFor(rest)
    readonly property real fullOpacity: pulling ? (pullFrom === "single" ? pullIn : 1) : single ? 0 : 1

    readonly property real baseHeight: barRunning ? 37 : 40
    readonly property real titleBottom: hasTitle && !conversation ? summary.y + summary.height : 16
    readonly property real expandedTextBottom: androidChat ? messages.y + messages.height
                                              : hasText ? bodyBox.y + bodyBox.height : titleBottom
    readonly property real expandedBarBottom: jobRunning || (androidProgress && !hasText) ? expandedTextBottom + 23 : expandedTextBottom
    readonly property real expandedContentBottom: androidPicture ? bigPicture.y + bigPicture.height : expandedBarBottom
    readonly property string rest: single ? "single" : effectiveExpanded ? "open" : "line"
    readonly property real footerY: pulled(footerFor(pullFrom), footerFor(pullTo), footerFor(rest))
    readonly property bool actionsMove: M3.classic || pills || headsUp
    readonly property real actionsY: pulled(actionsAt(pullFrom), actionsAt(pullTo), actionsAt(rest))

    function actionsFor(which: string): bool {
        return hasActions && which !== "single" && (headsUp || which === "open" || emphasized);
    }

    function footerFor(which: string): real {
        return (which === "open" ? expandedContentBottom : hasText ? 44 : 20) + 12;
    }

    function actionsAt(which: string): real {
        const open = which === "open";
        return pills ? (open ? expandedContentBottom + 12 : 50) : open || !actionsMove ? expandedContentBottom : baseHeight - 4;
    }

    function heightFor(which: string): real {
        if (which === "single") {
            return 20;
        }
        if (actionsFor(which)) {
            return actionsAt(which) + actions.implicitHeight - (pills ? 3 : 10);
        }
        if (hasFooter) {
            return footerFor(which) + footerLoader.height;
        }
        return which === "open" ? expandedContentBottom : baseHeight;
    }

    body: bodyLabel
    icon: rightIcon
    footer: footerLoader.item

    readonly property bool morphing: pulling || Math.abs(implicitHeight - targetHeight) > 0.5
    readonly property real targetHeight: {
        if (guts.open) {
            return guts.implicitHeight - 32;
        }
        return heightFor(rest);
    }
    implicitHeight: pulling ? heightFor(pullFrom) + (heightFor(pullTo) - heightFor(pullFrom)) * pull : targetHeight

    property bool pulling: false
    property real pull: 0
    property string pullFrom: "line"
    property string pullTo: "open"
    readonly property real pullRange: heightFor("open") - heightFor("line")
    readonly property bool pullable: expandable && !expanded && !single && !cramped && !guts.shown && pullRange > 0.5
    readonly property real pullShare: Math.max(0, Math.min(1, pull))
    readonly property real pullGlide: curve([0.4, 0, 0.2, 1], pullShare)
    readonly property real pullOut: 1 - (M3.classic ? curve([0, 0, 0.8, 1], pullShare * 2) : curve([0.2, 0, 1, 1], pullShare * 360 / 210))
    readonly property real pullIn: M3.classic ? curve([0.4, 0, 1, 1], pullShare * 2 - 1) : curve([0.4, 0, 1, 1], pullShare * 360 / 210)

    function curve(c: var, x: real): real {
        if (x <= 0 || x >= 1) {
            return x <= 0 ? 0 : 1;
        }
        let low = 0;
        let high = 1;
        for (let step = 0; step < 16; ++step) {
            const t = (low + high) / 2;
            if (3 * (1 - t) * (1 - t) * t * c[0] + 3 * (1 - t) * t * t * c[2] + t * t * t < x) {
                low = t;
            } else {
                high = t;
            }
        }
        const t = (low + high) / 2;
        return 3 * (1 - t) * (1 - t) * t * c[1] + 3 * (1 - t) * t * t * c[3] + t * t * t;
    }

    function pulled(from: real, to: real, still: real): real {
        return pulling ? from + (to - from) * pullGlide : still;
    }

    function pulledShown(which: string, still: real): real {
        return !pulling ? still : which === pullTo ? pullIn : which === pullFrom ? pullOut : 0;
    }

    function pulledFade(before: bool, after: bool, still: bool): real {
        return !pulling ? (still ? 1 : 0) : before && after ? 1 : after ? pullIn : before ? pullOut : 0;
    }

    function matchFaces(from: string, to: string): void {
        const title = titleOf(from);
        sameTitle = title !== "" && title === titleOf(to);
        sameText = from !== "single" && to !== "single" && !barRunning && !androidChat
            && bodyLabel.implicitHeight < 25 && !collapsedText.truncated;
    }

    function beginPull(from: string): void {
        glideTimer.stop();
        gliding = false;
        pullFrom = from;
        pullTo = from === "single" && !(expanded && expandable && !cramped) ? "line" : "open";
        if (!M3.classic) {
            matchFaces(pullFrom, pullTo);
        }
        if (from === "single") {
            openFace = pullTo === "open";
        }
        pull = 0;
        pulling = true;
    }

    function endPull(open: bool): void {
        if (open && pullFrom === "line") {
            expanded = true;
        }
        pulling = false;
    }

    readonly property string pose: single ? "single" : effectiveExpanded && !cramped ? "open" : "line"
    property string face: "line"
    property bool openFace: false
    property bool sameTitle: false
    property bool sameText: false
    readonly property bool lineFace: face === "line"

    function titleOf(which: string): string {
        if (which === "single") {
            return singleTitle.truncated ? "" : singleTitle.text;
        }
        if (which === "open") {
            return titleInHeader ? (headerTop.titleTruncated ? "" : headerTop.leadText)
                                                : summary.truncated || summary.lineCount > 1 ? "" : summary.text;
        }
        return collapsedTop.titleTruncated ? "" : collapsedTop.leadText;
    }

    onPoseChanged: {
        if (face === pose) {
            return;
        }
        if (!M3.classic) {
            matchFaces(face, pose);
            if (!pulling) {
                gliding = morphReady;
                glideTimer.restart();
            }
        }
        if (pose !== "single") {
            openFace = pose === "open";
        }
        face = pose;
    }

    Component.onCompleted: {
        openFace = pose === "open";
        face = pose;
    }

    FontMetrics {
        id: bodyMetrics
        font: M3.bodyMedium
    }

    property bool gliding: false
    Timer {
        id: glideTimer
        interval: Math.round(400 * M3.motionScale)
        onTriggered: card.gliding = false
    }

    readonly property real fullTop: 16
    readonly property real lag: M3.classic && !pulling ? 0 : fullTop - contentTop
    readonly property real lineTop: !secondLine ? 10 : barRunning ? 3 : 0
    readonly property real lineTitleAt: fullTop + lineTop + collapsedTop.leadY
    readonly property real openTitleAt: fullTop + (titleInHeader ? headerTop.leadY : summary.y)
    readonly property real lineTextAt: fullTop + collapsedText.y
    readonly property real openTextAt: fullTop + bodyBox.y
    readonly property real bodySink: M3.classic ? 0 : Math.max(0, (M3.bodyMediumLineHeight - bodyMetrics.height) / 2)
    readonly property real barLineAt: fullTop + collapsedProgress.y
    readonly property real barOpenAt: fullTop + openProgress.y + (openProgress.height - collapsedProgress.height) / 2

    function titleFor(which: string): real {
        return which === "single" ? 0 : which === "open" ? openTitleAt : lineTitleAt;
    }

    function lineTextFor(which: string): real {
        return which === "line" ? lineTextAt : which === "open" ? openTextAt + bodySink : lineTextAt + (20 - lineTextAt) * 0.33;
    }

    function openTextFor(which: string): real {
        return which === "open" ? openTextAt : which === "line" ? lineTextAt - bodySink : openTextAt + (20 - openTextAt) * 0.33;
    }

    readonly property bool faceBefore: pulling && pullFrom === "line" ? false : openFace
    readonly property bool faceAfter: pulling ? pullTo === "open" : openFace
    property real titleAt: pulled(titleFor(pullFrom), titleFor(pullTo), titleFor(face))
    property real titleLeft: pulled(pullFrom === "single" ? singleTitle.x : 0, 0, face === "single" ? singleTitle.x : 0)
    property real lineTextNow: pulled(lineTextFor(pullFrom), lineTextFor(pullTo), lineTextFor(face))
    property real openTextNow: pulled(openTextFor(pullFrom), openTextFor(pullTo), openTextFor(face))
    property real barAt: pulled(barFor(faceBefore), barFor(faceAfter), barFor(openFace))
    property real timeLeft: pulled(timeLeftFor(faceBefore), timeLeftFor(faceAfter), timeLeftFor(openFace))
    property real timeAt: pulled(timeFor(faceBefore), timeFor(faceAfter), timeFor(openFace))

    function barFor(open: bool): real {
        return open ? barOpenAt : barLineAt;
    }

    function timeLeftFor(open: bool): real {
        return open ? headerTop.partsX : collapsedTop.partsX;
    }

    function timeFor(open: bool): real {
        return open ? headerTop.y + headerTop.partsY : collapsedTop.y + collapsedTop.partsY;
    }

    Glide on titleAt {}
    Glide on titleLeft {}
    Glide on lineTextNow {}
    Glide on openTextNow {}
    Glide on barAt {}
    Glide on timeLeft {}
    Glide on timeAt {}

    property real singleShown: pulledShown("single", face === "single" ? 1 : 0)
    property real lineShown: pulledShown("line", lineFace ? 1 : 0)
    property real openShown: pulledShown("open", face === "open" ? 1 : 0)
    property real downShown: pulledFade(!faceBefore, !faceAfter, !openFace)
    property real upShown: pulledFade(faceBefore, faceAfter, openFace)
    property real tallShown: pulledFade(pullFrom !== "single", true, face !== "single")
    property real textRole: barRunning ? 0 : 1
    property real barRole: barRunning ? 1 : 0
    MorphFade on singleShown {}
    MorphFade on lineShown {}
    MorphFade on openShown {}
    MorphFade on downShown {}
    MorphFade on upShown {}
    MorphFade on tallShown {}
    MorphFade on textRole {}
    MorphFade on barRole {}

    function swapped(same: bool, current: bool, shown: real): real {
        return same && !M3.classic ? (current ? 1 : 0) : shown;
    }
    readonly property real singleTitleShown: swapped(sameTitle, face === "single", singleShown)
    readonly property real lineTitleShown: swapped(sameTitle, lineFace, lineShown)
    readonly property real openTitleShown: swapped(sameTitle, face === "open", openShown)
    readonly property real lineTextShown: swapped(sameText, lineFace, lineShown)
    readonly property real openTextShown: swapped(sameText, face === "open", openShown)
    readonly property bool titleInHeader: conversation && !androidChat

    component Glide: Behavior {
        enabled: card.gliding
        NumberAnimation {
            duration: Math.round(360 * M3.motionScale)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
        }
    }

    component MorphFade: Behavior {
        id: fade
        enabled: card.morphReady && !card.pulling
        SequentialAnimation {
            PauseAnimation {
                duration: M3.classic && fade.targetValue > 0.5 ? Math.round(180 * M3.motionScale) : 0
            }
            NumberAnimation {
                duration: Math.round((M3.classic ? 180 : 210) * M3.motionScale)
                easing.type: Easing.BezierSpline
                easing.bezierCurve: fade.targetValue > 0.5 ? [0.4, 0, 1, 1, 1, 1] : M3.classic ? [0, 0, 0.8, 1, 1, 1] : [0.2, 0, 1, 1, 1, 1]
            }
        }
    }

    component MorphMove: Behavior {
        enabled: card.morphReady && !card.pulling
        NumberAnimation {
            duration: Math.round(360 * M3.motionScale)
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
        }
    }

    Behavior on implicitHeight {
        enabled: card.morphReady && !card.pulling
        Components.CardSpring {}
    }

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
        active: card.conversation && (card.showIcon || card.androidChat)
        opacity: card.showIcon ? 1 : card.fullOpacity
        visible: active && opacity > 0
        MorphFade on opacity {}
        sourceComponent: Components.ConversationIcon {
            modelInterface: card.modelInterface
        }
    }

    Components.TopLine {
        id: collapsedTop
        x: 56
        y: card.lineTop + card.lag
        width: card.width - 56 - (card.hasImage ? 100 : card.expandable ? 44 : 0)
        opacity: M3.classic ? card.lineShown : 1
        visible: opacity > 0 && (leadOpacity > 0 || partsOpacity > 0 || bulletOpacity > 0)
        leadOpacity: M3.classic ? 1 : card.lineTitleShown
        leadShiftX: M3.classic ? 0 : card.titleLeft
        leadShiftY: M3.classic ? 0 : card.titleAt - card.contentTop - y - leadY
        partsOpacity: M3.classic ? 1 : card.openFace ? 0 : card.tallShown
        extrasOpacity: M3.classic ? 1 : card.lineShown
        bulletOpacity: bulletStays ? card.lineShown : partsOpacity
        bulletStays: !M3.classic && headerTop.leadText === ""
        partsShiftX: M3.classic ? 0 : card.timeLeft - partsX
        partsShiftY: M3.classic ? 0 : card.timeAt - y - partsY
        modelInterface: card.modelInterface
        title: summary.text
    }

    MText {
        id: collapsedText
        x: 56
        y: 20
        width: card.width - 56 - (card.hasImage ? 100 : 0)
        height: 20
        opacity: card.lineTextShown * card.textRole
        visible: card.hasText && opacity > 0
        transform: Translate {
            y: M3.classic ? 0 : card.lineTextNow - card.contentTop - collapsedText.y
        }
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
        y: 23
        width: card.width - 56 - (card.hasImage ? 100 : 0)
        height: 20
        opacity: (M3.classic ? card.lineShown : card.openFace ? 0 : card.tallShown) * card.barRole
        visible: opacity > 0
        transform: Translate {
            y: M3.classic ? 0 : card.barAt - card.contentTop - collapsedProgress.y
        }
        value: card.barValue
        indeterminate: card.barIndeterminate
        trackColor: Qt.alpha(card.modelInterface.contentColor, 0.26)
    }

    Components.TopLine {
        id: headerTop
        x: 56
        y: card.lag
        width: card.width - 56 - (card.hasImage ? 100 : 44)
        opacity: M3.classic ? card.openShown : 1
        visible: opacity > 0 && (leadOpacity > 0 || partsOpacity > 0)
        leadOpacity: M3.classic ? 1 : card.titleInHeader ? card.openTitleShown : card.openShown
        leadShiftX: M3.classic || !card.titleInHeader ? 0 : card.titleLeft
        leadShiftY: M3.classic || !card.titleInHeader ? 0 : card.titleAt - card.contentTop - y - leadY
        partsOpacity: M3.classic ? 1 : card.openFace ? card.tallShown : 0
        extrasOpacity: M3.classic ? 1 : card.openShown
        partsShiftX: M3.classic ? 0 : card.timeLeft - partsX
        partsShiftY: M3.classic ? 0 : card.timeAt - y - partsY
        header: !card.conversation || card.androidChat
        withApp: card.conversation && !card.androidChat
        nameless: !card.showIcon && !M3.classic
        modelInterface: card.modelInterface
        title: summary.text
    }

    Components.Summary {
        id: summary
        x: 56
        y: 22
        width: card.width - 56 - (card.hasImage ? 100 : 0)
        maximumLineCount: 2
        opacity: card.openTitleShown
        visible: opacity > 0 && text !== "" && (!card.conversation || card.androidChat)
        transform: Translate {
            x: M3.classic ? 0 : card.titleLeft
            y: M3.classic ? 0 : card.titleAt - card.contentTop - summary.y
        }
        modelInterface: card.modelInterface
    }

    Item {
        id: bodyBox
        x: 56
        y: (card.hasTitle && !card.conversation ? summary.y + summary.implicitHeight + (card.timer ? 0 : M3.classic ? 8 : 6) : M3.classic ? 22 : 20)
           + (card.androidProgress ? 23 : 0)
        width: card.width - 56
        height: card.modelInterface.maximumLineCount > 0
                ? Math.min(bodyLabel.implicitHeight, 20 * card.modelInterface.maximumLineCount)
                : bodyLabel.implicitHeight
        clip: true
        opacity: card.androidChat ? 0 : card.openTextShown
        visible: opacity > 0 && card.hasText
        transform: Translate {
            y: M3.classic ? 0 : card.openTextNow - card.contentTop - bodyBox.y
        }

        Components.Body {
            id: bodyLabel
            width: parent.width
            color: card.modelInterface.contentColor
            modelInterface: card.modelInterface
            content: card.isJob ? card.jobText : card.modelInterface.body
            Accessible.ignored: true
        }
    }

    Components.AndroidMessages {
        id: messages
        x: 0
        y: (summary.text !== "" ? summary.y + summary.implicitHeight : 22) + (leadHidden ? 2 : 16)
        width: card.width
        opacity: card.androidChat ? card.pulledFade(false, card.pullTo === "open", card.effectiveExpanded) : 0
        visible: card.androidChat && opacity > 0
        MorphFade on opacity {}
        modelInterface: card.modelInterface
    }

    RoundedClip {
        id: bigPicture
        x: 56
        y: card.expandedBarBottom + 13
        width: card.width - 56
        height: card.androidPicture ? Math.min(284, Math.round(width * aspect)) : 0
        readonly property real aspect: pictureImage.status === Image.Ready && pictureImage.implicitWidth > 0
                                       ? pictureImage.implicitHeight / pictureImage.implicitWidth : 9 / 16
        radius: 16
        opacity: card.androidPicture ? card.pulledFade(false, card.pullTo === "open", card.effectiveExpanded) : 0
        visible: card.androidPicture && opacity > 0
        MorphFade on opacity {}

        Image {
            id: pictureImage
            anchors.fill: parent
            source: card.androidPicture ? card.modelInterface.androidImage(card.android.picture) : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            smooth: true
            mipmap: true
        }
    }

    Components.ProgressLine {
        id: openProgress
        x: 56
        y: card.androidProgress ? card.titleBottom + 8 : card.expandedTextBottom + 8
        width: card.width - 56
        height: 15
        opacity: (M3.classic ? card.openShown : card.openFace ? card.tallShown : 0) * card.barRole
        visible: opacity > 0
        transform: Translate {
            y: M3.classic ? 0 : card.barAt - card.barOpenAt + card.lag
        }
        value: card.barValue
        indeterminate: card.barIndeterminate
        trackColor: Qt.alpha(card.modelInterface.contentColor, 0.26)
    }

    Components.Icon {
        id: rightIcon
        x: card.width - 84
        y: -4 + card.lag
        modelInterface: card.modelInterface
        suppressed: card.conversation || (card.showIcon && badge.showsPicture)
                    || (card.androidPicture && card.effectiveExpanded && !!card.android.largeIconBigSet && !card.android.largeIconBig)
        opacity: card.fullOpacity
        MorphFade on opacity {}
    }

    Components.ExpandButton {
        anchors.right: parent.right
        readonly property real lineY: !card.secondLine || card.timer ? 11 : 0
        y: card.pulled(lineY, card.pullTo === "open" ? 0 : lineY, !card.effectiveExpanded || card.cramped ? lineY : 0)
        transform: Translate { y: card.lag }
        MorphMove on y {}
        visible: card.expandable && opacity > 0
        opacity: card.fullOpacity
        MorphFade on opacity {}
        colorized: card.modelInterface.colorized
        expanded: card.effectiveExpanded && !card.cramped
        downShown: card.downShown
        upShown: card.upShown
        onClicked: card.toggleExpanded()
    }

    Components.FooterLoader {
        id: footerLoader
        x: 56
        y: card.footerY
        transform: Translate { y: card.lag }
        MorphMove on y {}
        width: card.width - 56
        opacity: card.fullOpacity
        visible: opacity > 0
        MorphFade on opacity {}
        modelInterface: card.modelInterface
        iconContainerItem: rightIcon
    }

    Item {
        id: singleLine
        x: 56
        width: card.width - 52
        height: 20
        opacity: M3.classic ? card.singleShown : 1
        visible: opacity > 0 && (card.singleShown > 0 || card.singleTitleShown > 0)

        Item {
            id: singleFace
            opacity: M3.classic ? 1 : card.singleShown
            y: 2
            width: card.conversation ? 24 : 0
            height: 16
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
            id: singleTitle
            x: singleFace.width
            width: Math.min(Math.ceil(implicitWidth), parent.width - x)
            height: 20
            rightPadding: 4
            visible: text !== ""
            opacity: M3.classic ? 1 : card.singleTitleShown
            transform: Translate {
                x: M3.classic ? 0 : card.titleLeft - singleTitle.x
                y: M3.classic ? 0 : card.titleAt - card.contentTop
            }
            role: card.modelInterface.titleRole
            color: card.modelInterface.contentColor
            maximumLineCount: 1
            text: card.modelInterface.summary || ""
        }

        MText {
            x: singleTitle.x + (singleTitle.visible ? singleTitle.width : 0)
            width: Math.max(0, parent.width - x)
            height: 20
            visible: width > 12
            opacity: M3.classic ? 1 : card.singleShown
            transform: Translate {
                y: M3.classic ? 0 : card.titleAt - card.contentTop
            }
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
        transform: Translate { y: card.lag }
        Behavior on y {
            enabled: card.morphReady && card.actionsMove && !card.pulling
            NumberAnimation {
                duration: Math.round(360 * M3.motionScale)
                easing.type: Easing.BezierSpline
                easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
            }
        }
        width: card.width + 32
        indent: 56
        replyInset: 16
        emphasized: card.pills
        jobButtons: card.jobButtons
        opacity: card.pulledFade(card.actionsFor(card.pullFrom), card.actionsFor(card.pullTo), card.showActions)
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
