// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "colours.h"

#include <KColorScheme>
#include <KConfigGroup>

#include <QFileInfo>
#include <QHash>
#include <QStandardPaths>

#include <utility>

namespace desk
{
namespace
{
QString fileOf(const QString &scheme)
{
    if (scheme.isEmpty() || scheme == QLatin1String("kdeglobals")) {
        return {};
    }
    const QFileInfo file(scheme);
    if (file.isAbsolute()) {
        return file.isFile() ? scheme : QString();
    }
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("color-schemes/%1.colors").arg(scheme));
}
}

std::shared_ptr<Colours> Colours::of(const QString &scheme)
{
    static QHash<QString, std::weak_ptr<Colours>> known;
    const QString file = fileOf(scheme);
    std::shared_ptr<Colours> found = known.value(file).lock();
    if (!found) {
        found = std::make_shared<Colours>(file);
        known.insert(file, found);
    }
    return found;
}

Colours::Colours(const QString &scheme)
    : m_config(scheme.isEmpty() ? KSharedConfig::openConfig() : KSharedConfig::openConfig(scheme, KConfig::SimpleConfig))
    , m_watcher(KConfigWatcher::create(m_config))
{
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, &Colours::read);
    read();
}

QPalette Colours::palette() const
{
    return m_palette;
}

QColor Colours::bar(bool active) const
{
    return m_bar[active];
}

QColor Colours::text(bool active) const
{
    return m_text[active];
}

QColor Colours::warning() const
{
    return m_warning;
}

void Colours::read()
{
    m_config->reparseConfiguration();
    m_palette = KColorScheme::createApplicationPalette(m_config);
    const KConfigGroup titles(m_config, QStringLiteral("WM"));
    const bool header = KColorScheme::isColorSetSupported(m_config, KColorScheme::Header);
    if (!header && titles.exists()) {
        const QColor lit = titles.readEntry("activeForeground", m_palette.color(QPalette::Active, QPalette::HighlightedText));
        m_bar[true] = titles.readEntry("activeBackground", m_palette.color(QPalette::Active, QPalette::Highlight));
        m_bar[false] = titles.readEntry("inactiveBackground", m_bar[true]);
        m_text[true] = lit;
        m_text[false] = titles.readEntry("inactiveForeground", lit.darker());
        m_warning = KConfigGroup(m_config, QStringLiteral("Colors:Window")).readEntry("ForegroundNegative", QColor(237, 21, 2));
    } else {
        const KColorScheme::ColorSet set = header ? KColorScheme::Header : KColorScheme::Window;
        for (const bool active : {false, true}) {
            const KColorScheme scheme(active ? QPalette::Active : QPalette::Inactive, set, m_config);
            m_bar[active] = scheme.background().color();
            m_text[active] = scheme.foreground().color();
        }
        m_warning = KColorScheme(QPalette::Inactive, set, m_config).foreground(KColorScheme::NegativeText).color();
    }
    Q_EMIT changed();
}
}
