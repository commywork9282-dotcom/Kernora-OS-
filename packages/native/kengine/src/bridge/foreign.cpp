// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "foreign.h"

#include "shell.h"

#include <algorithm>
#include <array>
#include <sys/random.h>
#include <utility>
#include <xdg-foreign-unstable-v2-server.h>

namespace bridge
{
namespace
{
wl_resource *toplevelOf(const Surface &surface)
{
    if (surface.kind() == RoleKind::Toplevel && surface.role()) {
        return static_cast<const ShellSurface *>(surface.role())->toplevelResource();
    }
    return nullptr;
}
}

std::string newHandle()
{
    std::array<unsigned char, 16> bytes;
    if (getrandom(bytes.data(), bytes.size(), GRND_NONBLOCK) != static_cast<ssize_t>(bytes.size())) {
        return {};
    }
    constexpr std::string_view hex = "0123456789abcdef";
    std::string handle;
    handle.reserve(bytes.size() * 2);
    for (unsigned char byte : bytes) {
        handle.push_back(hex[byte >> 4]);
        handle.push_back(hex[byte & 0xf]);
    }
    return handle;
}

class Foreign::Imported
{
public:
    Imported(wl_resource *resource, Foreign &foreign, Exported *parent);
    ~Imported();

    void set_parent_of(wl_resource *resource)
    {
        if (!m_parent) {
            return;
        }
        auto &child = *from<Surface>(resource);
        if (!toplevelOf(child)) {
            wl_resource_post_error(m_resource, ZXDG_IMPORTED_V2_ERROR_INVALID_SURFACE, "the child must be a toplevel");
            return;
        }
        m_foreign.setParent(child, *this);
    }

    const Surface *parent() const;
    void revoke()
    {
        m_parent = nullptr;
        m_foreign.clearParent(*this);
        zxdg_imported_v2_send_destroyed(m_resource);
    }

private:
    wl_resource *m_resource;
    Foreign &m_foreign;
    Exported *m_parent;
};

class Foreign::Exported
{
public:
    Exported(wl_resource *resource, Foreign &foreign, Surface &surface, wl_resource *role, std::string handle)
        : m_foreign(foreign)
        , m_handle(std::move(handle))
        , m_own(surface)
        , m_shown(role)
    {
        observe(m_surface, surface.resource());
        observe(m_role, role);
        m_foreign.m_exports.emplace(m_handle, this);
        if (resource) {
            zxdg_exported_v2_send_handle(resource, m_handle.c_str());
        }
    }
    ~Exported()
    {
        revoke();
    }

    const std::string &handle() const
    {
        return m_handle;
    }
    const Surface &surface() const
    {
        return m_own;
    }
    bool shows(const wl_resource *role) const
    {
        return m_shown == role && !m_handle.empty();
    }

    void add(Imported &imported)
    {
        m_imports.push_back(&imported);
    }
    void remove(Imported &imported)
    {
        std::erase(m_imports, &imported);
    }

private:
    struct Watch {
        wl_listener listener;
        Exported *object;
    };

    void observe(Watch &watch, wl_resource *resource)
    {
        watch.object = this;
        watch.listener.notify = [](wl_listener *listener, void *) {
            reinterpret_cast<Watch *>(listener)->object->revoke();
        };
        wl_resource_add_destroy_listener(resource, &watch.listener);
    }
    void revoke()
    {
        if (m_handle.empty()) {
            return;
        }
        wl_list_remove(&m_surface.listener.link);
        wl_list_remove(&m_role.listener.link);
        m_foreign.m_exports.erase(m_handle);
        m_handle.clear();
        for (Imported *imported : m_imports) {
            imported->revoke();
        }
        m_imports.clear();
    }

