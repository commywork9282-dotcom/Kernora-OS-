// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "drm.h"

#include "choices.h"
#include "input.h"
#include "scanout.h"
#include "session.h"

#include <libudev.h>
#include <sys/epoll.h>
#include <sys/sysmacros.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>

namespace kengine
{
namespace
{
using namespace drm;
using Udev = std::unique_ptr<udev, decltype(&udev_unref)>;
using UdevMonitor = std::unique_ptr<udev_monitor, decltype(&udev_monitor_unref)>;
using UdevDevice = std::unique_ptr<udev_device, decltype(&udev_device_unref)>;

CardChoice screensOn(int fd)
{
    CardChoice choice;
    const std::unique_ptr<char, decltype(&std::free)> render(drmGetRenderDeviceNameFromFd(fd), std::free);
    choice.draws = render != nullptr;
    const std::unique_ptr<drmModeRes, decltype(&drmModeFreeResources)> resources(drmModeGetResources(fd), drmModeFreeResources);
    for (int i = 0; resources && i < resources->count_connectors; ++i) {
        const std::unique_ptr<drmModeConnector, decltype(&drmModeFreeConnector)>
            connector(drmModeGetConnector(fd, resources->connectors[i]), drmModeFreeConnector);
        if (connector && connector->connection == DRM_MODE_CONNECTED) {
            ++choice.screens;
            choice.internal += isBuiltIn(connector->connector_type);
        }
    }
    return choice;
}

bool isPlaceholder(int fd)
{
    const std::unique_ptr<drmVersion, decltype(&drmFreeVersion)> driver(drmGetVersion(fd), drmFreeVersion);
    return driver && driver->name && std::string_view(driver->name) == "simpledrm";
}

bool isCard(udev_device *device)
{
    const char *name = udev_device_get_sysname(device);
    if (!name) {
        return false;
    }
    const std::string_view text(name);
    return text.starts_with("card") && text.size() > 4 &&
        std::all_of(text.begin() + 4, text.end(), [](char c) { return c >= '0' && c <= '9'; }) &&
        udev_device_get_devnode(device);
}

class DrmBackend final : public Backend
{
public:
    ~DrmBackend() override { close(); }

    bool start(Loop &loop, BackendEvents &events) override;
    Gpu &gpu() override { return m_scanout->gpu(); }
    bool hasLid() const override { return m_input && m_input->hasLid(); }
    void refresh(std::function<void(bool)> done) override;
    std::optional<DmaBuffer> allocate(uint32_t width, uint32_t height, uint32_t format, std::span<const uint64_t> modifiers) override
    {
        return m_scanout->allocate(width, height, format, modifiers);
    }
    void stop() override { close(); }

private:
    struct Side {
        dev_t device = 0;
        Fd card;
        std::unique_ptr<Scanout> scanout;
        bool running = false;
        bool lost = false;
    };

    std::vector<dev_t> cards() const;
    bool findGpu();
    Fd take(dev_t device);
    bool findSides(const std::vector<dev_t> &among);
    bool dropSides(const std::function<bool(const Side &)> &which);
    void dropLost();
    void resumeSides();
    void follow(const std::vector<dev_t> &among, std::function<void(bool)> done = {});
    void lookAgain(std::function<void(bool)> done = {});
    std::vector<std::optional<size_t>> chooseModes(const Scanout *asking, std::span<const Offer> offers);
    Side *sideOn(dev_t device);
    bool watchHotplug();
    void hotplug();
    void deactivate();
    void updateActive();
    void failed();
    void close();

