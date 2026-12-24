// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "scanout.h"

#include "canvas.h"
#include "choices.h"
#include "edid.h"
#include "loop.h"
#include "render/gpu.h"
#include "session.h"
#include "server/panels.h"

#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <drm_fourcc.h>
#include <gbm.h>
#include <xf86drm.h>

#include <sys/epoll.h>
#include <sys/mman.h>
#include <time.h>

#include <algorithm>
#include <array>
#include <poll.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <libintl.h>
#include <iterator>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kengine::drm
{
namespace
{
constexpr uint32_t format = DRM_FORMAT_XRGB8888;
constexpr Nanoseconds flipDeadline = 5000000000;
constexpr Nanoseconds commitTime = 1500000;
constexpr uint64_t largestPointer = 512;
using Resources = std::unique_ptr<drmModeRes, decltype(&drmModeFreeResources)>;
using Connector = std::unique_ptr<drmModeConnector, decltype(&drmModeFreeConnector)>;
using Encoder = std::unique_ptr<drmModeEncoder, decltype(&drmModeFreeEncoder)>;
using Planes = std::unique_ptr<drmModePlaneRes, decltype(&drmModeFreePlaneResources)>;
using Plane = std::unique_ptr<drmModePlane, decltype(&drmModeFreePlane)>;
using Crtc = std::unique_ptr<drmModeCrtc, decltype(&drmModeFreeCrtc)>;
using Blob = std::unique_ptr<drmModePropertyBlobRes, decltype(&drmModeFreePropertyBlob)>;
using Atomic = std::unique_ptr<drmModeAtomicReq, decltype(&drmModeAtomicFree)>;

struct Property {
    uint32_t id;
    uint64_t value;
};

struct Object {
    uint32_t id;
    std::map<std::string, Property> properties;

    uint64_t value(const char *name) const
    {
        const auto found = properties.find(name);
        return found == properties.end() ? 0 : found->second.value;
    }
};

std::optional<Object> readObject(int fd, uint32_t id, uint32_t type)
{
    const std::unique_ptr<drmModeObjectProperties, decltype(&drmModeFreeObjectProperties)>
        values(drmModeObjectGetProperties(fd, id, type), drmModeFreeObjectProperties);
    if (!values) {
        return {};
    }
    Object object{id, {}};
    for (uint32_t i = 0; i < values->count_props; ++i) {
        const std::unique_ptr<drmModePropertyRes, decltype(&drmModeFreeProperty)>
            property(drmModeGetProperty(fd, values->props[i]), drmModeFreeProperty);
        if (!property) {
            return {};
        }
        object.properties.emplace(std::string(property->name, strnlen(property->name, sizeof(property->name))),
                                  Property{property->prop_id, values->prop_values[i]});
    }
    return object;
}

struct Snapshot {
    std::map<uint32_t, std::map<uint32_t, uint64_t>> values;
    std::vector<uint32_t> blobs;
};

class Transaction
{
public:
    Transaction(int fd, Snapshot *saved = nullptr)
        : m_fd(fd), m_saved(saved), m_request(drmModeAtomicAlloc(), drmModeAtomicFree)
    {
    }

    ~Transaction()
    {
        for (const auto blob : m_new.blobs) {
            drmModeDestroyPropertyBlob(m_fd, blob);
        }
    }

    void set(const Object &object, const char *name, uint64_t value)
    {
        const auto previous = object.properties.find(name);
        if (previous == object.properties.end()) {
            m_valid = false;
            return;
        }
        const auto [id, oldValue] = previous->second;
        if (oldValue != value) {
            add(object.id, id, value);
        }
        if (!m_saved || m_saved->values[object.id].contains(id) || m_new.values[object.id].contains(id)) {
            return;
        }
        uint64_t restore = oldValue;
        if (oldValue && std::strcmp(name, "MODE_ID") == 0) {
            const Blob old(drmModeGetPropertyBlob(m_fd, oldValue), drmModeFreePropertyBlob);
            uint32_t copy = 0;
            if (!old || drmModeCreatePropertyBlob(m_fd, old->data, old->length, &copy) != 0) {
                m_valid = false;
                return;
            }
            m_new.blobs.push_back(copy);
            restore = copy;
        }
        m_new.values[object.id].emplace(id, restore);
    }

    void add(uint32_t object, uint32_t property, uint64_t value)
    {
        if (!m_request || drmModeAtomicAddProperty(m_request.get(), object, property, value) < 0) {
            m_valid = false;
        } else {
            m_empty = false;
        }
    }

    bool commit(uint32_t flags, void *data = nullptr)
    {
        if (!m_valid || !m_request) {
            errno = EINVAL;
            return false;
        }
        if (!m_empty && drmModeAtomicCommit(m_fd, m_request.get(), flags, data) != 0) {
            return false;
        }
        if (m_saved && !(flags & DRM_MODE_ATOMIC_TEST_ONLY)) {
            for (auto &[object, entries] : m_new.values) {
                m_saved->values[object].merge(entries);
            }
            m_saved->blobs.insert(m_saved->blobs.end(), m_new.blobs.begin(), m_new.blobs.end());
            m_new.blobs.clear();
        }
        return true;
    }

private:
    int m_fd;
    Snapshot *m_saved;
    Atomic m_request;
    Snapshot m_new;
    bool m_valid = true;
    bool m_empty = true;
};

struct Buffer {
    explicit Buffer(int deviceFd) : fd(deviceFd) {}
    ~Buffer()
    {
        if (fbo) {
            glDeleteFramebuffers(1, &fbo);
        }
        if (colour) {
            glDeleteRenderbuffers(1, &colour);
        }
        if (fb) {
            drmModeRmFB(fd, fb);
        }
        if (bo) {
            gbm_bo_destroy(bo);
        }
    }

    bool create(gbm_device *device, Gpu &gpu, uint32_t width, uint32_t height,
                const std::vector<uint64_t> &modifiers, bool addModifiers);
    int fd;
    gbm_bo *bo = nullptr;
    uint32_t fb = 0;
    GLuint fbo = 0;
    GLuint colour = 0;
};

struct Borrowed {
    explicit Borrowed(int deviceFd) : fd(deviceFd) {}
    ~Borrowed() { drop(); }
    Borrowed(const Borrowed &) = delete;
    Borrowed &operator=(const Borrowed &) = delete;

    void drop()
    {
        if (fb) {
            drmModeRmFB(fd, std::exchange(fb, 0));
        }
        if (bo) {
            gbm_bo_destroy(std::exchange(bo, nullptr));
        }
    }
    void take(gbm_device *device, const DmaBuffer &picture, bool addModifiers);

    int fd;
    gbm_bo *bo = nullptr;
    uint32_t fb = 0;
    std::map<uint32_t, bool> planes;
};

uint32_t solidFormat(uint32_t kind)
{
    switch (kind) {
    case DRM_FORMAT_ARGB8888: return DRM_FORMAT_XRGB8888;
    case DRM_FORMAT_ABGR8888: return DRM_FORMAT_XBGR8888;
    case DRM_FORMAT_ARGB2101010: return DRM_FORMAT_XRGB2101010;
    case DRM_FORMAT_ABGR2101010: return DRM_FORMAT_XBGR2101010;
    default: return kind;
    }
}

void Borrowed::take(gbm_device *device, const DmaBuffer &picture, bool addModifiers)
{
    const bool fits = addModifiers ? picture.modifier != DRM_FORMAT_MOD_INVALID : picture.modifier == DRM_FORMAT_MOD_LINEAR || picture.modifier == DRM_FORMAT_MOD_INVALID;
    if (picture.count < 1 || picture.count > picture.planes.size() || !fits) {
        return;
    }
    gbm_import_fd_modifier_data source{};
    source.width = picture.width;
    source.height = picture.height;
    source.format = picture.format;
    source.num_fds = picture.count;
    source.modifier = picture.modifier;
    for (uint32_t plane = 0; plane < picture.count; ++plane) {
        source.fds[plane] = picture.planes[plane].fd.get();
        source.strides[plane] = static_cast<int>(picture.planes[plane].stride);
        source.offsets[plane] = static_cast<int>(picture.planes[plane].offset);
    }
    bo = gbm_bo_import(device, GBM_BO_IMPORT_FD_MODIFIER, &source, GBM_BO_USE_SCANOUT);
    if (!bo) {
        return;
    }
    std::array<uint32_t, 4> handles{}, pitches{}, offsets{};
    std::array<uint64_t, 4> layout{};
    for (uint32_t plane = 0; plane < picture.count; ++plane) {
        handles[plane] = gbm_bo_get_handle_for_plane(bo, static_cast<int>(plane)).u32;
        pitches[plane] = picture.planes[plane].stride;
        offsets[plane] = picture.planes[plane].offset;
        layout[plane] = picture.modifier;
    }
    const uint32_t kind = solidFormat(picture.format);
    if (addModifiers) {
        drmModeAddFB2WithModifiers(fd, picture.width, picture.height, kind, handles.data(), pitches.data(), offsets.data(), layout.data(), &fb, DRM_MODE_FB_MODIFIERS);
    } else {
        drmModeAddFB2(fd, picture.width, picture.height, kind, handles.data(), pitches.data(), offsets.data(), &fb, 0);
    }
}

class PointerSheet
{
public:
    static std::unique_ptr<PointerSheet> create(int fd, uint32_t width, uint32_t height)
    {
        drm_mode_create_dumb made{};
        made.width = width;
        made.height = height;
        made.bpp = 32;
        if (drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &made) != 0) {
            return {};
        }
        std::unique_ptr<PointerSheet> sheet(new PointerSheet(fd, made.handle, made.size));
        drm_mode_map_dumb map{};
        map.handle = made.handle;
        if (made.pitch != width * 4 || drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map) != 0) {
            return {};
        }
        void *memory = mmap(nullptr, made.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, static_cast<off_t>(map.offset));
        if (memory == MAP_FAILED) {
            return {};
        }
        sheet->m_pixels = {static_cast<uint32_t *>(memory), size_t(width) * height};
        std::ranges::fill(sheet->m_pixels, 0);
        return sheet;
    }
    ~PointerSheet()
    {
        if (!m_pixels.empty()) {
            munmap(m_pixels.data(), m_bytes);
        }
        drm_mode_destroy_dumb gone{m_handle};
        drmIoctl(m_fd, DRM_IOCTL_MODE_DESTROY_DUMB, &gone);
    }
    PointerSheet(const PointerSheet &) = delete;
    PointerSheet &operator=(const PointerSheet &) = delete;

    uint32_t handle() const { return m_handle; }
    std::span<uint32_t> pixels() const { return m_pixels; }

private:
    PointerSheet(int fd, uint32_t handle, size_t bytes) : m_fd(fd), m_handle(handle), m_bytes(bytes) {}

    int m_fd;
    uint32_t m_handle;
    size_t m_bytes;
    std::span<uint32_t> m_pixels;
};

