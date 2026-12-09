/*
    SPDX-FileCopyrightText: 2018-2019 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2024 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick

import org.kde.notificationmanager as NotificationManager
import org.kde.plasma.extras as PlasmaExtras

import org.kernora.m3

import "../components" as Components

BaseDelegate {
    id: card

    property bool headsUp: false
    property bool showIcon: true
    property bool expanded: false
    property bool morphReady: false

    readonly property bool conversation: modelInterface.conversation
    readonly property bool isJob: modelInterface.notificationType === NotificationManager.Notifications.JobType
    readonly property bool hasUrls: (modelInterface.urls || []).length > 0
    readonly property bool hasTitle: summary.text !== ""
    readonly property bool hasImage: rightIcon.visible
    readonly property bool hasFooter: footerLoader.sourceComponent !== null
    readonly property bool hasActions: !isJob && !hasUrls
                                       && ((modelInterface.actionNames || []).length > 0 || modelInterface.hasReplyAction)

    readonly property real collapsedTopWidth: width - 56 - (hasImage ? 100 : 44)
    readonly property bool titleTruncated: collapsedTop.implicitWidth > collapsedTopWidth + 0.5
    readonly property bool expandable: (hasBodyText && collapsedText.truncated) || titleTruncated || (hasActions && (!headsUp || hasTitle))
    readonly property bool effectiveExpanded: expanded && expandable
    readonly property bool secondLine: hasBodyText || hasFooter
    readonly property bool showActions: hasActions && (headsUp || effectiveExpanded)

    readonly property real baseHeight: hasBodyText ? 44 : 40
    readonly property real expandedContentBottom: hasBodyText ? bodyBox.y + bodyBox.height
                                                              : hasTitle && !conversation ? summary.y + summary.height : 16
    readonly property real contentBottom: effectiveExpanded ? expandedContentBottom : (hasBodyText ? 44 : 20)
    readonly property real footerY: contentBottom + 12
    readonly property real actionsY: effectiveExpanded ? expandedContentBottom : baseHeight - 4

    body: bodyLabel
    icon: rightIcon
    footer: footerLoader.item

    readonly property bool morphing: Math.abs(implicitHeight - targetHeight) > 0.5
    readonly property real targetHeight: {
        if (showActions) {
            return actionsY + actions.implicitHeight - 10;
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
        if (!modelInterface.configurable && !modelInterface.dismissable) {
            return false;
        }
        cardMenu.open(x, y);
        return true;
    }

    Components.AppBadge {
        id: badge
        opacity: card.showIcon && !card.conversation ? 1 : 0
        visible: opacity > 0
        MorphFade on opacity {}
        modelInterface: card.modelInterface
    }

    Loader {
        active: card.conversation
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
        opacity: card.effectiveExpanded ? 0 : 1
        visible: opacity > 0
        modelInterface: card.modelInterface
        title: summary.text
        MorphFade on opacity {}
    }

    MText {
        id: collapsedText
        x: 56
        y: 22
        width: card.width - 56 - (card.hasImage ? 100 : 0)
        height: 20
        opacity: card.effectiveExpanded ? 0 : 1
        visible: card.hasBodyText && opacity > 0
        MorphFade on opacity {}
        role: "bodyMedium"
        color: M3.surfaceContent
        linkColor: M3.primary
        textFormat: Text.StyledText
        wrapMode: Text.NoWrap
        maximumLineCount: 1
        verticalAlignment: Text.AlignTop
        text: (card.modelInterface.body || "").replace(/<br\s*\/?>|\n/gi, " ")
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
        y: card.hasTitle && !card.conversation ? summary.y + summary.implicitHeight + 8 : 22
        width: card.width - 56
        height: card.modelInterface.maximumLineCount > 0
                ? Math.min(bodyLabel.implicitHeight, 20 * card.modelInterface.maximumLineCount)
                : bodyLabel.implicitHeight
        clip: true
        opacity: card.effectiveExpanded ? 1 : 0
        visible: opacity > 0 && card.hasBodyText
        MorphFade on opacity {}

        Components.Body {
            id: bodyLabel
            width: parent.width
            color: M3.surfaceContent
            modelInterface: card.modelInterface
            Accessible.ignored: true
        }
    }

    Components.Icon {
        id: rightIcon
        x: card.width - 84
        y: -4
        modelInterface: card.modelInterface
        suppressed: card.conversation || (card.showIcon && badge.showsPicture)
    }

    Components.ExpandButton {
        anchors.right: parent.right
        y: !card.effectiveExpanded && !card.secondLine ? 11 : 0
        MorphMove on y {}
        visible: card.expandable
        expanded: card.effectiveExpanded
        onClicked: card.toggleExpanded()
    }

    Components.FooterLoader {
        id: footerLoader
        x: 56
        y: card.footerY
        MorphMove on y {}
        width: card.width - 56
        modelInterface: card.modelInterface
        iconContainerItem: rightIcon
    }

    Components.ActionContainer {
        id: actions
        x: -16
        y: card.actionsY
        MorphMove on y {}
        width: card.width + 32
        indent: 56
        replyInset: 16
        opacity: card.showActions ? 1 : 0
        visible: opacity > 0
        MorphFade on opacity {}
        modelInterface: card.modelInterface
    }

    PlasmaExtras.Menu {
        id: cardMenu
        visualParent: card
        onStatusChanged: card.cardMenuOpen = status === PlasmaExtras.Menu.Open

        PlasmaExtras.MenuItem {
            visible: card.modelInterface.configurable
            icon: "configure"
            text: card.modelInterface.configureActionLabel || i18nd("kernora-notifications", "Notification settings")
            onClicked: card.modelInterface.configureClicked()
        }

        PlasmaExtras.MenuItem {
            visible: card.modelInterface.dismissable
            icon: card.modelInterface.dismissed ? "window-restore" : "window-minimize"
            text: card.modelInterface.dismissed
                ? i18ndc("plasma_applet_org.kde.plasma.notifications", "Opposite of minimize", "Restore")
                : i18nd("plasma_applet_org.kde.plasma.notifications", "Minimize")
            onClicked: card.modelInterface.dismissClicked()
        }
    }
}
