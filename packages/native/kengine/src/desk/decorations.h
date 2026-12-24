// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "desk.h"

#include <KConfigWatcher>
#include <KDecoration3/Decoration>
#include <KDecoration3/DecorationSettings>
#include <KDecoration3/Private/DecorationBridge>
#include <KSharedConfig>

#include <map>
#include <memory>

class KPluginFactory;

namespace desk
{
class Colours;
class Frame;

class Decorations final : public KDecoration3::DecorationBridge
{
    Q_OBJECT

public:
    explicit Decorations(Desk &desk);
    ~Decorations() override;

    bool start();
    void titleBarPressedTwice(KWin::Window &window) const;
    void maximiseButtonClicked(KWin::Window &window, Qt::MouseButtons buttons) const;
    std::shared_ptr<KDecoration3::Decoration> make(KWin::Window &window);

    std::unique_ptr<KDecoration3::DecoratedWindowPrivate> createClient(KDecoration3::DecoratedWindow *client, KDecoration3::Decoration *decoration) override;
    std::unique_ptr<KDecoration3::DecorationSettingsPrivate> settings(KDecoration3::DecorationSettings *parent) override;

Q_SIGNALS:
    void menuWanted(KWin::Window *window, const QPoint &at);

private:
    bool offer(const KDecoration3::Decoration *example);
    void operate(KWin::Window &window, const char *key, const QString &otherwise) const;
    void refresh(KWin::Window &window);

    Desk &m_desk;
    KSharedConfig::Ptr m_config;
    std::shared_ptr<Colours> m_colours;
    KConfigWatcher::Ptr m_watcher;
    KPluginFactory *m_factory = nullptr;
    std::shared_ptr<KDecoration3::DecorationSettings> m_settings;
    std::map<KWin::Window *, std::unique_ptr<Frame>> m_frames;
};
}
