// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
struct PipeWireDaemon {
    explicit PipeWireDaemon(const std::string &where)
        : folder(where)
    {
        const std::string config = folder + "/pipewire-test.conf";
        CHECK(bool(std::ofstream(config) << R"(
context.properties = { core.daemon = true core.name = pipewire-0 support.dbus = false }
context.spa-libs = { support.* = support/libspa-support }
context.modules = [
  { name = libpipewire-module-protocol-native }
  { name = libpipewire-module-spa-node-factory }
  { name = libpipewire-module-client-node }
  { name = libpipewire-module-access }
  { name = libpipewire-module-link-factory }
]
)"));
        CHECK(setenv("PIPEWIRE_RUNTIME_DIR", folder.c_str(), 1) == 0);
        child = fork();
        CHECK(child >= 0);
        if (child == 0) {
            prctl(PR_SET_PDEATHSIG, SIGKILL);
            execlp("pipewire", "pipewire", "-c", config.c_str(), nullptr);
            _exit(127);
        }
        const auto end = std::chrono::steady_clock::now() + 3s;
        while (!std::filesystem::exists(folder + "/pipewire-0")) {
            CHECK(std::chrono::steady_clock::now() < end);
            std::this_thread::sleep_for(5ms);
        }
    }
    ~PipeWireDaemon()
    {
        end();
    }
    void end()
    {
        if (child > 0) {
            CHECK(kill(child, SIGKILL) == 0);
            CHECK(waitpid(child, nullptr, 0) == child);
            child = 0;
            std::filesystem::remove(folder + "/pipewire-0");
            std::filesystem::remove(folder + "/pipewire-0.lock");
        }
    }
    std::string folder;
    pid_t child = 0;
};

struct Viewer {
    explicit Viewer(uint32_t node, uint32_t rate = 60, bool wantsGpu = false)
        : loop(pw_loop_new(nullptr))
        , gpu(wantsGpu)
    {
        CHECK(loop);
        pw_loop_enter(loop);
        context = pw_context_new(loop, nullptr, 0);
        CHECK(context);
        core = pw_context_connect(context, nullptr, 0);
        CHECK(core);
        static const pw_core_events coreEvents = [] {
            pw_core_events made{};
            made.version = PW_VERSION_CORE_EVENTS;
            made.done = [](void *data, uint32_t, int) { static_cast<Viewer *>(data)->settled(); };
            return made;
        }();
        pw_core_add_listener(core, &coreHook, &coreEvents, this);
        stream = pw_stream_new(core, "test-viewer", nullptr);
        CHECK(stream);
        static const pw_stream_events events = [] {
            pw_stream_events made{};
            made.version = PW_VERSION_STREAM_EVENTS;
            made.state_changed = [](void *data, pw_stream_state, pw_stream_state state, const char *) { static_cast<Viewer *>(data)->changed(state); };
            made.param_changed = [](void *data, uint32_t id, const spa_pod *param) { static_cast<Viewer *>(data)->agreed(id, param); };
            made.process = [](void *data) { static_cast<Viewer *>(data)->read(); };
            made.add_buffer = [](void *data, pw_buffer *buffer) {
                CHECK(buffer->buffer->n_datas == 1 && buffer->buffer->datas[0].type == static_cast<Viewer *>(data)->kind());
            };
            return made;
        }();
        pw_stream_add_listener(stream, &hook, &events, this);
        source = node;
        std::array<uint8_t, 1024> bytes{};
        spa_pod_builder pod = SPA_POD_BUILDER_INIT(bytes.data(), bytes.size());
        const spa_rectangle usual = SPA_RECTANGLE(320, 240);
        const spa_rectangle least = SPA_RECTANGLE(1, 1);
        const spa_rectangle most = SPA_RECTANGLE(8192, 8192);
        const spa_fraction any = SPA_FRACTION(0, 1);
        const spa_fraction wanted = SPA_FRACTION(rate, 1);
        spa_pod_frame frame{};
        spa_pod_builder_push_object(&pod, &frame, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat);
        spa_pod_builder_add(
            &pod, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype,
            SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), SPA_FORMAT_VIDEO_format, SPA_POD_Id(SPA_VIDEO_FORMAT_BGRA), SPA_FORMAT_VIDEO_size,
            SPA_POD_CHOICE_RANGE_Rectangle(&usual, &least, &most), SPA_FORMAT_VIDEO_framerate, SPA_POD_CHOICE_RANGE_Fraction(&any, &any, &wanted),
            SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&wanted, &any, &wanted), 0);
        if (gpu) {
            spa_pod_builder_prop(&pod, SPA_FORMAT_VIDEO_modifier, SPA_POD_PROP_FLAG_MANDATORY);
            spa_pod_builder_long(&pod, 0);
        }
        const auto *format = static_cast<const spa_pod *>(spa_pod_builder_pop(&pod, &frame));
        CHECK(pw_stream_connect(stream, PW_DIRECTION_INPUT, PW_ID_ANY, PW_STREAM_FLAG_MAP_BUFFERS, &format, 1) == 0);
    }
    ~Viewer()
    {
        pw_stream_destroy(stream);
        if (link) {
            pw_proxy_destroy(link);
        }
        pw_core_disconnect(core);
        pw_context_destroy(context);
        pw_loop_leave(loop);
        pw_loop_destroy(loop);
    }
    void turn()
    {
        pw_loop_iterate(loop, 0);
    }
    uint32_t kind() const
    {
        return gpu ? SPA_DATA_DmaBuf : SPA_DATA_MemFd;
    }
    void changed(pw_stream_state state)
    {
        failed = failed || state == PW_STREAM_STATE_ERROR;
        if (state == PW_STREAM_STATE_PAUSED && !link) {
            pw_core_sync(core, PW_ID_CORE, 0);
        }
    }
    void settled()
    {
        if (!link) {
            const std::string from = std::to_string(source);
            const std::string to = std::to_string(pw_stream_get_node_id(stream));
            const std::array items{SPA_DICT_ITEM_INIT(PW_KEY_LINK_OUTPUT_NODE, from.c_str()), SPA_DICT_ITEM_INIT(PW_KEY_LINK_INPUT_NODE, to.c_str())};
            const spa_dict wanted = SPA_DICT_INIT(items.data(), static_cast<uint32_t>(items.size()));
            link = static_cast<pw_proxy *>(pw_core_create_object(core, "link-factory", PW_TYPE_INTERFACE_Link, PW_VERSION_LINK, &wanted, 0));
            CHECK(link);
        }
    }
    void agreed(uint32_t id, const spa_pod *param)
    {
        if (id != SPA_PARAM_Format || !param) {
            return;
        }
        CHECK(spa_format_video_raw_parse(param, &video) >= 0);
        std::array<uint8_t, 512> bytes{};
        spa_pod_builder pod = SPA_POD_BUILDER_INIT(bytes.data(), bytes.size());
        std::array<const spa_pod *, 2> params{
            static_cast<const spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers, SPA_PARAM_BUFFERS_buffers,
                                                                    SPA_POD_CHOICE_RANGE_Int(8, 2, 16), SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int(1 << kind()))),
            static_cast<const spa_pod *>(spa_pod_builder_add_object(&pod, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Header),
                                                                    SPA_PARAM_META_size, SPA_POD_Int(sizeof(spa_meta_header))))};
        pw_stream_update_params(stream, params.data(), static_cast<uint32_t>(params.size()));
    }
    void read()
    {
        while (pw_buffer *buffer = pw_stream_dequeue_buffer(stream)) {
            const spa_data &data = buffer->buffer->datas[0];
            CHECK(data.type == kind());
            void *memory = gpu ? mmap(nullptr, data.maxsize, PROT_READ, MAP_SHARED, static_cast<int>(data.fd), 0) : data.data;
            CHECK(memory && memory != MAP_FAILED);
            wide = static_cast<int>(video.size.width);
            high = static_cast<int>(video.size.height);
            stride = data.chunk->stride;
            CHECK(stride == wide * 4 && data.chunk->size == static_cast<uint32_t>(stride * high));
            const auto *first = static_cast<const uint8_t *>(memory) + data.chunk->offset;
            pixels.assign(first, first + data.chunk->size);
            if (gpu) {
                munmap(memory, data.maxsize);
            }
            const auto *header = static_cast<const spa_meta_header *>(spa_buffer_find_meta_data(buffer->buffer, SPA_META_Header, sizeof(spa_meta_header)));
            CHECK(header && header->pts > 0 && (frames == 0 || header->seq > sequence));
            sequence = header->seq;
            ++frames;
            held.push_back(buffer);
            while (!holds && held.size() > keeps) {
                pw_stream_queue_buffer(stream, held.front());
                held.erase(held.begin());
            }
        }
    }
    void letGo()
    {
        holds = false;
        keeps = 0;
        for (pw_buffer *buffer : std::exchange(held, {})) {
            pw_stream_queue_buffer(stream, buffer);
        }
    }
    Pixel at(int x, int y) const
    {
        CHECK(x >= 0 && y >= 0 && x < wide && y < high);
        const uint8_t *pixel = pixels.data() + y * stride + x * 4;
        return {pixel[2], pixel[1], pixel[0], pixel[3]};
    }
    bool shows(int w, int h, const Pixel &color) const
    {
        return frames && wide == w && high == h && at(0, 0) == color && at(w - 1, h - 1) == color;
    }

    pw_loop *loop;
    bool gpu;
    pw_context *context = nullptr;
    pw_core *core = nullptr;
    pw_stream *stream = nullptr;
    pw_proxy *link = nullptr;
    spa_hook hook{};
    spa_hook coreHook{};
    uint32_t source = 0;
    spa_video_info_raw video{};
    std::vector<uint8_t> pixels;
    std::vector<pw_buffer *> held;
    int wide = 0;
    int high = 0;
    int stride = 0;
    size_t frames = 0;
    uint64_t sequence = 0;
    bool holds = false;
    size_t keeps = 0;
    bool failed = false;
};

