// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "server/rules.h"
#include "settings.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unistd.h>

using namespace kengine;

namespace
{
const auto folder = std::filesystem::temp_directory_path() / ("kengine-rules-" + std::to_string(getpid()));

RuleBook from(const std::string &content)
{
    std::filesystem::create_directories(folder);
    std::ofstream(folder / "rc") << content;
    RuleBook book = RuleBook::read(Settings::read({(folder / "rc").string()}));
    std::filesystem::remove_all(folder);
    return book;
}

RuleBook one(const std::string &lines)
{
    return from("[General]\ncount=1\nrules=a\n[a]\n" + lines);
}

bool stands(const std::optional<Point> &point, float x, float y)
{
    return point && point->x == x && point->y == y;
}

bool hits(const std::string &lines, const Subject &subject)
{
    return !one(lines + "\naboverule=2\nabove=true\n").find(subject).empty();
}
}

CASE("a window is found by its class, name, role, title, machine and type")
{
    const Subject files{.name = "kernora-files", .className = "org.kernora.files", .role = "browser#1", .machine = "work", .title = "Home — Files"};
    CHECK(hits("", files));
    CHECK(hits("wmclass=org.kernora.files\nwmclassmatch=1", files));
    CHECK(!hits("wmclass=org.kernora.file\nwmclassmatch=1", files));
    CHECK(hits("wmclass=kernora.file\nwmclassmatch=2", files));
    CHECK(!hits("wmclass=Kernora\nwmclassmatch=2", files));
    CHECK(hits("wmclass=nothing\nwmclassmatch=0", files));
    CHECK(hits("wmclass=kernora-files org.kernora.files\nwmclassmatch=1\nwmclasscomplete=true", files));
    CHECK(!hits("wmclass=org.kernora.files\nwmclassmatch=1\nwmclasscomplete=true", files));
    CHECK(hits("wmclass=^org\\\\.kernora\\\\.(files|editor)$\nwmclassmatch=3", files));
    CHECK(!hits("wmclass=^kernora\nwmclassmatch=3", files));
    CHECK(!hits("wmclass=(\nwmclassmatch=3", files));
    CHECK(hits("windowrole=browser\nwindowrolematch=2", files));
    CHECK(!hits("windowrole=browser\nwindowrolematch=1", files));
    CHECK(hits("title=— Files$\ntitlematch=3", files));
    CHECK(!hits("title=Trash\ntitlematch=2", files));
    CHECK(hits("clientmachine=WORK\nclientmachinematch=1", files));
    CHECK(!hits("clientmachine=localhost\nclientmachinematch=1", files));
    Subject here = files;
    here.local = true;
    CHECK(hits("clientmachine=localhost\nclientmachinematch=1", here));
    CHECK(hits("types=1", files));
    CHECK(!hits("types=32", files));
    Subject dialog = files;
    dialog.type = WindowType::Dialog;
    CHECK(hits("types=33", dialog));
    CHECK(!hits("types=1", dialog));
    CHECK(!hits("Enabled=false", files));
}

