// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "frames.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <sstream>

namespace kengine::effects
{
namespace
{
constexpr size_t mostApps = 4096;
constexpr double largestSide = 100000;

std::string_view tail(std::string_view id)
{
    return id.substr(id.rfind('.') + 1);
}

bool near(bool maximisedA, Extent a, bool maximisedB, Extent b)
{
    return maximisedA == maximisedB && (maximisedA || (std::abs(a.width() - b.width()) < 2 && std::abs(a.height() - b.height()) < 2));
}

std::optional<double> number(std::string_view text)
{
    double value = 0;
    const auto [end, problem] = std::from_chars(text.data(), text.data() + text.size(), value);
    return problem == std::errc{} && end == text.data() + text.size() && value >= 0 && value <= largestSide ? std::optional(value) : std::nullopt;
}

Extent extent(std::string_view text)
{
    const size_t comma = text.find(',');
    if (comma == std::string_view::npos) {
        return {};
    }
    const auto width = number(text.substr(0, comma));
    const auto height = number(text.substr(comma + 1));
    return width && height ? Extent(*width, *height) : Extent();
}

std::string textOf(double value)
{
    std::array<char, 32> text;
    return {text.data(), std::to_chars(text.data(), text.data() + text.size(), value).ptr};
}

std::string textOf(Extent size)
{
    return textOf(size.width()) + ',' + textOf(size.height());
}
}

std::string plainName(std::string_view id)
{
    std::string name(id);
    std::ranges::transform(name, name.begin(), [](char letter) {
        return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter + 'a' - 'A') : letter;
    });
    constexpr std::string_view ending = ".desktop";
    if (name.ends_with(ending)) {
        name.resize(name.size() - ending.size());
    }
    return name;
}

bool sameApp(std::string_view a, std::string_view b)
{
    return !a.empty() && !b.empty() && (a == b || tail(a) == tail(b));
}

bool silentApp(std::string_view app)
{
    const std::string name = plainName(app);
    return name == "org.kernora.appgroup" || name == "org.kernora.screenshot" || name == "org.kde.spectacle";
}

void Frames::read(std::string_view text)
{
    Memory *memory = nullptr;
    while (!text.empty()) {
        const size_t end = text.find('\n');
        const std::string_view line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        if (line.size() > 2 && line.front() == '[' && line.back() == ']') {
            memory = m_known.size() < mostApps ? &m_known[std::string(line.substr(1, line.size() - 2))] : nullptr;
            continue;
        }
        const size_t equals = line.find('=');
        if (!memory || equals == std::string_view::npos) {
            continue;
        }
        const std::string_view key = line.substr(0, equals);
        const std::string_view value = line.substr(equals + 1);
        if (key == "Opened") {
            memory->opened = extent(value);
        } else if (key == "OpenedMaximized") {
            memory->openedMaximised = value == "true";
        } else if (key == "Last") {
            memory->last = extent(value);
        } else if (key == "LastMaximized") {
            memory->lastMaximised = value == "true";
        } else if (key == "Restores") {
            memory->restores = value != "false";
        }
    }
}

std::string Frames::write() const
{
    const auto flag = [](bool on) {
        return on ? "true" : "false";
    };
    std::ostringstream text;
    for (const auto &[app, memory] : m_known) {
        text << '[' << app << "]\nLast=" << textOf(memory.last) << "\nLastMaximized=" << flag(memory.lastMaximised) << "\nOpened=" << textOf(memory.opened)
             << "\nOpenedMaximized=" << flag(memory.openedMaximised) << "\nRestores=" << flag(memory.restores) << "\n\n";
    }
    return text.str();
}

void Frames::opened(const std::string &app, bool maximised, Extent size)
{
    if (const auto known = m_known.find(app); known != m_known.end()) {
        Memory &memory = known->second;
        const bool asLast = near(maximised, size, memory.lastMaximised, memory.last);
        if (asLast != near(maximised, size, memory.openedMaximised, memory.opened)) {
            memory.restores = asLast;
        }
    }
    Memory &memory = m_known[app];
    memory.openedMaximised = maximised;
    memory.lastMaximised = maximised;
    if (!maximised) {
        memory.opened = size;
        memory.last = size;
    }
}

void Frames::last(const std::string &app, bool maximised, Extent size)
{
    Memory &memory = m_known[app];
    memory.lastMaximised = maximised;
    if (!maximised) {
        memory.last = size;
    }
}

std::optional<Frames::Guess> Frames::guess(std::string_view app) const
{
    auto found = m_known.find(app);
    if (found == m_known.end()) {
        for (auto at = m_known.begin(); at != m_known.end(); ++at) {
            if (sameApp(at->first, app)) {
                found = at;
            }
        }
    }
    if (found == m_known.end()) {
        return std::nullopt;
    }
    const Memory &memory = found->second;
    return memory.restores ? Guess{memory.lastMaximised, memory.last} : Guess{memory.openedMaximised, memory.opened};
}
}