struct Recording {
    explicit Recording(zkde_screencast_stream_unstable_v1 *made)
        : stream(made)
    {
        static const zkde_screencast_stream_unstable_v1_listener listener{
            .closed = [](void *data, auto *) { ++static_cast<Recording *>(data)->closed; },
            .created = [](void *data, auto *, uint32_t id) { static_cast<Recording *>(data)->node = id; },
            .failed = [](void *data, auto *, const char *text) { static_cast<Recording *>(data)->why = text; },
        };
        zkde_screencast_stream_unstable_v1_add_listener(stream, &listener, this);
    }
    ~Recording()
    {
        zkde_screencast_stream_unstable_v1_close(stream);
    }
    zkde_screencast_stream_unstable_v1 *stream;
    uint32_t node = 0;
    int closed = 0;
    std::string why;
};

struct Studio {
    explicit Studio(bool gpu = false)
    {
        CHECK(std::filesystem::create_directories(applications.path + "/applications"));
        CHECK(bool(std::ofstream(applications.path + "/applications/org.kernora.test.desktop")
            << "[Desktop Entry]\nName=Test\nExec=" << std::filesystem::read_symlink("/proc/self/exe").string() << "\nX-KDE-Wayland-Interfaces=zkde_screencast_unstable_v1\n"));
        CHECK(setenv("XDG_DATA_DIRS", applications.path.c_str(), 1) == 0);
        pw_init(nullptr, nullptr);
        world.emplace(false, "default", std::string{}, 1.0f, bridge::captureRole, gpu);
        client.emplace(&*world);
        manager = global<zkde_screencast_unstable_v1>(*client, zkde_screencast_unstable_v1_interface);
        CHECK(manager);
        window.emplace(*client);
        window->configure(*client);
        paint(red, 60, 40);
        client->wait([&] {
            id = world->engine.desktop().focused();
            return id != 0;
        });
    }
    void paint(uint32_t color, int w, int h)
    {
        pictures.push_back(std::make_unique<Buffer>(*client, w, h, color));
        pictures.back()->commit(window->surface);
        client->sync();
    }
    std::unique_ptr<Recording> record(uint32_t pointer = 1)
    {
        return std::make_unique<Recording>(zkde_screencast_unstable_v1_stream_window(manager, bridge::Windows::label(static_cast<uint32_t>(id)).c_str(), pointer));
    }
    void wait(const std::function<bool()> &condition, Viewer *viewer = nullptr, const std::source_location &location = std::source_location::current())
    {
        client->wait(
            [&] {
                if (viewer) {
                    viewer->turn();
                    check(!viewer->failed, "the viewer failed", location);
                }
                return condition();
            },
            true, location);
    }
    static constexpr uint32_t red = 0xffff0000;
    static constexpr uint32_t green = 0xff00ff00;
    static constexpr Pixel redPixel{255, 0, 0, 255};
    static constexpr Pixel greenPixel{0, 255, 0, 255};