bool Buffer::create(gbm_device *device, Gpu &gpu, uint32_t width, uint32_t height,
                    const std::vector<uint64_t> &modifiers, bool addModifiers)
{
    const bool linear = modifiers.size() == 1 && modifiers.front() == DRM_FORMAT_MOD_LINEAR;
    constexpr uint32_t usage = GBM_BO_USE_RENDERING | GBM_BO_USE_SCANOUT;
    if (addModifiers && !modifiers.empty()) {
        bo = gbm_bo_create_with_modifiers2(device, width, height, format, modifiers.data(), modifiers.size(), usage);
    }
    if (!bo && linear) {
        bo = gbm_bo_create(device, width, height, format, usage | GBM_BO_USE_LINEAR);
    }
    if (!bo) {
        return false;
    }

    const int count = gbm_bo_get_plane_count(bo);
    const uint64_t modifier = gbm_bo_get_modifier(bo);
    if (count < 1 || count > 4 || (modifier != DRM_FORMAT_MOD_INVALID &&
        std::find(modifiers.begin(), modifiers.end(), modifier) == modifiers.end()) ||
        (modifier == DRM_FORMAT_MOD_INVALID && !linear)) {
        return false;
    }
    const bool explicitModifier = addModifiers && modifier != DRM_FORMAT_MOD_INVALID;
    const bool imageModifiers = gpu.has("EGL_EXT_image_dma_buf_import_modifiers");
    if (!gpu.has("EGL_EXT_image_dma_buf_import") ||
        (!imageModifiers && (count > 3 || (modifier != DRM_FORMAT_MOD_INVALID && modifier != DRM_FORMAT_MOD_LINEAR)))) {
        return false;
    }

    std::array<uint32_t, 4> handles{}, pitches{}, offsets{};
    std::array<uint64_t, 4> layout{};
    std::array<Fd, 4> dmaFds{Fd(), Fd(), Fd(), Fd()};
    std::vector<EGLAttrib> attrs{EGL_WIDTH, width, EGL_HEIGHT, height, EGL_LINUX_DRM_FOURCC_EXT, format};
    constexpr EGLAttrib fdAttr[] = {EGL_DMA_BUF_PLANE0_FD_EXT, EGL_DMA_BUF_PLANE1_FD_EXT,
                                    EGL_DMA_BUF_PLANE2_FD_EXT, EGL_DMA_BUF_PLANE3_FD_EXT};
    constexpr EGLAttrib offsetAttr[] = {EGL_DMA_BUF_PLANE0_OFFSET_EXT, EGL_DMA_BUF_PLANE1_OFFSET_EXT,
                                        EGL_DMA_BUF_PLANE2_OFFSET_EXT, EGL_DMA_BUF_PLANE3_OFFSET_EXT};
    constexpr EGLAttrib pitchAttr[] = {EGL_DMA_BUF_PLANE0_PITCH_EXT, EGL_DMA_BUF_PLANE1_PITCH_EXT,
                                       EGL_DMA_BUF_PLANE2_PITCH_EXT, EGL_DMA_BUF_PLANE3_PITCH_EXT};
    constexpr EGLAttrib lowAttr[] = {EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT,
                                     EGL_DMA_BUF_PLANE2_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_LO_EXT};
    constexpr EGLAttrib highAttr[] = {EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT,
                                      EGL_DMA_BUF_PLANE2_MODIFIER_HI_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_HI_EXT};

    for (int i = 0; i < count; ++i) {
        handles[i] = gbm_bo_get_handle_for_plane(bo, i).u32;
        pitches[i] = gbm_bo_get_stride_for_plane(bo, i);
        offsets[i] = gbm_bo_get_offset(bo, i);
        layout[i] = modifier;
        dmaFds[i] = Fd(gbm_bo_get_fd_for_plane(bo, i));
        if (!dmaFds[i] || !pitches[i] || !handles[i]) {
            return false;
        }
        attrs.insert(attrs.end(), {fdAttr[i], dmaFds[i].get(), offsetAttr[i], offsets[i], pitchAttr[i], pitches[i]});
        if (imageModifiers && modifier != DRM_FORMAT_MOD_INVALID) {
            attrs.insert(attrs.end(), {lowAttr[i], static_cast<uint32_t>(modifier),
                                       highAttr[i], static_cast<uint32_t>(modifier >> 32)});
        }
    }
    int added = -1;
    if (explicitModifier) {
        added = drmModeAddFB2WithModifiers(fd, width, height, format, handles.data(), pitches.data(),
                                          offsets.data(), layout.data(), &fb, DRM_MODE_FB_MODIFIERS);
    }
    if (added != 0 && linear) {
        added = drmModeAddFB2(fd, width, height, format, handles.data(), pitches.data(), offsets.data(), &fb, 0);
    }
    if (added != 0) {
        return false;
    }

    attrs.push_back(EGL_NONE);
    const auto bindImage = reinterpret_cast<void (GL_APIENTRYP)(GLenum, void *)>(
        eglGetProcAddress("glEGLImageTargetRenderbufferStorageOES"));
    if (!bindImage) {
        return false;
    }
    const EGLImage image = eglCreateImage(gpu.display(), EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, attrs.data());
    if (image == EGL_NO_IMAGE) {
        return false;
    }
    glGenRenderbuffers(1, &colour);
    glBindRenderbuffer(GL_RENDERBUFFER, colour);
    bindImage(GL_RENDERBUFFER, image);
    eglDestroyImage(gpu.display(), image);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colour);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        return false;
    }
    constexpr GLfloat black[] = {0, 0, 0, 1};
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearBufferfv(GL_COLOR, 0, black);
    return true;
}

