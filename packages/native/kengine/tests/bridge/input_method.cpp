// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include <input-method-unstable-v1-client.h>

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <linux/input-event-codes.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

namespace
{
struct Method {
    ~Method()
    {
        for (void *object : {static_cast<void *>(keyboard), static_cast<void *>(context), static_cast<void *>(method),
                             static_cast<void *>(compositor), static_cast<void *>(shm), static_cast<void *>(output),
                             static_cast<void *>(panel), static_cast<void *>(surface), static_cast<void *>(panelSurface),
                             static_cast<void *>(buffer), static_cast<void *>(registry)}) {
            if (object) {
                wl_proxy_destroy(static_cast<wl_proxy *>(object));
            }
        }
        if (display) {
            wl_display_disconnect(display);
        }
    }

    zwp_input_method_v1 *method = nullptr;
    zwp_input_method_context_v1 *context = nullptr;
    wl_keyboard *keyboard = nullptr;
    wl_compositor *compositor = nullptr;
    wl_shm *shm = nullptr;
    wl_output *output = nullptr;
    zwp_input_panel_v1 *panel = nullptr;
    bool surrounding = false;
    wl_surface *surface = nullptr;
    zwp_input_panel_surface_v1 *panelSurface = nullptr;
    wl_buffer *buffer = nullptr;
    wl_registry *registry = nullptr;
    wl_display *display = nullptr;
};

const wl_keyboard_listener keyboardListener{
    .keymap = [](void *, wl_keyboard *, uint32_t, int32_t fd, uint32_t) { close(fd); },
    .enter = [](void *, wl_keyboard *, uint32_t, wl_surface *, wl_array *) {},
    .leave = [](void *, wl_keyboard *, uint32_t, wl_surface *) {},
    .key = [](void *data, wl_keyboard *, uint32_t serial, uint32_t time, uint32_t key, uint32_t state) {
        auto &method = *static_cast<Method *>(data);
        if (key != KEY_C && method.context) {
            zwp_input_method_context_v1_key(method.context, serial, time, key, state);
        }
    },
    .modifiers = [](void *, wl_keyboard *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {},
    .repeat_info = [](void *, wl_keyboard *, int32_t, int32_t) {},
};

const zwp_input_method_context_v1_listener contextListener{
    .surrounding_text = [](void *data, zwp_input_method_context_v1 *, const char *text, uint32_t cursor, uint32_t anchor) {
        static_cast<Method *>(data)->surrounding = std::strcmp(text, "abc") == 0 && cursor == 2 && anchor == 2;
    },
    .reset = [](void *, zwp_input_method_context_v1 *) {},
    .content_type = [](void *, zwp_input_method_context_v1 *, uint32_t, uint32_t) {},
    .invoke_action = [](void *, zwp_input_method_context_v1 *, uint32_t, uint32_t) {},
    .commit_state = [](void *data, zwp_input_method_context_v1 *context, uint32_t serial) {
        auto &method = *static_cast<Method *>(data);
        if (!method.surrounding || method.keyboard) {
            return;
        }
        method.keyboard = zwp_input_method_context_v1_grab_keyboard(context);
        wl_keyboard_add_listener(method.keyboard, &keyboardListener, &method);
        zwp_input_method_context_v1_preedit_cursor(context, 1);
        zwp_input_method_context_v1_preedit_string(context, serial, "xy", "xy");
        zwp_input_method_context_v1_delete_surrounding_text(context, -1, 2);
        zwp_input_method_context_v1_commit_string(context, serial, "composed");
    },
    .preferred_language = [](void *, zwp_input_method_context_v1 *, const char *) {},
};

const zwp_input_method_v1_listener methodListener{
    .activate = [](void *data, zwp_input_method_v1 *, zwp_input_method_context_v1 *context) {
        auto &method = *static_cast<Method *>(data);
        method.context = context;
        method.surrounding = false;
        zwp_input_method_context_v1_add_listener(context, &contextListener, data);
    },
    .deactivate = [](void *data, zwp_input_method_v1 *, zwp_input_method_context_v1 *context) {
        auto &method = *static_cast<Method *>(data);
        if (method.keyboard) {
            wl_keyboard_destroy(method.keyboard);
            method.keyboard = nullptr;
        }
        method.context = nullptr;
        zwp_input_method_context_v1_destroy(context);
    },
};

const wl_registry_listener registryListener{
    .global = [](void *data, wl_registry *registry, uint32_t id, const char *interface, uint32_t) {
        auto &method = *static_cast<Method *>(data);
        if (std::strcmp(interface, zwp_input_method_v1_interface.name) == 0) {
            method.method = static_cast<zwp_input_method_v1 *>(wl_registry_bind(registry, id, &zwp_input_method_v1_interface, 1));
            zwp_input_method_v1_add_listener(method.method, &methodListener, &method);
        } else if (std::strcmp(interface, wl_compositor_interface.name) == 0) {
            method.compositor = static_cast<wl_compositor *>(wl_registry_bind(registry, id, &wl_compositor_interface, 1));
        } else if (std::strcmp(interface, wl_shm_interface.name) == 0) {
            method.shm = static_cast<wl_shm *>(wl_registry_bind(registry, id, &wl_shm_interface, 1));
        } else if (std::strcmp(interface, wl_output_interface.name) == 0 && !method.output) {
            method.output = static_cast<wl_output *>(wl_registry_bind(registry, id, &wl_output_interface, 1));
        } else if (std::strcmp(interface, zwp_input_panel_v1_interface.name) == 0) {
            method.panel = static_cast<zwp_input_panel_v1 *>(wl_registry_bind(registry, id, &zwp_input_panel_v1_interface, 1));
        }
    },
    .global_remove = [](void *, wl_registry *, uint32_t) {},
};

bool paintPanel(Method &method)
{
    constexpr int width = 12, height = 8, stride = width * 4, bytes = height * stride;
    const int fd = memfd_create("input-panel-test", MFD_CLOEXEC);
    if (!method.panel || !method.compositor || !method.shm || !method.output || fd < 0 || ftruncate(fd, bytes) != 0) {
        if (fd >= 0) {
            close(fd);
        }
        return false;
    }
    void *memory = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (memory == MAP_FAILED) {
        close(fd);
        return false;
    }
    auto *pixels = static_cast<uint32_t *>(memory);
    for (int i = 0; i < width * height; ++i) {
        pixels[i] = 0xff0000ff;
    }
    munmap(memory, bytes);
    auto *pool = wl_shm_create_pool(method.shm, fd, bytes);
    close(fd);
    method.buffer = wl_shm_pool_create_buffer(pool, 0, width, height, stride, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool);
    method.surface = wl_compositor_create_surface(method.compositor);
    method.panelSurface = zwp_input_panel_v1_get_input_panel_surface(method.panel, method.surface);
    zwp_input_panel_surface_v1_set_toplevel(method.panelSurface, method.output, ZWP_INPUT_PANEL_SURFACE_V1_POSITION_CENTER_BOTTOM);
    wl_surface_attach(method.surface, method.buffer, 0, 0);
    wl_surface_commit(method.surface);
    return true;
}
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        return 1;
    }
    Method method;
    method.display = wl_display_connect(nullptr);
    if (!method.display) {
        return 2;
    }
    method.registry = wl_display_get_registry(method.display);
    wl_registry_add_listener(method.registry, &registryListener, &method);
    if (wl_display_roundtrip(method.display) == -1 || !method.method || !paintPanel(method)) {
        return 3;
    }
    FILE *log = std::fopen(argv[1], "a");
    if (!log) {
        return 4;
    }
    std::fprintf(log, "%d\n", getpid());
    std::fclose(log);
    while (wl_display_dispatch(method.display) >= 0) {
    }
    return 0;
}
