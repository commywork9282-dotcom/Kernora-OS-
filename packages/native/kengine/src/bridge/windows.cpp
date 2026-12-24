// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "windows.h"

#include "blur.h"
#include "connection.h"
#include "contrast.h"
#include "kind.h"
#include "surface.h"
#include "plasma-window-management-server.h"
#include "text.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unistd.h>

namespace bridge
{
namespace
{
constexpr uint32_t blurBehind = 1;
constexpr uint32_t contrastBehind = 2;
constexpr uint32_t normalLevel = 2;
constexpr uint32_t notInTaskBar = 1;
constexpr uint32_t notInSwitcher = 2;
constexpr uint32_t docked = 8;
constexpr uint32_t special = docked | 16 | 32 | 64;
constexpr uint32_t traitShift = 24;

enum State : uint32_t {
    Focused = 1,
    Maximised = 2,
    FullScreen = 4,
    Minimised = 16,
    Resizable = 32,
    Unseen = 128,
    DemandsAttention = 8192,
    KeptAbove = 16384,
    KeptBelow = 32768,
};

int32_t whole(float value)
{
    return static_cast<int32_t>(std::lround(value));
}

int since(wl_resource *resource)
{
    return wl_resource_get_version(resource);
}
}

class Windows::Row
{
public:
    Row(wl_resource *resource, Windows &windows, uint32_t window)
        : m_resource(resource)
        , m_windows(windows)
        , m_window(window)
    {
    }
    ~Row()
    {
        if (const auto at = m_windows.m_entries.find(m_window); at != m_windows.m_entries.end()) {
            std::erase(at->second.rows, m_resource);
        }
    }
    void set_state(uint32_t flags, uint32_t state)
    {
        constexpr std::array<std::pair<uint32_t, uint32_t>, 5> same = {{
            {ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MINIMIZED, Minimised},
            {ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MAXIMIZED, Maximised},
            {ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_FULLSCREEN, FullScreen},
            {ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_KEEP_ABOVE, KeptAbove},
            {ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_KEEP_BELOW, KeptBelow},
        }};
        kdp::Channel &engine = m_windows.m_engine.channel();
        for (const auto &[flag, own] : same) {
            if (flags & flag) {
                kdp::desk::set_state(engine, m_windows.m_desk, m_window, own, state & flag ? 1 : 0);
            }
        }
        if (flags & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ON_ALL_DESKTOPS) {
            const bool all = state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ON_ALL_DESKTOPS;
            m_windows.m_spaces.request(kdp::DesktopAction::replace, m_window, all ? std::string_view() : m_windows.m_spaces.current());
        }
        if (flags & state & ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ACTIVE) {
            kdp::desk::activate(engine, m_windows.m_desk, m_window);
        }
    }
    void set_virtual_desktop(uint32_t position)
    {
        const auto id = m_windows.m_spaces.idAt(position);
        if (!id.empty()) {
            m_windows.m_spaces.request(kdp::DesktopAction::replace, m_window, id);
        }
    }
    void enterDesktop(const char *id)
    {
        m_windows.m_spaces.request(kdp::DesktopAction::enter, m_window, id);
    }
    void leaveDesktop(const char *id)
    {
        m_windows.m_spaces.request(kdp::DesktopAction::leave, m_window, id);
    }
    void enterNewDesktop()
    {
        m_windows.m_spaces.request(kdp::DesktopAction::enterNew, m_window);
    }
    void close()
    {
        kdp::desk::close(m_windows.m_engine.channel(), m_windows.m_desk, m_window);
    }
    void set_minimized_geometry(wl_resource *panel, uint32_t x, uint32_t y, uint32_t width, uint32_t height)
    {
        placeIcon(panel, static_cast<float>(static_cast<int32_t>(x)), static_cast<float>(static_cast<int32_t>(y)), static_cast<float>(width), static_cast<float>(height));
    }
    void giveIcon(kdp::UniqueFd to)
    {
        m_windows.giveIcon(m_window, std::move(to));
    }
    void unset_minimized_geometry(wl_resource *panel)
    {
        placeIcon(panel, 0, 0, 0, 0);
    }

private:
    void placeIcon(wl_resource *panel, float x, float y, float width, float height)
    {
        constexpr float farthest = 1 << 20;
        const auto *surface = from<Surface>(panel);
        const uint32_t holder = surface && surface->role() ? surface->role()->number() : 0;
        if (holder && std::abs(x) <= farthest && std::abs(y) <= farthest && width <= farthest && height <= farthest) {
            kdp::desk::set_icon_place(m_windows.m_engine.channel(), m_windows.m_desk, m_window, holder, x, y, width, height);
        }
    }

