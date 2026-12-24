// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "resource.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace bridge
{
class Surface;

class Foreign
{
public:
    explicit Foreign(wl_display *display);
    ~Foreign();

    std::string share(Surface &surface);

private:
    class Exported;
    class Imported;
    struct Relation {
        Link<Surface> child;
        const Imported *parent;
    };

    void exportSurface(wl_client *client, wl_resource *manager, uint32_t id, wl_resource *surface);
    void importSurface(wl_client *client, uint32_t id, const char *handle);
    void setParent(Surface &child, const Imported &parent);
    void clearParent(const Imported &parent);

    std::map<std::string, Exported *, std::less<>> m_exports;
    std::vector<Relation> m_parents;
    std::vector<std::unique_ptr<Exported>> m_shared;
};
}
