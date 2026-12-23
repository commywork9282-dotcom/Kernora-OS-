// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "input_helpers.h"

#include "keyboard.h"
#include "loop.h"
#include "settings.h"

#include <charconv>
#include <cstring>
#include <filesystem>
#include <linux/input-event-codes.h>
#include <sys/epoll.h>
#include <sys/inotify.h>
#include <unistd.h>
#include <utility>

namespace kengine
{
namespace
{
constexpr std::array modifierCodes{KEY_LEFTSHIFT, KEY_LEFTCTRL, KEY_LEFTALT, KEY_LEFTMETA};
constexpr uint32_t qtModifierMask = 0x1e000000;
constexpr std::string_view mouseGroup = "ButtonRebinds][Mouse";
constexpr std::string_view padGroup = "ButtonRebinds][Tablet][";
constexpr std::string_view penGroup = "ButtonRebinds][TabletTool][";

std::optional<uint32_t> number(std::string_view value)
{
    uint32_t result = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    return error == std::errc{} && end == value.end() ? std::optional(result) : std::nullopt;
}

uint32_t mouseCode(std::string_view name)
{
    constexpr std::pair<std::string_view, uint32_t> buttons[] = {
        {"LeftButton", BTN_LEFT}, {"RightButton", BTN_RIGHT}, {"MiddleButton", BTN_MIDDLE}, {"MidButton", BTN_MIDDLE},
        {"BackButton", BTN_SIDE}, {"XButton1", BTN_SIDE}, {"ForwardButton", BTN_EXTRA}, {"XButton2", BTN_EXTRA},
        {"TaskButton", BTN_FORWARD},
    };
    for (const auto &[key, code] : buttons) {
        if (name == key) {
            return code;
        }
    }
    if (name.starts_with("ExtraButton")) {
        const auto extra = number(name.substr(11));
        if (extra && *extra >= 1 && *extra <= 24) {
            if (*extra <= 5) {
                return BTN_SIDE + *extra - 1;
            }
            return BTN_TASK + *extra - 5;
        }
    }
    return 0;
}

std::vector<std::string> files()
{
    auto paths = Settings::places("kaccessrc");
    auto input = Settings::places("kcminputrc");
    paths.insert(paths.end(), input.begin(), input.end());
    return paths;
}
}

InputHelpers::InputHelpers(Loop &loop)
    : m_loop(loop)
{
}

InputHelpers::~InputHelpers()
{
    if (m_watch) {
        m_loop.forget(m_watch.get());
    }
}

void InputHelpers::start(std::function<void()> changed)
{
    m_changed = std::move(changed);
    watch();
    load();
}

void InputHelpers::watch()
{
    if (m_watch) {
        m_loop.forget(m_watch.get());
    }
    m_names.clear();
    m_watch.reset(inotify_init1(IN_CLOEXEC | IN_NONBLOCK));
    if (!m_watch) {
        return;
    }
    for (const auto &file : files()) {
        auto path = std::filesystem::path(file).lexically_normal();
        bool ancestor = false;
        while (path.has_relative_path()) {
            const auto folder = path.parent_path();
            const auto flags = IN_ONLYDIR | IN_CLOSE_WRITE | IN_CREATE | IN_DELETE | IN_MOVED_TO | IN_MOVED_FROM | IN_DELETE_SELF | IN_MOVE_SELF;
            const int id = inotify_add_watch(m_watch.get(), folder.c_str(), flags);
            if (id >= 0) {
                m_names[id][path.filename().string()] |= ancestor;
                break;
            }
            path = folder;
            ancestor = true;
        }
    }
    if (!m_loop.watch(m_watch.get(), EPOLLIN, [this](uint32_t) { ready(); })) {
        m_watch.reset();
    }
}

void InputHelpers::ready()
{
    std::array<char, 8192> buffer;
    const ssize_t length = read(m_watch.get(), buffer.data(), buffer.size());
    bool reload = false;
    bool reopen = false;
    for (ssize_t offset = 0; length - offset >= static_cast<ssize_t>(sizeof(inotify_event));) {
        inotify_event event{};
        std::memcpy(&event, buffer.data() + offset, sizeof(event));
        offset += sizeof(event);
        if (event.len > static_cast<size_t>(length - offset)) {
            break;
        }
        if (event.mask & (IN_IGNORED | IN_Q_OVERFLOW | IN_MOVE_SELF | IN_DELETE_SELF)) {
            reopen = true;
        } else if (event.len) {
            if (const auto dir = m_names.find(event.wd); dir != m_names.end()) {
                const std::string_view entry(buffer.data() + offset, strnlen(buffer.data() + offset, event.len));
                if (const auto file = dir->second.find(entry); file != dir->second.end()) {
                    reopen |= file->second;
                    reload |= !(event.mask & IN_CREATE);
                }
            }
        }
        offset += event.len;
    }
    if (reopen) {
        watch();
    }
    if (reload || reopen) {
        load();
        m_changed();
    }
}

void InputHelpers::load()
{
    const auto accessibility = Settings::read(Settings::places("kaccessrc"));
    m_sticky = accessibility.flag("Keyboard", "StickyKeys", false);
    m_lock = accessibility.flag("Keyboard", "StickyKeysLatch", true);
    m_autoOff = accessibility.flag("Keyboard", "StickyKeysAutoOff", false);
    m_turnedOff = false;
    if (!m_sticky) {
        clearSticky();
    } else if (!m_lock) {
        m_locked = 0;
    }
    const double interval = accessibility.number("Keyboard", "BounceKeysDelay", 500);
    m_delay = accessibility.flag("Keyboard", "BounceKeys", false) && std::isfinite(interval)
        ? static_cast<Nanoseconds>(std::clamp(interval, 0.0, 30000.0) * 1000000) : 0;
    if (!m_delay) {
        m_last.clear();
    }

    m_actions.clear();
    const auto input = Settings::read(Settings::places("kcminputrc"));
    for (const auto &group : input.groups()) {
        const auto source = group == mouseGroup ? Mouse : group.starts_with(padGroup) ? Pad : Pen;
        if (source == Pen && !group.starts_with(penGroup)) {
            continue;
        }
        const std::string name = source == Mouse ? std::string() : group.substr(source == Pad ? padGroup.size() : penGroup.size());
        if (name.size() > 512) {
            continue;
        }
        for (const auto key : input.keys(group)) {
            const auto code = source == Mouse ? std::optional(mouseCode(key)) : number(key);
            if (!code || (source == Pad ? *code >= 256 : *code == 0 || *code > KEY_MAX) || m_actions.size() >= 1024) {
                continue;
            }
            const auto action = input.list(group, key);
            if (action.size() == 1 && action[0] == "Disabled") {
                m_actions.emplace(Trigger{source, name, *code}, Action{Disabled, 0, 0, {}});
            } else if (action.size() == 2 && action[0] == "Key" && action[1].size() <= 128) {
                m_actions.emplace(Trigger{source, name, *code}, Action{Key, 0, 0, action[1]});
            } else if ((action.size() == 2 || action.size() == 3) && action[0] == "MouseButton") {
                const auto button = number(action[1]);
                const auto mods = action.size() == 3 ? number(action[2]) : std::optional(0u);
                if (button && *button >= BTN_MOUSE && *button <= BTN_TASK + 19 && mods && !(*mods & ~qtModifierMask)) {
                    m_actions.emplace(Trigger{source, name, *code}, Action{Pointer, *button, *mods, {}});
                }
            } else if (action.size() == 2 && action[0] == "TabletToolButton") {
                const auto button = number(action[1]);
                if (button && *button >= BTN_STYLUS3 && *button <= KEY_MAX) {
                    m_actions.emplace(Trigger{source, name, *code}, Action{Tool, *button, 0, {}});
                }
            }
        }
    }
}

bool InputHelpers::key(Nanoseconds time, uint32_t code, bool pressed)
{
    if (!pressed) {
        return m_rejected.erase(code) == 0;
    }
    if (!m_delay) {
        return true;
    }
    const auto [at, first] = m_last.try_emplace(code, time);
    const auto elapsed = time - std::exchange(at->second, time);
    if (!first && elapsed >= 0 && elapsed < m_delay) {
        m_rejected.insert(code);
        return false;
    }
    return true;
}

void InputHelpers::sticky(uint32_t modifier, bool pressed)
{
    if (!m_sticky || m_turnedOff) {
        return;
    }
    if (!pressed) {
        m_pressedModifiers &= ~modifier;
    } else if (!modifier) {
        if (m_pressedModifiers && m_autoOff) {
            clearSticky();
            m_turnedOff = true;
        }
        m_latched = 0;
    } else if (!(m_pressedModifiers & modifier)) {
        m_pressedModifiers |= modifier;
        if (m_locked & modifier) {
            m_locked &= ~modifier;
        } else if ((m_latched & modifier) && m_lock) {
            m_latched &= ~modifier;
            m_locked |= modifier;
        } else {
            m_latched |= modifier;
        }
    }
}

void InputHelpers::apply(Modifiers &modifiers) const
{
    modifiers.latched |= m_latched;
    modifiers.locked |= m_locked;
}

void InputHelpers::clearSticky()
{
    m_latched = m_locked = m_pressedModifiers = 0;
}

std::optional<InputHelpers::Binding> InputHelpers::bind(const Keyboard &keyboard, Source source, std::string_view name, uint32_t code) const
{
    const auto at = m_actions.find({source, std::string(name), code});
    if (at == m_actions.end()) {
        return std::nullopt;
    }
    const auto &action = at->second;
    Binding binding{action.target, action.code, {}, m_pen, m_pen.point};
    if (action.target == Key) {
        if (const auto keys = keyboard.chord(action.key)) {
            binding.keys = *keys;
        } else {
            return std::nullopt;
        }
    } else if (action.target == Pointer) {
        for (size_t i = 0; i < modifierCodes.size(); ++i) {
            if (action.modifiers & (1u << (25 + i))) {
                binding.keys[i] = modifierCodes[i];
            }
        }
    } else if (action.target == Tool && !binding.tool.tool) {
        return std::nullopt;
    }
    return binding;
}

std::optional<InputHelpers::Binding> InputHelpers::button(const Keyboard &keyboard, Source source, std::string_view name, const TabletEvent &event)
{
    const Held key{source, event.device, event.tool, event.code};
    if (event.pressed) {
        if (m_held.size() >= 1024 || m_held.contains(key)) {
            return Binding{};
        }
        auto binding = bind(keyboard, source, name, event.code);
        m_held.emplace(key, binding);
        return binding;
    }
    const auto held = m_held.extract(key);
    return held.empty() ? std::nullopt : held.mapped();
}

void InputHelpers::tablet(const TabletEvent &event)
{
    switch (event.phase) {
    case TabletPhase::ProximityIn:
    case TabletPhase::Motion:
    case TabletPhase::Down:
    case TabletPhase::Up:
        m_pen = event;
        break;
    case TabletPhase::ProximityOut:
        if (m_pen.tool == event.tool) {
            m_pen.tool = 0;
        }
        break;
    default:
        break;
    }
}

void InputHelpers::releaseTablet(uint32_t device, uint32_t tool, const std::function<void(const Binding &)> &release)
{
    for (auto at = m_held.begin(); at != m_held.end();) {
        const auto &[source, id, pen, code] = at->first;
        if (source != Mouse && (!device || id == device) && (!tool || tool == pen)) {
            if (at->second) {
                release(*at->second);
            }
            at = m_held.erase(at);
        } else {
            ++at;
        }
    }
}
}