    wl_resource *m_resource;
    Windows &m_windows;
    uint32_t m_window;
};

namespace
{
const struct org_kde_plasma_window_interface rowCalls = {
    .set_state = on<&Windows::Row::set_state>,
    .set_virtual_desktop = on<&Windows::Row::set_virtual_desktop>,
    .set_minimized_geometry = on<&Windows::Row::set_minimized_geometry>,
    .unset_minimized_geometry = on<&Windows::Row::unset_minimized_geometry>,
    .close = on<&Windows::Row::close>,
    .request_move = ignore<>,
    .request_resize = ignore<>,
    .destroy = letGo,
    .get_icon =
        [](wl_client *, wl_resource *resource, int32_t file) {
            kdp::UniqueFd to(file);
            if (auto *row = from<Windows::Row>(resource)) {
                row->giveIcon(std::move(to));
            }
        },
    .request_enter_virtual_desktop = on<&Windows::Row::enterDesktop>,
    .request_enter_new_virtual_desktop = on<&Windows::Row::enterNewDesktop>,
    .request_leave_virtual_desktop = on<&Windows::Row::leaveDesktop>,
    .request_enter_activity = ignore<const char *>,
    .request_leave_activity = ignore<const char *>,
    .send_to_output = ignore<wl_resource *>,
};

const struct org_kde_plasma_window_management_interface managerCalls = {
    .show_desktop =
        [](wl_client *, wl_resource *manager, uint32_t state) {
            from<Windows>(manager)->showDesktop(state != 0);
        },
    .get_window =
        [](wl_client *, wl_resource *manager, uint32_t id, uint32_t window) {
            from<Windows>(manager)->giveWindow(manager, id, window);
        },
    .get_window_by_uuid =
        [](wl_client *, wl_resource *manager, uint32_t id, const char *label) {
            auto *windows = from<Windows>(manager);
            windows->giveWindow(manager, id, windows->find(label));
        },
    .get_stacking_order =
        [](wl_client *, wl_resource *manager, uint32_t id) {
            from<Windows>(manager)->giveStack(manager, id);
        },
};
}

uint32_t Windows::Entry::flags() const
{
    uint32_t all = ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_CLOSEABLE | ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MINIMIZABLE
        | ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MOVABLE | ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_VIRTUAL_DESKTOP_CHANGEABLE;
    const auto add = [&](bool set, uint32_t flag) {
        all |= set ? flag : 0;
    };
    add(desktops.empty(), ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ON_ALL_DESKTOPS);
    add(states & Focused, ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_ACTIVE);
    add(states & DemandsAttention, ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_DEMANDS_ATTENTION);
    add(states & Minimised, ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MINIMIZED);
    add(states & Maximised, ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MAXIMIZED);
    add(states & FullScreen, ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_FULLSCREEN);
    add(states & Resizable,
        ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_RESIZABLE | ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MAXIMIZABLE
            | ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_FULLSCREENABLE);
    add(level > normalLevel || states & KeptAbove, ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_KEEP_ABOVE);
    add(level < normalLevel || states & KeptBelow, ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_KEEP_BELOW);
    add(hints & notInTaskBar || level != normalLevel, ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_SKIPTASKBAR);
    add(hints & notInSwitcher || level != normalLevel, ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_SKIPSWITCHER);
    return all;
}

bool Windows::anyVisible(uint32_t except) const
{
    return !m_desktop && std::ranges::any_of(m_entries, [this, except](const auto &at) {
        const Entry &entry = at.second;
        return (entry.desktops.empty() || std::ranges::find(entry.desktops, m_spaces.current()) != entry.desktops.end())
            && at.first != except && entry.told && !(entry.hints & special) && !(entry.states & (Minimised | Unseen));
    });
}

bool Windows::Entry::shown() const
{
    return told && !(hints & (docked | unmanagedTrait << traitShift));
}

Windows::Windows(wl_display *display, kdp::Display &engine, Programs &programs, Spaces &spaces, BlurManager &blur, ContrastManager &contrast)
    : m_engine(engine)
    , m_programs(programs)
    , m_spaces(spaces)
    , m_wayland(display)
    , m_blur(blur)
    , m_contrast(contrast)
    , m_parcels(wl_display_get_event_loop(display))
    , m_desk(engine.allocate_id(kdp::ObjectType::desk))
{
    kdp::connection::get_desk(engine.channel(), Client::home, m_desk);
    engine.listen(m_desk, static_cast<kdp::DeskEvents *>(this));
    spaces.attach(engine, m_desk);
    wl_global_create(display, &org_kde_plasma_window_management_interface, 18, this, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        wl_resource *manager = makePlain(client, org_kde_plasma_window_management_interface, &managerCalls, static_cast<int>(version), id, data, [](wl_resource *gone) {
            from<Windows>(gone)->leave(gone);
        });
        if (manager) {
            static_cast<Windows *>(data)->introduce(manager);
        }
    });
    m_launches.announce(display);
}

