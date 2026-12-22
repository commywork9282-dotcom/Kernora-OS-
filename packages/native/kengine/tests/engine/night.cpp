// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "night.h"

#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <unistd.h>
#include <vector>

using namespace kengine;

namespace
{
constexpr Milliseconds second = 1000;
constexpr Milliseconds minute = 60 * second;
constexpr Milliseconds hour = 60 * minute;
constexpr Milliseconds day = 24 * hour;

Milliseconds at(int year, int month, int date, int hourOfDay, int minuteOfHour, int secondOfMinute)
{
    const int y = year - (month <= 2 ? 1 : 0);
    const int era = (y >= 0 ? y : y - 399) / 400;
    const int yearOfEra = y - era * 400;
    const int shifted = month > 2 ? month - 3 : month + 9;
    const int dayOfYear = (153 * shifted + 2) / 5 + date - 1;
    const int dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    const int64_t days = static_cast<int64_t>(era) * 146097 + dayOfEra - 719468;
    return days * day + static_cast<Milliseconds>(hourOfDay) * hour + static_cast<Milliseconds>(minuteOfHour) * minute +
           static_cast<Milliseconds>(secondOfMinute) * second;
}

Settings readFile(const std::string &name, const std::string &content)
{
    const auto file = std::filesystem::temp_directory_path() / ("kengine-night-" + std::to_string(getpid()) + "-" + name);
    std::ofstream(file, std::ios::binary) << content;
    const Settings settings = Settings::read({file.string()});
    std::filesystem::remove(file);
    return settings;
}

Settings nightFile(const std::string &name, const std::string &content)
{
    return readFile(name, "[NightColor]\n" + content);
}

bool close(Milliseconds actual, Milliseconds wanted, Milliseconds allowed)
{
    return actual >= wanted - allowed && actual <= wanted + allowed;
}

NightHabits timesHabits(int morning, int evening, int transition)
{
    NightHabits habits;
    habits.active = true;
    habits.mode = NightMode::Times;
    habits.morning = morning;
    habits.evening = evening;
    habits.transition = transition;
    return habits;
}
}

CASE("empty settings give the usual night light habits")
{
    const NightHabits habits = NightHabits::read(Settings{});
    CHECK(!habits.active);
    CHECK(habits.mode == NightMode::Automatic);
    CHECK(habits.day == 6500);
    CHECK(habits.night == 4500);
    CHECK(habits.latitude == 0);
    CHECK(habits.longitude == 0);
    CHECK(habits.morning == 6 * 3600);
    CHECK(habits.evening == 18 * 3600);
    CHECK(habits.transition == 1800);
}

CASE("mode reads words and numbers")
{
    struct Value {
        const char *text;
        NightMode mode;
    };
    const std::vector<Value> values{{"Automatic", NightMode::Automatic}, {"Location", NightMode::Location},
                                    {"Times", NightMode::Times},       {"Constant", NightMode::Constant},
                                    {"0", NightMode::Automatic},       {"1", NightMode::Location},
                                    {"2", NightMode::Times},           {"3", NightMode::Constant},
                                    {"automatic", NightMode::Automatic}, {"Somewhere", NightMode::Automatic},
                                    {"4", NightMode::Automatic},       {"", NightMode::Automatic}};
    for (const Value &value : values) {
        const std::string content = std::string("Mode=") + value.text + "\n";
        CHECK(NightHabits::read(nightFile("mode", content)).mode == value.mode);
    }
}

CASE("active reads like the other flags")
{
    CHECK(NightHabits::read(nightFile("active", "Active=true\n")).active);
    CHECK(NightHabits::read(nightFile("active", "Active=1\n")).active);
    CHECK(!NightHabits::read(nightFile("active", "Active=false\n")).active);
    CHECK(!NightHabits::read(nightFile("active", "Active=maybe\n")).active);
}

