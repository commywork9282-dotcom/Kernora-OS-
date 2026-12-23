// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
struct Guest {
    explicit Guest(const std::string &path)
        : display(wl_display_connect(path.c_str()))
    {
    }
    ~Guest()
    {
        if (display) {
            wl_display_disconnect(display);
        }
    }
    Guest(const Guest &) = delete;
    Guest &operator=(const Guest &) = delete;
    bool greeted() const
    {
        return display && wl_display_roundtrip(display) >= 0;
    }
    wl_display *display;
};

void doorServer(const char *ready)
{
    CHECK(bool(std::ofstream(std::string(ready) + ".tmp") << getpid() << '\n'));
    CHECK(rename((std::string(ready) + ".tmp").c_str(), ready) == 0);
    pause();
}

struct Session {
    Session(World &place, const char *supervisor, std::vector<const char *> words)
        : world(place)
    {
        int pair[2];
        CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, pair) == 0);
        engine = kdp::UniqueFd(pair[1]);
        CHECK(world.engine.server().adopt(kdp::UniqueFd(pair[0]), 15));
        const auto socket = std::to_string(engine.get());
        words.insert(words.begin(), supervisor);
        words.push_back(nullptr);
        manager = fork();
        CHECK(manager >= 0);
        if (!manager) {
            CHECK(fcntl(engine.get(), F_SETFD, 0) == 0);
            CHECK(setenv("KDP_SOCKET", socket.c_str(), 1) == 0);
            CHECK(unsetenv("WAYLAND_DISPLAY") == 0);
            execv(supervisor, const_cast<char **>(words.data()));
            _exit(127);
        }
    }
    pid_t server(pid_t before = 0)
    {
        pid_t found = 0;
        world.until([&] {
            std::ifstream children("/proc/" + std::to_string(manager) + "/task/" + std::to_string(manager) + "/children");
            return children >> found && found != before;
        }, true, 5s);
        return found;
    }
    int ended()
    {
        int status = 0;
        world.until([&] { return waitpid(manager, &status, WNOHANG) == manager; }, true, 5s);
        CHECK(WIFEXITED(status));
        return WEXITSTATUS(status);
    }
    World &world;
    kdp::UniqueFd engine;
    pid_t manager = -1;
};

void supervisedDoor(const char *supervisor, const char *bridge, const char *self)
{
    World world;
    const std::string path = world.directory.path + "/wayland-0";
    const std::string file = world.directory.path + "/ready";
    const auto greeted = [&](const Guest &guest) {
        std::atomic<int> answer = -1;
        std::thread visitor([&] { answer = guest.greeted(); });
        const auto end = std::chrono::steady_clock::now() + 5s;
        while (answer < 0 && std::chrono::steady_clock::now() < end) {
            world.turn();
            std::this_thread::sleep_for(1ms);
        }
        CHECK(answer >= 0);
        visitor.join();
        return answer == 1;
    };
    const auto left = [&](const Guest &guest) {
        pollfd watch{wl_display_get_fd(guest.display), POLLRDHUP, 0};
        world.until([&] { return poll(&watch, 1, 0) == 1 && (watch.revents & (POLLHUP | POLLRDHUP)); }, true, 5s);
    };
    {
        Session session(world, supervisor, {bridge});
        world.until([&] { return std::filesystem::exists(path); }, true, 5s);
        const pid_t first = session.server();
        Guest early(path);
        CHECK(greeted(early));
        CHECK(kill(first, SIGKILL) == 0);
        left(early);
        CHECK(std::filesystem::exists(path));
        Guest last(path);
        CHECK(greeted(last));
        const pid_t second = session.server(first);
        CHECK(kill(session.manager, SIGSTOP) == 0);
        CHECK(kill(second, SIGTERM) == 0);
        left(last);
        CHECK(!Guest(path).display);
        CHECK(kill(session.manager, SIGCONT) == 0);
        CHECK(kill(session.manager, SIGTERM) == 0);
        CHECK(session.ended() == 0);
        CHECK(!std::filesystem::exists(path) && !std::filesystem::exists(path + ".lock"));
    }
    {
        Session session(world, supervisor, {bridge});
        world.until([&] { return std::filesystem::exists(path); }, true, 5s);
        Guest last(path);
        CHECK(greeted(last));
        const pid_t server = session.server();
        CHECK(kill(session.manager, SIGTERM) == 0);
        left(last);
        CHECK(!Guest(path).display);
        CHECK(session.ended() == 0);
        world.until([&] { return kill(server, 0) < 0; }, true, 5s);
    }
    {
        Session session(world, supervisor, {self, "door-server", file.c_str()});
        world.until([&] { return std::filesystem::exists(file); }, true, 5s);
        Guest waiting(path);
        CHECK(waiting.display);
        CHECK(shutdown(session.engine.get(), SHUT_RDWR) == 0);
        CHECK(session.ended() == 69);
        CHECK(!Guest(path).display && !std::filesystem::exists(path));
    }
    {
        const std::string words = world.directory.path + "/words";
        const std::string script = world.directory.path + "/announcer";
        CHECK(bool(std::ofstream(script) << "#!/bin/sh\necho $$ > " << words << ".pid\nexec cat > " << words << "\n"));
        CHECK(chmod(script.c_str(), 0755) == 0);
        Session session(world, supervisor, {"--announce", script.c_str(), bridge});
        const auto announced = [&](int wanted) {
            world.until([&] {
                std::ifstream said(words);
                std::string line;
                int found = 0;
                while (std::getline(said, line)) {
                    found += line == "WAYLAND_DISPLAY=wayland-0";
                }
                return found == wanted;
            }, true, 5s);
        };
        announced(1);
        pid_t announcer = 0;
        CHECK(std::ifstream(words + ".pid") >> announcer);
        pid_t server = 0;
        CHECK(std::ifstream("/proc/" + std::to_string(session.manager) + "/task/" + std::to_string(session.manager) + "/children") >> server >> server);
        CHECK(server != announcer && kill(server, SIGKILL) == 0);
        announced(2);
        CHECK(kill(announcer, SIGKILL) == 0);
        CHECK(session.ended() == 69);
        CHECK(!std::filesystem::exists(path));
    }
}