    Foreign &m_foreign;
    std::string m_handle;
    Surface &m_own;
    const wl_resource *m_shown;
    Watch m_surface{};
    Watch m_role{};
    std::vector<Imported *> m_imports;
};

Foreign::Imported::Imported(wl_resource *resource, Foreign &foreign, Exported *parent)
    : m_resource(resource)
    , m_foreign(foreign)
    , m_parent(parent)
{
    if (m_parent) {
        m_parent->add(*this);
    } else {
        zxdg_imported_v2_send_destroyed(m_resource);
    }
}

Foreign::Imported::~Imported()
{
    if (m_parent) {
        std::exchange(m_parent, nullptr)->remove(*this);
        m_foreign.clearParent(*this);
    }
}

const Surface *Foreign::Imported::parent() const
{
    return m_parent ? &m_parent->surface() : nullptr;
}

Foreign::Foreign(wl_display *display)
{
    static const struct zxdg_exporter_v2_interface exporter{
        letGo,
        [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *surface) {
            from<Foreign>(manager)->exportSurface(client, manager, id, surface);
        },
    };
    static const struct zxdg_importer_v2_interface importer{
        letGo,
        [](wl_client *client, wl_resource *manager, uint32_t id, const char *handle) {
            from<Foreign>(manager)->importSurface(client, id, handle);
        },
    };
    wl_global_create(display, &zxdg_exporter_v2_interface, 1, this, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        makePlain(client, zxdg_exporter_v2_interface, &exporter, static_cast<int>(version), id, data);
    });
    wl_global_create(display, &zxdg_importer_v2_interface, 1, this, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        makePlain(client, zxdg_importer_v2_interface, &importer, static_cast<int>(version), id, data);
    });
}

Foreign::~Foreign() = default;

std::string Foreign::share(Surface &surface)
{
    std::erase_if(m_shared, [](const auto &one) {
        return one->handle().empty();
    });
    wl_resource *role = toplevelOf(surface);
    if (!role) {
        return {};
    }
    const auto known = std::ranges::find_if(m_shared, [role](const auto &one) {
        return one->shows(role);
    });
    if (known != m_shared.end()) {
        return (*known)->handle();
    }
    auto handle = newHandle();
    if (handle.empty() || m_exports.contains(handle)) {
        return {};
    }
    return m_shared.emplace_back(std::make_unique<Exported>(nullptr, *this, surface, role, std::move(handle)))->handle();
}

void Foreign::exportSurface(wl_client *client, wl_resource *manager, uint32_t id, wl_resource *resource)
{
    auto &surface = *from<Surface>(resource);
    wl_resource *role = toplevelOf(surface);
    if (!role) {
        wl_resource_post_error(manager, ZXDG_EXPORTER_V2_ERROR_INVALID_SURFACE, "the surface must be a toplevel");
        return;
    }
    auto handle = newHandle();
    if (handle.empty() || m_exports.contains(handle)) {
        wl_client_post_implementation_error(client, "could not allocate a unique surface handle");
        return;
    }
    static const struct zxdg_exported_v2_interface calls{letGo};
    make<Exported>(client, zxdg_exported_v2_interface, &calls, 1, id, *this, surface, role, std::move(handle));
}

void Foreign::importSurface(wl_client *client, uint32_t id, const char *handle)
{
    const auto found = m_exports.find(handle);
    static const struct zxdg_imported_v2_interface calls{letGo, on<&Imported::set_parent_of>};
    make<Imported>(client, zxdg_imported_v2_interface, &calls, 1, id, *this, found == m_exports.end() ? nullptr : found->second);
}

void Foreign::setParent(Surface &child, const Imported &parent)
{
    std::erase_if(m_parents, [&child](const Relation &relation) { return !relation.child || relation.child.get() == &child; });
    m_parents.push_back({child.link(), &parent});
    tell(child);
}

void Foreign::tell(const Surface &child)
{
    if (toplevelOf(child)) {
        static_cast<ShellSurface *>(child.role())->parentChanged();
    }
}

std::string Foreign::parentOf(const Surface &child) const
{
    const auto known = std::ranges::find_if(m_parents, [&child](const Relation &relation) { return relation.child.get() == &child; });
    const Surface *above = known == m_parents.end() ? nullptr : known->parent->parent();
    return above && toplevelOf(*above) ? static_cast<ShellSurface *>(above->role())->token() : std::string();
}

void Foreign::clearParent(const Imported &parent)
{
    std::vector<Link<Surface>> orphans;
    std::erase_if(m_parents, [&](const Relation &relation) {
        if (relation.child && relation.parent == &parent) {
            orphans.push_back(relation.child);
        }
        return !relation.child || relation.parent == &parent;
    });
    for (const auto &orphan : orphans) {
        tell(*orphan.get());
    }
}
}
