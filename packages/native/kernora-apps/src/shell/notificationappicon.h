// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QImage>
#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>

class NotificationAppIcon : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString desktopEntry READ desktopEntry WRITE setDesktopEntry NOTIFY desktopEntryChanged)
    Q_PROPERTY(QString iconName READ iconName WRITE setIconName NOTIFY iconNameChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY stateChanged)
    Q_PROPERTY(bool headless READ headless NOTIFY stateChanged)
    Q_PROPERTY(bool valid READ valid NOTIFY stateChanged)

public:
    explicit NotificationAppIcon(QQuickItem *parent = nullptr);

    QString desktopEntry() const;
    void setDesktopEntry(const QString &desktopEntry);
    QString iconName() const;
    void setIconName(const QString &iconName);
    bool ready() const;
    bool headless() const;
    bool valid() const;

    void paint(QPainter *painter) override;
    void componentComplete() override;

Q_SIGNALS:
    void desktopEntryChanged();
    void iconNameChanged();
    void stateChanged();

private:
    void resolve();
    void finish(bool headless, const QImage &image);

    QString m_desktopEntry;
    QString m_iconName;
    QImage m_image;
    QImage m_scaled;
    quint64 m_request = 0;
    bool m_ready = false;
    bool m_headless = false;
};