    const Directory applications;
    std::optional<World> world;
    std::optional<Client> client;
    std::optional<Window> window;
    std::vector<std::unique_ptr<Buffer>> pictures;
    zkde_screencast_unstable_v1 *manager = nullptr;
    kengine::WindowId id = 0;
};

void screencastWindow()
{
    Studio studio;
    PipeWireDaemon daemon(studio.world->directory.path);
    auto cast = studio.record();
    studio.wait([&] { return cast->node != 0; });
    CHECK(cast->why.empty() && cast->closed == 0);
    {
        Viewer viewer(cast->node);
        studio.wait([&] { return viewer.shows(60, 40, Studio::redPixel); }, &viewer);
        studio.paint(Studio::green, 60, 40);
        studio.wait([&] { return viewer.shows(60, 40, Studio::greenPixel); }, &viewer);
        studio.paint(Studio::red, 75, 50);
        studio.wait([&] { return viewer.shows(75, 50, Studio::redPixel); }, &viewer);

        viewer.holds = true;
        size_t painted = 0;
        while (viewer.held.size() < 3) {
            studio.paint(++painted % 2 ? Studio::green : Studio::red, 75, 50);
            viewer.turn();
            CHECK(painted < 300);
        }
        studio.paint(Studio::red, 75, 50);
        studio.paint(Studio::green, 75, 50);
        const size_t held = viewer.frames;
        viewer.letGo();
        studio.wait([&] { return viewer.frames > held && viewer.shows(75, 50, Studio::greenPixel); }, &viewer);

        viewer.keeps = 2;
        for (const uint32_t color : {Studio::red, Studio::green, Studio::red, Studio::green}) {
            studio.paint(color, 75, 50);
            studio.wait([&] { return viewer.shows(75, 50, color == Studio::red ? Studio::redPixel : Studio::greenPixel); }, &viewer);
        }
        const auto still = [&](std::chrono::milliseconds time) {
            const size_t before = viewer.frames;
            const auto end = std::chrono::steady_clock::now() + time;
            studio.wait([&] { return std::chrono::steady_clock::now() > end; }, &viewer);
            return viewer.frames - before;
        };
        still(300ms);
        CHECK(still(300ms) == 0);
        viewer.letGo();
    }
    studio.paint(Studio::red, 75, 50);
    Viewer second(cast->node);
    studio.wait([&] { return second.shows(75, 50, Studio::redPixel); }, &second);
    xdg_toplevel_destroy(studio.window->toplevel);
    studio.client->forget(studio.window->toplevel);
    studio.wait([&] { return cast->closed == 1; }, &second);
    CHECK(cast->why.empty());
}

