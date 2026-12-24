// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

namespace desk
{
class RuleKeeper final : public QObject
{
    Q_OBJECT

public:
    explicit RuleKeeper(QObject *parent = nullptr);
    ~RuleKeeper() override;

    void change(const QString &rule, const QString &key, const QString &value);
    void save();

private:
    struct Change {
        QString rule;
        QString key;
        QString value;
    };
    QList<Change> m_changes;
    QTimer m_later;
};
}
