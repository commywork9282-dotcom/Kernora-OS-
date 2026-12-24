// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "window.h"

#include <QHash>
#include <QPointer>

#include <memory>

class QAction;

namespace desk
{
class Desk;
class KeyChooser;

class WindowKeys final : public QObject
{
    Q_OBJECT

public:
    explicit WindowKeys(Desk &desk);
    ~WindowKeys() override;

    void ask(KWin::Window &window);

private:
    void give(KWin::Window &window, const QString &keys);
    void set(KWin::Window &window, const QKeySequence &keys);
    bool free(const QKeySequence &keys, const KWin::Window &window) const;
    void drop(uint32_t window);
    void close();
    void finish(bool good);

    Desk &m_desk;
    QHash<uint32_t, QAction *> m_actions;
    std::unique_ptr<KeyChooser> m_chooser;
    QPointer<KWin::Window> m_window;
};
}