void screencastScreen()
{
    Studio studio;
    PipeWireDaemon daemon(studio.world->directory.path);
    auto *output = global<wl_output>(*studio.client, wl_output_interface);
    const auto place = *studio.world->engine.desktop().place(studio.id);
    const int x = static_cast<int>(place.x);
    const int y = static_cast<int>(place.y);
    studio.world->aim(place.x + 20, place.y + 10);
    Recording plain(zkde_screencast_unstable_v1_stream_output(studio.manager, output, 1));
    Recording pointed(zkde_screencast_unstable_v1_stream_output(studio.manager, output, 2));
    Recording part(zkde_screencast_unstable_v1_stream_region(studio.manager, x, y, 30, 20, wl_fixed_from_int(2), 1));
    studio.wait([&] { return plain.node && pointed.node && part.node; });
    Viewer whole(plain.node);
    studio.wait([&] { return whole.frames && whole.wide == width && whole.high == height && whole.at(x, y) == Studio::redPixel && whole.at(x + 21, y + 14) == Studio::redPixel; }, &whole);
    Viewer cursor(pointed.node);
    studio.wait([&] { return cursor.frames && cursor.at(x, y) == Studio::redPixel && cursor.at(x + 21, y + 14) != Studio::redPixel; }, &cursor);
    Viewer region(part.node);
    studio.wait([&] { return region.shows(60, 40, Studio::redPixel); }, &region);
}

