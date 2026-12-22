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
class Frame;

class Decorations final : public KDecoration3::DecorationBridge
{
    Q_OBJECT

public:
    explicit Decorations(Desk &desk);
    ~Decorations() override;

    bool start();
    bool maximisesOnDoubleClick() const;
    std::shared_ptr<KDecoration3::Decoration> make(KWin::Window &window);

    std::unique_ptr<KDecoration3::DecoratedWindowPrivate> createClient(KDecoration3::DecoratedWindow *client, KDecoration3::Decoration *decoration) override;
    std::unique_ptr<KDecoration3::DecorationSettingsPrivate> settings(KDecoration3::DecorationSettings *parent) override;

Q_SIGNALS:
    void paletteChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void offer(const KDecoration3::Decoration &example);
    void refresh(KWin::Window &window);

    Desk &m_desk;
    KSharedConfig::Ptr m_config;
    KSharedConfig::Ptr m_colours;
    KConfigWatcher::Ptr m_watcher;
    KPluginFactory *m_factory = nullptr;
    std::shared_ptr<KDecoration3::DecorationSettings> m_settings;
    std::map<KWin::Window *, std::unique_ptr<Frame>> m_frames;
};
}
