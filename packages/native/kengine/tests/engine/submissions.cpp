// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "server/submissions.h"

#include <array>
#include <fcntl.h>
#include <map>
#include <unistd.h>

using namespace kengine;

namespace
{
struct Queue {
    Queue()
        : all(loop,
              [this](const Submission &submission) {
                  for (const Change &change : submission.changes) {
                      const auto *place = std::get_if<SetProperty>(&change);
                      if (place && place->property == Property::Zoom && !done(static_cast<size_t>(place->value))) {
                          return pipes[static_cast<size_t>(place->value)][0];
                      }
                  }
                  return -1;
              },
              [this](Submission &submission) {
                  applied.push_back(submission.serial);
                  last = submission;
                  return submission.serial != stopAt;
              })
    {
    }
    ~Queue()
    {
        for (const auto &pipe : pipes) {
            close(pipe[0]);
            close(pipe[1]);
        }
    }
    float picture()
    {
        std::array<int, 2> pipe{};
        CHECK(pipe2(pipe.data(), O_CLOEXEC | O_NONBLOCK) == 0);
        pipes.push_back(pipe);
        ready.push_back(false);
        return static_cast<float>(pipes.size() - 1);
    }
    bool done(size_t number) const
    {
        return ready[number];
    }
    void finish(float picture)
    {
        const auto number = static_cast<size_t>(picture);
        ready[number] = true;
        CHECK(write(pipes[number][1], "x", 1) == 1);
        loop.turn(0);
    }

    Loop loop;
    std::vector<std::array<int, 2>> pipes;
    std::vector<bool> ready;
    std::vector<uint32_t> applied;
    Submission last;
    uint32_t stopAt = 0;
    Submissions all;
};

using Serials = std::vector<uint32_t>;

Submission submission(uint32_t serial, std::vector<Change> changes, uint32_t transaction = 9)
{
    return {transaction, serial, std::move(changes), {}};
}
}

CASE("finished pictures go through at once, an unfinished one holds back all that follow")
{
    Queue queue;
    const float slow = queue.picture();
    CHECK(queue.all.add(submission(1, {SetProperty{1, Property::X, 5}})));
    CHECK((queue.applied == Serials{1}) && queue.all.count() == 0 && queue.all.weight() == 0);
    queue.all.add(submission(2, {SetProperty{1, Property::Zoom, slow}, SetProperty{1, Property::X, 6}}));
    Submission heavy = submission(3, {SetProperty{1, Property::X, 7}});
    heavy.areas.push_back({1, 1, {{0, 0, 1, 1}, {2, 2, 1, 1}}, {}});
    CHECK(heavy.weight() == 4);
    queue.all.add(std::move(heavy));
    queue.loop.turn(0);
    CHECK((queue.applied == Serials{1}) && queue.all.count() == 2 && queue.all.weight() == 6);
    queue.finish(slow);
    CHECK((queue.applied == Serials{1, 2, 3}) && queue.all.count() == 0 && queue.all.weight() == 0);
}

CASE("a layer that goes away takes its waiting changes along, once")
{
    Queue queue;
    const float slow = queue.picture();
    queue.all.add(submission(1, {SetProperty{1, Property::Zoom, slow}, SetProperty{2, Property::X, 1}, SetProperty{2, Property::Y, 1}}));
    queue.all.add(submission(2, {SetProperty{2, Property::X, 2}, SetParent{3, 2}, SetProperty{3, Property::X, 2}}));
    CHECK(queue.all.weight() == 6);
    queue.all.layerGone(2);
    CHECK(queue.all.weight() == 2 && queue.applied.empty());
    CHECK(queue.all.advance() && queue.applied.empty());
    queue.finish(slow);
    CHECK((queue.applied == Serials{1, 2}) && queue.last.changes.size() == 1);
    CHECK(queue.all.weight() == 0);
}

CASE("the queue moves on when the picture it waits for goes away with its layer")
{
    Queue queue;
    const float slow = queue.picture();
    const float slower = queue.picture();
    queue.all.add(submission(1, {SetProperty{1, Property::Zoom, slow}}));
    queue.all.add(submission(2, {SetProperty{2, Property::X, 1}}));
    queue.all.add(submission(3, {SetProperty{2, Property::Zoom, slower}}));
    queue.all.layerGone(1);
    CHECK(queue.all.advance());
    CHECK((queue.applied == Serials{1, 2}) && queue.all.count() == 1 && queue.all.weight() == 1);
    queue.finish(slow);
    CHECK(queue.applied.size() == 2);
    queue.finish(slower);
    CHECK((queue.applied == Serials{1, 2, 3}) && queue.all.weight() == 0);
}

CASE("a transaction that is gone is not told, and a client that failed gets nothing more")
{
    Queue queue;
    const float slow = queue.picture();
    queue.all.add(submission(1, {SetProperty{1, Property::Zoom, slow}}, 7));
    queue.all.add(submission(2, {}, 8));
    queue.all.add(submission(3, {}, 7));
    queue.all.transactionGone(7);
    queue.stopAt = 2;
    queue.finish(slow);
    CHECK((queue.applied == Serials{1, 2}) && queue.last.transaction == 8);
    CHECK(queue.all.count() == 1);
    queue.stopAt = 0;
    CHECK(queue.all.advance() && queue.last.serial == 3 && queue.last.transaction == 0);
}

CHECK_MAIN
