// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "loop.h"
#include "pointer_constraints.h"
#include "scene.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <vector>

namespace kengine
{
struct Submission {
    uint32_t transaction = 0;
    uint32_t serial = 0;
    std::vector<Change> changes;
    std::vector<PointerArea> areas;

    size_t weight() const;
};

class Submissions
{
public:
    using Pending = std::function<int(const Submission &)>;
    using Apply = std::function<bool(Submission &)>;

    Submissions(Loop &loop, Pending pending, Apply apply);
    ~Submissions();
    Submissions(const Submissions &) = delete;
    Submissions &operator=(const Submissions &) = delete;

    size_t count() const;
    size_t weight() const;
    bool add(Submission submission);
    void transactionGone(uint32_t transaction);
    void layerGone(LayerId layer);
    bool advance();

private:
    void stopWaiting();

    Loop &m_loop;
    Pending m_pending;
    Apply m_apply;
    std::deque<Submission> m_all;
    size_t m_weight = 0;
    int m_awaited = -1;
};
}