CASE("temperatures are forced into the range and bad ones use the usual")
{
    NightHabits habits = NightHabits::read(nightFile("temp", "DayTemperature=6000\nNightTemperature=3000\n"));
    CHECK(habits.day == 6000);
    CHECK(habits.night == 3000);
    habits = NightHabits::read(nightFile("temp", "DayTemperature=99999\nNightTemperature=5\n"));
    CHECK(habits.day == 6500);
    CHECK(habits.night == 1000);
    habits = NightHabits::read(nightFile("temp", "DayTemperature=1000\nNightTemperature=6500\n"));
    CHECK(habits.day == 1000);
    CHECK(habits.night == 6500);
    for (const char *bad : {"warm", "6000.5", "", "-", "6500k", "6e3"}) {
        habits = NightHabits::read(nightFile("temp", std::string("DayTemperature=") + bad + "\nNightTemperature=" + bad + "\n"));
        CHECK(habits.day == 6500);
        CHECK(habits.night == 4500);
    }
}

CASE("automatic reads the automatic coordinates and location the fixed ones")
{
    const Settings automatic = nightFile("coords", "LatitudeAuto=50.45\nLongitudeAuto=30.52\nLatitudeFixed=-33.87\nLongitudeFixed=151.21\n");
    NightHabits habits = NightHabits::read(automatic);
    CHECK(habits.mode == NightMode::Automatic);
    CHECK(habits.latitude == 50.45);
    CHECK(habits.longitude == 30.52);
    const Settings location = nightFile("coords", "Mode=Location\nLatitudeAuto=50.45\nLongitudeAuto=30.52\nLatitudeFixed=-33.87\nLongitudeFixed=151.21\n");
    habits = NightHabits::read(location);
    CHECK(habits.latitude == -33.87);
    CHECK(habits.longitude == 151.21);
    const Settings times = nightFile("coords", "Mode=Times\nLatitudeFixed=10\nLongitudeFixed=20\nLatitudeAuto=30\nLongitudeAuto=40\n");
    habits = NightHabits::read(times);
    CHECK(habits.latitude == 10);
    CHECK(habits.longitude == 20);
    habits = NightHabits::read(nightFile("coords", "Mode=Location\nLatitudeAuto=50.45\nLongitudeAuto=30.52\n"));
    CHECK(habits.latitude == 0);
    CHECK(habits.longitude == 0);
}

CASE("bad coordinates zero both")
{
    struct Value {
        const char *latitude;
        const char *longitude;
        bool kept;
    };
    const std::vector<Value> values{{"89.9", "179.9", true},   {"-89.9", "-179.9", true}, {"0", "0", true},
                                    {"90.1", "0", false},     {"-90.1", "0", false},   {"0", "180.1", false},
                                    {"0", "-180.1", false},   {"nan", "10", false},    {"10", "nan", false},
                                    {"inf", "10", false},     {"-inf", "10", false},   {"10", "-inf", false},
                                    {"1e999", "10", false},   {"abc", "10", false},    {"", "", false},
                                    {"50,45", "30,52", false}, {"50.45x", "30.52", false}, {"50.45", "", false}};
    for (const Value &value : values) {
        const std::string content = std::string("LatitudeFixed=") + value.latitude + "\nLongitudeFixed=" + value.longitude + "\n";
        const NightHabits habits = NightHabits::read(nightFile("coords", content));
        if (value.kept) {
            const double wantLat = std::strtod(value.latitude, nullptr);
            const double wantLon = std::strtod(value.longitude, nullptr);
            CHECK(habits.latitude == wantLat);
            CHECK(habits.longitude == wantLon);
        } else {
            CHECK(habits.latitude == 0);
            CHECK(habits.longitude == 0);
        }
    }
}

CASE("fixed times and transition are read")
{
    NightHabits habits = NightHabits::read(nightFile("times", "MorningBeginFixed=0700\nEveningBeginFixed=2100\nTransitionTime=45\n"));
    CHECK(habits.morning == 7 * 3600);
    CHECK(habits.evening == 21 * 3600);
    CHECK(habits.transition == 45 * 60);
}

