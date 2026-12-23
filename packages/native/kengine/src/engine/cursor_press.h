// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "loop.h"
#include "server/xcursor.h"

#include <list>
#include <string>

namespace kengine
{
class CursorPress
{
public:
    CursorPress(Loop &loop, std::string program);
    ~CursorPress();
    CursorPress(const CursorPress &) = delete;
    CursorPress &operator=(const CursorPress &) = delete;

    void print(const CursorWish &wish, std::function<void(CursorPictures)> done);

private:
    struct Run;

    void pull(std::list<Run>::iterator run);
    void finish(std::list<Run>::iterator run, bool whole);

    Loop &m_loop;
    std::string m_program;
    std::list<Run> m_runs;
};
}
