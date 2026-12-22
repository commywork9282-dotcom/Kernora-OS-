// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "drm.h"

#include "input.h"
#include "scanout.h"
#include "session.h"

#include <libudev.h>
#include <sys/epoll.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include <algorithm>
#include <cstdio>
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

bool connected(int fd)
{
    const std::unique_ptr<drmModeRes, decltype(&drmModeFreeResources)>
        resources(drmModeGetResources(fd), drmModeFreeResources);
    if (!resources) {
        return false;
    }
    for (int i = 0; i < resources->count_connectors; ++i) {
        const std::unique_ptr<drmModeConnector, decltype(&drmModeFreeConnector)>
            connector(drmModeGetConnector(fd, resources->connectors[i]), drmModeFreeConnector);
        if (connector && connector->connection == DRM_MODE_CONNECTED) {
            return true;
        }
    }
    return false;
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
    bool findGpu();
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
    m_scanout = std::make_unique<Scanout>(m_card.get(), loop, events);
    m_active = true;
    if (!m_scanout->start()) {
        std::fprintf(stderr, "KEngine DRM: cannot initialize GPU scanout\n");
        close();
        return false;
    }
    events.activeChanged(true);
    return true;
}

bool DrmBackend::findGpu()
{
    using Enumerate = std::unique_ptr<udev_enumerate, decltype(&udev_enumerate_unref)>;
    const Enumerate cards(udev_enumerate_new(m_udev.get()), udev_enumerate_unref);
    if (!cards || udev_enumerate_add_match_subsystem(cards.get(), "drm") < 0 ||
        udev_enumerate_scan_devices(cards.get()) < 0) {
        return false;
    }

    struct Candidate {
        dev_t device;
        bool boot;
    };
    std::vector<Candidate> candidates;
    udev_list_entry *item = nullptr;
    udev_list_entry_foreach(item, udev_enumerate_get_list_entry(cards.get())) {
        const UdevDevice device(udev_device_new_from_syspath(m_udev.get(), udev_list_entry_get_name(item)),
                                udev_device_unref);
        if (!device || !isCard(device.get())) {
            continue;
        }
        const char *seat = udev_device_get_property_value(device.get(), "ID_SEAT");
        if (m_session.seat() != (seat ? seat : "seat0")) {
            continue;
        }
        auto *parent = udev_device_get_parent_with_subsystem_devtype(device.get(), "pci", nullptr);
        const char *boot = parent ? udev_device_get_sysattr_value(parent, "boot_vga") : nullptr;
        candidates.push_back({udev_device_get_devnum(device.get()), boot && std::string_view(boot) == "1"});
    }
    std::stable_partition(candidates.begin(), candidates.end(), [](const Candidate &card) { return card.boot; });
    for (const auto &candidate : candidates) {
        bool paused = false;
        auto fd = m_session.take(candidate.device, paused);
        if (!fd) {
            continue;
        }
        if (!paused && drmIsMaster(fd.get()) && (candidate.boot || connected(fd.get()))) {
            m_gpuDevice = candidate.device;
            m_card = std::move(fd);
            return true;
        }
        fd = Fd();
        m_session.release(candidate.device);
    }
    return false;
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
        probe = true;
    }
    if (probe && !m_failed) {
        m_scanout->hotplug();
    }
}

void DrmBackend::refresh(std::function<void(bool)> done)
{
    if (m_failed || !m_active) {
        done(false);
        return;
    }
    m_scanout->hotplug(std::move(done));
}

void DrmBackend::deactivate()
{
    if (m_active) {
        m_active = false;
        m_scanout->pause();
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
        m_events->activeChanged(true);
        m_scanout->hotplug();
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