CASE("the day may run over midnight")
{
    const NightHabits habits = NightHabits::read(nightFile("times", "MorningBeginFixed=2200\nEveningBeginFixed=0600\nTransitionTime=30\n"));
    CHECK(habits.morning == 22 * 3600);
    CHECK(habits.evening == 6 * 3600);
    CHECK(habits.transition == 30 * 60);
}

CASE("bad times or transition that leaves no time for a change use the usual")
{
    const std::string usualTimes = "MorningBeginFixed=0600\nEveningBeginFixed=1800\n";
    struct Value {
        const char *morning;
        const char *evening;
        const char *transition;
        bool kept;
    };
    const std::vector<Value> values{{"0600", "0600", "30", false}, {"1200", "0700", "60", false},
                                    {"0700", "1200", "30", true},  {"0600", "1201", "30", true},
                                    {"0600", "1200", "30", false}, {"1800", "0600", "30", false},
                                    {"0600", "1800", "10", true},  {"0600", "1800", "9", true},
                                    {"0600", "1800", "11", true},  {"2400", "1200", "30", false},
                                    {"0060", "1200", "30", false}, {"6:00", "1200", "30", false},
                                    {"060", "1200", "30", false},  {"06000", "1200", "30", false},
                                    {"0630", "1200", "0", false},  {"0630", "1200", "-5", false},
                                    {"0630", "1200", "x", false},  {"0630", "1200", "5.5", false},
                                    {"", "1200", "30", false},     {"0630", "", "30", false},
                                    {"0630", "1200", "", false},   {"0630", "1200", "99999999999", false}};
    for (const Value &value : values) {
        const std::string content =
            usualTimes + "MorningBeginFixed=" + value.morning + "\nEveningBeginFixed=" + value.evening + "\nTransitionTime=" + value.transition + "\n";
        const NightHabits habits = NightHabits::read(nightFile("times", content));
        if (value.kept) {
            const std::string morningText = value.morning;
            const std::string eveningText = value.evening;
            const int morning = std::stoi(morningText.substr(0, 2)) * 3600 + std::stoi(morningText.substr(2)) * 60;
            const int evening = std::stoi(eveningText.substr(0, 2)) * 3600 + std::stoi(eveningText.substr(2)) * 60;
            CHECK(habits.morning == morning);
            CHECK(habits.evening == evening);
            CHECK(habits.transition == std::stoi(value.transition) * 60);
        } else {
            CHECK(habits.morning == 6 * 3600);
            CHECK(habits.evening == 18 * 3600);
            CHECK(habits.transition == 1800);
        }
    }
}

CASE("nonsense in every key gives the usual habits")
{
    const Settings settings = nightFile("nonsense", "Active=maybe\nMode=forever\nDayTemperature=hot\nNightTemperature=cold\n"
                                                     "LatitudeAuto=north\nLongitudeAuto=east\nLatitudeFixed=down\nLongitudeFixed=left\n"
                                                     "MorningBeginFixed=lunch\nEveningBeginFixed=dinner\nTransitionTime=0\n");
    const NightHabits habits = NightHabits::read(settings);
    CHECK(!habits.active);
    CHECK(habits.mode == NightMode::Automatic);
    CHECK(habits.day == 6500);
    CHECK(habits.night == 4500);
    CHECK(habits.latitude == 0);
    CHECK(habits.longitude == 0);
    CHECK(habits.morning == 6 * 3600);
    CHECK(habits.evening == 18 * 3600);
    CHECK(habits.transition == 1800);
}

