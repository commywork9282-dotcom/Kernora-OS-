// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wire.h>

#include <string_view>
#include <filesystem>

struct wl_client;

struct wl_display;

namespace kdp { class Display; }
namespace bridge
{
class Bridge;

bool startSessionLock(Bridge &bridge, kdp::Display &engine, std::string_view program = {});
inline constexpr uint32_t lockOverlayRole = 32;
inline constexpr std::string_view lockOverlayName = "kde_lockscreen_overlay_v1";
bool mayUseLockOverlay(const std::filesystem::path &program);
void announceLockOverlay(wl_display *display);
bool isGreeter(wl_display *display, const wl_client *client);
bool introduceGreeter(wl_display *display, kdp::UniqueFd &socket);
}