    Loop *m_loop = nullptr;
    BackendEvents *m_events = nullptr;
    Session m_session;
    Udev m_udev{nullptr, udev_unref};
    UdevMonitor m_monitor{nullptr, udev_monitor_unref};
    int m_monitorFd = -1;
    Fd m_card;
    dev_t m_gpuDevice = 0;
    std::unique_ptr<Scanout> m_scanout;
    std::vector<std::unique_ptr<Side>> m_sides;
    uint32_t m_lastFamily = 0;
    std::unique_ptr<Input> m_input;
    bool m_active = false;
    bool m_gpuPaused = false;
    bool m_failed = false;
};

bool DrmBackend::start(Loop &loop, BackendEvents &events)
{
    if (m_loop) {
        return false;
    }
    m_loop = &loop;
    m_events = &events;
    if (!m_session.open(loop, [this](bool) { updateActive(); },
                        [this](dev_t device, DevicePause pause) {
                            if (device == m_gpuDevice) {
                                m_gpuPaused = true;
                                deactivate();
                                if (pause == DevicePause::Gone) {
                                    failed();
                                }
                            } else if (Side *side = sideOn(device)) {
                                side->running = false;
                                side->scanout->pause();
                                if (pause == DevicePause::Gone) {
                                    side->lost = true;
                                    dropLost();
                                }
                            } else if (pause != DevicePause::Gone && m_input->owns(device)) {
                                deactivate();
                            }
                        },
                        [this](dev_t device, Fd fd) {
                            if (device == m_gpuDevice) {
                                if (!fd || !drmIsMaster(fd.get()) || !drmIsMaster(m_card.get())) {
                                    std::fprintf(stderr, "KEngine DRM: logind did not restore DRM master\n");
                                    failed();
                                    return;
                                }
                                m_gpuPaused = false;
                                updateActive();
                            } else if (sideOn(device) && m_active) {
                                resumeSides();
                            }
                        },
                        [this] { failed(); })) {
        close();
        return false;
    }

    m_udev.reset(udev_new());
    if (!m_udev || !watchHotplug() || !findGpu()) {
        std::fprintf(stderr, "KEngine DRM: cannot find or monitor a usable GPU on %s\n", m_session.seat().c_str());
        close();
        return false;
    }
    m_input = std::make_unique<Input>(m_session, loop, events);
    if (!m_input->start(m_udev.get())) {
        std::fprintf(stderr, "KEngine DRM: cannot start libinput on %s\n", m_session.seat().c_str());
        close();
        return false;
    }
    m_active = true;
    if (!m_scanout->start()) {
        std::fprintf(stderr, "KEngine DRM: cannot initialize GPU scanout\n");
        close();
        return false;
    }
    if (findSides(cards())) {
        lookAgain();
    }
    events.activeChanged(true);
    return true;
}

std::vector<dev_t> DrmBackend::cards() const
{
    using Enumerate = std::unique_ptr<udev_enumerate, decltype(&udev_enumerate_unref)>;
    const Enumerate found(udev_enumerate_new(m_udev.get()), udev_enumerate_unref);
    if (!found || udev_enumerate_add_match_subsystem(found.get(), "drm") < 0 || udev_enumerate_scan_devices(found.get()) < 0) {
        return {};
    }
    std::vector<dev_t> boot;
    std::vector<dev_t> other;
    udev_list_entry *item = nullptr;
    udev_list_entry_foreach(item, udev_enumerate_get_list_entry(found.get())) {
        const UdevDevice device(udev_device_new_from_syspath(m_udev.get(), udev_list_entry_get_name(item)), udev_device_unref);
        if (!device || !isCard(device.get())) {
            continue;
        }
        const char *seat = udev_device_get_property_value(device.get(), "ID_SEAT");
        if (m_session.seat() != (seat ? seat : "seat0")) {
            continue;
        }
        auto *parent = udev_device_get_parent_with_subsystem_devtype(device.get(), "pci", nullptr);
        const char *first = parent ? udev_device_get_sysattr_value(parent, "boot_vga") : nullptr;
        (first && std::string_view(first) == "1" ? boot : other).push_back(udev_device_get_devnum(device.get()));
    }
    boot.insert(boot.end(), other.begin(), other.end());
    return boot;
}

Fd DrmBackend::take(dev_t device)
{
    bool paused = false;
    Fd card = m_session.take(device, paused);
    if (card && (paused || !drmIsMaster(card.get()))) {
        card = Fd();
        m_session.release(device);
    }
    return card;
}

bool DrmBackend::findGpu()
{
    std::vector<CardChoice> choices;
    std::vector<std::pair<dev_t, Fd>> open;
    for (const dev_t device : cards()) {
        if (Fd card = take(device)) {
            choices.push_back(screensOn(card.get()));
            open.emplace_back(device, std::move(card));
        }
    }
    for (const size_t at : bestCards(choices)) {
        auto &[device, card] = open[at];
        Scanout::Part part;
        part.choose = [this](std::span<const Offer> offers) { return chooseModes(m_scanout.get(), offers); };
        part.lost = [this] { m_loop->stop(70); };
        auto scanout = std::make_unique<Scanout>(card.get(), *m_loop, *m_events, std::move(part));
        if (scanout->open()) {
            m_scanout = std::move(scanout);
            m_gpuDevice = device;
            m_card = std::move(card);
            break;
        }
        std::fprintf(stderr, "KEngine DRM: nothing can be drawn with the card %u:%u\n", major(device), minor(device));
    }
    for (auto &[device, card] : open) {
        if (card) {
            card = Fd();
            m_session.release(device);
        }
    }
    return m_scanout != nullptr;
}

DrmBackend::Side *DrmBackend::sideOn(dev_t device)
{
    const auto at = std::ranges::find(m_sides, device, [](const auto &side) { return side->device; });
    return at == m_sides.end() ? nullptr : at->get();
}

bool DrmBackend::findSides(const std::vector<dev_t> &among)
{
    bool more = false;
    for (const dev_t device : among) {
        if (device == m_gpuDevice || sideOn(device)) {
            continue;
        }
        Fd card = take(device);
        if (!card) {
            continue;
        }
        if (isPlaceholder(card.get()) || !screensOn(card.get()).screens) {
            card = Fd();
            m_session.release(device);
            continue;
        }
        m_sides.push_back(std::make_unique<Side>(Side{device, std::move(card), nullptr, true, false}));
        Side &side = *m_sides.back();
        Scanout::Part part;
        part.choose = [this, &side](std::span<const Offer> offers) { return chooseModes(side.scanout.get(), offers); };
        part.lost = [this, &side] {
            side.lost = true;
            m_loop->later([this] { dropLost(); });
        };
        part.painter = &m_scanout->gpu();
        part.family = ++m_lastFamily % 255 + 1;
        side.scanout = std::make_unique<Scanout>(side.card.get(), *m_loop, *m_events, std::move(part));
        if (side.scanout->open() && side.scanout->start()) {
            more = true;
        } else {
            std::fprintf(stderr, "KEngine DRM: the screens of the card %u:%u stay dark\n", major(device), minor(device));
            side.lost = true;
        }
    }
    dropLost();
    return more;
}

bool DrmBackend::dropSides(const std::function<bool(const Side &)> &which)
{
    return std::erase_if(m_sides, [&](const std::unique_ptr<Side> &side) {
        if (!which(*side)) {
            return false;
        }
        std::fprintf(stderr, "KEngine DRM: the card %u:%u is let go%s\n", major(side->device), minor(side->device), side->lost ? ", it does not answer" : "");
        side->scanout->stop(side->running && !side->lost && drmIsMaster(side->card.get()));
        side->scanout.reset();
        side->card = Fd();
        m_session.release(side->device);
        return true;
    }) > 0;
}

void DrmBackend::dropLost()
{
    if (dropSides([](const Side &side) { return side.lost; }) && m_active) {
        lookAgain();
    }
}

void DrmBackend::resumeSides()
{
    for (const auto &side : m_sides) {
        if (!side->running && drmIsMaster(side->card.get())) {
            side->running = side->scanout->resume();
            side->lost = !side->running;
        }
    }
    dropLost();
}

std::vector<std::optional<size_t>> DrmBackend::chooseModes(const Scanout *asking, std::span<const Offer> offers)
{
    std::vector<Offer> all;
    size_t from = 0;
    const auto add = [&](const Scanout *each) {
        if (each == asking) {
            from = all.size();
            all.insert(all.end(), offers.begin(), offers.end());
        } else if (each) {
            all.insert(all.end(), each->offers().begin(), each->offers().end());
        }
    };
    add(m_scanout.get());
    for (const auto &side : m_sides) {
        add(side->scanout.get());
    }
    const auto chosen = m_events->chooseModes(all);
    const auto first = chosen.begin() + static_cast<ptrdiff_t>(from);
    return {first, first + static_cast<ptrdiff_t>(offers.size())};
}

void DrmBackend::lookAgain(std::function<void(bool)> done)
{
    if (m_sides.empty()) {
        m_scanout->hotplug(std::move(done));
        return;
    }
    m_scanout->look();
    for (const auto &side : m_sides) {
        side->scanout->look();
    }
    struct Answer {
        size_t left;
        bool good;
        std::function<void(bool)> done;
    };
    const auto answer = std::make_shared<Answer>(Answer{m_sides.size() + 1, true, std::move(done)});
    const auto each = [answer](bool good) {
        answer->good = answer->good && good;
        if (--answer->left == 0 && answer->done) {
            answer->done(answer->good);
        }
    };
    m_scanout->hotplug(each);
    for (const auto &side : m_sides) {
        side->scanout->hotplug(each);
    }
}

bool DrmBackend::watchHotplug()
{
    m_monitor.reset(udev_monitor_new_from_netlink(m_udev.get(), "udev"));
    if (!m_monitor || udev_monitor_filter_add_match_subsystem_devtype(m_monitor.get(), "drm", nullptr) < 0 ||
        udev_monitor_enable_receiving(m_monitor.get()) < 0) {
        return false;
    }
    const int fd = udev_monitor_get_fd(m_monitor.get());
    if (fd < 0 || !m_loop->watch(fd, EPOLLIN, [this](uint32_t flags) {
            if (flags & (EPOLLERR | EPOLLHUP)) {
                failed();
            } else {
                hotplug();
            }
        })) {
        return false;
    }
    m_monitorFd = fd;
    return true;
}

void DrmBackend::hotplug()
{
    bool probe = false;
    std::vector<dev_t> called;
    for (unsigned i = 0; i < 64; ++i) {
        const UdevDevice device(udev_monitor_receive_device(m_monitor.get()), udev_device_unref);
        if (!device) {
            break;
        }
        const char *action = udev_device_get_action(device.get());
        if (action && std::string_view(action) == "remove" && udev_device_get_devnum(device.get()) == m_gpuDevice) {
            failed();
            return;
        }
        const dev_t number = udev_device_get_devnum(device.get());
        if (Side *side = action && std::string_view(action) == "remove" ? sideOn(number) : nullptr) {
            side->lost = true;
        } else if (isCard(device.get()) && std::ranges::find(called, number) == called.end()) {
            called.push_back(number);
        }
        probe = true;
    }
    if (probe && !m_failed) {
        const std::vector<dev_t> here = cards();
        std::erase_if(called, [&here](dev_t number) { return std::ranges::find(here, number) == here.end(); });
        follow(called);
    }
}

void DrmBackend::follow(const std::vector<dev_t> &among, std::function<void(bool)> done)
{
    dropSides([](const Side &side) { return side.lost; });
    if (m_active) {
        findSides(among);
    }
    lookAgain(std::move(done));
    dropSides([](const Side &side) { return side.running && side.scanout->empty(); });
}

void DrmBackend::refresh(std::function<void(bool)> done)
{
    if (m_failed || !m_active) {
        done(false);
        return;
    }
    follow({}, std::move(done));
}

void DrmBackend::deactivate()
{
    if (m_active) {
        m_active = false;
        m_scanout->pause();
        for (const auto &side : m_sides) {
            side->running = false;
            side->scanout->pause();
        }
        m_events->activeChanged(false);
        m_input->suspend();
    }
}

void DrmBackend::updateActive()
{
    if (m_failed) {
        return;
    }
    if (!m_session.active() || m_gpuPaused) {
        deactivate();
    } else if (!m_active) {
        if (!m_scanout->resume() || !m_input->resume()) {
            std::fprintf(stderr, "KEngine DRM: cannot resume the display session\n");
            failed();
            return;
        }
        m_active = true;
        resumeSides();
        m_events->activeChanged(true);
        follow(cards());
    }
}

void DrmBackend::failed()
{
    if (!m_failed) {
        m_failed = true;
        deactivate();
        m_loop->stop(70);
    }
}

void DrmBackend::close()
{
    if (!m_loop) {
        return;
    }
    m_session.stopWatching();
    if (m_monitorFd >= 0) {
        m_loop->forget(m_monitorFd);
        m_monitorFd = -1;
    }
    dropSides([](const Side &) { return true; });
    if (m_scanout) {
        m_scanout->stop(m_session.active() && !m_gpuPaused && drmIsMaster(m_card.get()));
        m_scanout.reset();
    }
    m_input.reset();
    if (m_card) {
        m_card = Fd();
        m_session.release(m_gpuDevice);
    }
    m_monitor.reset();
    m_udev.reset();
    m_session.close();
    m_gpuDevice = 0;
    m_active = false;
    m_gpuPaused = false;
    m_failed = false;
    m_loop = nullptr;
}
}

std::unique_ptr<Backend> makeDrmBackend()
{
    return std::make_unique<DrmBackend>();
}
}