void screencastRate()
{
    Studio studio;
    PipeWireDaemon daemon(studio.world->directory.path);
    auto cast = studio.record();
    studio.wait([&] { return cast->node != 0; });
    Viewer viewer(cast->node, 10);
    studio.wait([&] { return viewer.frames > 0; }, &viewer);
    const auto began = std::chrono::steady_clock::now();
    const size_t before = viewer.frames;
    size_t painted = 0;
    while (viewer.frames < before + 4) {
        studio.paint(++painted % 2 ? Studio::green : Studio::red, 60, 40);
        viewer.turn();
        CHECK(std::chrono::steady_clock::now() - began < 4s);
    }
    CHECK(std::chrono::steady_clock::now() - began >= 290ms);
    studio.paint(Studio::green, 60, 40);
    studio.wait([&] { return viewer.shows(60, 40, Studio::greenPixel); }, &viewer);
}

void screencastGpu()
{
    Studio studio(true);
    PipeWireDaemon daemon(studio.world->directory.path);
    auto cast = studio.record();
    studio.wait([&] { return cast->node != 0; });
    for (const bool gpu : {false, true, false, false, true, true}) {
        Viewer viewer(cast->node, 60, gpu);
        studio.paint(Studio::red, 60, 40);
        studio.wait([&] { return viewer.shows(60, 40, Studio::redPixel); }, &viewer);
        studio.paint(Studio::green, 60, 40);
        studio.wait([&] { return viewer.shows(60, 40, Studio::greenPixel); }, &viewer);
        studio.paint(Studio::red, 75, 50);
        studio.wait([&] { return viewer.shows(75, 50, Studio::redPixel); }, &viewer);
        studio.paint(Studio::green, 75, 50);
        studio.wait([&] { return viewer.shows(75, 50, Studio::greenPixel); }, &viewer);
    }
    CHECK(cast->why.empty() && cast->closed == 0);
}

void screencastTrouble()
{
    Studio studio;
    CHECK(setenv("PIPEWIRE_RUNTIME_DIR", studio.world->directory.path.c_str(), 1) == 0);
    auto silent = studio.record();
    studio.wait([&] { return !silent->why.empty(); });
    CHECK(silent->why == "Failed to connect to PipeWire" && silent->node == 0);
    Recording unknown(zkde_screencast_unstable_v1_stream_window(studio.manager, "{00000000-0000-0000-0000-00000000ffff}", 1));
    Recording empty(zkde_screencast_unstable_v1_stream_region(studio.manager, 0, 0, 0, 20, wl_fixed_from_int(1), 1));
    Recording huge(zkde_screencast_unstable_v1_stream_region(studio.manager, 0, 0, 4000000000u, 20, 0, 1));
    Recording negative(zkde_screencast_unstable_v1_stream_region(studio.manager, 0, 0, 20, 20, wl_fixed_from_int(-1), 1));
    Recording made(zkde_screencast_unstable_v1_stream_virtual_output(studio.manager, "more", 640, 480, wl_fixed_from_int(1), 1));
    studio.wait([&] { return !unknown.why.empty() && !empty.why.empty() && !huge.why.empty() && !negative.why.empty() && !made.why.empty(); });
    CHECK(unknown.why == "Could not find window id {00000000-0000-0000-0000-00000000ffff}");

    {
        PipeWireDaemon daemon(studio.world->directory.path);
        auto cast = studio.record();
        studio.wait([&] { return cast->node != 0; });
        daemon.end();
        studio.wait([&] { return cast->closed == 1; });
    }
    PipeWireDaemon again(studio.world->directory.path);
    auto cast = studio.record();
    studio.wait([&] { return cast->node != 0; });
    Viewer viewer(cast->node);
    studio.wait([&] { return viewer.shows(60, 40, Studio::redPixel); }, &viewer);
    cast.reset();
    studio.client->sync();
    CHECK(wl_display_get_error(studio.client->display) == 0);
}
