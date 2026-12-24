// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "scanout.h"

#include "canvas.h"
#include "choices.h"
#include "edid.h"
#include "loop.h"
#include "plain.h"
#include "render/gpu.h"
#include "session.h"
#include "server/panels.h"

#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <drm_fourcc.h>
#include <gbm.h>
#include <xf86drm.h>

#include <sys/epoll.h>
#include <time.h>

#include <algorithm>
#include <array>
#include <poll.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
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
constexpr Nanoseconds againAfter = 2000000;
constexpr uint32_t familyShift = 24;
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

bool holdsBlob(std::string_view name)
{
    constexpr std::array<std::string_view, 5> names{"MODE_ID", "GAMMA_LUT", "DEGAMMA_LUT", "CTM", "HDR_OUTPUT_METADATA"};
    return std::ranges::find(names, name) != names.end();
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
        if (oldValue && holdsBlob(name)) {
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
        if (fetched) {
            glDeleteBuffers(1, &fetched);
        }
        if (fb && !plain) {
            drmModeRmFB(fd, fb);
        }
        if (bo) {
            gbm_bo_destroy(bo);
        }
    }

    bool createCopied(uint32_t width, uint32_t height);
    void fetch(const Box &changed);
    bool copy();
    void blacken();
    bool create(gbm_device *device, Gpu &gpu, uint32_t width, uint32_t height,
                const std::vector<uint64_t> &modifiers, bool addModifiers);
    int fd;
    gbm_bo *bo = nullptr;
    uint32_t fb = 0;
    GLuint fbo = 0;
    GLuint colour = 0;
    std::unique_ptr<PlainPicture> plain;
    GLuint fetched = 0;
    Box part;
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

bool Buffer::createCopied(uint32_t width, uint32_t height)
{
    plain = PlainPicture::create(fd, width, height, format);
    if (!plain) {
        return false;
    }
    fb = plain->frame();
    glGenRenderbuffers(1, &colour);
    glBindRenderbuffer(GL_RENDERBUFFER, colour);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colour);
    glGenBuffers(1, &fetched);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, fetched);
    glBufferData(GL_PIXEL_PACK_BUFFER, GLsizeiptr{width} * height * 4, nullptr, GL_STREAM_READ);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && glGetError() == GL_NO_ERROR;
}

void Buffer::fetch(const Box &changed)
{
    part = changed;
    if (part.empty()) {
        return;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, fetched);
    glReadPixels(part.left, part.top, part.right - part.left, part.bottom - part.top, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
}

bool Buffer::copy()
{
    if (part.empty()) {
        return true;
    }
    const size_t count = static_cast<size_t>(part.right - part.left) * static_cast<size_t>(part.bottom - part.top);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, fetched);
    const void *pixels = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, static_cast<GLsizeiptr>(count * 4), GL_MAP_READ_BIT);
    if (pixels) {
        plain->take({static_cast<const uint32_t *>(pixels), count}, part);
        glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    return pixels != nullptr;
}

void Buffer::blacken()
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    if (plain) {
        plain->clear();
    }
}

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
    uint32_t power;
    std::vector<drmModeModeInfo> modes;
    std::optional<drmModeModeInfo> mode;
    Route route;
    Monitor monitor;
};

uint32_t propertyOf(int fd, const drmModeConnector &connector, std::string_view name)
{
    for (int i = 0; i < connector.count_props; ++i) {
        const std::unique_ptr<drmModePropertyRes, decltype(&drmModeFreeProperty)> property(drmModeGetProperty(fd, connector.props[i]), drmModeFreeProperty);
        if (property && name == property->name) {
            return property->prop_id;
        }
    }
    return 0;
}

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
    monitor.internal = isBuiltIn(connector.connector_type);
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
    std::vector<Primary> pointers;
    std::map<uint32_t, Object> objects;
};

void forget(Transaction &request, const Object &object, std::initializer_list<const char *> names)
{
    for (const char *name : names) {
        if (object.properties.contains(name)) {
            request.set(object, name, 0);
        }
    }
}

