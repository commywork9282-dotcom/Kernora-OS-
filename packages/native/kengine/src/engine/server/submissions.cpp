// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "submissions.h"

#include <sys/epoll.h>
#include <utility>

namespace kengine
{
size_t Submission::weight() const
{
    size_t sum = changes.size();
    for (const PointerArea &area : areas) {
        sum += area.region.size() + 1;
    }
    return sum;
}

Submissions::Submissions(Loop &loop, Pending pending, Apply apply)
    : m_loop(loop)
    , m_pending(std::move(pending))
    , m_apply(std::move(apply))
{
}

Submissions::~Submissions()
{
    stopWaiting();
}

size_t Submissions::count() const
{
    return m_all.size();
}

size_t Submissions::weight() const
{
    return m_weight;
}

bool Submissions::add(Submission submission)
{
    if (m_all.empty() && m_pending(submission) < 0) {
        return m_apply(submission);
    }
    m_weight += submission.weight();
    m_all.push_back(std::move(submission));
    return m_awaited >= 0 || advance();
}

void Submissions::transactionGone(uint32_t transaction)
{
    for (Submission &submission : m_all) {
        if (submission.transaction == transaction) {
            submission.transaction = 0;
        }
    }
}

void Submissions::layerGone(LayerId layer)
{
    if (m_all.empty()) {
        return;
    }
    stopWaiting();
    for (Submission &submission : m_all) {
        m_weight -= std::erase_if(submission.changes, [layer](const Change &change) {
            if (const auto *parent = std::get_if<SetParent>(&change); parent && parent->parent == layer) {
                return true;
            }
            return std::visit([layer](const auto &entry) { return entry.layer == layer; }, change);
        });
    }
}

bool Submissions::advance()
{
    stopWaiting();
    while (!m_all.empty()) {
        const int file = m_pending(m_all.front());
        if (file >= 0 && m_loop.watch(file, EPOLLIN, [this](uint32_t) {
                advance();
            })) {
            m_awaited = file;
            return true;
        }
        Submission next = std::move(m_all.front());
        m_all.pop_front();
        m_weight -= next.weight();
        if (!m_apply(next)) {
            return false;
        }
    }
    return true;
}

void Submissions::stopWaiting()
{
    if (m_awaited >= 0) {
        m_loop.forget(std::exchange(m_awaited, -1));
    }
}
}
