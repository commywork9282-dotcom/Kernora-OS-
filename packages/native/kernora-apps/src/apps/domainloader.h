// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QPointer>
#include <QQuickItem>
#include <QVariantMap>

class DomainLoader : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QString folder MEMBER m_folder NOTIFY sourceChanged)
    Q_PROPERTY(QString file MEMBER m_file NOTIFY sourceChanged)
    Q_PROPERTY(QString domain MEMBER m_domain NOTIFY sourceChanged)
    Q_PROPERTY(QVariantMap initialProperties MEMBER m_initialProperties NOTIFY sourceChanged)
    Q_PROPERTY(QQuickItem *item READ item NOTIFY itemChanged)

public:
    explicit DomainLoader(QQuickItem *parent = nullptr);

    QQuickItem *item() const;

Q_SIGNALS:
    void sourceChanged();
    void itemChanged();

protected:
    void componentComplete() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    void load();

    QString m_folder;
    QString m_file;
    QString m_domain;
    QVariantMap m_initialProperties;
    QPointer<QQuickItem> m_item;
};