Windows::~Windows()
{
    m_engine.destroy(m_desk);
}

std::string Windows::label(uint32_t window)
{
    char text[40];
    std::snprintf(text, sizeof(text), "{6b647000-0000-4000-9000-%012x}", window);
    return text;
}

uint32_t Windows::find(std::string_view wanted) const
{
    const auto at = std::ranges::find_if(m_entries, [&](const auto &entry) {
        return label(entry.first) == wanted;
    });
    return at == m_entries.end() ? 0 : at->first;
}

std::string Windows::application(uint32_t window) const
{
    const auto at = m_entries.find(window);
    return at == m_entries.end() ? std::string{} : at->second.app;
}

void Windows::introduce(wl_resource *manager)
{
    m_managers.push_back(manager);
    org_kde_plasma_window_management_send_show_desktop_changed(manager, m_desktop ? 1 : 0);
    for (const auto &[window, entry] : m_entries) {
        if (!entry.shown()) {
            continue;
        }
        if (since(manager) >= ORG_KDE_PLASMA_WINDOW_MANAGEMENT_WINDOW_WITH_UUID_SINCE_VERSION) {
            org_kde_plasma_window_management_send_window_with_uuid(manager, window, label(window).c_str());
        } else {
            org_kde_plasma_window_management_send_window(manager, window);
        }
    }
    sendStack(manager);
}

void Windows::leave(wl_resource *manager)
{
    std::erase(m_managers, manager);
}

void Windows::showDesktop(bool on)
{
    kdp::desk::show_desktop(m_engine.channel(), m_desk, on ? 1 : 0);
}

void Windows::giveWindow(wl_resource *manager, uint32_t id, uint32_t window)
{
    wl_client *client = wl_resource_get_client(manager);
    wl_resource *resource = wl_resource_create(client, &org_kde_plasma_window_interface, since(manager), id);
    if (!resource) {
        wl_client_post_no_memory(client);
        return;
    }
    const auto at = m_entries.find(window);
    if (at == m_entries.end() || !at->second.shown()) {
        wl_resource_set_implementation(resource, &rowCalls, nullptr, nullptr);
        org_kde_plasma_window_send_unmapped(resource);
        return;
    }
    wl_resource_set_implementation(resource, &rowCalls, new Row(resource, *this, window), discard<Row>);
    Entry &entry = at->second;
    entry.rows.push_back(resource);

    org_kde_plasma_window_send_title_changed(resource, entry.shownTitle().c_str());
    org_kde_plasma_window_send_app_id_changed(resource, entry.app.c_str());
    org_kde_plasma_window_send_pid_changed(resource, entry.process);
    if (since(resource) >= ORG_KDE_PLASMA_WINDOW_RESOURCE_NAME_CHANGED_SINCE_VERSION) {
        org_kde_plasma_window_send_resource_name_changed(resource, entry.program.c_str());
    }
    org_kde_plasma_window_send_state_changed(resource, entry.flags());
    if (!entry.icon.empty()) {
        org_kde_plasma_window_send_themed_icon_name_changed(resource, entry.icon.c_str());
    } else if (entry.pictures && since(resource) >= ORG_KDE_PLASMA_WINDOW_ICON_CHANGED_SINCE_VERSION) {
        org_kde_plasma_window_send_icon_changed(resource);
    }
    if (since(resource) >= ORG_KDE_PLASMA_WINDOW_VIRTUAL_DESKTOP_ENTERED_SINCE_VERSION) {
        for (const auto &desktop : entry.desktops) {
            org_kde_plasma_window_send_virtual_desktop_entered(resource, desktop.c_str());
        }
    } else if (!entry.desktops.empty()) {
        org_kde_plasma_window_send_virtual_desktop_changed(resource, m_spaces.positionOf(entry.desktops.front()));
    }
    if (entry.width && since(resource) >= ORG_KDE_PLASMA_WINDOW_GEOMETRY_SINCE_VERSION) {
        org_kde_plasma_window_send_geometry(resource, entry.x, entry.y, entry.width, entry.height);
    }
    if (entry.width && since(resource) >= ORG_KDE_PLASMA_WINDOW_CLIENT_GEOMETRY_SINCE_VERSION) {
        org_kde_plasma_window_send_client_geometry(resource, entry.x, entry.y, entry.width, entry.height);
    }
    if (since(resource) >= ORG_KDE_PLASMA_WINDOW_INITIAL_STATE_SINCE_VERSION) {
        org_kde_plasma_window_send_initial_state(resource);
    }
    parent(window, entry.parent);
}

