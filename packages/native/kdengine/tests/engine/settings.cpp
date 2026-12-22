// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "settings.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

using namespace kdengine;

namespace
{
std::filesystem::path temporaryFolder()
{
    const auto folder = std::filesystem::temp_directory_path() / ("kdengine-settings-" + std::to_string(getpid()) + "-" + std::to_string(std::rand()));
    std::filesystem::create_directories(folder);
    return folder;
}

std::string write(const std::filesystem::path &folder, const std::string &name, const std::string &content)
{
    const auto file = folder / name;
    std::ofstream stream(file, std::ios::binary);
    stream << content;
    return file.string();
}
}

CASE("later files win, missing files are skipped, empty group name is legal")
{
    const auto folder = temporaryFolder();
    const std::string weakest = write(folder, "a", "Outside=1\n[Group]\nKey=weak\n");
    const std::string middle = write(folder, "b", "[Group]\nKey=middle\n");
    const std::string strongest = write(folder, "c", "[Group]\nKey=strong\n");
    const Settings settings = Settings::read({weakest, folder / "missing", middle, strongest});
    CHECK(settings.text("", "Outside") == std::string("1"));
    CHECK(settings.text("Group", "Key") == std::string("strong"));
    CHECK(!settings.text("Group", "Absent").has_value());
    CHECK(settings.text("Group", "Absent", "fallback") == std::string("fallback"));
    std::filesystem::remove_all(folder);
}

CASE("group names are literal and brackets are removed")
{
    const auto folder = temporaryFolder();
    const std::string file = write(folder, "a", "[A][B]\nKey=value\n");
    const Settings settings = Settings::read({file});
    CHECK(settings.text("A][B", "Key") == std::string("value"));
    CHECK(!settings.text("A", "Key").has_value());
    std::filesystem::remove_all(folder);
}

CASE("spaces are cut and comments are ignored")
{
    const auto folder = temporaryFolder();
    const std::string file = write(folder, "a", "# top\n  [Group]  \n  Key  =  value  \n\t# another\n");
    const Settings settings = Settings::read({file});
    CHECK(settings.text("Group", "Key") == std::string("value"));
    std::filesystem::remove_all(folder);
}

CASE("language keys are skipped")
{
    const auto folder = temporaryFolder();
    const std::string file = write(folder, "a", "[Group]\nKey[de]=Wert\nKey=en\n");
    const Settings settings = Settings::read({file});
    CHECK(!settings.text("Group", "Key[de]").has_value());
    CHECK(settings.text("Group", "Key") == std::string("en"));
    std::filesystem::remove_all(folder);
}

CASE("values use escapes")
{
    const auto folder = temporaryFolder();
    const std::string file = write(folder, "a", "[Group]\nKey=one\\stwo\\tthree\\nfour\\\\five\\x41six\\q\n");
    const Settings settings = Settings::read({file});
    CHECK(settings.text("Group", "Key") == std::string("one two\tthree\nfour\\fiveAsix\\q"));
    std::filesystem::remove_all(folder);
}

CASE("immutable keys, groups and files win over later files")
{
    const auto folder = temporaryFolder();
    const std::string first = write(folder, "a", "[Group]\nKey[$i]=first\nOther=1\n[Locked][$i]\nInside=one\n");
    const std::string second = write(folder, "b", "[Group]\nKey=second\nOther=2\n[Locked]\nInside=two\n");
    const Settings settings = Settings::read({first, second});
    CHECK(settings.text("Group", "Key") == std::string("first"));
    CHECK(settings.text("Group", "Other") == std::string("2"));
    CHECK(settings.text("Locked", "Inside") == std::string("one"));
    const std::string whole = write(folder, "c", "[$i]\nKey=weak\n[Group]\nNew=value\n");
    const std::string after = write(folder, "d", "Key=later\n[Group]\nNew=later\nNew[$d]\nOther=later\n");
    const Settings fixed = Settings::read({whole, after});
    CHECK(fixed.text("", "Key") == std::string("weak"));
    CHECK(fixed.text("Group", "New") == std::string("value"));
    CHECK(!fixed.text("Group", "Other").has_value());
    std::filesystem::remove_all(folder);
}

CASE("keys are deleted")
{
    const auto folder = temporaryFolder();
    const std::string file = write(folder, "a", "[Group]\nKey=value\nKey[$d]\nOther=1\n");
    const Settings settings = Settings::read({file});
    CHECK(!settings.text("Group", "Key").has_value());
    CHECK(settings.text("Group", "Other") == std::string("1"));
    const std::string later = write(folder, "b", "[Group]\nOther[$d]\n");
    CHECK(!Settings::read({file, later}).text("Group", "Other").has_value());
    std::filesystem::remove_all(folder);
}

