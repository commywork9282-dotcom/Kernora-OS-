/*
    SPDX-FileCopyrightText: 2026 Kernora Developers
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick

import org.kde.kirigami as Kirigami

import org.kernora.m3

Item {
    id: pip

    property var entry: null
    readonly property string glyph: entry ? PixelGlyphs.find(entry.iconName, entry.notifyRcName, entry.applicationIconSource) : ""
    readonly property AppBadge badge: loader.item
    readonly property bool plain: glyph.length > 0 || badge !== null && badge.showsGlyph

    implicitWidth: 15
    implicitHeight: 15

    Kirigami.Icon {
        anchors.fill: parent
        visible: pip.plain
        source: pip.glyph || (pip.badge ? pip.badge.iconName : "") || pip.entry.applicationIconSource || PixelGlyphs.bell
        fallback: PixelGlyphs.bell
        isMask: true
        color: M3.surfaceContent
    }

    Loader {
        id: loader
        anchors.fill: parent
        active: pip.entry !== null && pip.glyph.length === 0
        visible: !pip.plain
        sourceComponent: AppBadge {
            modelInterface: ModelInterface {
                inHistory: true
                notificationId: Number(pip.entry.notificationId)
                applicationName: pip.entry.applicationName
                applicationIconSource: pip.entry.applicationIconSource
                iconName: pip.entry.iconName
                desktopEntry: pip.entry.desktopEntry
                notifyRcName: pip.entry.notifyRcName
                originName: pip.entry.originName
            }
        }
    }
}
