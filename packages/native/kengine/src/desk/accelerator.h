// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <kglobalaccel_interface.h>

#include <set>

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
    void attach(Desk &desk);
    void publish();
    bool grabKey(int key, bool grab) override;
    void setEnabled(bool enabled) override;

private:
    void changed();
    void input(uint32_t token, uint32_t phase);

    Desk *m_desk = nullptr;
    std::set<int> m_keys;
    bool m_enabled = true;
    bool m_pending = false;
};
}
