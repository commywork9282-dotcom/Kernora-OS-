// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace check
{
inline int failures = 0;

inline std::vector<std::pair<std::string, std::function<void()>>> &cases()
{
    static std::vector<std::pair<std::string, std::function<void()>>> all;
    return all;
}

struct Case {
    Case(std::string name, std::function<void()> run)
    {
        cases().emplace_back(std::move(name), std::move(run));
    }
};

inline void fail(const char *file, int line, const std::string &what)
{
    ++failures;
    std::cerr << file << ':' << line << ": " << what << '\n';
}

inline int run(int count, char **words)
{
    const std::string wanted = count > 1 ? words[1] : "";
    const bool others = wanted.starts_with('-');
    const int part = count > 3 ? std::atoi(words[2]) : 0;
    const int parts = count > 3 ? std::atoi(words[3]) : 1;
    int number = 0;
    for (const auto &[name, body] : cases()) {
        if (!wanted.empty() && (name.find(others ? wanted.substr(1) : wanted) != std::string::npos) == others) {
            continue;
        }
        if (number++ % parts != part) {
            continue;
        }
        const int before = failures;
        const auto begun = std::chrono::steady_clock::now();
        body();
        const auto spent = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begun).count();
        std::cerr << (failures == before ? "ok   " : "FAIL ") << name;
        if (spent > 500) {
            std::cerr << "  [" << spent << " ms]";
        }
        std::cerr << '\n';
    }
    return failures ? 1 : 0;
}
}

#define CHECK_JOIN_(a, b) a##b
#define CHECK_JOIN(a, b) CHECK_JOIN_(a, b)
#define CASE(name) \
    static void CHECK_JOIN(case_, __LINE__)(); \
    static const check::Case CHECK_JOIN(entry_, __LINE__){name, CHECK_JOIN(case_, __LINE__)}; \
    static void CHECK_JOIN(case_, __LINE__)()
#define CHECK(condition) \
    do { \
        if (!(condition)) \
            check::fail(__FILE__, __LINE__, #condition); \
    } while (false)
#define NEAR(actual, wanted, allowed) \
    do { \
        const double got_ = (actual), want_ = (wanted); \
        if (!(std::abs(got_ - want_) <= (allowed))) \
            check::fail(__FILE__, __LINE__, std::string(#actual) + " = " + std::to_string(got_) + ", wanted " + std::to_string(want_)); \
    } while (false)
#define CHECK_MAIN \
    int main(int count, char **words) \
    { \
        return check::run(count, words); \
    }
