// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "box.h"

#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace kengine::effects
{
std::string plainName(std::string_view id);
bool sameApp(std::string_view a, std::string_view b);
bool silentApp(std::string_view app);

class Frames
{
public:
    struct Guess {
        bool maximised = false;
        Extent size;
    };

    void read(std::string_view text);
    std::string write() const;
    void opened(const std::string &app, bool maximised, Extent size);
    void last(const std::string &app, bool maximised, Extent size);
    std::optional<Guess> guess(std::string_view app) const;

private:
    struct Memory {
        Extent opened;
        bool openedMaximised = false;
        Extent last;
        bool lastMaximised = false;
        bool restores = true;
    };

    std::map<std::string, Memory, std::less<>> m_known;
};
}
