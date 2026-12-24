// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <client.h>
#include <cstdint>
#include <memory>

namespace bridge
{
class Image;

class Timeline
{
public:
    virtual ~Timeline() = default;
    virtual kdp::UniqueFd ready(uint64_t number) const = 0;
    virtual void signal(uint64_t number) const = 0;
};

class Timelines
{
public:
    static std::unique_ptr<Timelines> open(uint64_t device);
    virtual ~Timelines() = default;
    virtual std::shared_ptr<const Timeline> import(kdp::UniqueFd file) const = 0;
    virtual bool takes(const Image &image) const;
};

struct Point {
    std::shared_ptr<const Timeline> timeline;
    uint64_t number = 0;
};

class LastUse
{
public:
    explicit LastUse(Point point);
    ~LastUse();
    LastUse(const LastUse &) = delete;
    LastUse &operator=(const LastUse &) = delete;

private:
    Point m_point;
};
}
