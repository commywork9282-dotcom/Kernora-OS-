// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <KConfigWatcher>
#include <KSharedConfig>

#include <QColor>
#include <QObject>
#include <QPalette>

#include <memory>

namespace desk
{
class Colours final : public QObject
{
    Q_OBJECT

public:
    static std::shared_ptr<Colours> of(const QString &scheme);

    explicit Colours(const QString &scheme);

    QPalette palette() const;
    QColor bar(bool active) const;
    QColor text(bool active) const;
    QColor warning() const;

public Q_SLOTS:
    void read();

Q_SIGNALS:
    void changed();

private:
    KSharedConfig::Ptr m_config;
    KConfigWatcher::Ptr m_watcher;
    QPalette m_palette;
    QColor m_bar[2];
    QColor m_text[2];
    QColor m_warning;
};
}