CASE("constant mode is always night with two zero spans")
{
    NightHabits habits = NightHabits::read(nightFile("constant", "Active=true\nMode=Constant\nDayTemperature=6000\nNightTemperature=3200\n"));
    const NightPlan plan = nightPlan(habits, at(2026, 6, 21, 12, 0, 0), 3 * 3600);
    const Span zero;
    CHECK(!plan.daylight);
    CHECK(plan.before == zero);
    CHECK(plan.next == zero);
    CHECK(plan.target == 3200);
    CHECK(plan.now == 3200);
    habits.active = false;
    const NightPlan off = nightPlan(habits, at(2026, 6, 21, 12, 0, 0), 3 * 3600);
    CHECK(!off.daylight);
    CHECK(off.before == zero);
    CHECK(off.next == zero);
    CHECK(off.target == 3200);
    CHECK(off.now == 6500);
}

CASE("the time zone moves the changes")
{
    const NightHabits habits = timesHabits(6 * 3600, 18 * 3600, 1800);
    for (const int zone : {0, 2, 13, -10}) {
        const Milliseconds midnight = at(2026, 3, 10, 0, 0, 0) - zone * hour;
        const NightPlan plan = nightPlan(habits, midnight + 12 * hour, zone * 3600);
        CHECK(plan.daylight && plan.now == 6500);
        CHECK(plan.before == (Span{midnight + 6 * hour, midnight + 6 * hour + 30 * minute}));
        CHECK(plan.next == (Span{midnight + 18 * hour, midnight + 18 * hour + 30 * minute}));
    }
}

CASE("times over midnight have day from the morning to the evening of the next day")
{
    const NightHabits habits = timesHabits(22 * 3600, 6 * 3600, 1800);
    const Milliseconds instant = at(2026, 6, 21, 1, 0, 0);
    const NightPlan plan = nightPlan(habits, instant, 0);
    CHECK(plan.daylight);
    CHECK(plan.before.begin == at(2026, 6, 20, 22, 0, 0));
    CHECK(plan.before.end == at(2026, 6, 20, 22, 30, 0));
    CHECK(plan.next.begin == at(2026, 6, 21, 6, 0, 0));
    const NightPlan late = nightPlan(habits, at(2026, 6, 21, 12, 0, 0), 0);
    CHECK(!late.daylight);
    CHECK(late.before.begin == at(2026, 6, 21, 6, 0, 0));
    CHECK(late.next.begin == at(2026, 6, 21, 22, 0, 0));
    CHECK(late.next.end == at(2026, 6, 21, 22, 30, 0));
}

CASE("a change is reached one second before its time")
{
    const NightHabits habits = timesHabits(6 * 3600, 18 * 3600, 1800);
    const Milliseconds midnight = at(2026, 3, 10, 0, 0, 0);
    const NightPlan early = nightPlan(habits, midnight + 5 * hour + 59 * minute + 58 * second, 0);
    CHECK(!early.daylight);
    CHECK(early.before.begin == midnight - 6 * hour);
    CHECK(early.next.begin == midnight + 6 * hour);
    const NightPlan atMinus = nightPlan(habits, midnight + 5 * hour + 59 * minute + 59 * second, 0);
    CHECK(atMinus.daylight);
    CHECK(atMinus.before.begin == midnight + 6 * hour);
    CHECK(atMinus.next.begin == midnight + 18 * hour);
    const NightPlan atEvening = nightPlan(habits, midnight + 17 * hour + 59 * minute + 59 * second, 0);
    CHECK(!atEvening.daylight);
    CHECK(atEvening.before.begin == midnight + 18 * hour);
    CHECK(atEvening.next.begin == midnight + 30 * hour);
}

