// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
struct Track {
    std::mutex guard;
    uint64_t reached = 0;
    std::vector<std::pair<uint64_t, kdp::UniqueFd>> waits;

    kdp::UniqueFd wait(uint64_t number)
    {
        const std::lock_guard lock(guard);
        kdp::UniqueFd event(eventfd(number <= reached, EFD_CLOEXEC | EFD_NONBLOCK));
        CHECK(event);
        if (number > reached) {
            waits.emplace_back(number, fcntl(event.get(), F_DUPFD_CLOEXEC, 0));
        }
        return event;
    }
    void reach(uint64_t number)
    {
        const std::lock_guard lock(guard);
        reached = std::max(reached, number);
        std::erase_if(waits, [this](const auto &wait) {
            return wait.first <= reached && eventfd_write(wait.second.get(), 1) == 0;
        });
    }
    uint64_t at()
    {
        const std::lock_guard lock(guard);
        return reached;
    }
    size_t waiting()
    {
        const std::lock_guard lock(guard);
        return waits.size();
    }
};

struct Tracks {
    std::array<Track, 2> all;
    std::atomic<bool> memoryToo = true;
};

struct TestTimeline final : bridge::Timeline {
    explicit TestTimeline(Track &on)
        : track(on)
    {
    }
    kdp::UniqueFd ready(uint64_t number) const override
    {
        return track.wait(number);
    }
    void signal(uint64_t number) const override
    {
        track.reach(number);
    }
    Track &track;
};

struct TestTimelines final : bridge::Timelines {
    explicit TestTimelines(Tracks &all)
        : tracks(all)
    {
    }
    std::shared_ptr<const bridge::Timeline> import(kdp::UniqueFd file) const override
    {
        uint8_t which = 255;
        if (pread(file.get(), &which, 1, 0) != 1 || which >= tracks.all.size()) {
            return nullptr;
        }
        return std::make_shared<TestTimeline>(tracks.all[which]);
    }
    bool takes(const bridge::Image &image) const override
    {
        return tracks.memoryToo || Timelines::takes(image);
    }
    Tracks &tracks;
};

Tracks *tracks = nullptr;
