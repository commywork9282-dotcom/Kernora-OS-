// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "blend.h"

#include "desk.h"
#include "effects.h"

#include <algorithm>

namespace desk
{
namespace
{
constexpr int longestDelay = 60000;
}

QString Blend::path()
{
    return QStringLiteral("/org/kde/KWin/BlendChanges");
}

Blend::Blend(Desk &desk, const Effects &effects)
    : m_desk(desk)
    , m_effects(effects)
{
}

void Blend::start(int delay)
{
    if (m_effects.isEffectLoaded(QStringLiteral("blendchanges"))) {
        m_desk.blend(static_cast<uint32_t>(std::clamp(delay, 0, longestDelay)));
    }
}
}