struct Connection {
    uint32_t id;
    uint32_t crtc;
    std::vector<drmModeModeInfo> modes;
    std::optional<drmModeModeInfo> mode;
    Route route;
    Monitor monitor;
};

std::vector<uint8_t> blobOf(int fd, const drmModeConnector &connector, std::string_view name)
{
    for (int i = 0; i < connector.count_props; ++i) {
        const std::unique_ptr<drmModePropertyRes, decltype(&drmModeFreeProperty)> property(drmModeGetProperty(fd, connector.props[i]), drmModeFreeProperty);
        if (!property || name != property->name || !(property->flags & DRM_MODE_PROP_BLOB) || !connector.prop_values[i]) {
            continue;
        }
        const Blob blob(drmModeGetPropertyBlob(fd, static_cast<uint32_t>(connector.prop_values[i])), drmModeFreePropertyBlob);
        if (blob && blob->data) {
            const auto *bytes = static_cast<const uint8_t *>(blob->data);
            return {bytes, bytes + blob->length};
        }
    }
    return {};
}

std::string chosenOf(int fd, const drmModeConnector &connector, std::string_view name)
{
    for (int i = 0; i < connector.count_props; ++i) {
        const std::unique_ptr<drmModePropertyRes, decltype(&drmModeFreeProperty)> property(drmModeGetProperty(fd, connector.props[i]), drmModeFreeProperty);
        if (!property || name != property->name || !(property->flags & DRM_MODE_PROP_ENUM)) {
            continue;
        }
        const std::span<const drm_mode_property_enum> choices(property->enums, static_cast<size_t>(property->count_enums));
        const auto at = std::ranges::find(choices, connector.prop_values[i], &drm_mode_property_enum::value);
        return at == choices.end() ? std::string() : std::string(at->name, strnlen(at->name, sizeof(at->name)));
    }
    return {};
}

Monitor monitorOf(int fd, const drmModeConnector &connector)
{
    Monitor monitor;
    const char *type = drmModeGetConnectorTypeName(connector.connector_type);
    monitor.connector = std::string(type ? type : "Unknown") + "-" + std::to_string(connector.connector_type_id);
    monitor.internal = connector.connector_type == DRM_MODE_CONNECTOR_LVDS || connector.connector_type == DRM_MODE_CONNECTOR_eDP ||
        connector.connector_type == DRM_MODE_CONNECTOR_DSI;
    if (connector.connection != DRM_MODE_CONNECTED) {
        return monitor;
    }
    monitor.standing = standingTurn(chosenOf(fd, connector, "panel orientation"));
    const std::vector<uint8_t> path = blobOf(fd, connector, "PATH");
    const std::string_view place(reinterpret_cast<const char *>(path.data()), strnlen(reinterpret_cast<const char *>(path.data()), path.size()));
    if (const size_t from = place.find('-'); place.starts_with("mst:") && from != std::string_view::npos) {
        monitor.path = place.substr(from);
    }
    const std::vector<uint8_t> bytes = blobOf(fd, connector, "EDID");
    if (!bytes.empty()) {
        monitor.hash = md5(bytes);
        monitor.edid = bytes;
    }
    const std::optional<Edid> edid = Edid::read(bytes);
    bind_textdomain_codeset("kwin", "UTF-8");
    monitor.model = modelOf(monitor.connector, edid, dgettext("kwin", "unknown"));
    if (edid) {
        std::ifstream vendors("/usr/share/hwdata/pnp.ids");
        monitor.maker = edid->vendor(vendors);
        monitor.identifier = edid->identifier();
        monitor.millimetresWide = edid->millimetresWide;
        monitor.millimetresHigh = edid->millimetresHigh;
    }
    if (monitor.millimetresWide <= 0 || monitor.millimetresHigh <= 0) {
        monitor.millimetresWide = static_cast<int>(std::min<uint32_t>(connector.mmWidth, UINT16_MAX));
        monitor.millimetresHigh = static_cast<int>(std::min<uint32_t>(connector.mmHeight, UINT16_MAX));
    }
    return monitor;
}

struct Primary {
    uint32_t id;
    uint32_t possible;
    bool xrgb;
};

struct Layout {
    std::vector<Connection> connectors;
    std::vector<uint32_t> crtcs;
    std::vector<Primary> primaries;
    std::map<uint32_t, Object> objects;
};

struct LegacyState {
    uint32_t fb;
    uint32_t x;
    uint32_t y;
    std::optional<drmModeModeInfo> mode;
    std::vector<uint32_t> connectors;
};
}

class Scanout::Card
{
public:
    Card(int deviceFd, Loop &eventLoop, BackendEvents &callbacks)
        : fd(deviceFd), loop(eventLoop), events(callbacks), gbm(nullptr, gbm_device_destroy)
    {
    }

