// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>

namespace bridge
{
bool readable(std::string_view text);
std::string cleaned(std::string_view text);
std::string oneLine(std::string_view text);
std::string printable(std::string_view text);
}
