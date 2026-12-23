// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "input_method.h"
#include "bridge.h"
#include "seat.h"
#include "surface.h"

#include <input-method-unstable-v1-server.h>
#include <text-input-unstable-v1-server.h>
#include <text-input-unstable-v2-server.h>
#include <text-input-unstable-v3-server.h>

#include <linux/input-event-codes.h>
#include <signal.h>
#include <sys/wait.h>

#include <algorithm>
#include <array>

namespace bridge
{
namespace
{
constexpr size_t mostText = 4000;
constexpr size_t mostInputs = 32;

bool boundary(std::string_view text, uint32_t offset)
{
    return offset <= text.size() && (offset == text.size() || (static_cast<unsigned char>(text[offset]) & 0xc0) != 0x80);
}

bool textValid(std::string_view text)
{
    if (text.size() > mostText) {
        return false;
    }
    size_t pos = 0;
    while (pos < text.size()) {
        const auto byte = static_cast<unsigned char>(text[pos++]);
        if (byte < 0x80) {
            continue;
        }
        const size_t count = byte >= 0xc2 && byte <= 0xdf ? 1 : byte >= 0xe0 && byte <= 0xef ? 2 : byte >= 0xf0 && byte <= 0xf4 ? 3 : 0;
        if (!count || count > text.size() - pos) {
            return false;
        }
        const auto first = static_cast<unsigned char>(text[pos]);
        if ((byte == 0xe0 && first < 0xa0) || (byte == 0xed && first >= 0xa0) ||
            (byte == 0xf0 && first < 0x90) || (byte == 0xf4 && first >= 0x90)) {
            return false;
        }
        for (size_t i = 0; i < count; ++i) {
            if ((static_cast<unsigned char>(text[pos++]) & 0xc0) != 0x80) {
                return false;
            }
        }
    }
    return true;
}

bool newer(uint32_t serial, uint32_t reference)
{
    return !reference || static_cast<int32_t>(serial - reference) > 0;
}
}

class TextInput
{
public:
    TextInput(wl_resource *target, InputMethod &owner, unsigned protocol)
        : resource(target), method(owner), version(protocol)
    {
    }
    ~TextInput()
    {
        cancelDone();
        method.removeText(*this);
    }

    void cancelDone()
    {
        if (done) {
            wl_event_source_remove(std::exchange(done, nullptr));
        }
    }

    void queueDone()
    {
        if (!done) {
            done = wl_event_loop_add_idle(method.m_bridge.loop(), [](void *data) {
                auto &text = *static_cast<TextInput *>(data);
                text.done = nullptr;
                if (text.method.m_active == &text && text.enabled()) {
                    zwp_text_input_v3_send_done(text.resource, text.applicationSerial);
                }
            }, this);
        }
    }

    bool owns(const Link<Surface> &surface) const
    {
        return surface && wl_resource_get_client(resource) == surface->client().wayland();
    }

    bool enabled() const
    {
        return wants && enabledSurface && method.m_target && enabledSurface->resource() == method.m_target->resource();
    }

    void focus(uint32_t serial, Link<Surface> target)
    {
        if (entered && version == 3) {
            zwp_text_input_v3_send_leave(resource, entered->resource());
        } else if (entered && version == 2) {
            zwp_text_input_v2_send_leave(resource, serial, entered->resource());
        } else if (entered) {
            zwp_text_input_v1_send_leave(resource);
        }
        cancelDone();
        entered = target;
        focusSerial = serial;
        if (version == 3) {
            pending = {};
            state = {};
            dirtyEnable = false;
            wants = false;
            enabledSurface = {};
        }
        if (entered && version == 3) {
            zwp_text_input_v3_send_enter(resource, entered->resource());
        } else if (entered && version == 2) {
            zwp_text_input_v2_send_enter(resource, serial, entered->resource());
        } else if (entered) {
            zwp_text_input_v1_send_enter(resource, entered->resource());
        }
    }