CASE("the temperature moves in a straight line during the change")
{
    const NightHabits habits = timesHabits(6 * 3600, 18 * 3600, 1800);
    const Milliseconds midnight = at(2026, 3, 10, 0, 0, 0);
    const Milliseconds begin = midnight + 6 * hour;
    const NightPlan before = nightPlan(habits, begin - second, 0);
    CHECK(before.now == 4500);
    const NightPlan start = nightPlan(habits, begin, 0);
    CHECK(start.daylight);
    CHECK(start.target == 6500);
    CHECK(start.now == 4500);
    const NightPlan middle = nightPlan(habits, begin + 15 * minute, 0);
    CHECK(middle.now == 5500);
    const NightPlan end = nightPlan(habits, begin + 30 * minute, 0);
    CHECK(end.now == 6500);
    const NightPlan after = nightPlan(habits, begin + 31 * minute, 0);
    CHECK(after.now == 6500);
    const NightPlan eveningStart = nightPlan(habits, midnight + 18 * hour, 0);
    CHECK(eveningStart.daylight == false);
    CHECK(eveningStart.target == 4500);
    CHECK(eveningStart.now == 6500);
    const NightPlan eveningMiddle = nightPlan(habits, midnight + 18 * hour + 15 * minute, 0);
    CHECK(eveningMiddle.now == 5500);
    const NightPlan eveningEnd = nightPlan(habits, midnight + 18 * hour + 30 * minute, 0);
    CHECK(eveningEnd.now == 4500);
}

CASE("the temperature is cut towards zero")
{
    const NightHabits habits = timesHabits(6 * 3600, 18 * 3600, 1800);
    const Milliseconds midnight = at(2026, 3, 10, 0, 0, 0);
    CHECK(nightPlan(habits, midnight + 6 * hour + 899 * second, 0).now == 5498);
    CHECK(nightPlan(habits, midnight + 6 * hour + 1799 * second, 0).now == 6498);
    CHECK(nightPlan(habits, midnight + 18 * hour + 899 * second, 0).now == 5501);
}

CASE("inactive keeps the plan but the temperature is 6500")
{
    NightHabits habits = timesHabits(6 * 3600, 18 * 3600, 1800);
    const Milliseconds midnight = at(2026, 3, 10, 0, 0, 0);
    habits.active = false;
    const NightPlan night = nightPlan(habits, midnight + 2 * hour, 0);
    CHECK(!night.daylight);
    CHECK(night.target == 4500);
    CHECK(night.now == 6500);
    CHECK(night.before.begin == midnight - 6 * hour);
    const NightPlan middle = nightPlan(habits, midnight + 6 * hour + 15 * minute, 0);
    CHECK(middle.daylight);
    CHECK(middle.target == 6500);
    CHECK(middle.now == 6500);
    const NightPlan evening = nightPlan(habits, midnight + 18 * hour + 15 * minute, 0);
    CHECK(evening.target == 4500);
    CHECK(evening.now == 6500);
}

CASE("the sun rises and sets when the tables say")
{
    struct Place {
        const char *name;
        double latitude;
        double longitude;
        int offset;
        int month;
        int date;
        Milliseconds dawn;
        Milliseconds rise;
        Milliseconds set;
        Milliseconds dusk;
    };
    for (const Place &place : {
             Place{"Kyiv in June", 50.45, 30.52, 3, 6, 21, 4 * hour + 3 * minute, 4 * hour + 47 * minute, 21 * hour + 13 * minute, 21 * hour + 56 * minute},
             Place{"Kyiv in December", 50.45, 30.52, 2, 12, 21, 7 * hour + 18 * minute, 7 * hour + 56 * minute, 15 * hour + 56 * minute, 16 * hour + 34 * minute},
             Place{"Sydney in June", -33.87, 151.21, 10, 6, 21, 6 * hour + 33 * minute, 7 * hour, 16 * hour + 54 * minute, 17 * hour + 22 * minute},
             Place{"the equator in March", 0, 0, 0, 3, 20, 5 * hour + 44 * minute, 6 * hour + 4 * minute, 18 * hour + 11 * minute, 18 * hour + 32 * minute},
             Place{"Honolulu in June", 21.31, -157.86, -10, 6, 21, 5 * hour + 26 * minute, 5 * hour + 50 * minute, 19 * hour + 16 * minute, 19 * hour + 40 * minute},
         }) {
        const Milliseconds offset = place.offset * hour;
        const Milliseconds midnight = at(2026, place.month, place.date, 0, 0, 0) - offset;
        const Span morning = sunSpan(midnight + 12 * hour, place.offset * 3600, place.latitude, place.longitude, true);
        const Span evening = sunSpan(midnight + 12 * hour, place.offset * 3600, place.latitude, place.longitude, false);
        const auto agrees = [&](Milliseconds one, Milliseconds wanted, Milliseconds allowed) {
            if (!close(one - midnight, wanted, allowed)) {
                check::fail(__FILE__, __LINE__, std::string(place.name) + ": " + std::to_string((one - midnight) / minute) + " min, wanted " + std::to_string(wanted / minute));
            }
        };
        agrees(morning.begin, place.dawn, 6 * minute);
        agrees(evening.end, place.dusk, 6 * minute);
        CHECK(morning.end > midnight + place.rise && morning.end < midnight + place.rise + 35 * minute);
        CHECK(evening.begin < midnight + place.set && evening.begin > midnight + place.set - 35 * minute);
    }
}