    class Screen final : public Output, public PanelPower, public PointerPlane
    {
    public:
        Screen(Card &owner, const Connection &connection, uint32_t crtcId, uint32_t planeId)
            : card(owner), connector(connection.id), crtc(crtcId), plane(planeId), mode(*connection.mode),
              shown(connection.monitor)
        {
        }

        ~Screen() override
        {
            hidePointer();
            card.loop.cancel(failure);
            card.loop.cancel(beating);
            if (modeBlob) {
                drmModeDestroyPropertyBlob(card.fd, modeBlob);
            }
        }

        uint32_t id() const override { return connector; }
        const Monitor &monitor() const override { return shown; }
        int width() const override { return mode.hdisplay; }
        int height() const override { return mode.vdisplay; }
        uint32_t refreshMillihertz() const override { return drm::refreshMillihertz(mode); }
        bool supportsPower() const override { return card.atomic; }
        bool setPower(bool on) override;
        int pointerRoom() const override { return card.pointerRoom; }
        bool showPointer(std::span<const uint32_t> pixels, int x, int y, int hotX, int hotY) override;
        void movePointer(int x, int y) override;
        void hidePointer() override;
        bool sendPointer(uint32_t flags);
        size_t prepareBlack();
        uint32_t beginFrame() override;
        int age() const override;
        bool needsFrameFence() const override
        {
            return fenceProperty && card.gpu->hasNativeFence();
        }
        bool present(int fence) override;
        bool presentPicture(const std::shared_ptr<kengine::Buffer> &picture) override;
        uint32_t current() const
        {
            return direct ? direct->fb : buffers[front]->fb;
        }
        std::optional<Nanoseconds> handover() const override
        {
            return drm::blanking(mode) + commitTime;
        }
        bool allocate(std::vector<uint64_t> modifiers);
        bool matches(const Connection &connection, uint32_t wantedCrtc, uint32_t wantedPlane) const;
        void failedFlip();

        Card &card;
        uint32_t connector;
        uint32_t crtc;
        uint32_t plane;
        drmModeModeInfo mode;
        Monitor shown;
        uint32_t modeBlob = 0;
        uint32_t fbProperty = 0;
        uint32_t fenceProperty = 0;
        std::array<std::unique_ptr<Buffer>, 3> buffers;
        std::array<uint64_t, 3> turns{};
        uint64_t turn = 0;
        int front = 0;
        int drawing = -1;
        int queued = -1;
        std::shared_ptr<Borrowed> direct;
        std::shared_ptr<Borrowed> coming;
        std::optional<Nanoseconds> completed;
        bool removed = false;
        bool powered = true;
        std::array<std::unique_ptr<PointerSheet>, 2> sheets;
        size_t sheet = 0;
        bool pointing = false;
        int pointerX = 0;
        int pointerY = 0;
        int hotX = 0;
        int hotY = 0;
        uint64_t failure = 0;
        uint64_t beating = 0;
        Beat beat;
    };

    ~Card()
    {
        for (const std::weak_ptr<Borrowed> &each : borrowed) {
            if (const auto picture = each.lock()) {
                picture->drop();
            }
        }
    }

    bool start();
    void stop(bool restoreState);
    std::shared_ptr<Borrowed> borrow(const kengine::Buffer &picture);
    bool makeCurrent() const;
    bool rebuild(bool force);
    std::optional<Layout> layout() const;
    void choose(std::vector<Connection> &connections) const;
    std::vector<uint64_t> modifiers(const Object &plane) const;
    bool commitAtomic(const Layout &layout, const std::vector<Screen *> &screens);
    bool commitLegacy(const Layout &layout, const std::vector<Screen *> &screens);
    bool restore();
    void hotplug(std::function<void(bool)> done = {});
    void answer(bool good);
    bool pending() const;
    void notifyPresented(Screen &screen);
    void tellPresented(Screen &screen);
    void pause();
    bool resume();
    void dispatch(uint32_t flags);
    static void pageFlip(int fd, unsigned sequence, unsigned seconds, unsigned micros, void *data);
    void flip(Screen &screen, unsigned seconds, unsigned micros);

    int fd;
    Loop &loop;
    BackendEvents &events;
    std::unique_ptr<gbm_device, decltype(&gbm_device_destroy)> gbm;
    std::unique_ptr<Gpu> gpu;
    EGLContext context = EGL_NO_CONTEXT;
    bool watched = false;
    bool atomic = false;
    bool active = false;
    bool dirty = false;
    bool stopped = false;
    bool changed = false;
    bool addModifiers = false;
    bool monotonic = false;
    int pointerRoom = 0;
    Snapshot saved;
    std::map<uint32_t, LegacyState> legacy;
    std::vector<std::weak_ptr<Borrowed>> borrowed;
    std::vector<std::unique_ptr<Screen>> screens;
    std::vector<std::function<void(bool)>> waiters;
};

bool Scanout::Card::Screen::allocate(std::vector<uint64_t> modifiers)
{
    for (auto &slot : buffers) {
        slot = std::make_unique<Buffer>(card.fd);
        if (!slot->create(card.gbm.get(), *card.gpu, width(), height(), modifiers, card.addModifiers)) {
            return false;
        }
        const auto modifier = gbm_bo_get_modifier(slot->bo);
        if (modifier != DRM_FORMAT_MOD_INVALID) {
            modifiers = {modifier};
        }
    }
    return true;
}

bool Scanout::Card::Screen::matches(const Connection &connection, uint32_t wantedCrtc, uint32_t wantedPlane) const
{
    return connector == connection.id && crtc == wantedCrtc && plane == wantedPlane &&
        shown.hash == connection.monitor.hash && std::memcmp(&mode, &*connection.mode, sizeof(mode)) == 0;
}

bool Scanout::Card::Screen::setPower(bool on)
{
    if (powered == on) {
        return true;
    }
    if (!card.atomic || !card.active || card.dirty || removed || queued >= 0) {
        return false;
    }
    const auto controller = readObject(card.fd, crtc, DRM_MODE_OBJECT_CRTC);
    const auto primary = readObject(card.fd, plane, DRM_MODE_OBJECT_PLANE);
    if (!controller || !primary) {
        return false;
    }
    Transaction request(card.fd);
    request.set(*controller, "ACTIVE", on);
    size_t blank = front;
    if (on) {
        if (!card.makeCurrent()) {
            return false;
        }
        blank = prepareBlack();
        glFinish();
        request.set(*primary, "FB_ID", buffers[blank]->fb);
    }
    if (!request.commit(DRM_MODE_ATOMIC_ALLOW_MODESET)) {
        return false;
    }
    if (on) {
        direct.reset();
        front = static_cast<int>(blank);
        drawing = -1;
    }
    powered = on;
    return true;
}

bool Scanout::Card::Screen::sendPointer(uint32_t flags)
{
    drm_mode_cursor2 wish{};
    wish.flags = flags;
    wish.crtc_id = crtc;
    wish.x = pointerX;
    wish.y = pointerY;
    if (pointing) {
        wish.width = static_cast<uint32_t>(card.pointerRoom);
        wish.height = static_cast<uint32_t>(card.pointerRoom);
        wish.handle = sheets[sheet]->handle();
        wish.hot_x = hotX;
        wish.hot_y = hotY;
    }
    return drmIoctl(card.fd, DRM_IOCTL_MODE_CURSOR2, &wish) == 0;
}