    void enable(wl_resource *surface)
    {
        enabledSurface = from<Surface>(surface)->link();
        wants = true;
        method.update();
    }
    void disable(wl_resource *surface)
    {
        if (!surface || (enabledSurface && enabledSurface->resource() == surface)) {
            wants = false;
            enabledSurface = {};
            method.update();
        }
    }
    void activate(wl_resource *, wl_resource *surface)
    {
        enable(surface);
        if (enabled() && !entered) {
            focus(method.m_focusSerial, enabledSurface);
        }
    }
    void deactivate(wl_resource *) { disable(nullptr); if (entered) focus(method.m_focusSerial, {}); }
    void enableLater()
    {
        if (entered) {
            pending = {};
            nextEnable = true;
            dirtyEnable = true;
        }
    }
    void disableLater()
    {
        nextEnable = false;
        dirtyEnable = true;
    }
    void show()
    {
        panelWanted = enabled();
        if (panelWanted) {
            method.showPanel(true);
        }
    }
    void hide()
    {
        panelWanted = false;
        if (enabled()) {
            method.showPanel(false);
        }
    }
    void reset() { if (method.m_active == this && method.m_context) zwp_input_method_context_v1_send_reset(method.m_context); }

    void surrounding(const char *text, int32_t cursor, int32_t anchor)
    {
        if (cursor >= 0 && anchor >= 0 && textValid(text) && boundary(text, cursor) && boundary(text, anchor)) {
            pending.text = text;
            pending.cursor = cursor;
            pending.anchor = anchor;
        }
    }
    void surroundingV1(const char *text, uint32_t cursor, uint32_t anchor)
    {
        if (cursor <= mostText && anchor <= mostText) {
            surrounding(text, static_cast<int32_t>(cursor), static_cast<int32_t>(anchor));
        }
    }
    void contentType(uint32_t hint, uint32_t purpose)
    {
        if (!(hint & ~1023u) && purpose <= 13) {
            pending.hint = hint;
            pending.purpose = purpose;
        }
    }
    void rectangle(int32_t x, int32_t y, int32_t width, int32_t height)
    {
        if (width >= 0 && height >= 0 && width <= 32768 && height <= 32768 && x >= -32768 && x <= 32768 && y >= -32768 && y <= 32768) {
            pending.rectangle = {x, y, width, height};
        }
    }
    void language(const char *language)
    {
        if (std::string_view(language).size() <= 128 && textValid(language)) {
            pending.language = language;
        }
    }
    void stateV1(uint32_t serial)
    {
        applicationSerial = serial;
        apply();
    }
    void stateV2(uint32_t serial, uint32_t reason)
    {
        if (serial != focusSerial || reason > 3) {
            return;
        }
        if (reason != 0) {
            reset();
        }
        apply();
    }
    void changeCause(uint32_t cause)
    {
        if (cause <= 1) {
            pending.cause = cause;
        }
    }
    void commit()
    {
        ++applicationSerial;
        if (!entered) {
            pending = {};
            dirtyEnable = false;
            return;
        }
        if (dirtyEnable) {
            wants = nextEnable;
            enabledSurface = wants ? entered : Link<Surface>{};
            dirtyEnable = false;
        }
        apply();
        pending.cause = 0;
    }
    void apply()
    {
        state = pending;
        if (method.m_active == this) {
            if (version == 3 && state.cause == 1) {
                reset();
            }
            method.refreshState();
        } else {
            method.update();
        }
    }
    void action(uint32_t button, uint32_t index)
    {
        if (method.m_active == this && method.m_context && button <= KEY_MAX && index <= mostText) {
            zwp_input_method_context_v1_send_invoke_action(method.m_context, button, index);
        }
    }

    struct State {
        std::string text;
        std::string language;
        uint32_t cursor = 0;
        uint32_t anchor = 0;
        uint32_t hint = 0;
        uint32_t purpose = 0;
        uint32_t cause = 0;
        std::array<int32_t, 4> rectangle{};
    } state, pending;

