// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "arrow.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string_view>
#include <vector>

namespace bridge::x11
{
namespace
{
constexpr uint8_t depth = 32;
constexpr uint16_t plainArrow = 68;

xcb_cursor_t fromFont(xcb_connection_t *xcb)
{
    constexpr std::string_view name = "cursor";
    const xcb_font_t font = xcb_generate_id(xcb);
    const xcb_cursor_t cursor = xcb_generate_id(xcb);
    constexpr uint16_t full = 0xffff;
    xcb_open_font(xcb, font, name.size(), name.data());
    xcb_create_glyph_cursor(xcb, cursor, font, font, plainArrow, plainArrow + 1, 0, 0, 0, full, full, full);
    xcb_close_font(xcb, font);
    return cursor;
}

xcb_cursor_t fromPicture(xcb_connection_t *xcb, xcb_window_t root, xcb_render_pictformat_t format, const kengine::CursorFrame &frame)
{
    const kengine::Pixels *pixels = frame.buffer->pixels();
    const auto width = static_cast<uint16_t>(frame.buffer->width());
    const auto height = static_cast<uint16_t>(frame.buffer->height());
    const size_t row = size_t{width} * 4;
    const size_t bytes = row * height;
    if (!pixels || !bytes || bytes + 64 > size_t{xcb_get_maximum_request_length(xcb)} * 4) {
        return XCB_NONE;
    }
    std::vector<uint8_t> tight(bytes);
    for (size_t y = 0; y < height; ++y) {
        std::memcpy(&tight[y * row], &pixels->data[y * pixels->stride], row);
    }
    const auto hot = [&frame](float place, uint16_t side) {
        return static_cast<uint16_t>(std::clamp(std::lround(place * frame.density), 0L, side - 1L));
    };
    const xcb_pixmap_t pixmap = xcb_generate_id(xcb);
    const xcb_gcontext_t pen = xcb_generate_id(xcb);
    const xcb_render_picture_t picture = xcb_generate_id(xcb);
    const xcb_cursor_t cursor = xcb_generate_id(xcb);
    xcb_create_pixmap(xcb, depth, pixmap, root, width, height);
    xcb_create_gc(xcb, pen, pixmap, 0, nullptr);
    xcb_put_image(xcb, XCB_IMAGE_FORMAT_Z_PIXMAP, pixmap, pen, width, height, 0, 0, 0, depth, static_cast<uint32_t>(bytes), tight.data());
    xcb_render_create_picture(xcb, picture, pixmap, format, 0, nullptr);
    xcb_render_create_cursor(xcb, cursor, picture, hot(frame.hot.x, width), hot(frame.hot.y, height));
    xcb_render_free_picture(xcb, picture);
    xcb_free_gc(xcb, pen);
    xcb_free_pixmap(xcb, pixmap);
    return cursor;
}
}

xcb_render_pictformat_t alphaFormat(const xcb_render_query_pict_formats_reply_t &formats)
{
    const xcb_render_pictforminfo_t *all = xcb_render_query_pict_formats_formats(&formats);
    for (int i = 0; i < xcb_render_query_pict_formats_formats_length(&formats); ++i) {
        const xcb_render_directformat_t &parts = all[i].direct;
        if (all[i].type == XCB_RENDER_PICT_TYPE_DIRECT && all[i].depth == depth && parts.alpha_mask == 0xff && parts.alpha_shift == 24 && parts.red_mask == 0xff && parts.red_shift == 16
            && parts.green_mask == 0xff && parts.green_shift == 8 && parts.blue_mask == 0xff && parts.blue_shift == 0) {
            return all[i].id;
        }
    }
    return 0;
}

void setArrow(xcb_connection_t *xcb, xcb_window_t root, xcb_render_pictformat_t format, const kengine::CursorChoice &choice, float scale)
{
    kengine::CursorTheme theme(choice.theme, choice.size);
    const kengine::CursorFrame *frame = format ? theme.at(1, scale, 0) : nullptr;
    xcb_cursor_t cursor = frame ? fromPicture(xcb, root, format, *frame) : XCB_NONE;
    if (!cursor) {
        cursor = fromFont(xcb);
    }
    xcb_change_window_attributes(xcb, root, XCB_CW_CURSOR, &cursor);
    xcb_free_cursor(xcb, cursor);
}
}