CASE("names of the environment are filled in only where the file asks for it")
{
    const auto folder = temporaryFolder();
    setenv("KDP_TEST_PLACE", "/some/place", 1);
    const std::string file = write(folder, "a",
                                   "[Group]\nOne[$e]=$KDP_TEST_PLACE/a\nTwo[$ie]=${KDP_TEST_PLACE}b$$\nPlain=$KDP_TEST_PLACE\n"
                                   "Broken[$e]=${KDP_TEST\n");
    const std::string later = write(folder, "b", "[Group]\nOne=x\nTwo=x\n");
    const Settings settings = Settings::read({file});
    CHECK(settings.text("Group", "One") == std::string("/some/place/a"));
    CHECK(settings.text("Group", "Two") == std::string("/some/placeb$"));
    CHECK(settings.text("Group", "Plain") == std::string("$KDP_TEST_PLACE"));
    CHECK(settings.text("Group", "Broken") == std::string("${KDP_TEST"));
    CHECK(Settings::read({file, later}).text("Group", "One") == std::string("x"));
    CHECK(Settings::read({file, later}).text("Group", "Two") == std::string("/some/placeb$"));
    std::filesystem::remove_all(folder);
}

CASE("flags accept the known words in any case")
{
    const auto folder = temporaryFolder();
    const std::string file = write(folder, "a",
                                   "[Group]\nT1=TRUE\nT2=On\nT3=Yes\nT4=1\nF1=false\nF2=OFF\nF3=no\nF4=0\nBad=maybe\n");
    const Settings settings = Settings::read({file});
    for (const char *key : {"T1", "T2", "T3", "T4"}) {
        CHECK(settings.flag("Group", key, false));
    }
    for (const char *key : {"F1", "F2", "F3", "F4"}) {
        CHECK(!settings.flag("Group", key, true));
    }
    CHECK(settings.flag("Group", "Bad", true));
    CHECK(!settings.flag("Group", "Absent", false));
    std::filesystem::remove_all(folder);
}

CASE("numbers use a point and reject garbage")
{
    const auto folder = temporaryFolder();
    const std::string file = write(folder, "a", "[Group]\nOne=1.5\nWhole=-3\nComma=1,5\nGarbage=abc\nHalf=1.5x\n");
    const Settings settings = Settings::read({file});
    NEAR(settings.number("Group", "One", 0), 1.5, 1e-12);
    NEAR(settings.number("Group", "Whole", 0), -3, 1e-12);
    NEAR(settings.number("Group", "Comma", 7), 7, 1e-12);
    NEAR(settings.number("Group", "Garbage", 8), 8, 1e-12);
    NEAR(settings.number("Group", "Half", 6), 6, 1e-12);
    NEAR(settings.number("Group", "Absent", 9), 9, 1e-12);
    std::filesystem::remove_all(folder);
}

CASE("lists split at commas and keep escaped commas")
{
    const auto folder = temporaryFolder();
    const std::string file = write(folder, "a", "[Group]\nOne=a,b\nEscaped=a\\,b,c\nEmpty=\n");
    const Settings settings = Settings::read({file});
    CHECK((settings.list("Group", "One") == std::vector<std::string>{"a", "b"}));
    CHECK((settings.list("Group", "Escaped") == std::vector<std::string>{"a,b", "c"}));
    CHECK(settings.list("Group", "Empty").empty());
    CHECK(settings.list("Group", "Absent").empty());
    std::filesystem::remove_all(folder);
}

CASE("the places go from the system to the user")
{
    setenv("XDG_CONFIG_DIRS", "/first:relative:/second", 1);
    setenv("XDG_CONFIG_HOME", "/mine", 1);
    CHECK((Settings::places("kwinrc") == std::vector<std::string>{"/second/kwinrc", "/first/kwinrc", "/mine/kwinrc"}));
    unsetenv("XDG_CONFIG_DIRS");
    unsetenv("XDG_CONFIG_HOME");
    setenv("HOME", "/home/someone", 1);
    CHECK((Settings::places("kwinrc") == std::vector<std::string>{"/etc/xdg/kwinrc", "/home/someone/.config/kwinrc"}));
}

CASE("broken bytes and files that are too large do no harm")
{
    const auto folder = temporaryFolder();
    const std::string broken = write(folder, "a", "[Group\nA=1\n[Group]\nKey=\xff\xfe\\x4\\\n]\n=\n[$d]=1\nLast=1");
    const Settings settings = Settings::read({broken});
    CHECK(settings.text("Group", "Key") == std::string("\xff\xfe\\x4\\"));
    CHECK(settings.text("Group", "Last") == std::string("1"));
    const std::string large = write(folder, "b", "[Group]\nKey=large\n" + std::string(4 * 1024 * 1024, '#'));
    CHECK(!Settings::read({large}).text("Group", "Key").has_value());
    std::filesystem::remove_all(folder);
}

CHECK_MAIN
