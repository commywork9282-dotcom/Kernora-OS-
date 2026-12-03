// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "domainloader.h"

#include <QDir>
#include <QFileInfo>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QStandardPaths>
#include <QUrl>

#include <KLocalizedQmlContext>

DomainLoader::DomainLoader(QQuickItem *parent)
    : QQuickItem(parent)
{
}

QQuickItem *DomainLoader::item() const
{
    return m_item;
}

void DomainLoader::componentComplete()
{
    QQuickItem::componentComplete();
    load();
}

void DomainLoader::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (m_item) {
        m_item->setSize(newGeometry.size());
    }
}

void DomainLoader::load()
{
    QQmlEngine *engine = qmlEngine(this);
    if (!engine || m_item || m_folder.isEmpty() || m_file.isEmpty()) {
        return;
    }
    const QByteArray variable = "KERNORA_QML_" + m_folder.toUpper().toLatin1();
    const QString override = qEnvironmentVariable(variable.constData());
    const QString path = !override.isEmpty()
        ? QDir(override).filePath(m_file)
        : QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("kernora/%1/%2").arg(m_folder, m_file));
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        qWarning("DomainLoader: %s/%s is not installed", qPrintable(m_folder), qPrintable(m_file));
        return;
    }

    auto *context = new QQmlContext(qmlContext(this), this);
    auto *localized = new KLocalizedQmlContext(context);
    localized->setTranslationDomain(m_domain);
    context->setContextObject(localized);

    QQmlComponent component(engine, QUrl::fromLocalFile(path));
    QObject *object = component.createWithInitialProperties(m_initialProperties, context);
    auto *created = qobject_cast<QQuickItem *>(object);
    if (!created) {
        const auto errors = component.errors();
        for (const QQmlError &error : errors) {
            qWarning("DomainLoader: %s", qPrintable(error.toString()));
        }
        delete object;
        return;
    }
    created->setParent(this);
    created->setParentItem(this);
    created->setSize(size());
    created->setFocus(true);
    m_item = created;
    Q_EMIT itemChanged();
}