bool Scanout::Card::Screen::showPointer(std::span<const uint32_t> pixels, int x, int y, int hotAcross, int hotAlong)
{
    const auto room = static_cast<uint32_t>(card.pointerRoom);
    if (!room || !card.active || removed || pixels.size() != size_t(room) * room) {
        return false;
    }
    const size_t next = 1 - sheet;
    if (!sheets[next]) {
        sheets[next] = PointerSheet::create(card.fd, room, room);
    }
    if (!sheets[next]) {
        return false;
    }
    std::ranges::copy(pixels, sheets[next]->pixels().begin());
    sheet = next;
    pointing = true;
    pointerX = x;
    pointerY = y;
    hotX = hotAcross;
    hotY = hotAlong;
    if (!sendPointer(DRM_MODE_CURSOR_BO | DRM_MODE_CURSOR_MOVE)) {
        std::fprintf(stderr, "KEngine DRM: no pointer plane on %s: %s\n", shown.connector.c_str(), std::strerror(errno));
        pointing = false;
        return false;
    }
    return true;
}

void Scanout::Card::Screen::movePointer(int x, int y)
{
    pointerX = x;
    pointerY = y;
    if (pointing && card.active) {
        sendPointer(DRM_MODE_CURSOR_MOVE);
    }
}

void Scanout::Card::Screen::hidePointer()
{
    if (std::exchange(pointing, false) && card.active) {
        sendPointer(DRM_MODE_CURSOR_BO);
    }
}

size_t Scanout::Card::Screen::prepareBlack()
{
    const auto blank = (front + 1) % buffers.size();
    glBindFramebuffer(GL_FRAMEBUFFER, buffers[blank]->fbo);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    turns.fill(0);
    return blank;
}

uint32_t Scanout::Card::Screen::beginFrame()
{
    if (!powered || !card.active || card.dirty || removed || queued >= 0 || !card.makeCurrent()) {
        return 0;
    }
    if (drawing < 0) {
        drawing = (front + 1) % buffers.size();
    }
    return buffers[drawing]->fbo;
}

int Scanout::Card::Screen::age() const
{
    return drawing < 0 || !turns[drawing] ? 0 : static_cast<int>(turn - turns[drawing] + 1);
}

bool Scanout::Card::Screen::present(int fence)
{
    if (!card.active || card.dirty || removed || drawing < 0 || queued >= 0) {
        return false;
    }
    const int next = std::exchange(drawing, -1);
    if (!card.makeCurrent() || (needsFrameFence() && fence < 0)) {
        failedFlip();
        return false;
    }
    if (!needsFrameFence()) {
        glFlush();
    }
    const uint32_t fb = buffers[next]->fb;
    bool submitted = false;
    if (card.atomic) {
        Transaction request(card.fd);
        request.add(plane, fbProperty, fb);
        if (needsFrameFence()) {
            request.add(plane, fenceProperty, static_cast<uint64_t>(fence));
        }
        submitted = request.commit(DRM_MODE_ATOMIC_NONBLOCK | DRM_MODE_PAGE_FLIP_EVENT, this);
    } else {
        submitted = drmModePageFlip(card.fd, crtc, fb, DRM_MODE_PAGE_FLIP_EVENT, this) == 0;
    }
    if (!submitted) {
        failedFlip();
        return false;
    }
    queued = next;
    turns[next] = ++turn;
    card.loop.cancel(std::exchange(failure, 0));
    return true;
}

bool Scanout::Card::Screen::presentPicture(const std::shared_ptr<kengine::Buffer> &picture)
{
    if (!card.atomic || !card.active || card.dirty || removed || !powered || queued >= 0 || static_cast<int>(picture->width()) != width() || static_cast<int>(picture->height()) != height()) {
        return false;
    }
    const std::shared_ptr<Borrowed> next = card.borrow(*picture);
    if (!next || !next->fb) {
        return false;
    }
    Transaction request(card.fd);
    request.add(plane, fbProperty, next->fb);
    const auto [fit, unknown] = next->planes.try_emplace(plane, false);
    if (unknown) {
        fit->second = request.commit(DRM_MODE_ATOMIC_TEST_ONLY);
    }
    if (!fit->second || !request.commit(DRM_MODE_ATOMIC_NONBLOCK | DRM_MODE_PAGE_FLIP_EVENT, this)) {
        return false;
    }
    coming = next;
    queued = front;
    ++turn;
    card.loop.cancel(std::exchange(failure, 0));
    return true;
}

std::shared_ptr<Borrowed> Scanout::Card::borrow(const kengine::Buffer &picture)
{
    const DmaTexture *texture = picture.dmaTexture();
    if (!texture || !picture.dma()) {
        return {};
    }
    if (!texture->scanout) {
        const auto made = std::make_shared<Borrowed>(fd);
        made->take(gbm.get(), *picture.dma(), addModifiers);
        std::erase_if(borrowed, [](const std::weak_ptr<Borrowed> &each) { return each.expired(); });
        borrowed.push_back(made);
        texture->scanout = made;
    }
    return std::static_pointer_cast<Borrowed>(texture->scanout);
}

void Scanout::Card::Screen::failedFlip()
{
    if (!failure) {
        failure = card.loop.at(monotonicNow() + flipDeadline, [this] {
            failure = 0;
            std::fprintf(stderr, "KEngine DRM: page flips failed for five seconds on %s\n", shown.connector.c_str());
            card.loop.stop(70);
        });
    }
}

bool Scanout::Card::makeCurrent() const
{
    return gpu && (eglGetCurrentContext() == context ||
        eglMakeCurrent(gpu->display(), EGL_NO_SURFACE, EGL_NO_SURFACE, context));
}

bool Scanout::Card::start()
{
    uint64_t cap = 0;
    monotonic = drmGetCap(fd, DRM_CAP_TIMESTAMP_MONOTONIC, &cap) == 0 && cap;
    addModifiers = drmGetCap(fd, DRM_CAP_ADDFB2_MODIFIERS, &cap) == 0 && cap;
    if (drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1) == 0) {
        atomic = true;
    } else if (errno != EINVAL && errno != EOPNOTSUPP && errno != ENOTTY) {
        return false;
    }
    uint64_t across = 0;
    uint64_t along = 0;
    if (drmGetCap(fd, DRM_CAP_CURSOR_WIDTH, &across) != 0 || drmGetCap(fd, DRM_CAP_CURSOR_HEIGHT, &along) != 0) {
        across = along = 64;
    }
    pointerRoom = across == along && across <= largestPointer ? static_cast<int>(across) : 0;
    gbm.reset(gbm_create_device(fd));
    if (!gbm) {
        return false;
    }
    gpu = Gpu::on(gbm.get(), fd);
    if (!gpu) {
        return false;
    }
    context = eglGetCurrentContext();
    watched = loop.watch(fd, EPOLLIN, [this](uint32_t flags) { dispatch(flags); });
    active = watched;
    return watched && rebuild(true);
}