CASE("a cruel pattern or title does not stop the engine")
{
    const std::string title(100'000, 'a');
    CHECK(!hits("title=^(a+)+$\ntitlematch=3", {.title = title + "!"}));
    CHECK(!hits("title=^(a|aa)+$\ntitlematch=3", {.title = title + "!"}));
    const std::string broken = "ab\xff\xfe\xc3";
    CHECK(hits("title=^ab\ntitlematch=3", {.title = broken}));
    CHECK(!hits("title=[\ntitlematch=3", {.title = broken}));
}

CASE("the policies say when a rule counts")
{
    const auto above = [](int policy, bool first) {
        return one("above=true\naboverule=" + std::to_string(policy)).find({}).of(&Rule::above, first);
    };
    for (const int policy : {0, 1, 7, -2}) {
        CHECK(!above(policy, false) && !above(policy, true));
    }
    for (const int policy : {2, 5, 6}) {
        CHECK(above(policy, false) == true && above(policy, true) == true);
    }
    for (const int policy : {3, 4}) {
        CHECK(!above(policy, false) && above(policy, true) == true);
    }
    const auto least = [](int policy) { return one("minsize=300,200\nminsizerule=" + std::to_string(policy)).find({}).of(&Rule::least, true); };
    CHECK(!least(1) && !least(3) && !least(4) && !least(5));
    CHECK(least(2) == Size(300, 200) && least(6) == Size(300, 200));
}

CASE("the first rule that speaks of a property decides")
{
    const Rulings rulings = from("[General]\nrules=a,b,c\ncount=3\n[a]\nskiptaskbarrule=2\nskiptaskbar=true\n[b]\naboverule=1\nskiptaskbarrule=2\nskiptaskbar=false\n"
                                 "[c]\naboverule=2\nabove=true\nbelowrule=2\nbelow=false\n").find({});
    CHECK(rulings.of(&Rule::notInTaskBar) == true);
    CHECK(!rulings.of(&Rule::above));
    CHECK(rulings.of(&Rule::below) == false);
    CHECK(!rulings.of(&Rule::fullScreen));
}

CASE("values without sense are not used")
{
    CHECK(!one("size=0,0\nsizerule=2").find({}).of(&Rule::size));
    CHECK(!one("size=many\nsizerule=2").find({}).of(&Rule::size));
    CHECK(one("size=640,480\nsizerule=2").find({}).of(&Rule::size) == Size(640, 480));
    CHECK(!one("position=5\npositionrule=2").find({}).of(&Rule::position));
    CHECK(stands(one("position=-5,7\npositionrule=2").find({}).of(&Rule::position), -5, 7));
    CHECK(one("minsizerule=2").find({}).of(&Rule::least) == Size(1, 1));
    CHECK(one("maxsize=0,0\nmaxsizerule=2").find({}).of(&Rule::most) == Size(32767, 32767));
    CHECK(one("placement=99\nplacementrule=2").find({}).of(&Rule::placing) == Placing::Centred);
    CHECK(one("placement=7\nplacementrule=2").find({}).of(&Rule::placing) == Placing::UnderPointer);
    CHECK(one("layer=70\nlayerrule=2").find({}).of(&Rule::level) == 9u);
    CHECK(one("opacityactive=300\nopacityactiverule=2").find({}).of(&Rule::opacityActive) == 100);
    CHECK((one("desktops=one,two\ndesktopsrule=3").find({}).of(&Rule::desktops, true) == std::vector<std::string>{"one", "two"}));
    CHECK(!one("decocolor=NoSuchScheme\ndecocolorrule=2").find({}).of(&Rule::colours));
}

CASE("the scheme of the title bar is found by its name")
{
    std::filesystem::create_directories(folder / "share/color-schemes");
    std::ofstream(folder / "share/color-schemes/Sea.colors") << "\n";
    setenv("XDG_DATA_HOME", (folder / "share").c_str(), 1);
    CHECK(one("decocolor=Sea\ndecocolorrule=2").find({}).of(&Rule::colours) == (folder / "share/color-schemes/Sea.colors").string());
    std::filesystem::create_directories(folder / "share/color-schemes");
    CHECK(!one("decocolor=../color-schemes/Sea\ndecocolorrule=2").find({}).of(&Rule::colours));
    unsetenv("XDG_DATA_HOME");
}

CASE("old files number their rules")
{
    const RuleBook book = from("[General]\ncount=2\n[1]\nwmclass=a\nwmclassmatch=1\naboverule=2\nabove=true\n[2]\nwmclass=b\nwmclassmatch=1\nbelowrule=2\nbelow=true\n[3]\nfullscreenrule=2\nfullscreen=true\n");
    CHECK(book.find({.className = "a"}).of(&Rule::above) == true);
    CHECK(book.find({.className = "b"}).of(&Rule::below) == true);
    CHECK(!book.find({.className = "b"}).of(&Rule::fullScreen));
    CHECK(from("[General]\ncount=1e300\n").empty());
    CHECK(from("").empty());
}

CASE("rules for once are used up, and a rule that says nothing more goes")
{
    std::vector<RuleChange> changes;
    RuleBook book = from("[General]\nrules=a,b,c\n[a]\naboverule=5\nabove=true\nbelowrule=6\nbelow=true\n[b]\naboverule=5\nabove=true\n[c]\naboverule=5\nabove=true\nshortcutrule=2\nshortcut=Meta+J\n");
    const Rulings rulings = book.find({});
    rulings.discard(false, changes);
    CHECK((changes == std::vector<RuleChange>{{"a", "aboverule", ""}, {"b", "", ""}, {"c", "aboverule", ""}}));
    CHECK(!rulings.of(&Rule::above) && rulings.of(&Rule::below) == true);
    changes.clear();
    rulings.discard(false, changes);
    CHECK(changes.empty());
    rulings.discard(true, changes);
    CHECK((changes == std::vector<RuleChange>{{"a", "", ""}}));
    book.clean();
    CHECK(!book.empty());
}

CASE("a rule keeps what the window was given last")
{
    std::vector<RuleChange> changes;
    const RuleBook book = one("positionrule=4\nsizerule=4\nabove=true\naboverule=4\nbelowrule=2\nbelow=true\ndesktopsrule=4\n");
    const Rulings rulings = book.find({});
    CHECK(rulings.remembers());
    CHECK(!rulings.of(&Rule::position, true));
    CHECK(rulings.remember(&Rule::position, Point{10.4f, 20}, changes));
    CHECK(rulings.remember(&Rule::size, Size{640, 480}, changes));
    CHECK(!rulings.remember(&Rule::above, true, changes));
    CHECK(!rulings.remember(&Rule::below, false, changes));
    CHECK(rulings.remember(&Rule::desktops, {"one", "two"}, changes));
    CHECK((changes == std::vector<RuleChange>{{"a", "position", "10,20"}, {"a", "size", "640,480"}, {"a", "desktops", "one,two"}}));
    CHECK(!rulings.remember(&Rule::position, Point{10, 20.3f}, changes));
    CHECK(stands(book.find({}).of(&Rule::position, true), 10.4f, 20));
    CHECK(!book.find({}).of(&Rule::position, false));
    CHECK(!one("aboverule=2").find({}).remembers());
}

CASE("the usual place for new windows is read")
{
    const auto placing = [](const std::string &value) {
        std::filesystem::create_directories(folder);
        std::ofstream(folder / "rc") << "[Windows]\nPlacement=" << value << "\n";
        const Placing result = placingOf(Settings::read({(folder / "rc").string()}));
        std::filesystem::remove_all(folder);
        return result;
    };
    CHECK(placing("Centered") == Placing::Centred);
    CHECK(placing("nonsense") == Placing::Centred);
    CHECK(placing("UnderMouse") == Placing::UnderPointer);
    CHECK(placing("Maximizing") == Placing::Maximising);
    CHECK(placing("Default") == Placing::Smart);
    CHECK(placingOf(Settings::read({})) == Placing::Centred);
}

CHECK_MAIN
