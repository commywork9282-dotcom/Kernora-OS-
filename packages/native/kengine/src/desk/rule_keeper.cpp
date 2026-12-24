// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "rule_keeper.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <utility>

using namespace std::chrono_literals;

namespace desk
{
namespace
{
void forget(KConfig &config, const QString &rule)
{
    KConfigGroup general(&config, QStringLiteral("General"));
    QStringList rules = general.readEntry("rules", QStringList());
    if (rules.isEmpty()) {
        for (int number = 1, count = general.readEntry("count", 0); number <= count && number <= 4096; ++number) {
            rules.append(QString::number(number));
        }
    }
    rules.removeAll(rule);
    general.writeEntry("rules", rules);
    general.writeEntry("count", rules.size());
    config.deleteGroup(rule);
}
}

RuleKeeper::RuleKeeper(QObject *parent)
    : QObject(parent)
{
    m_later.setSingleShot(true);
    m_later.setInterval(1s);
    connect(&m_later, &QTimer::timeout, this, &RuleKeeper::save);
}

RuleKeeper::~RuleKeeper()
{
    save();
}

void RuleKeeper::change(const QString &rule, const QString &key, const QString &value)
{
    if (rule.isEmpty() || rule == QLatin1String("General")) {
        return;
    }
    m_changes.removeIf([&](const Change &old) {
        return old.rule == rule && (old.key == key || key.isEmpty());
    });
    m_changes.append({rule, key, value});
    m_later.start();
}

void RuleKeeper::save()
{
    m_later.stop();
    if (m_changes.isEmpty()) {
        return;
    }
    const KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("kwinrulesrc"), KConfig::NoGlobals);
    config->reparseConfiguration();
    for (const Change &change : std::exchange(m_changes, {})) {
        if (!config->hasGroup(change.rule)) {
            continue;
        }
        KConfigGroup group(config, change.rule);
        if (change.key.isEmpty()) {
            forget(*config, change.rule);
        } else if (change.value.isEmpty() && change.key.endsWith(QLatin1String("rule"))) {
            group.deleteEntry(change.key);
        } else {
            group.writeEntry(change.key, change.value);
        }
    }
    config->sync();
}
}