std::optional<Layout> Scanout::Card::layout() const
{
    const Resources resources(drmModeGetResources(fd), drmModeFreeResources);
    if (!resources || resources->count_crtcs < 0 || resources->count_crtcs > 32) {
        return {};
    }
    Layout layout;
    auto read = [&](uint32_t id, uint32_t type) {
        auto object = readObject(fd, id, type);
        if (!object) {
            return false;
        }
        layout.objects.emplace(id, std::move(*object));
        return true;
    };
    for (int i = 0; i < resources->count_crtcs; ++i) {
        const auto crtc = resources->crtcs[i];
        layout.crtcs.push_back(crtc);
        if (atomic && !read(crtc, DRM_MODE_OBJECT_CRTC)) {
            return {};
        }
    }
    for (int i = 0; i < resources->count_connectors; ++i) {
        const auto id = resources->connectors[i];
        const Connector connector(drmModeGetConnector(fd, id), drmModeFreeConnector);
        if (!connector || (atomic && !read(id, DRM_MODE_OBJECT_CONNECTOR))) {
            return {};
        }

        Connection state{id, 0, {}, {}, {0, {}}, monitorOf(fd, *connector)};
        if (atomic) {
            state.crtc = layout.objects.at(id).value("CRTC_ID");
        } else if (connector->encoder_id) {
            const Encoder encoder(drmModeGetEncoder(fd, connector->encoder_id), drmModeFreeEncoder);
            if (encoder) {
                state.crtc = encoder->crtc_id;
            }
        }
        if (connector->connection == DRM_MODE_CONNECTED && connector->count_modes > 0) {
            std::copy_if(connector->modes, connector->modes + connector->count_modes, std::back_inserter(state.modes), usable);
            for (int j = 0; j < connector->count_encoders; ++j) {
                const Encoder encoder(drmModeGetEncoder(fd, connector->encoders[j]), drmModeFreeEncoder);
                if (encoder) {
                    state.route.possible |= encoder->possible_crtcs;
                }
            }
            if (const auto old = std::find(layout.crtcs.begin(), layout.crtcs.end(), state.crtc); old != layout.crtcs.end()) {
                state.route.preferred = old - layout.crtcs.begin();
            }
        }
        layout.connectors.push_back(std::move(state));
    }

    choose(layout.connectors);

    if (atomic) {
        const Planes planes(drmModeGetPlaneResources(fd), drmModeFreePlaneResources);
        if (!planes) {
            return {};
        }
        for (uint32_t i = 0; i < planes->count_planes; ++i) {
            const auto id = planes->planes[i];
            const Plane plane(drmModeGetPlane(fd, id), drmModeFreePlane);
            if (!plane || !read(id, DRM_MODE_OBJECT_PLANE)) {
                return {};
            }
            const auto &object = layout.objects.at(id);
            if (object.properties.contains("type") && object.value("type") == DRM_PLANE_TYPE_PRIMARY) {
                bool xrgb = false;
                for (uint32_t j = 0; j < plane->count_formats; ++j) {
                    xrgb |= plane->formats[j] == format;
                }
                layout.primaries.push_back({id, plane->possible_crtcs, xrgb});
            }
        }
    }
    return layout;
}

void Scanout::Card::choose(std::vector<Connection> &connections) const
{
    std::vector<Offer> offers;
    std::vector<Connection *> offered;
    for (Connection &connection : connections) {
        if (connection.modes.empty()) {
            continue;
        }
        Offer offer{connection.monitor, {}};
        for (const drmModeModeInfo &mode : connection.modes) {
            offer.modes.push_back({mode.hdisplay, mode.vdisplay, refreshMillihertz(mode), (mode.type & DRM_MODE_TYPE_PREFERRED) != 0});
        }
        offers.push_back(std::move(offer));
        offered.push_back(&connection);
    }
    const auto chosen = events.chooseModes(offers);
    for (size_t i = 0; i < offered.size(); ++i) {
        if (chosen[i]) {
            offered[i]->mode = offered[i]->modes[*chosen[i]];
        }
    }
}

std::vector<uint64_t> Scanout::Card::modifiers(const Object &plane) const
{
    const auto id = plane.value("IN_FORMATS");
    if (!id || !addModifiers || !gpu->has("EGL_EXT_image_dma_buf_import_modifiers")) {
        return {DRM_FORMAT_MOD_LINEAR};
    }
    const Blob blob(drmModeGetPropertyBlob(fd, id), drmModeFreePropertyBlob);
    if (!blob || !blob->data) {
        return {};
    }
    auto parsed = parseModifiers({static_cast<const std::byte *>(blob->data), blob->length}, format);
    return parsed ? std::move(*parsed) : std::vector<uint64_t>{};
}

bool Scanout::Card::commitAtomic(const Layout &layout, const std::vector<Screen *> &next)
{
    Transaction request(fd, &saved);
    std::map<uint32_t, Screen *> byConnector, byCrtc, byPlane;
    for (auto *screen : next) {
        byConnector.emplace(screen->connector, screen);
        byCrtc.emplace(screen->crtc, screen);
        byPlane.emplace(screen->plane, screen);
    }
    for (const auto &connector : layout.connectors) {
        const auto target = byConnector.find(connector.id);
        request.set(layout.objects.at(connector.id), "CRTC_ID", target == byConnector.end() ? 0 : target->second->crtc);
    }
    for (const auto crtc : layout.crtcs) {
        const auto target = byCrtc.find(crtc);
        const auto &object = layout.objects.at(crtc);
        request.set(object, "MODE_ID", target == byCrtc.end() ? 0 : target->second->modeBlob);
        request.set(object, "ACTIVE", target != byCrtc.end() && target->second->powered);
    }
    for (const auto &[id, object] : layout.objects) {
        if (!object.properties.contains("FB_ID")) {
            continue;
        }
        const auto target = byPlane.find(id);
        if (target == byPlane.end()) {
            request.set(object, "FB_ID", 0);
            request.set(object, "CRTC_ID", 0);
            continue;
        }
        auto &screen = *target->second;
        request.set(object, "FB_ID", screen.current());
        request.set(object, "CRTC_ID", screen.crtc);
        request.set(object, "SRC_X", 0);
        request.set(object, "SRC_Y", 0);
        request.set(object, "SRC_W", uint64_t{screen.mode.hdisplay} << 16);
        request.set(object, "SRC_H", uint64_t{screen.mode.vdisplay} << 16);
        request.set(object, "CRTC_X", 0);
        request.set(object, "CRTC_Y", 0);
        request.set(object, "CRTC_W", screen.mode.hdisplay);
        request.set(object, "CRTC_H", screen.mode.vdisplay);
        if (object.properties.contains("rotation")) {
            request.set(object, "rotation", DRM_MODE_ROTATE_0);
        }
        if (object.properties.contains("alpha")) {
            request.set(object, "alpha", UINT16_MAX);
        }
    }
    if (!request.commit(DRM_MODE_ATOMIC_ALLOW_MODESET | DRM_MODE_ATOMIC_TEST_ONLY)) {
        return false;
    }
    kdp::UniqueFd fence;
    if (std::ranges::any_of(next, [](const Screen *screen) { return screen->needsFrameFence(); })) {
        fence = gpu->frameFence();
        if (!fence) {
            return false;
        }
        for (const auto *screen : next) {
            if (screen->needsFrameFence()) {
                request.add(screen->plane, screen->fenceProperty, static_cast<uint64_t>(fence.get()));
            }
        }
    }
    if (!request.commit(DRM_MODE_ATOMIC_ALLOW_MODESET)) {
        return false;
    }
    changed = true;
    return true;
}

