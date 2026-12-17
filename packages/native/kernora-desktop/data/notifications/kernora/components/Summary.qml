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

MText {
    id: summaryLabel

    Layout.fillWidth: true

    property ModelInterface modelInterface
    property alias metrics: summaryLabelTextMetrics

    role: modelInterface.titleRole
    color: modelInterface.contentColor
    maximumLineCount: 3
    wrapMode: Text.Wrap
    elide: Text.ElideRight
    text: {
        if (modelInterface.chronometer) {
            return modelInterface.chronometerText;
        }
        if (modelInterface.notificationType === NotificationManager.Notifications.JobType) {
            if (modelInterface.jobOpenUrl !== "") {
                const name = decodeURIComponent(modelInterface.jobOpenUrl.replace(/\/+$/, "").split("/").pop() || "");
                if (name) {
                    return name;
                }
            }
            if (modelInterface.jobState === NotificationManager.Notifications.JobStateStopped && modelInterface.jobError && !modelInterface.summary) {
                return i18nd("plasma_applet_org.kde.plasma.notifications", "Job Failed");
            }
            return modelInterface.summary || modelInterface.applicationName;
        }
        if (modelInterface.summary && modelInterface.summary.toLocaleLowerCase().trim() != modelInterface.applicationName.toLocaleLowerCase().trim()) {
            return modelInterface.summary;
        }
        return "";
    }
    visible: text !== ""

    TextMetrics {
        id: summaryLabelTextMetrics
        font: summaryLabel.font
        text: summaryLabel.text
    }
}