CASE("without sunrise the changes have their usual times")
{
    const Milliseconds midnight = at(2026, 6, 21, 0, 0, 0) - 2 * hour;
    CHECK(sunSpan(midnight + 12 * hour, 7200, 69.65, 18.96, true) == (Span{midnight + 6 * hour, midnight + 6 * hour + 30 * minute}));
    CHECK(sunSpan(midnight + 12 * hour, 7200, 69.65, 18.96, false) == (Span{midnight + 18 * hour, midnight + 18 * hour + 30 * minute}));
    CHECK(sunSpan(midnight + 12 * hour, 7200, 90, 0, true) == (Span{midnight + 6 * hour, midnight + 6 * hour + 30 * minute}));
}

CASE("when the sun passes only one of the two heights the change is thirty minutes long")
{
    const Milliseconds winter = at(2026, 12, 21, 11, 0, 0);
    const Span morning = sunSpan(winter, 3600, 69.65, 18.96, true);
    const Span evening = sunSpan(winter, 3600, 69.65, 18.96, false);
    CHECK(morning.end - morning.begin == 30 * minute);
    CHECK(evening.end - evening.begin == 30 * minute);
    CHECK(close(morning.begin, at(2026, 12, 21, 8, 15, 0), 45 * minute));
    CHECK(close(evening.end, at(2026, 12, 21, 13, 0, 0), 45 * minute));
}

CASE("automatic and location use the sun")
{
    const std::string places = "LatitudeAuto=50.45\nLongitudeAuto=30.52\nLatitudeFixed=-33.87\nLongitudeFixed=151.21\n";
    const NightHabits kyiv = NightHabits::read(nightFile("auto", "Active=true\nMode=Automatic\n" + places));
    const Milliseconds midnight = at(2026, 6, 21, 0, 0, 0) - 3 * hour;
    const NightPlan noon = nightPlan(kyiv, midnight + 12 * hour, 3 * 3600);
    CHECK(noon.daylight && noon.now == 6500);
    CHECK(noon.before == sunSpan(midnight + 12 * hour, 3 * 3600, 50.45, 30.52, true));
    CHECK(noon.next == sunSpan(midnight + 12 * hour, 3 * 3600, 50.45, 30.52, false));
    for (const Milliseconds away : {23 * hour, 26 * hour}) {
        const NightPlan night = nightPlan(kyiv, midnight + away, 3 * 3600);
        CHECK(!night.daylight && night.now == 4500);
        CHECK(night.before == noon.next);
        CHECK(close(night.next.begin, noon.before.begin + day, 2 * minute));
    }
    const NightHabits sydney = NightHabits::read(nightFile("location", "Active=true\nMode=Location\n" + places));
    CHECK(nightPlan(sydney, midnight + 12 * hour, 3 * 3600).before != noon.before);
}

