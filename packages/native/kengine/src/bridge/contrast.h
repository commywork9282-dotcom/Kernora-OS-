// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "retired.h"

namespace bridge
{
class ContrastManager
{
public:
    void offer(wl_display *display, bool on);
    void clear();

private:
    wl_global *m_global = nullptr;
    Retired m_retired;
};
}
