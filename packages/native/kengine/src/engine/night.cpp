// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "night.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kengine
{
namespace
{
constexpr int dayMilliseconds = 86'400'000;
constexpr double degreesPerRadian = 180.0 / 3.14159265358979323846;
constexpr double radiansPerDegree = 3.14159265358979323846 / 180.0;
constexpr double j2000 = 2451545.0;
constexpr Milliseconds secondMilliseconds = 1000;
constexpr Milliseconds usualChange = 1800 * secondMilliseconds;
constexpr double twilight = -6;
constexpr double sunHigh = 2;

std::optional<int> whole(std::string_view value)
{
    if (value.empty()) {
        return std::nullopt;
    }
    int parsed = 0;
    const char *begin = value.data();
    const char *end = value.data() + value.size();
    const auto outcome = std::from_chars(begin, end, parsed);
    if (outcome.ec != std::errc{} || outcome.ptr != end) {
        return std::nullopt;
    }
    return parsed;
}

std::optional<double> real(std::string_view value)
{
    if (value.empty()) {
        return std::nullopt;
    }
    double parsed = 0;
    const char *begin = value.data();
    const char *end = value.data() + value.size();
    const auto outcome = std::from_chars(begin, end, parsed, std::chars_format::general);
    if (outcome.ec != std::errc{} || outcome.ptr != end || !std::isfinite(parsed)) {
        return std::nullopt;
    }
    return parsed;
}

NightMode modeOf(std::string_view value)
{
    if (value == "Automatic" || value == "0") {
        return NightMode::Automatic;
    }
    if (value == "Location" || value == "1") {
        return NightMode::Location;
    }
    if (value == "Times" || value == "2") {
        return NightMode::Times;
    }
    if (value == "Constant" || value == "3") {
        return NightMode::Constant;
    }
    return NightMode::Automatic;
}

int temperatureOf(const std::optional<std::string> &value, int otherwise)
{
    if (!value) {
        return otherwise;
    }
    const std::optional<int> parsed = whole(*value);
    if (!parsed) {
        return otherwise;
    }
    return std::clamp(*parsed, 1000, 6500);
}

std::optional<int> clockOf(const std::optional<std::string> &value)
{
    if (!value || value->size() != 4) {
        return std::nullopt;
    }
    for (const char c : *value) {
        if (c < '0' || c > '9') {
            return std::nullopt;
        }
    }
    const int hours = ((*value)[0] - '0') * 10 + ((*value)[1] - '0');
    const int minutes = ((*value)[2] - '0') * 10 + ((*value)[3] - '0');
    if (hours > 23 || minutes > 59) {
        return std::nullopt;
    }
    return hours * 3600 + minutes * 60;
}

Milliseconds floorDay(Milliseconds value)
{
    const Milliseconds rest = value % dayMilliseconds;
    return value - (rest < 0 ? rest + dayMilliseconds : rest);
}

double sine(double degrees)
{
    return std::sin(degrees * radiansPerDegree);
}

double julianDay(Milliseconds now)
{
    const Milliseconds days = now >= 0 ? now / dayMilliseconds : -((-now + dayMilliseconds - 1) / dayMilliseconds);
    return static_cast<double>(days) + 2440588.0;
}

double normalizeDegrees(double degrees)
{
    double result = std::fmod(degrees, 360.0);
    if (result < 0) {
        result += 360.0;
    }
    if (!(result < 360.0)) {
        result = 0.0;
    }
    return result;
}

double meanAnomaly(double day)
{
    return normalizeDegrees(357.5291 + 0.98560028 * (day - j2000));
}

double meanLongitude(double anomaly)
{
    return anomaly + 282.9372;
}

double centre(double anomaly)
{
    return 1.9148 * sine(anomaly) + 0.02 * sine(2 * anomaly) + 0.0003 * sine(3 * anomaly);
}

double declination(double day)
{
    return std::asin(sine(23.4397) * sine(meanLongitude(meanAnomaly(day)) + centre(meanAnomaly(day))));
}

std::optional<double> hourAngle(double reach, double noon, double latitude)
{
    const double low = std::sin(latitude * radiansPerDegree) * std::sin(declination(noon));
    const double high = std::cos(latitude * radiansPerDegree) * std::cos(declination(noon));
    if (high == 0) {
        return std::nullopt;
    }
    const double cosine = (std::sin(reach * radiansPerDegree) - low) / high;
    if (!(cosine >= -1.0 && cosine <= 1.0)) {
        return std::nullopt;
    }
    return std::acos(cosine) * degreesPerRadian;
}

Milliseconds midnightOf(Milliseconds now, int utcOffset)
{
    const Milliseconds offset = utcOffset * secondMilliseconds;
    return floorDay(now + offset) - offset;
}

Milliseconds onDay(Milliseconds now, int utcOffset, double julian)
{
    const double part = julian + 0.5 - std::floor(julian + 0.5);
    const Milliseconds universal = static_cast<Milliseconds>(part * dayMilliseconds);
    const Milliseconds local = universal + utcOffset * secondMilliseconds;
    return midnightOf(now, utcOffset) + local - floorDay(local);
}

int levelOn(const NightHabits &habits, const Span &before, bool daylight, Milliseconds now)
{
    const int target = daylight ? habits.day : habits.night;
    const int other = daylight ? habits.night : habits.day;
    if (now <= before.begin) {
        return other;
    }
    if (now >= before.end) {
        return target;
    }
    const long double done = static_cast<long double>(now - before.begin);
    const long double length = static_cast<long double>(before.end - before.begin);
    const long double temperature = static_cast<long double>(other) + static_cast<long double>(target - other) * done / length;
    return static_cast<int>(temperature);
}

NightPlan finish(const NightHabits &habits, bool daylight, const Span &before, const Span &next, Milliseconds now)
{
    NightPlan plan;
    plan.daylight = daylight;
    plan.before = before;
    plan.next = next;
    plan.target = daylight ? habits.day : habits.night;
    plan.now = habits.active ? levelOn(habits, before, daylight, now) : 6500;
    return plan;
}

Span changeOn(const NightHabits &habits, Milliseconds midnight, int utcOffset, bool morning)
{
    if (habits.mode != NightMode::Times) {
        return sunSpan(midnight + dayMilliseconds / 2, utcOffset, habits.latitude, habits.longitude, morning);
    }
    const Milliseconds begin = midnight + std::clamp(morning ? habits.morning : habits.evening, 0, 86399) * secondMilliseconds;
    return {begin, begin + std::max(habits.transition, 0) * secondMilliseconds};
}
}

NightHabits NightHabits::read(const Settings &kwinrc)
{
    NightHabits result;
    result.active = kwinrc.flag("NightColor", "Active", false);
    result.mode = modeOf(kwinrc.text("NightColor", "Mode").value_or("Automatic"));
    result.day = temperatureOf(kwinrc.text("NightColor", "DayTemperature"), 6500);
    result.night = temperatureOf(kwinrc.text("NightColor", "NightTemperature"), 4500);
    const bool automatic = result.mode == NightMode::Automatic;
    const std::optional<double> latitude = real(kwinrc.text("NightColor", automatic ? "LatitudeAuto" : "LatitudeFixed").value_or(""));
    const std::optional<double> longitude = real(kwinrc.text("NightColor", automatic ? "LongitudeAuto" : "LongitudeFixed").value_or(""));
    const bool latitudeGood = latitude && std::isfinite(*latitude) && *latitude >= -90 && *latitude <= 90;
    const bool longitudeGood = longitude && std::isfinite(*longitude) && *longitude >= -180 && *longitude <= 180;
    if (latitudeGood && longitudeGood) {
        result.latitude = *latitude;
        result.longitude = *longitude;
    } else {
        result.latitude = 0;
        result.longitude = 0;
    }
    const std::optional<int> morning = clockOf(kwinrc.text("NightColor", "MorningBeginFixed"));
    const std::optional<int> evening = clockOf(kwinrc.text("NightColor", "EveningBeginFixed"));
    const std::optional<int> minutes = whole(kwinrc.text("NightColor", "TransitionTime").value_or("30"));
    const int transition = std::clamp(minutes.value_or(30), 1, 24 * 60) * 60;
    if (morning && evening) {
        const int dayLength = ((*evening - *morning) % 86400 + 86400) % 86400;
        const int shorter = std::min(dayLength, 86400 - dayLength);
        if (shorter > transition) {
            result.morning = *morning;
            result.evening = *evening;
            result.transition = transition;
            return result;
        }
    }
    result.morning = 6 * 3600;
    result.evening = 18 * 3600;
    result.transition = 1800;
    return result;
}

Span sunSpan(Milliseconds now, int utcOffset, double latitude, double longitude, bool morning)
{
    const double day = julianDay(now);
    const double n = day - j2000 - 0.0009 + longitude / 360;
    const double x = day + std::round(n) - n;
    const double anomaly = meanAnomaly(x);
    const double noon = x + 0.0053 * sine(anomaly) - 0.0068 * sine(2 * meanLongitude(anomaly));
    const auto moment = [&](double height) -> std::optional<Milliseconds> {
        const std::optional<double> angle = hourAngle(height, noon, latitude);
        return angle ? std::optional(onDay(now, utcOffset, noon + (morning ? -*angle : *angle) / 360)) : std::nullopt;
    };
    const std::optional<Milliseconds> begin = moment(morning ? twilight : sunHigh);
    const std::optional<Milliseconds> end = moment(morning ? sunHigh : twilight);
    if (begin && end) {
        return {*begin, *end < *begin ? *end + dayMilliseconds : *end};
    }
    if (begin) {
        return {*begin, *begin + usualChange};
    }
    if (end) {
        return {*end - usualChange, *end};
    }
    const Milliseconds usual = midnightOf(now, utcOffset) + (morning ? 6 : 18) * 3600 * secondMilliseconds;
    return {usual, usual + usualChange};
}

NightPlan nightPlan(const NightHabits &habits, Milliseconds now, int utcOffset)
{
    if (habits.mode == NightMode::Constant) {
        return {false, {}, {}, habits.night, habits.active ? habits.night : 6500};
    }
    struct Change {
        Span span;
        bool morning;
    };
    std::vector<Change> changes;
    const Milliseconds midnight = midnightOf(now, utcOffset);
    for (int away = -2; away <= 2; ++away) {
        for (const bool morning : {true, false}) {
            changes.push_back({changeOn(habits, midnight + Milliseconds{away} * dayMilliseconds, utcOffset, morning), morning});
        }
    }
    std::ranges::stable_sort(changes, {}, [](const Change &change) {
        return change.span.begin;
    });
    const auto next = std::ranges::find_if(changes, [&](const Change &change) {
        return now < change.span.begin - secondMilliseconds;
    });
    const Change &before = *std::prev(next);
    return finish(habits, before.morning, before.span, next->span, now);
}
}