void Windows::giveStack(wl_resource *manager, uint32_t id) const
{
    wl_resource *order = makePlain(wl_resource_get_client(manager), org_kde_plasma_stacking_order_interface, nullptr, since(manager), id);
    if (!order) {
        return;
    }
    for (const uint32_t window : m_stack) {
        org_kde_plasma_stacking_order_send_window(order, label(window).c_str());
    }
    org_kde_plasma_stacking_order_send_done(order);
    wl_resource_destroy(order);
}

void Windows::sendStack(wl_resource *manager) const
{
    const int version = since(manager);
    if (version >= ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STACKING_ORDER_CHANGED_2_SINCE_VERSION) {
        org_kde_plasma_window_management_send_stacking_order_changed_2(manager);
        return;
    }
    if (version >= ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STACKING_ORDER_UUID_CHANGED_SINCE_VERSION) {
        std::string all;
        for (const uint32_t window : m_stack) {
            all += (all.empty() ? "" : ";") + label(window);
        }
        org_kde_plasma_window_management_send_stacking_order_uuid_changed(manager, all.c_str());
    }
    if (version >= ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STACKING_ORDER_CHANGED_SINCE_VERSION) {
        wl_array ids;
        wl_array_init(&ids);
        if (void *room = wl_array_add(&ids, m_stack.size() * sizeof(uint32_t)); room && !m_stack.empty()) {
            std::memcpy(room, m_stack.data(), m_stack.size() * sizeof(uint32_t));
        }
        org_kde_plasma_window_management_send_stacking_order_changed(manager, &ids);
        wl_array_release(&ids);
    }
}

void Windows::tell(uint32_t window, Entry &entry)
{
    if (entry.told || !entry.placed || !entry.desktopsKnown) {
        return;
    }
    entry.told = true;
    if (!entry.shown()) {
        return;
    }
    for (wl_resource *manager : m_managers) {
        if (since(manager) >= ORG_KDE_PLASMA_WINDOW_MANAGEMENT_WINDOW_WITH_UUID_SINCE_VERSION) {
            org_kde_plasma_window_management_send_window_with_uuid(manager, window, label(window).c_str());
        } else {
            org_kde_plasma_window_management_send_window(manager, window);
        }
    }
}

template<typename Send>
void Windows::each(uint32_t window, Send send)
{
    const auto at = m_entries.find(window);
    if (at != m_entries.end()) {
        for (wl_resource *row : at->second.rows) {
            send(row, at->second);
        }
    }
}

void Windows::opened(uint32_t window, uint32_t process, uint32_t level, uint32_t hints)
{
    Entry &entry = m_entries[window];
    if (entry.process != process || entry.program.empty()) {
        const std::optional<std::filesystem::path> program = Programs::running(static_cast<pid_t>(process));
        const auto known = m_names.find(window);
        entry.program = known != m_names.end() ? known->second : program ? cleaned(program->filename().string()) : std::string{};
    }
    entry.process = process;
    entry.level = level;
    entry.hints = hints;
    each(window, [](wl_resource *row, const Entry &known) {
        org_kde_plasma_window_send_state_changed(row, known.flags());
    });
}

void Windows::title(uint32_t window, std::string_view title)
{
    Entry &entry = m_entries[window];
    entry.title = title;
    if (entry.taskTitle.empty()) {
        sendTitle(window);
    }
}