    wl_resource *resource;
    InputMethod &method;
    unsigned version;
    Link<Surface> enabledSurface;
    Link<Surface> entered;
    uint32_t applicationSerial = 0;
    uint32_t focusSerial = 0;
    bool wants = false;
    bool dirtyEnable = false;
    bool nextEnable = false;
    bool panelWanted = false;
    wl_event_source *done = nullptr;
};

InputMethod::InputMethod(Bridge &bridge)
    : m_bridge(bridge)
{
    m_watcher.owner = this;
}

InputMethod::~InputMethod()
{
    if (m_timer) {
        wl_event_source_remove(m_timer);
    }
    if (m_child > 0) {
        kill(m_child, SIGKILL);
        while (waitpid(m_child, nullptr, 0) < 0 && errno == EINTR) {
        }
    }
}

void InputMethod::announce(bool launch)
{
    static const struct zwp_text_input_manager_v1_interface one{
        .create_text_input = [](wl_client *client, wl_resource *manager, uint32_t id) { from<InputMethod>(manager)->addText(client, manager, id, 1); },
    };
    static const struct zwp_text_input_manager_v2_interface two{
        .destroy = letGo,
        .get_text_input = [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *) { from<InputMethod>(manager)->addText(client, manager, id, 2); },
    };
    static const struct zwp_text_input_manager_v3_interface three{
        .destroy = letGo,
        .get_text_input = [](wl_client *client, wl_resource *manager, uint32_t id, wl_resource *) { from<InputMethod>(manager)->addText(client, manager, id, 3); },
    };
    wl_display *display = m_bridge.wayland();
    wl_global_create(display, &zwp_text_input_manager_v1_interface, 1, this, [](wl_client *client, void *data, uint32_t, uint32_t id) {
        makePlain(client, zwp_text_input_manager_v1_interface, &one, 1, id, data);
    });
    wl_global_create(display, &zwp_text_input_manager_v2_interface, 1, this, [](wl_client *client, void *data, uint32_t, uint32_t id) {
        makePlain(client, zwp_text_input_manager_v2_interface, &two, 1, id, data);
    });
    wl_global_create(display, &zwp_text_input_manager_v3_interface, 1, this, [](wl_client *client, void *data, uint32_t, uint32_t id) {
        makePlain(client, zwp_text_input_manager_v3_interface, &three, 1, id, data);
    });
    wl_global_create(display, &zwp_input_method_v1_interface, 1, this, [](wl_client *client, void *data, uint32_t, uint32_t id) {
        static_cast<InputMethod *>(data)->bind(client, id);
    });
    announceInputPanel(m_bridge);
    if (!launch) {
        return;
    }
    m_timer = wl_event_loop_add_timer(m_bridge.loop(), [](void *data) {
        auto &method = *static_cast<InputMethod *>(data);
        method.programTick();
        wl_event_source_timer_update(method.m_timer, 250);
        return 0;
    }, this);
    if (m_timer) {
        wl_event_source_timer_update(m_timer, 1);
    }
}

bool InputMethod::allows(const wl_client *client) const
{
    return client == m_peer;
}

void InputMethod::addText(wl_client *client, wl_resource *manager, uint32_t id, unsigned version)
{
    if (std::ranges::count_if(m_inputs, [client](const TextInput *text) { return wl_resource_get_client(text->resource) == client; }) >= static_cast<std::ptrdiff_t>(mostInputs)) {
        wl_resource_post_no_memory(manager);
        return;
    }
    static const struct zwp_text_input_v1_interface one{
        .activate = on<&TextInput::activate>,
        .deactivate = on<&TextInput::deactivate>,
        .show_input_panel = on<&TextInput::show>,
        .hide_input_panel = on<&TextInput::hide>,
        .reset = on<&TextInput::reset>,
        .set_surrounding_text = on<&TextInput::surroundingV1>,
        .set_content_type = on<&TextInput::contentType>,
        .set_cursor_rectangle = on<&TextInput::rectangle>,
        .set_preferred_language = on<&TextInput::language>,
        .commit_state = on<&TextInput::stateV1>,
        .invoke_action = on<&TextInput::action>,
    };
    static const struct zwp_text_input_v2_interface two{
        .destroy = letGo,
        .enable = on<&TextInput::enable>,
        .disable = on<&TextInput::disable>,
        .show_input_panel = on<&TextInput::show>,
        .hide_input_panel = on<&TextInput::hide>,
        .set_surrounding_text = on<&TextInput::surrounding>,
        .set_content_type = on<&TextInput::contentType>,
        .set_cursor_rectangle = on<&TextInput::rectangle>,
        .set_preferred_language = on<&TextInput::language>,
        .update_state = on<&TextInput::stateV2>,
    };
    static const struct zwp_text_input_v3_interface three{
        .destroy = letGo,
        .enable = on<&TextInput::enableLater>,
        .disable = on<&TextInput::disableLater>,
        .set_surrounding_text = on<&TextInput::surrounding>,
        .set_text_change_cause = on<&TextInput::changeCause>,
        .set_content_type = on<&TextInput::contentType>,
        .set_cursor_rectangle = on<&TextInput::rectangle>,
        .commit = on<&TextInput::commit>,
    };
    TextInput *text = version == 1 ? make<TextInput>(client, zwp_text_input_v1_interface, &one, 1, id, *this, version)
        : version == 2 ? make<TextInput>(client, zwp_text_input_v2_interface, &two, 1, id, *this, version)
        : make<TextInput>(client, zwp_text_input_v3_interface, &three, 1, id, *this, version);
    if (text) {
        m_inputs.push_back(text);
        if (version != 1 && text->owns(m_target)) {
            text->focus(m_focusSerial, m_target);
        }
    }
}

void InputMethod::removeText(TextInput &text)
{
    m_inputs.remove(&text);
    if (m_active == &text) {
        deactivate();
        update();
    }
}

void InputMethod::bind(wl_client *client, uint32_t id)
{
    if (!allows(client) || m_method) {
        wl_client_post_implementation_error(client, "input method unavailable");
        return;
    }
    m_method = makePlain(client, zwp_input_method_v1_interface, nullptr, 1, id, this, [](wl_resource *resource) {
        auto &method = *from<InputMethod>(resource);
        method.m_method = nullptr;
        method.deactivate();
    });
    update();
}

void InputMethod::enter(Seat &seat, uint32_t serial, Link<Surface> target, bool protectedKeyboard)
{
    if (!newer(serial, m_focusSerial)) {
        return;
    }
    deactivate();
    m_focusSerial = serial;
    m_seat = &seat;
    m_target = target;
    m_protected = protectedKeyboard;
    for (auto *text : m_inputs) {
        const bool accepts = text->owns(target) && (text->version != 1 || text->enabled());
        if (text->entered || accepts) {
            text->focus(serial, accepts ? target : Link<Surface>{});
        }
    }
    update();
}

void InputMethod::leave(Seat &seat, uint32_t serial)
{
    if (m_seat == &seat && newer(serial, m_focusSerial)) {
        enter(seat, serial, {}, false);
        m_seat = nullptr;
    }
}

void InputMethod::clientGone(Client &client)
{
    if (m_seat == &client.seat()) {
        deactivate();
        m_seat = nullptr;
        m_target = {};
    }
}

void InputMethod::deactivate()
{
    resetKeyboard();
    if (m_context && m_method && m_peer) {
        zwp_input_method_v1_send_deactivate(m_method, m_context);
    }
    m_context = nullptr;
    m_active = nullptr;
    m_show = false;
    m_preeditCursor = -1;
    syncPanels();
    report();
}

void InputMethod::contextGone(wl_resource *resource)
{
    --m_contexts;
    if (resource == m_context) {
        m_context = nullptr;
        deactivate();
    }
}

bool InputMethod::current(wl_resource *resource) const
{
    return resource == m_context && m_active && m_target && m_seat && !m_protected && m_peer;
}

void InputMethod::update()
{
    TextInput *chosen = nullptr;
    if (!m_protected && m_method && m_target) {
        for (TextInput *text : m_inputs) {
            if (text->enabled() && (!chosen || text->version >= chosen->version)) {
                chosen = text;
            }
        }
    }
    if (chosen == m_active) {
        return;
    }
    deactivate();
    if (!chosen || !m_peer) {
        return;
    }
    if (m_contexts >= mostInputs) {
        wl_resource_post_no_memory(m_method);
        return;
    }

    struct Context {
        static InputMethod *valid(wl_resource *resource)
        {
            auto *method = from<InputMethod>(resource);
            return method->current(resource) ? method : nullptr;
        }
    };
    static const struct zwp_input_method_context_v1_interface calls{
        .destroy = letGo,
        .commit_string = [](wl_client *, wl_resource *resource, uint32_t serial, const char *text) {
            if (auto *method = Context::valid(resource)) method->inputString(serial, text);
        },
        .preedit_string = [](wl_client *, wl_resource *resource, uint32_t serial, const char *text, const char *fallback) {
            if (auto *method = Context::valid(resource)) method->preedit(serial, text, fallback);
        },
        .preedit_styling = [](wl_client *, wl_resource *resource, uint32_t index, uint32_t length, uint32_t style) {
            if (auto *method = Context::valid(resource); method && index <= mostText && length <= mostText - index && style <= 7) {
                const auto &target = *method->m_active;
                if (target.version == 1) zwp_text_input_v1_send_preedit_styling(target.resource, index, length, style);
                if (target.version == 2) zwp_text_input_v2_send_preedit_styling(target.resource, index, length, style);
            }
        },
        .preedit_cursor = [](wl_client *, wl_resource *resource, int32_t index) {
            if (auto *method = Context::valid(resource); method && index >= -1 && index <= static_cast<int32_t>(mostText)) method->m_preeditCursor = index;
        },
        .delete_surrounding_text = [](wl_client *, wl_resource *resource, int32_t start, uint32_t length) {
            if (auto *method = Context::valid(resource)) method->eraseText(start, length);
        },
        .cursor_position = [](wl_client *, wl_resource *resource, int32_t index, int32_t anchor) {
            if (auto *method = Context::valid(resource); method && std::abs(int64_t{index}) <= static_cast<int64_t>(mostText) && std::abs(int64_t{anchor}) <= static_cast<int64_t>(mostText)) {
                const auto &target = *method->m_active;
                if (target.version == 1) zwp_text_input_v1_send_cursor_position(target.resource, index, anchor);
                if (target.version == 2) zwp_text_input_v2_send_cursor_position(target.resource, index, anchor);
            }
        },
        .modifiers_map = [](wl_client *, wl_resource *resource, wl_array *map) {
            if (auto *method = Context::valid(resource); method && map->size <= 1024) {
                const auto &target = *method->m_active;
                if (target.version == 1) zwp_text_input_v1_send_modifiers_map(target.resource, map);
                if (target.version == 2) zwp_text_input_v2_send_modifiers_map(target.resource, map);
            }
        },
        .keysym = [](wl_client *, wl_resource *resource, uint32_t serial, uint32_t time, uint32_t sym, uint32_t state, uint32_t mods) {
            if (auto *method = Context::valid(resource); method && serial == method->m_stateSerial && state <= 1 && sym <= 0x1fffffff) {
                const auto &target = *method->m_active;
                if (target.version == 1) zwp_text_input_v1_send_keysym(target.resource, target.applicationSerial, time, sym, state, mods);
                if (target.version == 2) zwp_text_input_v2_send_keysym(target.resource, time, sym, state, mods);
            }
        },
        .grab_keyboard = [](wl_client *client, wl_resource *resource, uint32_t id) { from<InputMethod>(resource)->grab(client, resource, id); },
        .key = [](wl_client *, wl_resource *resource, uint32_t serial, uint32_t time, uint32_t code, uint32_t pressed) {
            if (auto *method = Context::valid(resource)) method->sendKey(serial, time, code, pressed);
        },
        .modifiers = [](wl_client *, wl_resource *resource, uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group) {
            if (auto *method = Context::valid(resource)) method->sendModifiers(serial, depressed, latched, locked, group);
        },
        .language = [](wl_client *, wl_resource *resource, uint32_t serial, const char *language) {
            if (auto *method = Context::valid(resource); method && serial == method->m_stateSerial && std::string_view(language).size() <= 128 && textValid(language)) {
                const auto &target = *method->m_active;
                if (target.version == 1) zwp_text_input_v1_send_language(target.resource, target.applicationSerial, language);
                if (target.version == 2) zwp_text_input_v2_send_language(target.resource, language);
            }
        },
        .text_direction = [](wl_client *, wl_resource *resource, uint32_t serial, uint32_t direction) {
            if (auto *method = Context::valid(resource); method && serial == method->m_stateSerial && direction <= 2) {
                const auto &target = *method->m_active;
                if (target.version == 1) zwp_text_input_v1_send_text_direction(target.resource, target.applicationSerial, direction);
                if (target.version == 2) zwp_text_input_v2_send_text_direction(target.resource, direction);
            }
        },
    };

    m_context = makePlain(m_peer, zwp_input_method_context_v1_interface, &calls, 1, 0, this, [](wl_resource *resource) {
        from<InputMethod>(resource)->contextGone(resource);
    });
    if (m_context) {
        ++m_contexts;
        m_active = chosen;
        zwp_input_method_v1_send_activate(m_method, m_context);
        refreshState();
        showPanel(chosen->version == 3 || chosen->panelWanted);
    }
}

void InputMethod::refreshState()
{
    if (!m_context || !m_active) {
        return;
    }
    const auto &state = m_active->state;
    zwp_input_method_context_v1_send_surrounding_text(m_context, state.text.c_str(), state.cursor, state.anchor);
    zwp_input_method_context_v1_send_content_type(m_context, state.hint, state.purpose);
    if (!state.language.empty()) {
        zwp_input_method_context_v1_send_preferred_language(m_context, state.language.c_str());
    }
    m_stateSerial = wl_display_next_serial(m_bridge.wayland());
    zwp_input_method_context_v1_send_commit_state(m_context, m_stateSerial);
    syncPanels();
}

std::optional<std::pair<float, float>> InputMethod::caretPosition() const
{
    if (m_active && m_target && m_target->role()) {
        if (auto position = m_target->role()->screenPosition()) {
            const auto &rect = m_active->state.rectangle;
            return std::pair{position->first + rect[0], position->second + rect[1] + rect[3]};
        }
    }
    return std::nullopt;
}

void InputMethod::positionChanged(Surface &surface)
{
    if (m_show && m_target.get() == &surface) {
        syncPanels();
    }
}

void InputMethod::inputString(uint32_t serial, const char *value)
{
    if (serial != m_stateSerial || !textValid(value)) {
        return;
    }
    auto &target = *m_active;
    if (target.version == 1) {
        zwp_text_input_v1_send_commit_string(target.resource, target.applicationSerial, value);
    } else if (target.version == 2) {
        zwp_text_input_v2_send_commit_string(target.resource, value);
    } else {
        zwp_text_input_v3_send_commit_string(target.resource, value);
        target.queueDone();
    }
}

void InputMethod::preedit(uint32_t serial, const char *value, const char *fallback)
{
    if (serial != m_stateSerial || !textValid(value) || !textValid(fallback)) {
        return;
    }
    auto &target = *m_active;
    int32_t cursor = std::exchange(m_preeditCursor, -1);
    if (cursor >= 0 && !boundary(value, cursor)) {
        cursor = -1;
    }
    if (target.version == 1) {
        zwp_text_input_v1_send_preedit_cursor(target.resource, cursor);
        zwp_text_input_v1_send_preedit_string(target.resource, target.applicationSerial, value, fallback);
    } else if (target.version == 2) {
        zwp_text_input_v2_send_preedit_cursor(target.resource, cursor);
        zwp_text_input_v2_send_preedit_string(target.resource, value, fallback);
    } else {
        zwp_text_input_v3_send_preedit_string(target.resource, value, cursor, cursor);
        target.queueDone();
    }
}

void InputMethod::eraseText(int32_t start, uint32_t length)
{
    auto &target = *m_active;
    const int64_t first = int64_t{target.state.cursor} + start;
    const int64_t last = first + length;
    if (first < 0 || last > static_cast<int64_t>(target.state.text.size()) || !boundary(target.state.text, first)
        || !boundary(target.state.text, last)) {
        return;
    }
    if (target.version == 1) {
        zwp_text_input_v1_send_delete_surrounding_text(target.resource, start, length);
    } else if (start <= 0 && last >= target.state.cursor) {
        const uint32_t before = target.state.cursor - first;
        const uint32_t after = last - target.state.cursor;
        if (target.version == 2) {
            zwp_text_input_v2_send_delete_surrounding_text(target.resource, before, after);
        } else {
            zwp_text_input_v3_send_delete_surrounding_text(target.resource, before, after);
            target.queueDone();
        }
    }
}

void InputMethod::grab(wl_client *client, wl_resource *resource, uint32_t id)
{
    if (!current(resource) || m_keyboard) {
        wl_resource_post_error(resource, WL_DISPLAY_ERROR_INVALID_METHOD, "keyboard grab unavailable");
        return;
    }
    m_keyboard = makePlain(client, wl_keyboard_interface, nullptr, 1, id, this, [](wl_resource *keyboard) {
        auto &method = *from<InputMethod>(keyboard);
        if (method.m_keyboard == keyboard) {
            method.m_keyboard = nullptr;
            method.resetKeyboard();
        }
    });
    if (m_keyboard) {
        if (m_seat->m_focus) {
            m_alreadyDown.insert(m_seat->m_focus->keys.begin(), m_seat->m_focus->keys.end());
        }
        keymap(*m_seat);
        const auto &mods = m_seat->m_modifiers;
        modifiers(*m_seat, mods.serial, mods.depressed, mods.latched, mods.locked, mods.group);
    }
}

void InputMethod::resetKeyboard()
{
    auto *keyboard = std::exchange(m_keyboard, nullptr);
    if (keyboard) {
        wl_resource_destroy(keyboard);
    }
    if ((keyboard || !m_keySerials.empty()) && m_seat && !m_protected && m_target) {
        const uint32_t serial = wl_display_next_serial(m_bridge.wayland());
        m_seat->m_skipReleases.insert(m_grabbedDown.begin(), m_grabbedDown.end());
        for (uint32_t key : m_keysSent) {
            m_seat->sendKey(serial, 0, key, 0);
        }
        const auto &mods = m_seat->m_modifiers;
        m_seat->sendModifiers(serial, mods.depressed, mods.latched, mods.locked, mods.group);
    }
    m_keysSent.clear();
    m_alreadyDown.clear();
    m_grabbedDown.clear();
    m_keySerials.clear();
}

void InputMethod::keymap(Seat &seat)
{
    if (m_seat == &seat && m_keyboard && m_context && !m_protected) {
        seat.sendKeymap(m_keyboard);
    }
}

bool InputMethod::key(Seat &seat, uint32_t serial, uint32_t time, uint32_t code, uint32_t state)
{
    if (m_seat != &seat || !m_keyboard || !m_context || !current(m_context)) {
        return false;
    }
    if (state) {
        m_grabbedDown.insert(code);
    } else {
        m_grabbedDown.erase(code);
        if (m_alreadyDown.erase(code)) {
            return false;
        }
    }
    wl_keyboard_send_key(m_keyboard, serial, time, code, state);
    m_keySerials.push_back(serial);
    if (m_keySerials.size() > 256) {
        m_keySerials.pop_front();
    }
    return true;
}

bool InputMethod::modifiers(Seat &seat, uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group)
{
    if (m_seat != &seat || !m_keyboard || !m_context || !current(m_context)) {
        return false;
    }
    wl_keyboard_send_modifiers(m_keyboard, serial, depressed, latched, locked, group);
    return true;
}

void InputMethod::sendKey(uint32_t serial, uint32_t time, uint32_t code, uint32_t state)
{
    if (!m_keyboard || code == KEY_RESERVED || code > KEY_MAX || state > 1 || std::ranges::find(m_keySerials, serial) == m_keySerials.end()) {
        return;
    }
    if (state) {
        m_keysSent.insert(code);
    } else {
        m_keysSent.erase(code);
    }
    m_seat->sendKey(serial, time, code, state);
}

void InputMethod::sendModifiers(uint32_t serial, uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group)
{
    if (m_keyboard && group < 32 && serial && (serial == m_seat->m_modifiers.serial || std::ranges::find(m_keySerials, serial) != m_keySerials.end())) {
        m_seat->sendModifiers(serial, depressed, latched, locked, group);
    }
}

void InputMethod::report()
{
    if (m_protected) {
        if (std::exchange(m_reported, 0u) != 0u) {
            m_bridge.reportInputMethod(0);
        }
        return;
    }
    const bool supported = m_target && std::ranges::any_of(m_inputs, [this](const TextInput *text) { return text->owns(m_target); });
    const uint32_t state = (m_method ? 1 : 0) | (m_active ? 2 : 0) | (panelVisible() ? 4 : 0) | (supported ? 8 : 0);
    if (std::exchange(m_reported, state) != state) {
        m_bridge.reportInputMethod(state);
    }
}

void InputMethod::showPanel(bool shown)
{
    m_show = shown && m_active && !m_protected;
    syncPanels();
    report();
    if (m_active && m_active->version == 1) {
        zwp_text_input_v1_send_input_panel_state(m_active->resource, m_show);
    } else if (m_active && m_active->version == 2) {
        zwp_text_input_v2_send_input_panel_state(m_active->resource, m_show, 0, 0, 0, 0);
    }
}
}
