// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "timeline.h"

#include "card.h"
#include "image.h"

#include <cerrno>
#include <fcntl.h>
#include <sys/eventfd.h>
#include <utility>
#include <xf86drm.h>

namespace bridge
{
namespace
{
class CardTimeline final : public Timeline
{
public:
    CardTimeline(std::shared_ptr<const kdp::UniqueFd> card, uint32_t handle)
        : m_card(std::move(card))
        , m_handle(handle)
    {
    }
    ~CardTimeline() override
    {
        drmSyncobjDestroy(m_card->get(), m_handle);
    }
    kdp::UniqueFd ready(uint64_t number) const override
    {
        kdp::UniqueFd event(eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK));
        if (event && drmSyncobjEventfd(m_card->get(), m_handle, number, event.get(), 0) != 0) {
            event.reset();
        }
        return event;
    }
    void signal(uint64_t number) const override
    {
        drmSyncobjTimelineSignal(m_card->get(), &m_handle, &number, 1);
    }

private:
    std::shared_ptr<const kdp::UniqueFd> m_card;
    uint32_t m_handle;
};

class CardTimelines final : public Timelines
{
public:
    explicit CardTimelines(kdp::UniqueFd card)
        : m_card(std::make_shared<const kdp::UniqueFd>(std::move(card)))
    {
    }
    std::shared_ptr<const Timeline> import(kdp::UniqueFd file) const override
    {
        uint32_t handle = 0;
        if (drmSyncobjFDToHandle(m_card->get(), file.get(), &handle) != 0) {
            return nullptr;
        }
        return std::make_shared<CardTimeline>(m_card, handle);
    }

private:
    std::shared_ptr<const kdp::UniqueFd> m_card;
};
}

std::unique_ptr<Timelines> Timelines::open(uint64_t device)
{
    const std::string node = nodeOf(device);
    kdp::UniqueFd card(node.empty() ? -1 : ::open(node.c_str(), O_RDWR | O_CLOEXEC));
    uint64_t able = 0;
    if (!card || drmGetCap(card.get(), DRM_CAP_SYNCOBJ_TIMELINE, &able) != 0 || !able) {
        return nullptr;
    }
    if (drmSyncobjEventfd(card.get(), 0, 0, -1, 0) == 0 || errno != ENOENT) {
        return nullptr;
    }
    return std::make_unique<CardTimelines>(std::move(card));
}

bool Timelines::takes(const Image &image) const
{
    return image.ofGraphics();
}

LastUse::LastUse(Point point)
    : m_point(std::move(point))
{
}

LastUse::~LastUse()
{
    m_point.timeline->signal(m_point.number);
}
}