bool wished(const char *name)
{
    const char *value = std::getenv(name);
    return value && std::string_view(value) == "1";
}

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
    Card(int deviceFd, Loop &eventLoop, BackendEvents &callbacks, Part role)
        : fd(deviceFd), loop(eventLoop), events(callbacks), part(std::move(role)), gbm(nullptr, gbm_device_destroy), gpu(part.painter),
          copies(gpu != nullptr)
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
            abandon();
            card.loop.cancel(failure);
            card.loop.cancel(silence);
            card.loop.cancel(beating);
            if (modeBlob) {
                drmModeDestroyPropertyBlob(card.fd, modeBlob);
            }
        }

        uint32_t id() const override { return connector | card.part.family << familyShift; }
        const Monitor &monitor() const override { return shown; }
        int width() const override { return mode.hdisplay; }
        int height() const override { return mode.vdisplay; }
        uint32_t refreshMillihertz() const override { return drm::refreshMillihertz(mode); }
        bool supportsPower() const override { return card.atomic || powerProperty; }
        bool setPower(bool on) override;
        bool setOldPower(bool on);
        int pointerRoom() const override { return card.waits && !pointerPlane ? 0 : card.pointerRoom; }
        bool pointerRides() const override { return card.waits; }
        bool pointerWaits() const override { return card.waits && pointerStale; }
        bool sendPointer() override;
        void addPointer(Transaction &request) const;
        bool showPointer(std::span<const uint32_t> pixels, int x, int y, int hotX, int hotY) override;
        void movePointer(int x, int y) override;
        void hidePointer() override;
        bool tellPointer(uint32_t flags);
        size_t prepareBlack();
        uint32_t beginFrame() override;
        int age() const override;
        bool needsFrameFence() const override
        {
            return (card.waits || fenceProperty) && !card.copies && card.gpu->hasNativeFence();
        }
        bool present(int fence, const Box &changed) override;
        bool presentPicture(const std::shared_ptr<kengine::Buffer> &picture) override;
        void waitFor(kdp::UniqueFd fence);
        void send();
        bool submit(int fence);
        void sent();
        void abandon();
        uint32_t current() const
        {
            return direct ? direct->fb : buffers[front]->fb;
        }
        std::optional<Nanoseconds> handover() const override
        {
            return drm::blanking(mode) + commitTime + copying;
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
        uint32_t powerProperty = 0;
        std::optional<Object> pointerPlane;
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
        std::array<std::unique_ptr<PlainPicture>, 2> sheets;
        size_t sheet = 0;
        size_t seen = 0;
        bool pointing = false;
        bool pointerStale = false;
        int pointerX = 0;
        int pointerY = 0;
        int hotX = 0;
        int hotY = 0;
        kdp::UniqueFd finishing;
        bool waiting = false;
        uint64_t again = 0;
        Nanoseconds began = 0;
        Nanoseconds copying = 0;
        uint64_t failure = 0;
        uint64_t silence = 0;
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

    bool open();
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
    void flip(Screen &screen, Nanoseconds time);

    int fd;
    Loop &loop;
    BackendEvents &events;
    Part part;
    std::unique_ptr<gbm_device, decltype(&gbm_device_destroy)> gbm;
    std::unique_ptr<Gpu> own;
    Gpu *gpu;
    bool copies;
    bool waits = false;
    mutable std::vector<Offer> offers;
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
        if (card.copies) {
            if (!slot->createCopied(static_cast<uint32_t>(width()), static_cast<uint32_t>(height()))) {
                return false;
            }
            continue;
        }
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
    if (!supportsPower() || !card.active || card.dirty || removed || queued >= 0) {
        return false;
    }
    if (!card.atomic) {
        return setOldPower(on);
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

bool Scanout::Card::Screen::setOldPower(bool on)
{
    if (on) {
        if (!card.makeCurrent()) {
            return false;
        }
        const size_t blank = prepareBlack();
        glFinish();
        if (drmModeSetCrtc(card.fd, crtc, buffers[blank]->fb, 0, 0, &connector, 1, &mode) != 0) {
            return false;
        }
        front = static_cast<int>(blank);
        drawing = -1;
    }
    if (drmModeConnectorSetProperty(card.fd, connector, powerProperty, on ? DRM_MODE_DPMS_ON : DRM_MODE_DPMS_OFF) != 0) {
        return false;
    }
    powered = on;
    return true;
}

bool Scanout::Card::Screen::tellPointer(uint32_t flags)
{
    if (card.waits) {
        pointerStale = true;
        return true;
    }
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
    const size_t next = 1 - (card.waits ? seen : sheet);
    if (!sheets[next]) {
        sheets[next] = PlainPicture::create(card.fd, room, room, card.waits ? DRM_FORMAT_ARGB8888 : 0);
    }
    if (!sheets[next]) {
        return false;
    }
    sheets[next]->fill(pixels);
    sheet = next;
    pointing = true;
    pointerX = x;
    pointerY = y;
    hotX = hotAcross;
    hotY = hotAlong;
    if (!tellPointer(DRM_MODE_CURSOR_BO | DRM_MODE_CURSOR_MOVE)) {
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
        tellPointer(DRM_MODE_CURSOR_MOVE);
    }
}

void Scanout::Card::Screen::hidePointer()
{
    if (std::exchange(pointing, false) && card.active) {
        tellPointer(DRM_MODE_CURSOR_BO);
    }
}

void Scanout::Card::Screen::addPointer(Transaction &request) const
{
    const auto add = [&](const char *name, uint64_t value) {
        if (const auto at = pointerPlane->properties.find(name); at != pointerPlane->properties.end()) {
            request.add(pointerPlane->id, at->second.id, value);
        }
    };
    const auto room = static_cast<uint64_t>(card.pointerRoom);
    add("FB_ID", pointing ? sheets[sheet]->frame() : 0);
    add("CRTC_ID", pointing ? crtc : 0);
    if (pointing) {
        add("SRC_X", 0);
        add("SRC_Y", 0);
        add("SRC_W", room << 16);
        add("SRC_H", room << 16);
        add("CRTC_X", static_cast<uint64_t>(static_cast<int64_t>(pointerX)));
        add("CRTC_Y", static_cast<uint64_t>(static_cast<int64_t>(pointerY)));
        add("CRTC_W", room);
        add("CRTC_H", room);
        add("HOTSPOT_X", static_cast<uint64_t>(hotX));
        add("HOTSPOT_Y", static_cast<uint64_t>(hotY));
    }
}

bool Scanout::Card::Screen::sendPointer()
{
    if (!pointerWaits() || !pointerPlane || !card.active || card.dirty || removed || !powered || queued >= 0) {
        return false;
    }
    Transaction request(card.fd);
    request.add(plane, fbProperty, current());
    addPointer(request);
    if (!request.commit(DRM_MODE_ATOMIC_NONBLOCK | DRM_MODE_PAGE_FLIP_EVENT, this)) {
        return false;
    }
    coming = direct;
    queued = front;
    sent();
    return true;
}

size_t Scanout::Card::Screen::prepareBlack()
{
    const auto blank = (front + 1) % buffers.size();
    buffers[blank]->blacken();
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

bool Scanout::Card::Screen::present(int fence, const Box &changed)
{
    if (!card.active || card.dirty || removed || drawing < 0 || queued >= 0) {
        return false;
    }
    const int next = std::exchange(drawing, -1);
    if (!card.makeCurrent() || (needsFrameFence() && fence < 0)) {
        failedFlip();
        return false;
    }
    queued = next;
    turns[next] = ++turn;
    if (card.copies || card.waits) {
        began = monotonicNow();
        kdp::UniqueFd ready;
        if (card.copies) {
            buffers[next]->fetch(changed);
            ready = card.gpu->frameFence();
        } else if (fence >= 0) {
            ready = kdp::UniqueFd(fcntl(fence, F_DUPFD_CLOEXEC, 0));
        }
        waitFor(std::move(ready));
        return true;
    }
    if (!needsFrameFence()) {
        glFlush();
    }
    if (!submit(fence)) {
        queued = -1;
        turns[next] = 0;
        failedFlip();
        return false;
    }
    sent();
    return true;
}

void Scanout::Card::Screen::waitFor(kdp::UniqueFd fence)
{
    waiting = true;
    finishing = std::move(fence);
    if (finishing && card.loop.watch(finishing.get(), EPOLLIN, [this](uint32_t) { send(); })) {
        return;
    }
    finishing = {};
    glFinish();
    send();
}

void Scanout::Card::Screen::send()
{
    if (finishing) {
        card.loop.forget(finishing.get());
        finishing = {};
    }
    if (card.copies && !again && !(card.makeCurrent() && buffers[queued]->copy())) {
        turns[queued] = 0;
    }
    again = 0;
    if (!submit(-1)) {
        failedFlip();
        again = card.loop.at(monotonicNow() + againAfter, [this] { send(); });
        return;
    }
    waiting = false;
    if (card.copies) {
        copying = std::max(monotonicNow() - began, copying - copying / 16);
    }
    sent();
}

bool Scanout::Card::Screen::submit(int fence)
{
    const uint32_t fb = buffers[queued]->fb;
    if (!card.atomic) {
        return drmModePageFlip(card.fd, crtc, fb, DRM_MODE_PAGE_FLIP_EVENT, this) == 0;
    }
    Transaction request(card.fd);
    request.add(plane, fbProperty, fb);
    if (fence >= 0 && fenceProperty) {
        request.add(plane, fenceProperty, static_cast<uint64_t>(fence));
    }
    if (pointerWaits() && pointerPlane) {
        addPointer(request);
    }
    return request.commit(DRM_MODE_ATOMIC_NONBLOCK | DRM_MODE_PAGE_FLIP_EVENT, this);
}

void Scanout::Card::Screen::sent()
{
    if (std::exchange(pointerStale, false)) {
        seen = sheet;
    }
    card.loop.cancel(std::exchange(failure, 0));
    card.loop.cancel(silence);
    silence = card.loop.at(monotonicNow() + flipDeadline, [this] {
        silence = 0;
        std::fprintf(stderr, "KEngine DRM: the driver did not say that a frame is shown on %s\n", shown.connector.c_str());
        card.flip(*this, monotonicNow());
    });
}

void Scanout::Card::Screen::abandon()
{
    if (!std::exchange(waiting, false)) {
        return;
    }
    if (finishing) {
        card.loop.forget(finishing.get());
        finishing = {};
    }
    card.loop.cancel(std::exchange(again, 0));
    queued = -1;
    turns.fill(0);
    completed = monotonicNow();
}

bool Scanout::Card::Screen::presentPicture(const std::shared_ptr<kengine::Buffer> &picture)
{
    if (!card.atomic || card.copies || !card.active || card.dirty || removed || !powered || queued >= 0 || static_cast<int>(picture->width()) != width() || static_cast<int>(picture->height()) != height()) {
        return false;
    }
    const std::shared_ptr<Borrowed> next = card.borrow(*picture);
    if (!next || !next->fb) {
        return false;
    }
    Transaction request(card.fd);
    request.add(plane, fbProperty, next->fb);
    if (pointerWaits() && pointerPlane) {
        addPointer(request);
    }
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
    sent();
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
            card.part.lost();
        });
    }
}

