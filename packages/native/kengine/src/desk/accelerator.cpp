// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "accelerator.h"
#include "desk.h"

#include <KKeyServer>
#include <kglobalacceld.h>
#include <kglobalshortcutinfo.h>

#include <QPluginLoader>
#include <QTimer>

#include <algorithm>
#include <array>
#include <map>
#include <xkbcommon/xkbcommon.h>

Q_IMPORT_PLUGIN(Accelerator)

namespace desk
{
namespace
{
constexpr uint32_t lockAllowed = 1u << 31;
constexpr uint32_t wheelToken = 1u << 31;

uint32_t tapSymbol(int key)
{
    switch (key & ~Qt::KeyboardModifierMask) {
    case Qt::Key_Shift: return XKB_KEY_Shift_L;
    case Qt::Key_Control: return XKB_KEY_Control_L;
    case Qt::Key_Alt: return XKB_KEY_Alt_L;
    case Qt::Key_Super_L: case Qt::Key_Super_R: case Qt::Key_Meta: return XKB_KEY_Super_L;
    default: return 0;
    }
}

uint32_t modifiers(int key)
{
    return (key & Qt::ShiftModifier ? 1 : 0) | (key & Qt::ControlModifier ? 2 : 0)
        | (key & Qt::AltModifier ? 4 : 0) | (key & Qt::MetaModifier ? 8 : 0)
        | (key & Qt::KeypadModifier ? 16 : 0);
}

bool keypadSymbol(uint32_t sym)
{
    return sym >= XKB_KEY_KP_Space && sym <= XKB_KEY_KP_Equal;
}
}

Accelerator::Accelerator()
    : KGlobalAccelInterface(nullptr)
{
}

Accelerator *Accelerator::find()
{
    for (QObject *plugin : QPluginLoader::staticInstances()) {
        if (auto *accel = qobject_cast<Accelerator *>(plugin)) {
            return accel;
        }
    }
    return nullptr;
}

void Accelerator::attach(Desk &desk, KGlobalAccelD &registry)
{
    m_registry = &registry;
    m_desk = &desk;
    connect(&desk, &Desk::shortcutEvent, this, &Accelerator::input);
    connect(&desk, &QObject::destroyed, this, [this] { m_desk = nullptr; });
}

bool Accelerator::allowedWhileLocked(int key) const
{
    if (!m_registry) {
        return false;
    }
    const auto shortcuts = m_registry->globalShortcutsByKey(QKeySequence(key), KGlobalAccel::Equal);
    return !shortcuts.empty() && std::ranges::all_of(shortcuts, [](const KGlobalShortcutInfo &info) {
        const QString component = info.componentUniqueName();
        const QString action = info.uniqueName();
        if (component == QStringLiteral("kmix")) {
            return action == QStringLiteral("mute") || action == QStringLiteral("decrease_volume") || action == QStringLiteral("increase_volume");
        }
        if (component == QStringLiteral("mediacontrol")) {
            return action == QStringLiteral("stopmedia") || action == QStringLiteral("nextmedia")
                || action == QStringLiteral("previousmedia") || action == QStringLiteral("playpausemedia");
        }
        if (component == QStringLiteral("org_kde_powerdevil")) {
            return action == QStringLiteral("Increase Screen Brightness") || action == QStringLiteral("Decrease Screen Brightness")
                || action == QStringLiteral("Increase Keyboard Brightness") || action == QStringLiteral("Decrease Keyboard Brightness")
                || action == QStringLiteral("Toggle Keyboard Backlight") || action == QStringLiteral("Turn Off Screen")
                || action == QStringLiteral("Sleep") || action == QStringLiteral("Hibernate");
        }
        return false;
    });
}

void Accelerator::grabWheel(uint32_t direction, uint32_t modifiers, std::function<void()> run)
{
    m_wheels[wheelToken | direction << 8 | modifiers] = std::move(run);
    changed();
}

void Accelerator::dropWheel(uint32_t direction, uint32_t modifiers)
{
    m_wheels.erase(wheelToken | direction << 8 | modifiers);
    changed();
}

void Accelerator::input(uint32_t token, uint32_t phase)
{
    if (!m_enabled) {
        return;
    }
    if (const auto wheel = m_wheels.find(token); wheel != m_wheels.end()) {
        if (phase & ~lockAllowed) {
            const auto run = wheel->second;
            run();
        }
        return;
    }
    const int key = static_cast<int>(token);
    if (!(phase & ~lockAllowed)) {
        keyReleased(key);
    } else if (m_keys.contains(key) && (!(phase & lockAllowed) || allowedWhileLocked(key))) {
        keyPressed(key);
    }
}

bool Accelerator::grabKey(int key, bool grab)
{
    if (grab) {
        m_keys.insert(key);
    } else {
        m_keys.erase(key);
    }
    changed();
    return true;
}

void Accelerator::setEnabled(bool enabled)
{
    m_enabled = enabled;
    changed();
}

void Accelerator::changed()
{
    if (m_desk && !m_pending) {
        m_pending = true;
        QTimer::singleShot(0, this, [this] {
            if (m_pending) {
                publish();
            }
        });
    }
}

void Accelerator::publish()
{
    m_pending = false;
    if (!m_desk) {
        return;
    }
    std::map<std::array<uint32_t, 3>, uint32_t> chords;
    if (m_enabled) {
        for (const int key : m_keys) {
            const uint32_t token = static_cast<uint32_t>(key);
            if (const auto symbol = tapSymbol(key)) {
                chords.try_emplace({2, symbol, 0}, token);
                continue;
            }
            const uint32_t kind = 1u | (allowedWhileLocked(key) ? lockAllowed : 0u);
            auto symbols = KKeyServer::keyQtToSymXs(key);
            const int base = key & ~Qt::KeyboardModifierMask;
            if (symbols.empty() && base > 0 && base <= 0x10ffff) {
                symbols.append(static_cast<int>(xkb_utf32_to_keysym(base)));
            }
            for (const uint32_t sym : symbols) {
                if (!sym || keypadSymbol(sym) != bool(key & Qt::KeypadModifier)) {
                    continue;
                }
                const auto unicode = keypadSymbol(sym) ? 0 : xkb_keysym_to_utf32(sym);
                const auto normalized = xkb_keysym_to_upper(unicode ? xkb_utf32_to_keysym(unicode) : sym);
                chords.try_emplace({kind, normalized, modifiers(key)}, token);
            }
        }
    }
    if (m_enabled) {
        for (const auto &[token, run] : m_wheels) {
            chords.try_emplace({4, token >> 8 & 0xff, token & 0xff}, token);
        }
    }
    std::vector<uint32_t> table;
    table.reserve(chords.size() * 4);
    for (const auto &[chord, token] : chords) {
        table.insert(table.end(), chord.begin(), chord.end());
        table.push_back(token);
    }
    kdp::desk::set_shortcuts(m_desk->channel(), m_desk->id(), std::as_bytes(std::span(table)));
    m_desk->flushLater();
}
}
