// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "xcursor.h"

#include <xcb/render.h>
#include <xcb/xcb.h>

namespace bridge::x11
{
xcb_render_pictformat_t alphaFormat(const xcb_render_query_pict_formats_reply_t &formats);
void setArrow(xcb_connection_t *xcb, xcb_window_t root, xcb_render_pictformat_t format, const kengine::CursorChoice &choice, float scale);
}