void Windows::task_title(uint32_t window, std::string_view title)
{
    m_entries[window].taskTitle = title;
    sendTitle(window);
}

const std::string &Windows::Entry::shownTitle() const
{
    return taskTitle.empty() ? title : taskTitle;
}

void Windows::sendTitle(uint32_t window)
{
    each(window, [](wl_resource *row, const Entry &known) {
        org_kde_plasma_window_send_title_changed(row, known.shownTitle().c_str());
    });
}

void Windows::app(uint32_t window, std::string_view app)
{
    Entry &entry = m_entries[window];
    entry.app = app;
    each(window, [](wl_resource *row, const Entry &known) {
        org_kde_plasma_window_send_app_id_changed(row, known.app.c_str());
    });
    if (!entry.iconKnown && !(entry.hints & classedTrait << traitShift)) {
        nameIcon(window, entry, m_programs.iconOf(entry.app));
    }
}

void Windows::nameIcon(uint32_t window, Entry &entry, std::string_view icon)
{
    if (entry.icon != icon) {
        entry.icon = icon;
        each(window, [](wl_resource *row, const Entry &known) {
            org_kde_plasma_window_send_themed_icon_name_changed(row, known.icon.c_str());
        });
    }
}

void Windows::task_icon(uint32_t window, std::string_view icon)
{
    Entry &entry = m_entries[window];
    entry.iconKnown = true;
    entry.pictures.reset();
    entry.parcel.reset();
    nameIcon(window, entry, icon);
}

void Windows::task_pictures(uint32_t window, kdp::UniqueFd memory, std::span<const std::byte> sizes)
{
    std::optional<std::vector<PictureSize>> known = pictureSizes(sizes);
    if (!known) {
        return;
    }
    Entry &entry = m_entries[window];
    entry.pictures = std::make_shared<Pictures>(std::move(memory), std::move(*known));
    entry.parcel.reset();
    each(window, [](wl_resource *row, const Entry &) {
        if (since(row) >= ORG_KDE_PLASMA_WINDOW_ICON_CHANGED_SINCE_VERSION) {
            org_kde_plasma_window_send_icon_changed(row);
        }
    });
}

void Windows::giveIcon(uint32_t window, kdp::UniqueFd to)
{
    const auto at = m_entries.find(window);
    if (at == m_entries.end()) {
        return;
    }
    Entry &entry = at->second;
    if (!entry.parcel) {
        entry.parcel = std::make_shared<const std::vector<std::byte>>(entry.pictures ? packedIcon(*entry.pictures) : packedIcon({}));
    }
    m_parcels.send(std::move(to), entry.parcel);
}

void Windows::call(uint32_t window, std::string_view instance)
{
    if (instance.empty()) {
        m_names.erase(window);
        return;
    }
    m_names.insert_or_assign(window, std::string(instance));
    if (const auto at = m_entries.find(window); at != m_entries.end() && std::exchange(at->second.program, std::string(instance)) != instance) {
        each(window, [](wl_resource *row, const Entry &known) {
            if (since(row) >= ORG_KDE_PLASMA_WINDOW_RESOURCE_NAME_CHANGED_SINCE_VERSION) {
                org_kde_plasma_window_send_resource_name_changed(row, known.program.c_str());
            }
        });
    }
}

void Windows::parent(uint32_t window, uint32_t parent)
{
    m_entries[window].parent = parent;
    each(window, [&](wl_resource *row, const Entry &) {
        if (since(row) < ORG_KDE_PLASMA_WINDOW_PARENT_WINDOW_SINCE_VERSION) {
            return;
        }
        wl_resource *above = nullptr;
        if (const auto at = m_entries.find(parent); at != m_entries.end()) {
            const auto same = std::ranges::find_if(at->second.rows, [&](wl_resource *other) {
                return wl_resource_get_client(other) == wl_resource_get_client(row);
            });
            above = same == at->second.rows.end() ? nullptr : *same;
        }
        org_kde_plasma_window_send_parent_window(row, above);
    });
}

void Windows::states(uint32_t window, uint32_t states)
{
    Entry &entry = m_entries[window];
    entry.states = states;
    each(window, [](wl_resource *row, const Entry &known) {
        org_kde_plasma_window_send_state_changed(row, known.flags());
    });
    tell(window, entry);
}

