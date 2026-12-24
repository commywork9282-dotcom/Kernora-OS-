// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#define PCRE2_CODE_UNIT_WIDTH 8
#include "rules.h"

#include "../settings.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <pcre2.h>
#include <type_traits>
#include <unistd.h>

namespace kengine
{
namespace
{
constexpr size_t mostRules = 4096;
constexpr uint32_t mostSteps = 100'000;
constexpr float farthest = 32767;
constexpr std::array placings{"NoPlacement", "Default", "Unknown", "Random", "Smart", "Centered", "ZeroCornered", "UnderMouse", "OnMainWindow", "Maximizing"};

std::optional<double> number(std::string_view text)
{
    double value = 0;
    const auto [end, problem] = std::from_chars(text.data(), text.data() + text.size(), value);
    return problem == std::errc{} && end == text.data() + text.size() && std::isfinite(value) ? std::optional(value) : std::nullopt;
}

std::optional<std::pair<float, float>> pairOf(std::string_view text)
{
    const size_t comma = text.find(',');
    if (comma == std::string_view::npos) {
        return std::nullopt;
    }
    const auto one = number(text.substr(0, comma));
    const auto other = number(text.substr(comma + 1));
    if (!one || !other || std::abs(*one) > 1e6 || std::abs(*other) > 1e6) {
        return std::nullopt;
    }
    return std::pair{static_cast<float>(*one), static_cast<float>(*other)};
}

uint32_t maskOf(WindowType type)
{
    switch (type) {
    case WindowType::Normal: return 1u << 0;
    case WindowType::Desktop: return 1u << 1;
    case WindowType::Dock: return 1u << 2;
    case WindowType::Toolbar: return 1u << 3;
    case WindowType::Menu: return 1u << 4;
    case WindowType::Dialog: return 1u << 5;
    case WindowType::Utility: return 1u << 8;
    case WindowType::Splash: return 1u << 9;
    case WindowType::DropdownMenu: return 1u << 10;
    case WindowType::PopupMenu: return 1u << 11;
    case WindowType::Tooltip: return 1u << 12;
    case WindowType::Notification: return 1u << 13;
    case WindowType::ComboBox: return 1u << 14;
    case WindowType::DragIcon: return 1u << 15;
    case WindowType::OnScreenDisplay: return 1u << 16;
    case WindowType::CriticalNotification: return 1u << 17;
    case WindowType::AppletPopup: return 1u << 18;
    default: return 0;
    }
}

std::string schemeFile(const std::string &scheme)
{
    if (scheme.empty() || scheme.find('/') != std::string::npos) {
        return {};
    }
    const auto from = [](const char *name) {
        const char *value = std::getenv(name);
        return std::string(value ? value : "");
    };
    std::string home = from("XDG_DATA_HOME");
    if (home.empty()) {
        home = from("HOME") + "/.local/share";
    }
    std::string rest = from("XDG_DATA_DIRS");
    if (rest.empty()) {
        rest = "/usr/local/share:/usr/share";
    }
    rest = home + ":" + rest;
    for (size_t start = 0; start <= rest.size();) {
        const size_t end = std::min(rest.find(':', start), rest.size());
        const std::string file = rest.substr(start, end - start) + "/color-schemes/" + scheme + ".colors";
        if (end > start && access(file.c_str(), R_OK) == 0) {
            return file;
        }
        start = end + 1;
    }
    return {};
}

std::string textOf(bool value) { return value ? "true" : "false"; }
std::string textOf(int value) { return std::to_string(value); }
std::string textOf(const std::string &value) { return value; }
std::string textOf(const Point &value) { return std::to_string(std::lround(value.x)) + "," + std::to_string(std::lround(value.y)); }
std::string textOf(const Size &value) { return std::to_string(std::lround(value.width)) + "," + std::to_string(std::lround(value.height)); }
std::string textOf(const std::vector<std::string> &value)
{
    std::string text;
    for (const std::string &one : value) {
        text += (text.empty() ? "" : ",") + one;
    }
    return text;
}

bool same(const Point &one, const Point &other) { return textOf(one) == textOf(other); }
bool same(const Size &one, const Size &other) { return textOf(one) == textOf(other); }
template<typename T>
bool same(const T &one, const T &other) { return one == other; }
}

Placing placingOf(const Settings &kwinrc)
{
    const std::string name = kwinrc.text("Windows", "Placement", "Centered");
    const auto known = std::ranges::find(placings, name, [](const char *text) { return std::string_view(text); });
    const auto placing = known == placings.end() ? Placing::Centred : static_cast<Placing>(known - placings.begin());
    return placing == Placing::Usual || placing == Placing::Unknown ? Placing::Smart : placing;
}

Wording::Wording(std::string text, uint32_t kind)
    : m_text(std::move(text))
    , m_kind(kind <= Pattern ? kind : uint32_t{Any})
{
    if (m_kind == Pattern) {
        int problem = 0;
        PCRE2_SIZE place = 0;
        m_pattern.reset(pcre2_compile(reinterpret_cast<PCRE2_SPTR>(m_text.data()), m_text.size(), PCRE2_UTF | PCRE2_MATCH_INVALID_UTF, &problem, &place, nullptr),
                        [](pcre2_code *code) { pcre2_code_free(code); });
    }
}

bool Wording::fits(std::string_view text) const
{
    if (m_kind == Exact) {
        return text == m_text;
    }
    if (m_kind == Part) {
        return text.find(m_text) != std::string_view::npos;
    }
    if (m_kind != Pattern) {
        return true;
    }
    if (!m_pattern) {
        return false;
    }
    const std::unique_ptr<pcre2_match_context, decltype(&pcre2_match_context_free)> limits(pcre2_match_context_create(nullptr), pcre2_match_context_free);
    const std::unique_ptr<pcre2_match_data, decltype(&pcre2_match_data_free)> found(pcre2_match_data_create(1, nullptr), pcre2_match_data_free);
    if (!limits || !found) {
        return false;
    }
    pcre2_set_match_limit(limits.get(), mostSteps);
    pcre2_set_depth_limit(limits.get(), mostSteps);
    return pcre2_match(m_pattern.get(), reinterpret_cast<PCRE2_SPTR>(text.data()), text.size(), 0, 0, found.get(), limits.get()) >= 0;
}

template<typename Visitor>
void Rule::each(Visitor &&visitor)
{
    visitor(position, false);
    visitor(size, false);
    visitor(ignoresPlace, false);
    visitor(desktops, false);
    visitor(screen, false);
    visitor(maximisedAlong, false);
    visitor(maximisedAcross, false);
    visitor(minimised, false);
    visitor(notInTaskBar, false);
    visitor(notInPager, false);
    visitor(notInSwitcher, false);
    visitor(above, false);
    visitor(below, false);
    visitor(fullScreen, false);
    visitor(bare, false);
    visitor(app, false);
    visitor(shortcut, false);
    visitor(placing, true);
    visitor(least, true);
    visitor(most, true);
    visitor(opacityActive, true);
    visitor(opacityInactive, true);
    visitor(colours, true);
    visitor(takesKeys, true);
    visitor(closable, true);
    visitor(noShortcuts, true);
    visitor(level, true);
    visitor(guard, true);
    visitor(hold, true);
}

Rule::Rule(std::string name, const Settings &file)
    : group(std::move(name))
{
    const auto wording = [&](const char *key) {
        return Wording(file.text(group, key, ""), static_cast<uint32_t>(std::clamp(file.number(group, std::string(key) + "match", 0), 0.0, 255.0)));
    };
    enabled = file.flag(group, "Enabled", true) && !file.flag(group, "deleteRule", false);
    className = wording("wmclass");
    wholeClass = file.flag(group, "wmclasscomplete", false);
    role = wording("windowrole");
    title = wording("title");
    std::string host = file.text(group, "clientmachine", "");
    std::ranges::transform(host, host.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    machine = Wording(host, static_cast<uint32_t>(std::clamp(file.number(group, "clientmachinematch", 0), 0.0, 255.0)));
    types = static_cast<uint32_t>(std::clamp(file.number(group, "types", 4294967295.0), 0.0, 4294967295.0));

    opacityActive.value = opacityInactive.value = 100;
    placing.value = Placing::Centred;
    level.value = 2;
    each([&](auto &ruling, bool only) {
        using Value = std::remove_cvref_t<decltype(ruling.value)>;
        const double policy = file.number(group, std::string(ruling.key) + "rule", 0);
        ruling.policy = policy >= 1 && policy <= 6 ? static_cast<Policy>(static_cast<uint32_t>(policy)) : Policy::Unused;
        if (only && ruling.policy != Policy::LeftAlone && ruling.policy != Policy::Force && ruling.policy != Policy::ForceForNow) {
            ruling.policy = Policy::Unused;
        }
        const std::optional<std::string> text = file.text(group, ruling.key);
        if constexpr (std::is_same_v<Value, bool>) {
            ruling.value = file.flag(group, ruling.key, false);
        } else if constexpr (std::is_same_v<Value, std::string>) {
            ruling.value = text.value_or("");
        } else if constexpr (std::is_same_v<Value, std::vector<std::string>>) {
            ruling.value = file.list(group, ruling.key);
        } else if constexpr (std::is_same_v<Value, Point> || std::is_same_v<Value, Size>) {
            const auto pair = pairOf(text.value_or(""));
            ruling.valid = pair.has_value();
            if (pair) {
                ruling.value = {pair->first, pair->second};
            }
        } else if (const auto value = number(text.value_or("")); value && *value >= 0 && *value <= 1000) {
            ruling.value = static_cast<Value>(static_cast<int>(*value));
        }
    });
    const auto useless = [](const Ruling<Size> &one) {
        return !one.valid || one.value.width <= 0 || one.value.height <= 0;
    };
    if (useless(size)) {
        size.valid = false;
        if (size.policy != Policy::Remember) {
            size.policy = Policy::Unused;
        }
    }
    if (useless(least)) {
        least.value = {1, 1};
        least.valid = true;
    }
    if (useless(most)) {
        most.value = {farthest, farthest};
        most.valid = true;
    }
    if (static_cast<uint32_t>(placing.value) > static_cast<uint32_t>(Placing::Maximising)) {
        placing.value = Placing::Centred;
    }
    level.value = std::min(level.value, 9u);
    guard.value = std::min(guard.value, 4);
    hold.value = std::min(hold.value, 4);
    opacityActive.value = std::min(opacityActive.value, 100);
    opacityInactive.value = std::min(opacityInactive.value, 100);
    m_more = std::ranges::any_of(file.keys(group), [&](std::string_view key) {
        bool known = !key.ends_with("rule") || file.number(group, key, 0) == 0;
        visit([&](const char *own, Policy &) { known = known || key == std::string(own) + "rule"; });
        return !known;
    });
    if (colours.policy != Policy::Unused) {
        colours.value = schemeFile(colours.value);
        if (colours.value.empty()) {
            colours.policy = Policy::Unused;
        }
    }
}

bool Rule::fits(const Subject &subject) const
{
    if (!enabled || (types != std::numeric_limits<uint32_t>::max() && !(types & maskOf(subject.type)))) {
        return false;
    }
    if (!className.fits(wholeClass ? std::string(subject.name) + ' ' + std::string(subject.className) : std::string(subject.className))) {
        return false;
    }
    if (!role.fits(subject.role) || !title.fits(subject.title)) {
        return false;
    }
    return machine.fits(subject.machine) || (subject.local && machine.fits("localhost"));
}

void Rule::visit(const std::function<void(const char *, Policy &)> &visitor)
{
    each([&](auto &ruling, bool) { visitor(ruling.key, ruling.policy); });
}

bool Rule::empty() const
{
    bool used = m_more;
    const_cast<Rule *>(this)->visit([&](const char *, Policy &policy) { used = used || policy != Policy::Unused; });
    return !used;
}

template<typename T>
bool Rulings::remember(Ruling<T> Rule::*what, const T &value, std::vector<RuleChange> &changes) const
{
    bool changed = false;
    for (const auto &rule : m_rules) {
        Ruling<T> &ruling = (*rule).*what;
        if (ruling.policy == Policy::Remember && (!ruling.valid || !same(ruling.value, value))) {
            ruling.value = value;
            ruling.valid = true;
            changes.push_back({rule->group, ruling.key, textOf(value)});
            changed = true;
        }
    }
    return changed;
}
template bool Rulings::remember(Ruling<bool> Rule::*, const bool &, std::vector<RuleChange> &) const;
template bool Rulings::remember(Ruling<int> Rule::*, const int &, std::vector<RuleChange> &) const;
template bool Rulings::remember(Ruling<Point> Rule::*, const Point &, std::vector<RuleChange> &) const;
template bool Rulings::remember(Ruling<Size> Rule::*, const Size &, std::vector<RuleChange> &) const;
template bool Rulings::remember(Ruling<std::string> Rule::*, const std::string &, std::vector<RuleChange> &) const;
template bool Rulings::remember(Ruling<std::vector<std::string>> Rule::*, const std::vector<std::string> &, std::vector<RuleChange> &) const;

bool Rulings::remembers() const
{
    return std::ranges::any_of(m_rules, [](const auto &rule) {
        bool any = false;
        rule->visit([&](const char *, Policy &policy) { any = any || policy == Policy::Remember; });
        return any;
    });
}

void Rulings::discard(bool closing, std::vector<RuleChange> &changes) const
{
    for (const auto &rule : m_rules) {
        const size_t before = changes.size();
        rule->visit([&](const char *key, Policy &policy) {
            if (policy == Policy::ApplyNow || (closing && policy == Policy::ForceForNow)) {
                policy = Policy::Unused;
                changes.push_back({rule->group, std::string(key) + "rule", ""});
            }
        });
        if (changes.size() > before && rule->empty()) {
            changes.resize(before);
            changes.push_back({rule->group, "", ""});
        }
    }
}

RuleBook RuleBook::read(const Settings &file)
{
    std::vector<std::string> groups = file.list("General", "rules");
    if (groups.empty()) {
        const double count = std::clamp(file.number("General", "count", 0), 0.0, static_cast<double>(mostRules));
        for (int number = 1; number <= count; ++number) {
            groups.push_back(std::to_string(number));
        }
    }
    RuleBook book;
    for (std::string &group : groups) {
        if (book.m_rules.size() < mostRules) {
            auto rule = std::make_shared<Rule>(std::move(group), file);
            if (rule->enabled && !rule->empty()) {
                book.m_rules.push_back(std::move(rule));
            }
        }
    }
    return book;
}

Rulings RuleBook::find(const Subject &subject) const
{
    Rulings rulings;
    std::ranges::copy_if(m_rules, std::back_inserter(rulings.m_rules), [&](const auto &rule) { return rule->fits(subject); });
    return rulings;
}

bool RuleBook::mindsTitles() const
{
    return std::ranges::any_of(m_rules, [](const auto &rule) { return rule->title.minds(); });
}

void RuleBook::clean()
{
    std::erase_if(m_rules, [](const auto &rule) { return rule->empty(); });
}
}