bool Scanout::Card::commitLegacy(const Layout &layout, const std::vector<Screen *> &next)
{
    for (const auto id : layout.crtcs) {
        if (legacy.contains(id)) {
            continue;
        }
        const Crtc previous(drmModeGetCrtc(fd, id), drmModeFreeCrtc);
        if (!previous) {
            return false;
        }
        LegacyState state{previous->buffer_id, previous->x, previous->y, {}, {}};
        if (previous->mode_valid) {
            state.mode = previous->mode;
        }
        for (const auto &connector : layout.connectors) {
            if (connector.crtc == id) {
                state.connectors.push_back(connector.id);
            }
        }
        legacy.emplace(id, std::move(state));
    }

    changed = true;
    for (const auto crtc : layout.crtcs) {
        const auto target = std::find_if(next.begin(), next.end(), [crtc](const Screen *screen) {
            return screen->crtc == crtc;
        });
        if (target == next.end() && drmModeSetCrtc(fd, crtc, 0, 0, 0, nullptr, 0, nullptr) != 0) {
            return false;
        }
    }
    for (auto *screen : next) {
        if (drmModeSetCrtc(fd, screen->crtc, screen->buffers[screen->front]->fb,
                           0, 0, &screen->connector, 1, &screen->mode) != 0) {
            return false;
        }
    }
    return true;
}

bool Scanout::Card::rebuild(bool force)
{
    if (!makeCurrent()) {
        return false;
    }
    const auto state = layout();
    if (!state) {
        return false;
    }

    std::vector<Route> routes;
    std::vector<const Connection *> connected;
    for (const auto &connector : state->connectors) {
        if (connector.mode && connector.route.possible) {
            routes.push_back(connector.route);
            connected.push_back(&connector);
        }
    }
    std::vector<std::optional<unsigned>> legacyCrtcs;
    std::vector<std::optional<Pipeline>> pipelines;
    if (atomic) {
        std::vector<uint32_t> planes;
        for (const auto &plane : state->primaries) {
            planes.push_back(plane.xrgb ? plane.possible : 0);
        }
        pipelines = assignScanout(routes, state->crtcs.size(), planes);
    } else {
        legacyCrtcs = assignCrtcs(routes, state->crtcs.size());
    }

    std::vector<Screen *> next;
    std::vector<std::unique_ptr<Screen>> created;
    for (size_t i = 0; i < connected.size(); ++i) {
        if (atomic ? !pipelines[i] : !legacyCrtcs[i]) {
            std::fprintf(stderr, "KEngine DRM: no scanout CRTC for %s\n", connected[i]->monitor.connector.c_str());
            continue;
        }
        const auto crtc = state->crtcs[atomic ? pipelines[i]->crtc : *legacyCrtcs[i]];
        const uint32_t plane = atomic ? state->primaries[pipelines[i]->plane].id : 0;
        const auto old = std::find_if(screens.begin(), screens.end(), [&](const auto &screen) {
            return screen->matches(*connected[i], crtc, plane);
        });
        if (old != screens.end()) {
            (*old)->removed = false;
            next.push_back(old->get());
            continue;
        }
        auto screen = std::make_unique<Screen>(*this, *connected[i], crtc, plane);
        auto formats = std::vector<uint64_t>{DRM_FORMAT_MOD_LINEAR};
        if (atomic) {
            const auto &object = state->objects.at(plane);
            const auto fb = object.properties.find("FB_ID");
            if (fb == object.properties.end() ||
                drmModeCreatePropertyBlob(fd, &screen->mode, sizeof(screen->mode), &screen->modeBlob) != 0) {
                return false;
            }
            screen->fbProperty = fb->second.id;
            if (const auto fence = object.properties.find("IN_FENCE_FD"); fence != object.properties.end()) {
                screen->fenceProperty = fence->second.id;
            }
            formats = modifiers(object);
        }
        if (!screen->allocate(formats) && !screen->allocate({DRM_FORMAT_MOD_LINEAR})) {
            std::fprintf(stderr, "KEngine DRM: cannot allocate scanout buffers for %s\n", screen->shown.connector.c_str());
            return false;
        }
        next.push_back(screen.get());
        created.push_back(std::move(screen));
    }

    if (next.empty() && screens.empty()) {
        return connected.empty();
    }
    for (auto &screen : created) {
        const auto old = std::ranges::find_if(screens, [&](const auto &entry) {
            return entry->connector == screen->connector && entry->shown == screen->shown;
        });
        if (old != screens.end()) {
            screen->powered = (*old)->powered;
        }
    }
    if (force || !created.empty() || next.size() != screens.size()) {
        glFlush();
        if (atomic && !commitAtomic(*state, next)) {
            if (created.empty()) {
                return false;
            }
            for (auto &screen : created) {
                if (!screen->allocate({DRM_FORMAT_MOD_LINEAR})) {
                    return false;
                }
            }
            glFlush();
            if (!commitAtomic(*state, next)) {
                return false;
            }
        } else if (!atomic && !commitLegacy(*state, next)) {
            return false;
        }
        for (Screen *screen : next) {
            if (screen->pointing) {
                screen->sendPointer(DRM_MODE_CURSOR_BO | DRM_MODE_CURSOR_MOVE);
            }
        }
    }

    for (auto &screen : created) {
        const auto old = std::ranges::find_if(screens, [&](const auto &entry) {
            return entry->connector == screen->connector && entry->shown == screen->shown;
        });
        if (old != screens.end()) {
            (*old)->removed = true;
            notifyPresented(**old);
            std::swap(*old, screen);
            events.outputReplaced(**old);
            screen.reset();
        }
    }
    std::erase(created, nullptr);
    std::erase_if(screens, [&](const auto &screen) {
        if (std::find(next.begin(), next.end(), screen.get()) != next.end()) {
            return false;
        }
        screen->removed = true;
        notifyPresented(*screen);
        events.outputRemoved(*screen);
        return true;
    });
    for (auto &screen : created) {
        screens.push_back(std::move(screen));
        events.outputAdded(*screens.back());
    }
    return true;
}

