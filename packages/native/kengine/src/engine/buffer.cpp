// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "buffer.h"

#include <algorithm>

namespace kengine
{
namespace
{
constexpr size_t mostSteps = 4;
}

void Buffer::follow(const std::shared_ptr<const Buffer> &last, const Region &parts)
{
    m_steps.clear();
    if (!last || last.get() == this || last->width() != width() || last->height() != height()) {
        return;
    }
    Region seen = parts;
    seen.clip(Box{0, 0, static_cast<int>(width()), static_cast<int>(height())});
    m_steps.push_back({last, last->revision(), seen});
    const size_t older = std::min(last->m_steps.size(), mostSteps - 1);
    for (size_t at = 0; at < older; ++at) {
        Step step = last->m_steps[at];
        step.parts.add(seen);
        m_steps.push_back(std::move(step));
    }
}
}
