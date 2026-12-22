// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <wayland-server.h>

namespace bridge
{
class Spaces
{
public:
    explicit Spaces(wl_display *display);
    const std::string &current() const;
    void describe(wl_resource *manager) const;

private:
    std::string m_current;
};
}