bool Scanout::Card::restore()
{
    if (!changed) {
        return true;
    }
    if (!atomic) {
        const auto state = layout();
        if (!state) {
            return false;
        }
        bool ok = true;
        for (auto &[id, old] : legacy) {
            auto connectors = old.connectors;
            std::erase_if(connectors, [&](uint32_t connector) {
                return std::none_of(state->connectors.begin(), state->connectors.end(),
                                    [connector](const Connection &entry) { return entry.id == connector; });
            });
            if (old.mode && !connectors.empty()) {
                ok &= drmModeSetCrtc(fd, id, old.fb, old.x, old.y, connectors.data(), connectors.size(), &*old.mode) == 0;
            } else {
                ok &= drmModeSetCrtc(fd, id, 0, 0, 0, nullptr, 0, nullptr) == 0;
            }
        }
        return ok;
    }

    const auto state = layout();
    if (!state) {
        return false;
    }
    Transaction request(fd);
    for (const auto &[id, entries] : saved.values) {
        if (!state->objects.contains(id)) {
            continue;
        }
        for (const auto &[property, value] : entries) {
            request.add(id, property, value);
        }
    }
    return request.commit(DRM_MODE_ATOMIC_ALLOW_MODESET);
}

void Scanout::Card::stop(bool restoreState)
{
    if (stopped) {
        return;
    }
    stopped = true;
    if (watched) {
        loop.forget(fd);
    }
    for (const auto &screen : screens) {
        screen->hidePointer();
    }
    active = false;
    makeCurrent();
    if (watched && pending()) {
        pollfd event{fd, POLLIN, 0};
        if (poll(&event, 1, 100) > 0 && (event.revents & POLLIN)) {
            dispatch(EPOLLIN);
        }
    }
    if (restoreState && !restore()) {
        std::fprintf(stderr, "KEngine DRM: could not restore the previous CRTC state: %s\n", std::strerror(errno));
    }
    if (watched && pending()) {
        dispatch(EPOLLIN);
    }
    for (auto &screen : screens) {
        notifyPresented(*screen);
        events.outputRemoved(*screen);
    }
    screens.clear();
    for (const auto blob : saved.blobs) {
        drmModeDestroyPropertyBlob(fd, blob);
    }
}

bool Scanout::Card::pending() const
{
    return std::any_of(screens.begin(), screens.end(), [](const auto &screen) { return screen->queued >= 0; });
}

void Scanout::Card::answer(bool good)
{
    for (const auto &done : std::exchange(waiters, {})) {
        done(good);
    }
}

void Scanout::Card::hotplug(std::function<void(bool)> done)
{
    if (done) {
        waiters.push_back(std::move(done));
    }
    dirty = true;
    if (!active) {
        answer(false);
    } else if (!pending()) {
        dirty = false;
        const bool good = rebuild(false);
        if (!good) {
            std::fprintf(stderr, "KEngine DRM: could not apply the changed screen layout\n");
            if (!atomic) {
                loop.stop(70);
            }
        }
        for (auto &screen : screens) {
            notifyPresented(*screen);
        }
        answer(good);
    }
}

void Scanout::Card::pause()
{
    active = false;
    answer(false);
    for (const auto &screen : screens) {
        screen->drawing = -1;
        screen->pointing = false;
        loop.cancel(std::exchange(screen->failure, 0));
    }
}

bool Scanout::Card::resume()
{
    if (!drmIsMaster(fd)) {
        return false;
    }
    dispatch(EPOLLIN);
    if (pending()) {
        return false;
    }
    const auto state = layout();
    if (!state) {
        return false;
    }
    dirty = false;
    std::vector<Screen *> current;
    for (const auto &screen : screens) {
        const auto connector = std::find_if(state->connectors.begin(), state->connectors.end(), [&](const auto &entry) {
            return entry.id == screen->connector && entry.mode.has_value();
        });
        if (connector != state->connectors.end()) {
            current.push_back(screen.get());
        }
        screen->removed = connector == state->connectors.end();
    }
    if (!current.empty()) {
        if (!makeCurrent()) {
            return false;
        }
        for (auto *screen : current) {
            screen->front = static_cast<int>(screen->prepareBlack());
            screen->direct.reset();
        }
        glFinish();
        if (!(atomic ? commitAtomic(*state, current) : commitLegacy(*state, current))) {
            return false;
        }
        for (Screen *screen : current) {
            screen->sendPointer(DRM_MODE_CURSOR_BO);
        }
    }
    active = true;
    return true;
}

void Scanout::Card::dispatch(uint32_t flags)
{
    if (flags & (EPOLLERR | EPOLLHUP)) {
        std::fprintf(stderr, "KEngine DRM: lost the GPU device\n");
        loop.stop(70);
        return;
    }
    drmEventContext handler{};
    handler.version = 2;
    handler.page_flip_handler = pageFlip;
    if (drmHandleEvent(fd, &handler) < 0 && errno != EAGAIN && errno != EINTR && !stopped) {
        std::fprintf(stderr, "KEngine DRM: could not read GPU events\n");
        loop.stop(70);
        return;
    }
    if (active && dirty && !pending()) {
        hotplug();
    }
}

void Scanout::Card::pageFlip(int, unsigned, unsigned seconds, unsigned micros, void *data)
{
    auto &screen = *static_cast<Screen *>(data);
    screen.card.flip(screen, seconds, micros);
}

void Scanout::Card::flip(Screen &screen, unsigned seconds, unsigned micros)
{
    if (screen.queued < 0) {
        return;
    }
    screen.front = std::exchange(screen.queued, -1);
    screen.direct = std::move(screen.coming);
    screen.coming.reset();
    Nanoseconds time = Nanoseconds{seconds} * 1000000000 + Nanoseconds{micros} * 1000;
    if (!monotonic) {
        timespec real{};
        clock_gettime(CLOCK_REALTIME, &real);
        time += monotonicNow() - (Nanoseconds{real.tv_sec} * 1000000000 + real.tv_nsec);
    }
    const Nanoseconds shown = screen.beat.shown(time, screen.refreshMillihertz());
    screen.completed = shown;
    if (shown == time) {
        tellPresented(screen);
        return;
    }
    loop.cancel(screen.beating);
    screen.beating = loop.at(shown, [this, &screen] {
        screen.beating = 0;
        tellPresented(screen);
    });
}

void Scanout::Card::tellPresented(Screen &screen)
{
    if (!dirty || !active) {
        notifyPresented(screen);
    }
}

void Scanout::Card::notifyPresented(Screen &screen)
{
    if (const auto time = std::exchange(screen.completed, {})) {
        events.framePresented(screen, *time);
    }
}

Scanout::Scanout(int fd, Loop &loop, BackendEvents &events)
    : m_card(std::make_unique<Card>(fd, loop, events))
{
}

Scanout::~Scanout()
{
    m_card->stop(false);
}

bool Scanout::start() { return m_card->start(); }
void Scanout::stop(bool restore) { m_card->stop(restore); }
Gpu &Scanout::gpu() { return *m_card->gpu; }
std::optional<DmaBuffer> Scanout::allocate(uint32_t width, uint32_t height, uint32_t format, std::span<const uint64_t> modifiers)
{
    return drm::allocate(m_card->gbm.get(), width, height, format, modifiers);
}
void Scanout::hotplug(std::function<void(bool)> done) { m_card->hotplug(std::move(done)); }
void Scanout::pause() { m_card->pause(); }
bool Scanout::resume() { return m_card->resume(); }
}
