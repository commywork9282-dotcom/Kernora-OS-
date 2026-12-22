// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <kglobalaccel_interface.h>

#include <functional>
#include <map>
#include <set>

class KGlobalAccelD;

namespace desk
{
class Desk;

class Accelerator final : public KGlobalAccelInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID KGlobalAccelInterface_iid FILE "accelerator-platform.json")
    Q_INTERFACES(KGlobalAccelInterface)

public:
    Accelerator();
    static Accelerator *find();
    void attach(Desk &desk, KGlobalAccelD &registry);
    void publish();
    void grabWheel(uint32_t direction, uint32_t modifiers, std::function<void()> run);
    void dropWheel(uint32_t direction, uint32_t modifiers);
    bool grabKey(int key, bool grab) override;
    void setEnabled(bool enabled) override;

private:
    bool allowedWhileLocked(int key) const;
    void changed();
    void input(uint32_t token, uint32_t phase);

    Desk *m_desk = nullptr;
    KGlobalAccelD *m_registry = nullptr;
    std::set<int> m_keys;
    std::map<uint32_t, std::function<void()>> m_wheels;
    bool m_enabled = true;
    bool m_pending = false;
};
}
