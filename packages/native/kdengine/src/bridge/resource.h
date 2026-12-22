// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <utility>
#include <wayland-server.h>

namespace bridge
{
template<typename Target>
class Link
{
public:
    Link() = default;
    explicit Link(std::shared_ptr<Target *> at)
        : m_at(std::move(at))
    {
    }
    Target *get() const
    {
        return m_at ? *m_at : nullptr;
    }
    explicit operator bool() const
    {
        return get() != nullptr;
    }
    Target *operator->() const
    {
        return get();
    }

private:
    std::shared_ptr<Target *> m_at;
};

template<typename Target>
class Linked
{
public:
    Link<Target> link()
    {
        return Link<Target>(m_self);
    }

protected:
    Linked()
        : m_self(std::make_shared<Target *>(static_cast<Target *>(this)))
    {
    }
    ~Linked()
    {
        unlink();
    }
    Linked(const Linked &) = delete;
    Linked &operator=(const Linked &) = delete;
    void unlink()
    {
        *m_self = nullptr;
    }

private:
    std::shared_ptr<Target *> m_self;
};

template<typename Object>
Object *from(wl_resource *resource)
{
    return resource ? static_cast<Object *>(wl_resource_get_user_data(resource)) : nullptr;
}

template<auto Method>
struct Call;

template<typename Object, typename... Arguments, void (Object::*Method)(Arguments...)>
struct Call<Method> {
    static void run(wl_client *, wl_resource *resource, Arguments... arguments)
    {
        if (Object *object = from<Object>(resource)) {
            (object->*Method)(arguments...);
        }
    }
};

template<auto Method>
inline constexpr auto on = &Call<Method>::run;

inline void letGo(wl_client *, wl_resource *resource)
{
    wl_resource_destroy(resource);
}

template<typename... Arguments>
void ignore(wl_client *, wl_resource *, Arguments...)
{
}

template<typename Object>
void discard(wl_resource *resource)
{
    delete from<Object>(resource);
}

template<typename Object, typename... Arguments>
Object *make(wl_client *client, const wl_interface &interface, const void *calls, int version, uint32_t id, Arguments &&...arguments)
{
    wl_resource *resource = wl_resource_create(client, &interface, version, id);
    if (!resource) {
        wl_client_post_no_memory(client);
        return nullptr;
    }
    auto *object = new Object(resource, std::forward<Arguments>(arguments)...);
    wl_resource_set_implementation(resource, calls, object, discard<Object>);
    return object;
}

inline wl_resource *makePlain(wl_client *client, const wl_interface &interface, const void *calls, int version, uint32_t id, void *data = nullptr,
                              wl_resource_destroy_func_t gone = nullptr)
{
    wl_resource *resource = wl_resource_create(client, &interface, version, id);
    if (!resource) {
        wl_client_post_no_memory(client);
        return nullptr;
    }
    wl_resource_set_implementation(resource, calls, data, gone);
    return resource;
}
}