bool Scanout::Card::makeCurrent() const
{
    return gpu && gpu->makeCurrent();
}

bool Scanout::Card::open()
{
    uint64_t cap = 0;
    monotonic = drmGetCap(fd, DRM_CAP_TIMESTAMP_MONOTONIC, &cap) == 0 && cap;
    addModifiers = drmGetCap(fd, DRM_CAP_ADDFB2_MODIFIERS, &cap) == 0 && cap;
    const std::unique_ptr<drmVersion, decltype(&drmFreeVersion)> driver(drmGetVersion(fd), drmFreeVersion);
    const std::string_view name(driver && driver->name ? driver->name : "");
    if (wished("KENGINE_DRM_OLD")) {
        std::fputs("KEngine DRM: only the old way of showing frames is used, as asked\n", stderr);
    } else if (drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1) == 0) {
        atomic = true;
    } else if (errno != EINVAL && errno != EOPNOTSUPP && errno != ENOTTY) {
        return false;
    }
    uint64_t across = 0;
    uint64_t along = 0;
    if (drmGetCap(fd, DRM_CAP_CURSOR_WIDTH, &across) != 0 || drmGetCap(fd, DRM_CAP_CURSOR_HEIGHT, &along) != 0) {
        across = along = 64;
    }
    waits = atomic && (name == "nvidia-drm" || wished("KENGINE_DRM_WAIT"));
    if (waits) {
        drmSetClientCap(fd, DRM_CLIENT_CAP_CURSOR_PLANE_HOTSPOT, 1);
    }
    std::fprintf(stderr, "KEngine DRM: %s %d.%d.%d%s%s%s\n", name.empty() ? "unknown driver" : driver->name, driver ? driver->version_major : 0,
                 driver ? driver->version_minor : 0, driver ? driver->version_patchlevel : 0, atomic ? "" : ", without atomic commits",
                 waits ? ", waits for its frames itself" : "", copies ? ", gets copies of the frames of the first card" : "");
    pointerRoom = across == along && across <= largestPointer ? static_cast<int>(across) : 0;
    if (!copies) {
        gbm.reset(gbm_create_device(fd));
        own = gbm ? Gpu::on(gbm.get(), fd) : nullptr;
        gpu = own.get();
        if (!gpu) {
            return false;
        }
    }
    watched = loop.watch(fd, EPOLLIN, [this](uint32_t flags) { dispatch(flags); });
    active = watched;
    return watched;
}