CASE("a place far from its time zone has every change once a day")
{
    for (const int offset : {13 * 3600, -10 * 3600, 0}) {
        NightHabits habits;
        habits.active = true;
        habits.latitude = 50.45;
        habits.longitude = 30.52;
        const Milliseconds start = at(2026, 12, 20, 0, 0, 0);
        Milliseconds lit = 0;
        for (Milliseconds now = start; now < start + 2 * day; now += minute) {
            const NightPlan plan = nightPlan(habits, now, offset);
            CHECK(plan.before.begin - second <= now && plan.next.begin > now);
            lit += plan.daylight ? minute : 0;
        }
        CHECK(close(lit, 2 * (8 * hour + 25 * minute), 60 * minute));
    }
}

CASE("five thousand random settings and moments keep the plan sane")
{
    std::mt19937_64 generator(0x5eed0808);
    std::uniform_int_distribution<int> pick(0, 7);
    std::uniform_int_distribution<int> small(0, 100000);
    std::uniform_int_distribution<int> seconds(0, 86399);
    std::uniform_int_distribution<int64_t> moment(-66268800000000LL, 253402300799000LL);
    std::uniform_int_distribution<int> offsets(-14 * 3600, 14 * 3600);
    for (int file = 0; file < 5000; ++file) {
        const double latitude = (static_cast<double>(small(generator)) - 50000.0) / 50000.0 * 95.0 * (pick(generator) == 0 ? 20.0 : 1.0);
        const double longitude = (static_cast<double>(small(generator)) - 50000.0) / 50000.0 * 190.0 * (pick(generator) == 0 ? 20.0 : 1.0);
        std::string content = "[NightColor]\n";
        content += std::string("Active=") + (pick(generator) % 3 == 0 ? "false" : "true") + "\n";
        content += "Mode=" + std::to_string(pick(generator) % 4) + "\n";
        content += "DayTemperature=" + std::to_string(small(generator) % 8000) + "\n";
        content += "NightTemperature=" + std::to_string(small(generator) % 8000) + "\n";
        content += "LatitudeAuto=" + std::to_string(latitude) + "\n";
        content += "LongitudeAuto=" + std::to_string(longitude) + "\n";
        content += "LatitudeFixed=" + std::to_string(-latitude / 2) + "\n";
        content += "LongitudeFixed=" + std::to_string(-longitude / 2) + "\n";
        content += "MorningBeginFixed=" + std::to_string(seconds(generator) / 60) + "\n";
        content += "EveningBeginFixed=" + std::to_string(seconds(generator) / 60) + "\n";
        content += "TransitionTime=" + std::to_string(small(generator) % 600) + "\n";
        const NightHabits habits = NightHabits::read(readFile("random", content));
        const Milliseconds now = moment(generator);
        const int utcOffset = offsets(generator);
        const Span probe = sunSpan(now, utcOffset, habits.latitude, habits.longitude, file % 2 == 0);
        CHECK(probe.begin <= probe.end);
        CHECK(probe.end - probe.begin <= day);
        const NightPlan plan = nightPlan(habits, now, utcOffset);
        CHECK(plan.before.begin <= plan.next.begin);
        CHECK(plan.target == habits.day || plan.target == habits.night);
        CHECK(plan.now >= std::min(habits.day, habits.night));
        CHECK(plan.now <= std::max(habits.day, habits.night));
        CHECK(plan.target == (plan.daylight ? habits.day : habits.night));
        CHECK(habits.latitude >= -90 && habits.latitude <= 90);
        CHECK(habits.longitude >= -180 && habits.longitude <= 180);
        CHECK(habits.day >= 1000 && habits.day <= 6500);
        CHECK(habits.night >= 1000 && habits.night <= 6500);
    }
}

CHECK_MAIN
