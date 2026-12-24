// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../effects/theatre.h"
#include "../geometry.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct pcre2_real_code_8;

namespace kengine
{
class Settings;

enum class Placing : uint32_t {
    Nowhere,
    Usual,
    Unknown,
    Random,
    Smart,
    Centred,
    Cornered,
    UnderPointer,
    OverParent,
    Maximising,
};
Placing placingOf(const Settings &kwinrc);

enum class Policy : uint32_t {
    Unused,
    LeftAlone,
    Force,
    Apply,
    Remember,
    ApplyNow,
    ForceForNow,
};

template<typename T>
struct Ruling {
    const char *key = nullptr;
    T value{};
    Policy policy = Policy::Unused;
    bool valid = true;

    bool counts(bool first) const
    {
        return valid && (policy == Policy::Force || policy == Policy::ApplyNow || policy == Policy::ForceForNow || (first && policy > Policy::LeftAlone));
    }
};

struct Subject {
    std::string_view name;
    std::string_view className;
    std::string_view role;
    std::string_view machine;
    bool local = false;
    std::string_view title;
    WindowType type = WindowType::Normal;
};

class Wording
{
public:
    enum Kind : uint32_t { Any, Exact, Part, Pattern };

    Wording() = default;
    Wording(std::string text, uint32_t kind);
    bool fits(std::string_view text) const;
    bool minds() const { return m_kind != Any; }

private:
    std::string m_text;
    uint32_t m_kind = Any;
    std::shared_ptr<pcre2_real_code_8> m_pattern;
};

struct Rule {
    Rule(std::string group, const Settings &file);
    bool fits(const Subject &subject) const;
    bool empty() const;
    void visit(const std::function<void(const char *key, Policy &policy)> &visitor);

    std::string group;
    bool enabled = true;
    Wording className;
    bool wholeClass = false;
    Wording role;
    Wording title;
    Wording machine;
    uint32_t types = 0;

    Ruling<Placing> placing{"placement"};
    Ruling<Point> position{"position"};
    Ruling<Size> size{"size"};
    Ruling<Size> least{"minsize"};
    Ruling<Size> most{"maxsize"};
    Ruling<int> opacityActive{"opacityactive"};
    Ruling<int> opacityInactive{"opacityinactive"};
    Ruling<bool> ignoresPlace{"ignoregeometry"};
    Ruling<std::vector<std::string>> desktops{"desktops"};
    Ruling<int> screen{"screen"};
    Ruling<bool> maximisedAlong{"maximizevert"};
    Ruling<bool> maximisedAcross{"maximizehoriz"};
    Ruling<bool> minimised{"minimize"};
    Ruling<bool> notInTaskBar{"skiptaskbar"};
    Ruling<bool> notInPager{"skippager"};
    Ruling<bool> notInSwitcher{"skipswitcher"};
    Ruling<bool> above{"above"};
    Ruling<bool> below{"below"};
    Ruling<bool> fullScreen{"fullscreen"};
    Ruling<bool> bare{"noborder"};
    Ruling<std::string> colours{"decocolor"};
    Ruling<bool> takesKeys{"acceptfocus"};
    Ruling<bool> closable{"closeable"};
    Ruling<bool> noShortcuts{"disableglobalshortcuts"};
    Ruling<std::string> app{"desktopfile"};
    Ruling<std::string> shortcut{"shortcut"};
    Ruling<uint32_t> level{"layer"};
    Ruling<int> guard{"fsplevel"};
    Ruling<int> hold{"fpplevel"};

private:
    template<typename Visitor>
    void each(Visitor &&visitor);
    bool m_more = false;
};

struct RuleChange {
    std::string group;
    std::string key;
    std::string value;
    bool operator==(const RuleChange &) const = default;
};

class Rulings
{
public:
    template<typename T>
    std::optional<T> of(Ruling<T> Rule::*what, bool first = false) const
    {
        for (const auto &rule : m_rules) {
            const Ruling<T> &ruling = (*rule).*what;
            if (ruling.policy != Policy::Unused) {
                return ruling.counts(first) ? std::optional(ruling.value) : std::nullopt;
            }
        }
        return std::nullopt;
    }
    template<typename T>
    bool remember(Ruling<T> Rule::*what, const T &value, std::vector<RuleChange> &changes) const;
    bool remembers() const;
    bool empty() const { return m_rules.empty(); }
    bool operator==(const Rulings &) const = default;
    void discard(bool closing, std::vector<RuleChange> &changes) const;

private:
    friend class RuleBook;
    std::vector<std::shared_ptr<Rule>> m_rules;
};

struct Remembered {
    std::optional<Point> position;
    std::optional<Size> size;
    std::optional<std::vector<std::string>> desktops;
    std::optional<int> screen;
    std::optional<bool> maximisedAlong;
    std::optional<bool> maximisedAcross;
    std::optional<bool> minimised;
    std::optional<bool> notInTaskBar;
    std::optional<bool> notInPager;
    std::optional<bool> notInSwitcher;
    std::optional<bool> above;
    std::optional<bool> below;
    std::optional<bool> fullScreen;
    std::optional<bool> bare;
    std::optional<std::string> app;
    std::optional<std::string> shortcut;
};

class RuleBook
{
public:
    static RuleBook read(const Settings &file);
    Rulings find(const Subject &subject) const;
    void clean();
    bool mindsTitles() const;
    bool empty() const { return m_rules.empty(); }

private:
    std::vector<std::shared_ptr<Rule>> m_rules;
};
}