void Windows::place(uint32_t window, float x, float y, float width, float height)
{
    Entry &entry = m_entries[window];
    entry.x = whole(x);
    entry.y = whole(y);
    entry.width = static_cast<uint32_t>(std::max(0, whole(width)));
    entry.height = static_cast<uint32_t>(std::max(0, whole(height)));
    each(window, [](wl_resource *row, const Entry &known) {
        if (since(row) >= ORG_KDE_PLASMA_WINDOW_GEOMETRY_SINCE_VERSION) {
            org_kde_plasma_window_send_geometry(row, known.x, known.y, known.width, known.height);
        }
        if (since(row) >= ORG_KDE_PLASMA_WINDOW_CLIENT_GEOMETRY_SINCE_VERSION) {
            org_kde_plasma_window_send_client_geometry(row, known.x, known.y, known.width, known.height);
        }
    });
    entry.placed = true;
    tell(window, entry);
}

void Windows::closed(uint32_t window)
{
    const auto at = m_entries.find(window);
    if (at == m_entries.end()) {
        return;
    }
    for (wl_resource *row : at->second.rows) {
        org_kde_plasma_window_send_unmapped(row);
    }
    m_entries.erase(at);
}

void Windows::stack(std::span<const std::byte> windows)
{
    std::vector<uint32_t> all(windows.size() / sizeof(uint32_t));
    std::ranges::copy(windows.first(all.size() * sizeof(uint32_t)), std::as_writable_bytes(std::span(all)).begin());
    std::erase_if(all, [&](uint32_t window) {
        const auto at = m_entries.find(window);
        return at == m_entries.end() || !at->second.shown();
    });
    if (all == m_stack) {
        return;
    }
    m_stack = std::move(all);
    for (wl_resource *manager : m_managers) {
        sendStack(manager);
    }
}

void Windows::room(uint32_t, float, float, float, float)
{
}

void Windows::outline(uint32_t, float, float, float, float)
{
}

void Windows::blurring(uint32_t kinds)
{
    m_blur.offer(m_wayland, kinds & blurBehind);
    m_contrast.offer(m_wayland, kinds & contrastBehind);
}

void Windows::desktop_info(std::string_view id, std::string_view label)
{
    m_spaces.stage(id, label);
}

void Windows::desktops_done(uint32_t rows, std::string_view current)
{
    m_spaces.commit(rows, current);
}

void Windows::current_desktop(std::string_view current)
{
    m_spaces.activate(current);
}

void Windows::window_desktops(uint32_t window, std::string_view desktops)
{
    auto &entry = m_entries[window];
    std::vector<std::string> next;
    while (!desktops.empty()) {
        const auto separator = desktops.find('\n');
        next.emplace_back(desktops.substr(0, separator));
        if (separator == std::string_view::npos) {
            break;
        }
        desktops.remove_prefix(separator + 1);
    }
    auto previous = std::exchange(entry.desktops, std::move(next));
    entry.desktopsKnown = true;
    each(window, [&](wl_resource *row, const Entry &known) {
        if (since(row) >= ORG_KDE_PLASMA_WINDOW_VIRTUAL_DESKTOP_ENTERED_SINCE_VERSION) {
            for (const auto &id : known.desktops) {
                if (std::ranges::find(previous, id) == previous.end()) {
                    org_kde_plasma_window_send_virtual_desktop_entered(row, id.c_str());
                }
            }
            for (const auto &id : previous) {
                if (std::ranges::find(known.desktops, id) == known.desktops.end()) {
                    org_kde_plasma_window_send_virtual_desktop_left(row, id.c_str());
                }
            }
        } else if (!known.desktops.empty()) {
            org_kde_plasma_window_send_virtual_desktop_changed(row, m_spaces.positionOf(known.desktops.front()));
        }
        if (previous.empty() != known.desktops.empty()) {
            org_kde_plasma_window_send_state_changed(row, known.flags());
        }
    });
    tell(window, entry);
}

void Windows::launching(std::string_view app)
{
    if (const std::string wanted(app); m_programs.announcesLaunch(wanted)) {
        m_launches.show(wanted);
    } else {
        m_launches.finish();
    }
}

void Windows::desktop_shown(uint32_t on)
{
    m_desktop = on != 0;
    for (wl_resource *manager : m_managers) {
        org_kde_plasma_window_management_send_show_desktop_changed(manager, on);
    }
}
}
