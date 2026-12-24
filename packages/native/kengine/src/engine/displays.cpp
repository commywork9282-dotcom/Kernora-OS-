// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "displays.h"

#include "json.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace kengine
{
namespace
{
constexpr double millimetresPerInch = 25.4;
constexpr uint32_t usableRefresh = 50000;

int64_t pixels(const Mode &mode)
{
    return int64_t{mode.width} * mode.height;
}

bool smaller(const Mode &one, const Mode &other)
{
    return pixels(one) == pixels(other) ? one.refresh < other.refresh : pixels(one) < pixels(other);
}

std::optional<size_t> biggest(std::span<const Mode> modes, const std::function<bool(const Mode &)> &fits)
{
    std::optional<size_t> best;
    for (size_t i = 0; i < modes.size(); ++i) {
        if (fits(modes[i]) && (!best || smaller(modes[*best], modes[i]))) {
            best = i;
        }
    }
    return best;
}

const Json &part(const Json &whole, std::string_view name)
{
    static const Json nothing;
    for (const Json &entry : whole.list()) {
        if (entry["name"].text() == name) {
            return entry["data"];
        }
    }
    return nothing;
}

Json::List &section(Json &whole, std::string_view name)
{
    for (Json &entry : whole.items()) {
        if (std::as_const(entry)["name"].text() == name) {
            return entry["data"].items();
        }
    }
    Json &added = whole.items().emplace_back();
    added["name"] = Json(std::string(name));
    return added["data"].items();
}
}

Displays Displays::parse(std::string_view text)
{
    Displays displays;
    const std::optional<Json> whole = Json::parse(text);
    if (!whole) {
        return displays;
    }
    for (const Json &entry : part(*whole, "outputs").list()) {
        Known known{entry["edidIdentifier"].text(), entry["edidHash"].text(), entry["mstPath"].text(), entry["connectorName"].text()};
        const Mode mode{entry["mode"]["width"].whole().value_or(0), entry["mode"]["height"].whole().value_or(0),
                        static_cast<uint32_t>(std::max(entry["mode"]["refreshRate"].whole().value_or(0), 0)), false};
        if (mode.width > 0 && mode.height > 0 && mode.refresh > 0) {
            known.mode = mode;
        }
        if (const double scale = entry["scale"].number().value_or(0); scale >= 0.5 && scale <= 5) {
            known.scale = static_cast<float>(scale);
        }
        known.brightness = static_cast<float>(std::clamp(entry["brightness"].number().value_or(1), 0.0, 1.0));
        known.softBrightness = entry["allowSdrSoftwareBrightness"].flag().value_or(true);
        known.turn = turnNamed(entry["transform"].text());
        displays.m_known.push_back(std::move(known));
    }
    for (const Json &entry : part(*whole, "setups").list()) {
        Setup setup;
        setup.closed = entry["lidClosed"].flag().value_or(false);
        bool good = !entry["outputs"].list().empty();
        bool lit = false;
        for (const Json &output : entry["outputs"].list()) {
            const std::optional<int> known = output["outputIndex"].whole();
            const std::optional<bool> enabled = output["enabled"].flag();
            const std::optional<int> x = output["position"]["x"].whole();
            const std::optional<int> y = output["position"]["y"].whole();
            const int priority = output["priority"].whole().value_or(-1);
            good = good && known && *known >= 0 && static_cast<size_t>(*known) < displays.m_known.size() && enabled && x && y && (priority >= 0 || !*enabled);
            if (!good) {
                break;
            }
            lit = lit || *enabled;
            setup.members.push_back({static_cast<size_t>(*known), {*x, *y, priority, *enabled}});
        }
        if (good && lit) {
            displays.m_setups.push_back(std::move(setup));
        }
    }
    return displays;
}

std::optional<size_t> Displays::bestMode(std::span<const Mode> modes)
{
    if (const auto wide = biggest(modes, [](const Mode &mode) {
            const double aspect = mode.height > 0 ? static_cast<double>(mode.width) / mode.height : 0;
            return aspect > 31 / 9.0 && aspect < 33 / 9.0;
        })) {
        return wide;
    }
    if (const auto native = biggest(modes, &Mode::preferred)) {
        const auto fastest = biggest(modes, [&wanted = modes[*native]](const Mode &mode) {
            return mode.width == wanted.width && mode.height == wanted.height;
        });
        if (modes[*fastest].refresh >= usableRefresh) {
            return fastest;
        }
    }
    if (const auto usable = biggest(modes, [](const Mode &mode) {
            return mode.refresh >= usableRefresh;
        })) {
        return usable;
    }
    return biggest(modes, [](const Mode &) {
        return true;
    });
}

float Displays::bestScale(const Monitor &monitor, const Mode &mode, bool laptop)
{
    if (monitor.millimetresWide < 3 || monitor.millimetresHigh < 3) {
        return 1;
    }
    const double density = !monitor.internal ? 96 : laptop ? 125 : 150;
    const double least = monitor.internal && !laptop ? 360 : 800;
    const auto along = [&](int size, int millimetres) {
        const double most = std::clamp(size / least, 1.0, 3.0);
        return std::clamp(size / (millimetres / millimetresPerInch) / density, 1.0, most);
    };
    const double scale = std::min(along(mode.width, monitor.millimetresWide), along(mode.height, monitor.millimetresHigh));
    return static_cast<float>(std::round(100 * scale / 5) * 5 / 100);
}

std::optional<size_t> Displays::find(const Monitor &monitor) const
{
    std::vector<size_t> left;
    const auto keep = [&](auto member, const std::string &value) {
        std::erase_if(left, [&](size_t index) {
            return m_known[index].*member != value;
        });
        return left.size();
    };
    const auto all = [&] {
        left.resize(m_known.size());
        for (size_t i = 0; i < left.size(); ++i) {
            left[i] = i;
        }
    };
    all();
    if (keep(&Known::identifier, monitor.identifier) == 1 && !monitor.identifier.empty()) {
        return left.front();
    }
    if (left.empty()) {
        all();
        keep(&Known::identifier, {});
    }
    if (keep(&Known::hash, monitor.hash) == 1 && !monitor.hash.empty()) {
        return left.front();
    }
    if (keep(&Known::path, monitor.path) == 1 && !monitor.path.empty()) {
        return left.front();
    }
    return keep(&Known::connector, monitor.connector) ? std::optional(left.front()) : std::nullopt;
}

std::optional<size_t> Displays::mode(const Monitor &monitor, std::span<const Mode> modes) const
{
    if (const auto known = find(monitor); known && m_known[*known].mode) {
        const Mode &wanted = *m_known[*known].mode;
        const auto at = std::ranges::find_if(modes, [&wanted](const Mode &mode) {
            return mode.width == wanted.width && mode.height == wanted.height && mode.refresh == wanted.refresh;
        });
        if (at != modes.end()) {
            return at - modes.begin();
        }
    }
    return bestMode(modes);
}

float Displays::scale(const Monitor &monitor, const Mode &mode, bool laptop) const
{
    const auto known = find(monitor);
    return known && m_known[*known].scale ? *m_known[*known].scale : bestScale(monitor, mode, laptop);
}

float Displays::brightness(const Monitor &monitor) const
{
    const auto known = find(monitor);
    return known ? m_known[*known].brightness : 1;
}

bool Displays::softBrightness(const Monitor &monitor) const
{
    const auto known = find(monitor);
    return !known || m_known[*known].softBrightness;
}

Turn Displays::turn(const Monitor &monitor) const
{
    const auto known = find(monitor);
    return known ? m_known[*known].turn.value_or(monitor.standing) : monitor.standing;
}

std::string Displays::changed(std::string_view text, std::span<const Wish> wishes, bool closed)
{
    if (std::ranges::none_of(wishes, [](const Wish &wish) { return wish.spot.enabled; })) {
        return std::string(text);
    }
    const Displays parsed = parse(text);
    Json whole = Json::parse(text).value_or(Json());
    section(whole, "outputs");
    section(whole, "setups");
    Json::List &outputs = section(whole, "outputs");
    Json::List &setups = section(whole, "setups");
    std::vector<size_t> places;
    for (const Wish &wish : wishes) {
        const std::optional<size_t> known = parsed.find(wish.monitor);
        size_t place = known.value_or(outputs.size());
        if (std::ranges::find(places, place) != places.end()) {
            place = outputs.size();
        }
        if (place == outputs.size()) {
            Json &added = outputs.emplace_back();
            for (const auto &[name, value] : {std::pair("connectorName", &wish.monitor.connector), {"edidIdentifier", &wish.monitor.identifier},
                                              {"edidHash", &wish.monitor.hash}, {"mstPath", &wish.monitor.path}}) {
                if (!value->empty()) {
                    added[name] = Json(*value);
                }
            }
        }
        for (const auto &[name, value] : wish.settings) {
            outputs[place][name] = value;
        }
        places.push_back(place);
    }
    const auto same = [&](const Json &setup) {
        std::vector<size_t> left = places;
        for (const Json &output : setup["outputs"].list()) {
            const auto at = std::ranges::find_if(left, [index = output["outputIndex"].whole()](size_t place) { return index && std::cmp_equal(*index, place); });
            if (at == left.end()) {
                return false;
            }
            left.erase(at);
        }
        return left.empty() && setup["lidClosed"].flag().value_or(false) == closed;
    };
    auto setup = std::ranges::find_if(setups, same);
    if (setup == setups.end()) {
        setups.emplace_back()["lidClosed"] = Json(closed);
        setup = setups.end() - 1;
    }
    Json::List &members = (*setup)["outputs"].items();
    for (size_t i = 0; i < wishes.size(); ++i) {
        auto member = std::ranges::find_if(members, [place = places[i]](const Json &output) {
            const std::optional<int> index = output["outputIndex"].whole();
            return index && std::cmp_equal(*index, place);
        });
        if (member == members.end()) {
            members.emplace_back()["outputIndex"] = Json(static_cast<double>(places[i]));
            member = members.end() - 1;
        }
        const Spot &spot = wishes[i].spot;
        (*member)["enabled"] = Json(spot.enabled);
        (*member)["priority"] = Json(static_cast<double>(spot.priority));
        (*member)["position"]["x"] = Json(static_cast<double>(spot.x));
        (*member)["position"]["y"] = Json(static_cast<double>(spot.y));
    }
    return whole.dump();
}

std::optional<std::vector<Spot>> Displays::spots(std::span<const Monitor> monitors, bool closed) const
{
    std::vector<size_t> known;
    for (const Monitor &monitor : monitors) {
        const auto found = find(monitor);
        if (!found) {
            return {};
        }
        known.push_back(*found);
    }
    for (const Setup &setup : m_setups) {
        if (setup.closed != closed || setup.members.size() != known.size()) {
            continue;
        }
        std::vector<Spot> spots;
        std::vector<Member> left = setup.members;
        for (const size_t index : known) {
            const auto at = std::ranges::find(left, index, &Member::known);
            if (at == left.end()) {
                break;
            }
            spots.push_back(at->spot);
            left.erase(at);
        }
        if (spots.size() == known.size()) {
            return spots;
        }
    }
    return {};
}
}
