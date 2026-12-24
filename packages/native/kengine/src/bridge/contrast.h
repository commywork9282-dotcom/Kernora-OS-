// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "retired.h"

#include <string_view>

namespace bridge
{
class ContrastManager
{
public:
    static constexpr std::string_view name = "org_kde_kwin_contrast_manager";

    void offer(wl_display *display, bool on);
    void clear();

private:
    wl_global *m_global = nullptr;
    Retired m_retired;
};
}