bool Scanout::Card::start()
{
    return rebuild(true);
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

        Connection state{id, 0, atomic ? 0 : propertyOf(fd, *connector, "DPMS"), {}, {}, {0, {}}, monitorOf(fd, *connector)};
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
            if (object.properties.contains("type") && object.value("type") == DRM_PLANE_TYPE_CURSOR) {
                layout.pointers.push_back({id, plane->possible_crtcs, true});
            } else if (object.properties.contains("type") && object.value("type") == DRM_PLANE_TYPE_PRIMARY) {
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
    offers.clear();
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
    const auto chosen = part.choose(offers);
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
        const auto &object = layout.objects.at(connector.id);
        request.set(object, "CRTC_ID", target == byConnector.end() ? 0 : target->second->crtc);
        if (target != byConnector.end()) {
            forget(request, object, {"link-status", "HDR_OUTPUT_METADATA", "Colorspace"});
        }
    }
    for (const auto crtc : layout.crtcs) {
        const auto target = byCrtc.find(crtc);
        const auto &object = layout.objects.at(crtc);
        request.set(object, "MODE_ID", target == byCrtc.end() ? 0 : target->second->modeBlob);
        request.set(object, "ACTIVE", target != byCrtc.end() && target->second->powered);
        if (target != byCrtc.end()) {
            forget(request, object, {"GAMMA_LUT", "DEGAMMA_LUT", "CTM", "VRR_ENABLED"});
        }
    }
    for (const auto &[id, object] : layout.objects) {
        if (!object.properties.contains("FB_ID")) {
            continue;
        }
        const auto target = byPlane.find(id);
        const auto pointed = std::ranges::find_if(next, [id](const Screen *screen) { return screen->pointerPlane && screen->pointerPlane->id == id && screen->pointing; });
        if (pointed != next.end()) {
            (*pointed)->addPointer(request);
            continue;
        }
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
        if (!screen->powered) {
            drmModeConnectorSetProperty(fd, screen->connector, screen->powerProperty, DRM_MODE_DPMS_OFF);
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
            if (!copies) {
                formats = modifiers(object);
            }
            if (waits) {
                const auto at = std::ranges::find(state->crtcs, crtc) - state->crtcs.begin();
                const auto free = std::ranges::find_if(state->pointers, [&](const Primary &each) {
                    return each.possible & 1u << at && std::ranges::none_of(next, [&each](const Screen *other) { return other->pointerPlane && other->pointerPlane->id == each.id; });
                });
                if (free != state->pointers.end()) {
                    screen->pointerPlane = state->objects.at(free->id);
                }
            }
        } else {
            screen->powerProperty = connected[i]->power;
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
    const bool broken = std::ranges::any_of(connected, [&](const Connection *each) {
        const auto at = state->objects.find(each->id);
        return at != state->objects.end() && at->second.value("link-status") == DRM_MODE_LINK_STATUS_BAD;
    });
    if (force || broken || !created.empty() || next.size() != screens.size()) {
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
                screen->tellPointer(DRM_MODE_CURSOR_BO | DRM_MODE_CURSOR_MOVE);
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
        screen->abandon();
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
                part.lost();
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
        screen->abandon();
        screen->drawing = -1;
        screen->pointing = false;
        screen->pointerStale = false;
        loop.cancel(std::exchange(screen->failure, 0));
    }
}

bool Scanout::Card::resume()
{
    if (!drmIsMaster(fd)) {
        return false;
    }
    dispatch(EPOLLIN);
    for (const auto &screen : screens) {
        flip(*screen, monotonicNow());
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
            screen->tellPointer(DRM_MODE_CURSOR_BO);
        }
    }
    active = true;
    return true;
}

void Scanout::Card::dispatch(uint32_t flags)
{
    if (flags & (EPOLLERR | EPOLLHUP)) {
        std::fprintf(stderr, "KEngine DRM: lost the GPU device\n");
        part.lost();
        return;
    }
    drmEventContext handler{};
    handler.version = 2;
    handler.page_flip_handler = pageFlip;
    if (drmHandleEvent(fd, &handler) < 0 && errno != EAGAIN && errno != EINTR && !stopped) {
        std::fprintf(stderr, "KEngine DRM: could not read GPU events\n");
        part.lost();
        return;
    }
    if (active && dirty && !pending()) {
        hotplug();
    }
}

void Scanout::Card::pageFlip(int, unsigned, unsigned seconds, unsigned micros, void *data)
{
    auto &screen = *static_cast<Screen *>(data);
    Nanoseconds time = Nanoseconds{seconds} * 1000000000 + Nanoseconds{micros} * 1000;
    if (!screen.card.monotonic) {
        timespec real{};
        clock_gettime(CLOCK_REALTIME, &real);
        time += monotonicNow() - (Nanoseconds{real.tv_sec} * 1000000000 + real.tv_nsec);
    }
    screen.card.flip(screen, time);
}

void Scanout::Card::flip(Screen &screen, Nanoseconds time)
{
    if (screen.queued < 0 || screen.waiting) {
        return;
    }
    loop.cancel(std::exchange(screen.silence, 0));
    screen.front = std::exchange(screen.queued, -1);
    screen.direct = std::move(screen.coming);
    screen.coming.reset();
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

Scanout::Scanout(int fd, Loop &loop, BackendEvents &events, Part part)
    : m_card(std::make_unique<Card>(fd, loop, events, std::move(part)))
{
}

Scanout::~Scanout()
{
    m_card->stop(false);
}

bool Scanout::open() { return m_card->open(); }
bool Scanout::start() { return m_card->start(); }
void Scanout::stop(bool restore) { m_card->stop(restore); }
Gpu &Scanout::gpu() { return *m_card->gpu; }
const std::vector<Offer> &Scanout::offers() const { return m_card->offers; }
void Scanout::look() { m_card->layout(); }
bool Scanout::empty() const { return m_card->offers.empty() && m_card->screens.empty(); }
std::optional<DmaBuffer> Scanout::allocate(uint32_t width, uint32_t height, uint32_t format, std::span<const uint64_t> modifiers)
{
    return drm::allocate(m_card->gbm.get(), width, height, format, modifiers);
}
void Scanout::hotplug(std::function<void(bool)> done) { m_card->hotplug(std::move(done)); }
void Scanout::pause() { m_card->pause(); }
bool Scanout::resume() { return m_card->resume(); }
}
