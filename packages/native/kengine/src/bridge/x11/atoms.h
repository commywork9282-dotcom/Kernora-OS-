// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <string_view>
#include <xcb/xcb.h>

namespace bridge::x11
{
#define KDP_X11_ATOMS(A) \
    A(WM_S0) A(WM_PROTOCOLS) A(WM_DELETE_WINDOW) A(WM_TAKE_FOCUS) A(WM_STATE) A(WM_CHANGE_STATE) \
    A(UTF8_STRING) A(WL_SURFACE_SERIAL) A(_MOTIF_WM_HINTS) A(_GTK_APPLICATION_ID) A(_KDE_NET_WM_DESKTOP_FILE) \
    A(_NET_SUPPORTING_WM_CHECK) A(_NET_SUPPORTED) A(_NET_WM_NAME) A(_NET_WM_STATE) A(_NET_WM_STATE_MAXIMIZED_VERT) \
    A(_NET_WM_STATE_MAXIMIZED_HORZ) A(_NET_WM_STATE_FULLSCREEN) A(_NET_WM_STATE_HIDDEN) A(_NET_WM_STATE_FOCUSED) \
    A(_NET_WM_STATE_SKIP_TASKBAR) A(_NET_ACTIVE_WINDOW) A(_NET_CLOSE_WINDOW) A(_NET_WM_MOVERESIZE) A(_NET_WM_WINDOW_TYPE) \
    A(_NET_WM_WINDOW_TYPE_DESKTOP) A(_NET_WM_WINDOW_TYPE_DOCK) A(_NET_WM_WINDOW_TYPE_DIALOG) A(_NET_WM_WINDOW_TYPE_NORMAL) \
    A(_NET_WM_WINDOW_TYPE_NOTIFICATION) A(_NET_WM_WINDOW_TYPE_MENU) A(_NET_WM_WINDOW_TYPE_DROPDOWN_MENU) \
    A(_NET_WM_WINDOW_TYPE_POPUP_MENU) A(_NET_WM_WINDOW_TYPE_TOOLTIP) A(_NET_WM_WINDOW_TYPE_DND) \
    A(_NET_STARTUP_ID) A(_NET_WM_STATE_DEMANDS_ATTENTION) A(_NET_WM_ICON) A(_NET_CLIENT_LIST) A(_NET_CLIENT_LIST_STACKING) A(CLIPBOARD) A(TARGETS) A(INCR) \
    A(TEXT) A(TIMESTAMP) A(KDP_CLIPBOARD) A(KDP_PRIMARY) \
    A(XdndSelection) A(XdndAware) A(XdndProxy) A(XdndTypeList) A(XdndActionList) A(XdndEnter) A(XdndPosition) A(XdndStatus) \
    A(XdndLeave) A(XdndDrop) A(XdndFinished) A(XdndActionCopy) A(XdndActionMove) A(XdndActionAsk)

#define KDP_ENUM(atom) atom,
enum class Atom { KDP_X11_ATOMS(KDP_ENUM) Count };
#undef KDP_ENUM
#define KDP_NAME(atom) std::string_view{#atom},
inline constexpr std::array atomNames{KDP_X11_ATOMS(KDP_NAME)};
#undef KDP_NAME
#undef KDP_X11_ATOMS
using Atoms = std::array<xcb_atom_t, atomNames.size()>;
}
