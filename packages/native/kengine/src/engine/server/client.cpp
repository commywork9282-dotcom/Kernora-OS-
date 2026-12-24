// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "client.h"
#include "input_devices.h"

#include "art.h"

#include "../loop.h"
#include "shared_image.h"
#include "idle.h"
#include "dmabuf_image.h"

#include <drm_fourcc.h>

#include <algorithm>
#include <array>
#include <set>
#include <cmath>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <ranges>
#include <span>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace kengine
{
namespace
{
constexpr uint32_t connectionId = 1;
constexpr size_t mostLayers = 4096;
constexpr size_t mostBuffers = 1024;
constexpr size_t mostWindows = 1024;
constexpr size_t mostTransactions = 256;
constexpr size_t mostSources = 64;
constexpr size_t mostTypes = 256;
constexpr size_t longestType = 255;
constexpr size_t mostTypeBytes = 32768;
constexpr uint32_t shellRole = 1;
constexpr uint32_t bridgeRole = 2;
constexpr uint32_t captureRole = 4;
constexpr uint32_t lockRole = 8;
constexpr uint32_t lockOverlayRole = 32;
constexpr uint32_t launchRole = 64;
constexpr uint32_t withCursor = 1;
constexpr uint32_t sharedMemoryOfGpu = 2;
constexpr uint32_t onlyContent = 4;
constexpr uint32_t allPictures = 8;
constexpr float largestStream = 16384;
constexpr uint32_t mostStreams = 512;
constexpr size_t mostShots = 64;
constexpr size_t mostPanels = 64;
constexpr size_t mostTiles = 1024;
constexpr uint32_t longestGlow = 3600000;
constexpr uint32_t longestZoom = 60000;
constexpr uint32_t longestDelay = 60000;
constexpr uint32_t longestShake = 60000;
constexpr float farthest = 1 << 20;
constexpr float mostTone = 100;
constexpr uint32_t coolest = 25000;
constexpr size_t mostChanges = 16384;
constexpr size_t mostPanes = 1024;
constexpr size_t mostParts = 64;
static_assert(sizeof(Rect) == 4 * sizeof(float) && std::is_trivially_copyable_v<Rect>);
constexpr size_t mostWaiting = 4096;
constexpr size_t mostFences = 1024;
constexpr size_t mostSharedBytes = size_t{512} << 20;
constexpr uint32_t longestMicroseconds = 60000000;
constexpr size_t longestText = 4096;
constexpr uint32_t keepSpeedOverride = 1;

enum ErrorCode : uint32_t {
    BadMessage = 1,
    UnknownObject = 2,
    WrongType = 3,
    IdInUse = 4,
    BadValue = 5,
    NotAllowed = 6,
    TooMuch = 7,
    WrongOrder = 8,
};

Nanoseconds fromMicroseconds(uint32_t value)
{
    return Nanoseconds{value} * 1000;
}

bool privateSocket(int fd)
{
    int family = 0;
    int type = 0;
    socklen_t size = sizeof(family);
    sockaddr_storage peer{};
    socklen_t peerSize = sizeof(peer);
    return getsockopt(fd, SOL_SOCKET, SO_DOMAIN, &family, &size) == 0 && family == AF_UNIX
        && getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &size) == 0 && type == SOCK_STREAM
        && getpeername(fd, reinterpret_cast<sockaddr *>(&peer), &peerSize) == 0;
}

bool isFence(int file)
{
    std::array<char, 64> name{};
    const ssize_t size = readlink(("/proc/self/fd/" + std::to_string(file)).c_str(), name.data(), name.size());
    const std::string_view kind(name.data(), size > 0 ? static_cast<size_t>(size) : 0);
    return kind == "anon_inode:[eventfd]" || kind == "anon_inode:sync_file";
}

bool between(float value, float least, float most)
{
    return std::isfinite(value) && value >= least && value <= most;
}
}

struct Client::Object {
    Object(Client &made, uint32_t number, Kind what)
        : client(made)
        , id(number)
        , sort(what)
    {
    }
    virtual ~Object() = default;
    Object(const Object &) = delete;
    Object &operator=(const Object &) = delete;
    virtual bool take(kdp::Reader &message) = 0;

    Client &client;
    const uint32_t id;
    const Kind sort;
};

struct Client::LayerObject final : Object, kdp::LayerRequests {
    static constexpr Kind own = Kind::Layer;

    LayerObject(Client &made, uint32_t number)
        : Object(made, number, own)
    {
        client.m_desktop.scene().create(client.global(id));
    }
    ~LayerObject() override
    {
        client.m_desktop.layerGone(client.global(id));
        client.m_desktop.scene().destroy(client.global(id));
    }
    bool take(kdp::Reader &message) override
    {
        return kdp::dispatch(static_cast<kdp::LayerRequests &>(*this), message);
    }
    void destroy() override
    {
        if (window) {
            client.fail(id, WrongOrder, "the layer belongs to a window");
            return;
        }
        client.m_desktop.changed();
        client.remove(id);
    }

    uint32_t window = 0;
    bool hasParent = false;
    std::optional<bool> activation;
};

struct Client::BufferObject final : Object, kdp::BufferRequests {
    static constexpr Kind own = Kind::Buffer;

    BufferObject(Client &made, uint32_t number, std::shared_ptr<SharedImage> picture)
        : Object(made, number, own)
        , image(std::move(picture))
    {
        client.m_sharedBytes += image->bytes();
        ++client.m_sharedBuffers;
    }
    BufferObject(Client &made, uint32_t number, std::shared_ptr<DmaBufImage> picture)
        : Object(made, number, own)
        , dma(std::move(picture))
    {
    }
    ~BufferObject() override
    {
        if (image) {
            client.m_sharedBytes -= image->bytes();
            --client.m_sharedBuffers;
        }
    }
    bool take(kdp::Reader &message) override
    {
        return kdp::dispatch(static_cast<kdp::BufferRequests &>(*this), message);
    }
    void destroy() override
    {
        client.remove(id);
    }
    void plane(kdp::UniqueFd fd, uint32_t offset, uint32_t stride) override
    {
        if (!dma || dma->complete()) {
            client.fail(id, WrongOrder, "the buffer has all its planes");
            return;
        }
        const auto result = dma->add(client.m_dmabuf->importer, {std::move(fd), offset, stride});
        if (result == DmaBufImage::Result::BadValue) {
            client.fail(id, BadValue, "bad dma-buf plane");
        } else if (result == DmaBufImage::Result::Failed) {
            kdp::buffer_event::failed(client.m_channel, id);
        }
    }

    std::shared_ptr<SharedImage> image;
    std::shared_ptr<DmaBufImage> dma;
    size_t uses = 0;
};

class Client::Attached final : public Buffer
{
public:
    explicit Attached(const BufferObject &buffer)
        : m_client(buffer.client.m_self)
        , m_id(buffer.id)
        , m_image(buffer.image)
        , m_dma(buffer.dma)
    {
    }
    ~Attached() override
    {
        begin();
        Client *client = *m_client;
        if (client && m_committed) {
            if (m_number) {
                client->unused(m_transaction, m_number);
            }
            if (BufferObject *buffer = object(*client); buffer && --buffer->uses == 0) {
                kdp::buffer_event::released(client->m_channel, m_id);
                client->send();
            }
        }
    }
    void commit(Client &client)
    {
        if (BufferObject *buffer = object(client)) {
            ++buffer->uses;
            m_committed = true;
        }
    }
    void wait(Client &client, kdp::UniqueFd ready, uint32_t transaction, uint32_t number)
    {
        begin();
        ++client.m_awaited;
        m_ready = std::move(ready);
        m_transaction = transaction;
        m_number = number;
    }
    void begin()
    {
        if (m_ready) {
            m_ready.reset();
            if (Client *client = *m_client) {
                --client->m_awaited;
            }
        }
    }
    bool awaits() const
    {
        return m_number != 0;
    }
    int unfinished() const
    {
        if (m_ready) {
            pollfd wait{m_ready.get(), POLLIN, 0};
            return poll(&wait, 1, 0) == 0 ? m_ready.get() : -1;
        }
        return m_dma && !m_number ? m_dma->unfinished() : -1;
    }
    uint32_t width() const override
    {
        return m_image ? m_image->shape().width : m_dma->buffer().width;
    }
    uint32_t height() const override
    {
        return m_image ? m_image->shape().height : m_dma->buffer().height;
    }
    const Pixels *pixels() const override
    {
        return m_image ? &m_image->pixels() : nullptr;
    }
    const DmaBuffer *dma() const override
    {
        return m_dma ? &m_dma->buffer() : nullptr;
    }
    const DmaTexture *dmaTexture() const override
    {
        return m_dma ? m_dma->texture() : nullptr;
    }

private:
    BufferObject *object(Client &client) const
    {
        BufferObject *buffer = client.find<BufferObject>(m_id);
        return buffer && buffer->image == m_image && buffer->dma == m_dma ? buffer : nullptr;
    }

    bool m_committed = false;
    kdp::UniqueFd m_ready;
    uint32_t m_transaction = 0;
    uint32_t m_number = 0;
    std::shared_ptr<Client *> m_client;
    uint32_t m_id;
    std::shared_ptr<SharedImage> m_image;
    std::shared_ptr<DmaBufImage> m_dma;
};

struct Client::TransactionObject final : Object, kdp::TransactionRequests {
    static constexpr Kind own = Kind::Transaction;

    TransactionObject(Client &made, uint32_t number)
        : Object(made, number, own)
    {
    }
    bool take(kdp::Reader &message) override
    {
        return kdp::dispatch(static_cast<kdp::TransactionRequests &>(*this), message);
    }
    bool add(Change change)
    {
        if (changes.size() >= mostChanges) {
            client.fail(id, TooMuch, "too many changes in one transaction");
            return false;
        }
        changes.push_back(std::move(change));
        return true;
    }
    std::optional<Property> property(uint32_t number, float value)
    {
        const std::optional<Property> known = propertyFrom(number);
        if (!known || !acceptable(*known, value)) {
            client.fail(id, BadValue, "bad property or value");
            return std::nullopt;
        }
        return known;
    }

    void destroy() override
    {
        client.remove(id);
    }
    void set_parent(uint32_t layer, uint32_t parent) override
    {
        LayerObject *child = client.find<LayerObject>(layer);
        if (!child || (parent && !client.find<LayerObject>(parent))) {
            client.fail(layer, UnknownObject, "no such layer");
            return;
        }
        if (child->window || client.m_desktop.dataDrag().isIcon(client.global(layer))) {
            client.fail(layer, BadValue, "the layer of a window has no parent");
            return;
        }
        child->hasParent = parent != 0;
        add(SetParent{client.global(layer), parent ? std::optional(client.global(parent)) : std::nullopt});
    }
    void set_order(uint32_t layer, int32_t order) override
    {
        if (known(layer)) {
            add(SetOrder{client.global(layer), order});
        }
    }
    void set_buffer(uint32_t layer, uint32_t buffer, float scale) override
    {
        if (!known(layer)) {
            return;
        }
        if (!buffer) {
            add(SetBuffer{client.global(layer), nullptr, 1});
            return;
        }
        BufferObject *object = client.find<BufferObject>(buffer);
        if (!object) {
            client.fail(buffer, UnknownObject, "no such buffer");
            return;
        }
        if (!between(scale, 0.125f, 16)) {
            client.fail(id, BadValue, "bad buffer scale");
            return;
        }
        if (object->dma && !object->dma->complete()) {
            client.fail(buffer, WrongOrder, "the dma-buf has not all its planes");
            return;
        }
        add(SetBuffer{client.global(layer), std::make_shared<Attached>(*object), scale});
    }
    void set_crop(uint32_t layer, float x, float y, float width, float height) override
    {
        if (!known(layer)) {
            return;
        }
        if (!between(x, 0, farthest) || !between(y, 0, farthest) || !between(width, 0, farthest) || !between(height, 0, farthest)) {
            client.fail(id, BadValue, "bad crop");
            return;
        }
        add(SetCrop{client.global(layer), width > 0 && height > 0 ? std::optional(Rect{x, y, width, height}) : std::nullopt});
    }
    void set_color(uint32_t layer, float red, float green, float blue, float alpha) override
    {
        if (!known(layer)) {
            return;
        }
        if (!between(red, 0, 1) || !between(green, 0, 1) || !between(blue, 0, 1) || !between(alpha, 0, 1)) {
            client.fail(id, BadValue, "bad colour");
            return;
        }
        add(SetColor{client.global(layer), {red, green, blue, alpha}});
    }
    void set_size(uint32_t layer, float width, float height) override
    {
        if (known(layer) && property(static_cast<uint32_t>(Property::Width), width) && property(static_cast<uint32_t>(Property::Height), height)
            && add(SetProperty{client.global(layer), Property::Width, width})) {
            add(SetProperty{client.global(layer), Property::Height, height});
        }
    }
    void set_corners(uint32_t layer, float top_left, float top_right, float bottom_right, float bottom_left) override
    {
        const Corners corners{top_left, top_right, bottom_right, bottom_left};
        if (!known(layer)) {
            return;
        }
        if (!std::ranges::all_of(corners, [](float corner) {
                return between(corner, 0, farthest);
            })) {
            client.fail(id, BadValue, "bad corner");
            return;
        }
        add(SetCorners{client.global(layer), corners});
    }
    void set_clip(uint32_t layer, uint32_t clip) override
    {
        if (known(layer)) {
            add(SetClip{client.global(layer), clip != 0});
        }
    }
    void set_input(uint32_t layer, uint32_t mode, float x, float y, float width, float height) override
    {
        if (!known(layer)) {
            return;
        }
        if (mode > 1 || !between(x, -farthest, farthest) || !between(y, -farthest, farthest) || !between(width, 0, 2 * farthest) || !between(height, 0, 2 * farthest)) {
            client.fail(id, BadValue, "bad input area");
            return;
        }
        add(SetInput{client.global(layer), mode ? std::optional(Rect{x, y, width, height}) : std::nullopt});
    }
    void set_hold(uint32_t layer, uint32_t edges) override
    {
        if (!known(layer)) {
            return;
        }
        if ((edges > allEdges && edges != joined && edges != grounded) || client.find<LayerObject>(layer)->window) {
            client.fail(id, BadValue, "bad edges");
            return;
        }
        add(SetHold{client.global(layer), edges});
    }
    void set_panes(uint32_t layer, std::span<const std::byte> rects) override
    {
        if (!known(layer)) {
            return;
        }
        std::vector<Rect> panes(rects.size() / sizeof(Rect));
        if (!panes.empty()) {
            std::memcpy(panes.data(), rects.data(), panes.size() * sizeof(Rect));
        }
        if (rects.size() % sizeof(Rect) || panes.size() > mostPanes || !std::ranges::all_of(panes, [](const Rect &pane) {
                return between(pane.x, -farthest, farthest) && between(pane.y, -farthest, farthest) && between(pane.width, 0, 2 * farthest)
                    && between(pane.height, 0, 2 * farthest);
            })) {
            client.fail(id, BadValue, "bad panes");
            return;
        }
        paneCount += panes.size();
        if (paneCount > mostChanges) {
            client.fail(id, TooMuch, "too many panes in one transaction");
            return;
        }
        add(SetPanes{client.global(layer), std::move(panes)});
    }
    void set_property(uint32_t layer, uint32_t number, float value) override
    {
        if (!known(layer)) {
            return;
        }
        if (const std::optional<Property> what = property(number, value); what && movable(layer, *what)) {
            add(SetProperty{client.global(layer), *what, value});
        }
    }
    void animate_spring(uint32_t layer, uint32_t number, float target, float stiffness, float damping_ratio, float velocity, uint32_t flags, uint32_t delay) override
    {
        if (!known(layer)) {
            return;
        }
        const std::optional<Property> what = property(number, target);
        if (!what || !movable(layer, *what)) {
            return;
        }
        if (!between(stiffness, 1, 100000) || !between(damping_ratio, 0.05f, 10) || !between(velocity, -1e6f, 1e6f) || flags > keepSpeedOverride
            || delay > longestMicroseconds) {
            client.fail(id, BadValue, "bad spring");
            return;
        }
        add(AnimateSpring{client.global(layer), *what, target, {stiffness, damping_ratio}, flags & keepSpeedOverride ? std::optional(velocity) : std::nullopt,
                          fromMicroseconds(delay)});
    }
    void animate_curve(uint32_t layer, uint32_t number, float target, uint32_t duration, float x1, float y1, float x2, float y2, uint32_t delay) override
    {
        if (!known(layer)) {
            return;
        }
        const std::optional<Property> what = property(number, target);
        if (!what || !movable(layer, *what)) {
            return;
        }
        if (!between(x1, 0, 1) || !between(x2, 0, 1) || !between(y1, -4, 4) || !between(y2, -4, 4) || duration > longestMicroseconds || delay > longestMicroseconds) {
            client.fail(id, BadValue, "bad curve");
            return;
        }
        add(AnimateCurve{client.global(layer), *what, target, {fromMicroseconds(duration), x1, y1, x2, y2}, fromMicroseconds(delay)});
    }
    void commit(uint32_t serial) override
    {
        paneCount = 0;
        client.commit(id, changes, serial, &areas);
        areaWeight = 0;
    }
    void update_pointer_constraint(uint32_t layer, uint32_t number, std::span<const std::byte> rects, uint32_t hint, float x, float y) override
    {
        if (auto area = client.pointerArea(id, layer, number, rects, hint, {x, y})) {
            areaWeight += area->region.size() + 1;
            if (areaWeight > mostChanges) {
                client.fail(id, TooMuch, "too many pointer constraint rectangles");
                return;
            }
            areas.push_back(std::move(*area));
        }
    }
    void set_opaque(uint32_t layer, std::span<const std::byte> rects) override
    {
        if (!known(layer)) {
            return;
        }
        const auto parts = partsOf(rects);
        if (!parts) {
            client.fail(id, BadValue, "bad opaque parts");
            return;
        }
        SetOpaque set{client.global(layer), {}};
        const auto side = [](int64_t value) {
            return static_cast<int>(std::clamp<int64_t>(value, 0, 1 << 20));
        };
        for (const auto &[x, y, width, height] : *parts) {
            const Box part{side(x), side(y), side(int64_t{x} + width), side(int64_t{y} + height)};
            if (!part.empty()) {
                set.parts.push_back(part);
            }
        }
        add(std::move(set));
    }
    void set_changed(uint32_t layer, std::span<const std::byte> rects) override
    {
        if (!known(layer)) {
            return;
        }
        const auto given = partsOf(rects);
        if (!given) {
            client.fail(id, BadValue, "bad changed parts");
            return;
        }
        SetBuffer *picture = pictureOf(layer);
        if (!picture) {
            client.fail(id, WrongOrder, "changed parts without a buffer");
            return;
        }
        picture->changed.emplace();
        for (const auto &[x, y, width, height] : *given) {
            const auto side = [](int64_t value, uint32_t most) {
                return static_cast<int>(std::clamp<int64_t>(value, 0, most));
            };
            const uint32_t across = picture->buffer->width();
            const uint32_t along = picture->buffer->height();
            picture->changed->add(Box{side(x, across), side(y, along), side(int64_t{x} + width, across), side(int64_t{y} + height, along)});
        }
    }

    void set_ready(uint32_t layer, kdp::UniqueFd ready, uint32_t number) override
    {
        if (!known(layer)) {
            return;
        }
        if (!number || !isFence(ready.get())) {
            client.fail(id, BadValue, "bad fence");
            return;
        }
        SetBuffer *picture = pictureOf(layer);
        if (!picture || static_cast<const Attached &>(*picture->buffer).awaits()) {
            client.fail(id, WrongOrder, "a fence without a buffer");
            return;
        }
        if (client.m_awaited >= mostFences) {
            client.fail(id, TooMuch, "too many fences");
            return;
        }
        static_cast<Attached &>(*picture->buffer).wait(client, std::move(ready), id, number);
    }
    SetBuffer *pictureOf(uint32_t layer)
    {
        for (Change &change : changes | std::views::reverse) {
            if (auto *set = std::get_if<SetBuffer>(&change); set && set->layer == client.global(layer)) {
                return set->buffer ? set : nullptr;
            }
        }
        return nullptr;
    }

    std::vector<Change> changes;
    std::vector<PointerArea> areas;
    size_t areaWeight = 0;
    size_t paneCount = 0;

private:
    using Part = std::array<int32_t, 4>;

    static std::optional<std::vector<Part>> partsOf(std::span<const std::byte> bytes)
    {
        std::vector<Part> parts(bytes.size() / sizeof(Part));
        if (!parts.empty()) {
            std::memcpy(parts.data(), bytes.data(), parts.size() * sizeof(Part));
        }
        if (bytes.size() % sizeof(Part) || parts.size() > mostParts || !std::ranges::all_of(parts, [](const Part &part) { return part[2] >= 0 && part[3] >= 0; })) {
            return std::nullopt;
        }
        return parts;
    }
    bool known(uint32_t layer)
    {
        if (!client.find<LayerObject>(layer)) {
            client.fail(layer, UnknownObject, "no such layer");
            return false;
        }
        return true;
    }
    bool movable(uint32_t layer, Property what)
    {
        if (client.find<LayerObject>(layer)->window && (what == Property::X || what == Property::Y)) {
            client.fail(layer, BadValue, "the engine places windows");
            return false;
        }
        return true;
    }
};

struct Client::WindowObject final : Object, kdp::WindowRequests {
    static constexpr Kind own = Kind::Window;

    WindowObject(Client &made, uint32_t number, uint32_t root, WindowKind wanted)
        : Object(made, number, own)
        , layer(root)
        , kind(wanted)
    {
    }
    ~WindowObject() override
    {
        client.m_desktop.closeWindow(window);
    }
    bool take(kdp::Reader &message) override
    {
        return kdp::dispatch(static_cast<kdp::WindowRequests &>(*this), message);
    }
    bool text(std::string_view value)
    {
        if (value.size() > longestText) {
            client.fail(id, BadValue, "the text is too long");
            return false;
        }
        return true;
    }

    void destroy() override
    {
        if (LayerObject *root = client.find<LayerObject>(layer)) {
            root->window = 0;
        }
        client.remove(id);
    }
    void set_title(std::string_view title) override
    {
        if (text(title)) {
            client.m_desktop.setTitle(window, std::string(title));
        }
    }
    void set_app(std::string_view app) override
    {
        if (text(app)) {
            client.m_desktop.setApp(window, std::string(app));
        }
    }
    void set_class(std::string_view name, std::string_view class_name, std::string_view role, std::string_view machine) override
    {
        if (text(name) && text(class_name) && text(role) && text(machine)) {
            client.m_desktop.setClass(window, {std::string(name), std::string(class_name), std::string(role), std::string(machine)});
        }
    }
    void set_parent(uint32_t parent) override
    {
        const WindowObject *above = client.find<WindowObject>(parent);
        if (parent && !above) {
            client.fail(parent, UnknownObject, "no such window");
            return;
        }
        client.m_desktop.setParent(window, above ? above->window : 0);
    }
    bool secret(std::string_view token)
    {
        const bool plain = std::ranges::all_of(token, [](char letter) { return letter > ' ' && letter <= '~'; });
        if (!plain || (!token.empty() && (token.size() < 16 || token.size() > 128))) {
            client.fail(id, BadValue, "bad token");
            return false;
        }
        return true;
    }
    void share(std::string_view token) override
    {
        if (secret(token) && !client.m_desktop.share(window, std::string(token))) {
            client.fail(id, BadValue, "the token belongs to another window");
        }
    }
    void join(std::string_view token) override
    {
        if (secret(token)) {
            client.m_desktop.join(window, std::string(token));
        }
    }
    void set_limits(float min_width, float min_height, float max_width, float max_height) override
    {
        for (const float limit : {min_width, min_height, max_width, max_height}) {
            if (!between(limit, 0, farthest)) {
                client.fail(id, BadValue, "bad limit");
                return;
            }
        }
        client.m_desktop.setLimits(window, {min_width, min_height}, {max_width, max_height});
    }
    void set_popup(uint32_t parent, uint32_t grab, float x, float y, float width, float height, uint32_t anchor, uint32_t gravity, float offset_x, float offset_y,
                   uint32_t adjust, float popup_width, float popup_height) override
    {
        const WindowObject *above = client.find<WindowObject>(parent);
        if (!above) {
            client.fail(parent, UnknownObject, "no such window");
            return;
        }
        for (const float place : {x, y, offset_x, offset_y}) {
            if (!between(place, -farthest, farthest)) {
                client.fail(id, BadValue, "bad position");
                return;
            }
        }
        for (const float side : {width, height, popup_width, popup_height}) {
            if (!between(side, 0, farthest)) {
                client.fail(id, BadValue, "bad size");
                return;
            }
        }
        if (anchor > allEdges || gravity > allEdges || opposite(anchor) || opposite(gravity) || adjust > allAdjusts) {
            client.fail(id, BadValue, "bad edges");
            return;
        }
        const Placement placement{{x, y, width, height}, anchor, gravity, {offset_x, offset_y}, adjust, {popup_width, popup_height}};
        if (!client.m_desktop.setPopup(window, above->window, placement, grab != 0)) {
            kdp::window_event::close(client.m_channel, id);
        }
    }
    void ack_configure(uint32_t serial) override
    {
        if (!client.m_desktop.acknowledge(window, serial)) {
            client.fail(id, BadValue, "no such configure");
        }
    }
    void set_state(uint32_t state, uint32_t on) override
    {
        if (state == KeptAbove || state == KeptBelow) {
            if (!client.allowed(bridgeRole, id)) {
                return;
            }
        } else if (state == NotResponding) {
            client.m_desktop.setResponding(window, !on);
            return;
        } else if (state != Maximised && state != MaximisedAcross && state != MaximisedAlong && state != FullScreen && state != Minimised) {
            client.fail(id, BadValue, "bad state");
            return;
        }
        client.m_desktop.setState(window, state, on != 0);
    }
    void begin_move(uint32_t serial) override
    {
        client.m_desktop.beginMove(window, serial);
    }
    void begin_resize(uint32_t serial, uint32_t edges) override
    {
        if (edges == 0 || edges > allEdges || opposite(edges)) {
            client.fail(id, BadValue, "bad edges");
            return;
        }
        client.m_desktop.beginResize(window, serial, edges);
    }
    void show_menu(float x, float y) override
    {
        if (!between(x, -16384, 16384) || !between(y, -16384, 16384)) {
            client.fail(id, BadValue, "bad place");
            return;
        }
        client.m_desktop.showMenu(window, {x, y});
    }
    bool shell()
    {
        return client.allowed(shellRole, id);
    }
    void set_dock(uint32_t output, uint32_t edges, float width, float height, float left, float top, float right, float bottom, float reserve) override
    {
        if (!shell()) {
            return;
        }
        for (const float side : {width, height}) {
            if (!between(side, 0, farthest)) {
                client.fail(id, BadValue, "bad size");
                return;
            }
        }
        for (const float margin : {left, top, right, bottom, reserve}) {
            if (!between(margin, -farthest, farthest)) {
                client.fail(id, BadValue, "bad margin");
                return;
            }
        }
        if (kind != WindowKind::Docked || edges > allEdges) {
            client.fail(id, BadValue, "bad dock");
            return;
        }
        client.m_desktop.setDock(window, {output, edges, {width, height}, {left, top, right, bottom}, reserve});
    }
    void set_level(uint32_t level) override
    {
        if (!client.allowed(shellRole | bridgeRole, id)) {
            return;
        }
        if (level > OverlayLevel || kind == WindowKind::Popup) {
            client.fail(id, BadValue, "bad level");
            return;
        }
        client.m_desktop.setLevel(window, level);
    }
    void set_place(float x, float y) override
    {
        if (!client.allowed(shellRole | bridgeRole, id)) {
            return;
        }
        if (!between(x, -farthest, farthest) || !between(y, -farthest, farthest)) {
            client.fail(id, BadValue, "bad position");
            return;
        }
        client.m_desktop.setPlace(window, {x, y});
    }
    void ask_place(float x, float y, float width, float height, uint32_t parts, uint32_t gravity) override
    {
        if (!client.allowed(bridgeRole, id)) {
            return;
        }
        if (!between(x, -farthest, farthest) || !between(y, -farthest, farthest) || !between(width, 0, farthest) || !between(height, 0, farthest)) {
            client.fail(id, BadValue, "bad place");
            return;
        }
        if (!(parts & (allAskedParts ^ AskedByTool)) || parts > allAskedParts || (gravity != staticGravity && (gravity > allEdges || opposite(gravity)))) {
            client.fail(id, BadValue, "bad gravity");
            return;
        }
        client.m_desktop.askPlace(window, {{x, y, width, height}, parts, gravity});
    }
    void ask_order(uint32_t order, uint32_t sibling, uint32_t by) override
    {
        if (!client.allowed(bridgeRole, id)) {
            return;
        }
        const WindowObject *other = client.find<WindowObject>(sibling);
        if (sibling && !other) {
            client.fail(sibling, UnknownObject, "no such window");
            return;
        }
        if (order > static_cast<uint32_t>(StackOrder::Opposite) || by > static_cast<uint32_t>(StackAsker::Tool)) {
            client.fail(id, BadValue, "bad order");
            return;
        }
        client.m_desktop.askOrder(window, static_cast<StackOrder>(order), other ? other->window : 0, static_cast<StackAsker>(by));
    }
    void set_keys(uint32_t mode) override
    {
        if (!client.allowed(shellRole | bridgeRole, id)) {
            return;
        }
        if (mode > static_cast<uint32_t>(Keys::Always)) {
            client.fail(id, BadValue, "bad mode");
            return;
        }
        client.m_desktop.setKeys(window, static_cast<Keys>(mode));
    }
    void set_hints(uint32_t hints) override
    {
        if (!client.allowed(shellRole | bridgeRole, id)) {
            return;
        }
        const uint32_t allowed = allHints | ((client.m_roles & bridgeRole) ? x11Hints : 0u);
        if ((hints & ~allowed) || (hints & x11Hints) == x11Hints) {
            client.fail(id, BadValue, "bad hints");
            return;
        }
        client.m_desktop.setHints(window, hints);
    }
    void set_framed(uint32_t on) override
    {
        client.m_desktop.setFramed(window, on != 0);
    }

    void set_icon(std::string_view name) override
    {
        if (text(name)) {
            client.m_desktop.setIcon(window, {std::string(name), nullptr});
        }
    }
    void set_icon_pictures(kdp::UniqueFd memory, std::span<const std::byte> sizes) override
    {
        if (auto pictures = picturesFrom(std::move(memory), sizes)) {
            client.m_desktop.setPictures(window, std::move(pictures));
        } else {
            client.fail(id, BadValue, "bad icon pictures");
        }
    }
    void set_colours(std::string_view scheme) override
    {
        if (text(scheme)) {
            client.m_desktop.setColours(window, std::string(scheme));
        }
    }
    void set_screen_edge(uint32_t edge) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (kind != WindowKind::Docked || edge > BottomEdge || (edge && (edge & (edge - 1)))) {
            client.fail(id, BadValue, "bad layer surface border");
            return;
        }
        client.m_desktop.setScreenEdge(window, edge);
    }

    void activate() override
    {
        if (client.allowed(bridgeRole, id)) {
            client.m_desktop.activate(window);
        }
    }

    void request_x11_activation(uint32_t timestamp, uint32_t tool) override
    {
        if (client.allowed(bridgeRole, id)) {
            client.m_desktop.requestX11Activation(window, timestamp, tool != 0);
        }
    }
    void set_user_time(uint32_t used, uint32_t created) override
    {
        if (client.allowed(bridgeRole, id)) {
            client.m_desktop.setUserTime(window, {used, created});
        }
    }
    void set_process(uint32_t process) override
    {
        if (client.allowed(bridgeRole, id)) {
            client.m_desktop.setProcess(window, process);
        }
    }
    void set_opacity(float opacity) override
    {
        if (!between(opacity, 0, 1)) {
            client.fail(id, BadValue, "bad opacity");
            return;
        }
        client.m_desktop.setOpacity(window, opacity);
    }
    void set_manner(uint32_t type, uint32_t traits) override
    {
        if (type >= windowTypes || traits & ~allTraits) {
            client.fail(id, BadValue, "bad manner");
            return;
        }
        const auto wanted = static_cast<WindowType>(type);
        const bool common = wanted == WindowType::Normal || wanted == WindowType::Menu || wanted == WindowType::Dialog || wanted == WindowType::Utility
            || wanted == WindowType::Splash || wanted == WindowType::DropdownMenu || wanted == WindowType::PopupMenu || wanted == WindowType::Tooltip
            || wanted == WindowType::ComboBox;
        if ((!common || traits & (Unmanaged | Aside)) && !client.allowed(shellRole | bridgeRole, id)) {
            return;
        }
        client.m_desktop.setManner(window, wanted, traits);
    }

    uint32_t layer;
    WindowKind kind;
    WindowId window = 0;
};

struct Client::ActivationObject final : Object, kdp::ActivationRequests {
    static constexpr Kind own = Kind::Activation;

    ActivationObject(Client &made, uint32_t number)
        : Object(made, number, own)
    {
    }
    bool take(kdp::Reader &message) override
    {
        return kdp::dispatch(static_cast<kdp::ActivationRequests &>(*this), message);
    }
    void destroy() override
    {
        client.remove(id);
    }
};

struct Client::DragObject final : Object, kdp::DragRequests, DragEndpoint {
    static constexpr Kind own = Kind::Drag;

    DragObject(Client &made, uint32_t number)
        : Object(made, number, own)
    {
        engine().connect(client, *this);
    }
    ~DragObject() override
    {
        engine().disconnect(client);
    }
    bool take(kdp::Reader &message) override
    {
        return kdp::dispatch(static_cast<kdp::DragRequests &>(*this), message);
    }
    void destroy() override
    {
        client.remove(id);
    }
    Drag &engine() const
    {
        return client.m_desktop.dataDrag();
    }
    void start(uint32_t source, uint32_t serial, uint32_t origin, uint32_t icon, float x, float y, uint32_t actions, std::string_view types, uint32_t x11) override
    {
        if (client.m_desktop.locked()) {
            cancelled(source);
            return;
        }
        if (x11 > 1) {
            client.fail(id, BadValue, "bad X11 drag flag");
            return;
        }
        if (x11 && !client.allowed(bridgeRole, id)) {
            return;
        }
        if (!client.find<LayerObject>(origin)) {
            return;
        }
        if (icon) {
            auto *picture = client.find<LayerObject>(icon);
            if (!picture) {
                return;
            }
            if (picture->window || picture->hasParent || origin == icon) {
                client.fail(id, BadValue, "bad drag icon layer");
                return;
            }
        }
        if (actions & ~7u || (!source && (actions || !types.empty())) || types.size() > 32768) {
            client.fail(id, BadValue, "bad drag source");
            return;
        }
        if (!validTypes(types)) {
            return;
        }
        if (!engine().start(client, source, serial, client.global(origin), icon ? client.global(icon) : 0, {x, y}, actions, types, x11 == 1)) {
            cancelled(source);
        }
    }
    bool validTypes(std::string_view types)
    {
        size_t count = 0;
        if (types.size() <= 32768) {
            while (!types.empty()) {
                const size_t length = std::min(types.find('\n'), types.size());
                if (!length || length > 255 || ++count > 256) {
                    break;
                }
                types.remove_prefix(std::min(length + 1, types.size()));
            }
            if (types.empty()) {
                return true;
            }
        }
        client.fail(id, BadValue, "bad drag types");
        return false;
    }
    void update_x11_source(uint32_t source, uint32_t actions, std::string_view types) override
    {
        if (!client.allowed(bridgeRole, id)) {
            return;
        }
        if (actions & ~7u) {
            client.fail(id, BadValue, "bad drag actions");
        } else if (validTypes(types)) {
            engine().updateX11(client, source, actions, types);
        }
    }
    void cancel(uint32_t source) override
    {
        engine().cancelSource(client, source);
    }
    void offset(uint32_t source, float x, float y) override
    {
        engine().offset(client, source, {x, y});
    }
    void attach(uint32_t source, uint32_t window, float x, float y) override
    {
        const auto *target = window ? client.find<WindowObject>(window) : nullptr;
        if (!window || target) {
            constexpr float limit = 1 << 20;
            engine().attach(client, source, target ? target->window : 0, {std::clamp(x, -limit, limit), std::clamp(y, -limit, limit)});
        }
    }
    void accept(uint32_t offer, std::string_view type) override
    {
        engine().accept(client, offer, type);
    }
    void set_actions(uint32_t offer, uint32_t actions, uint32_t preferred, uint32_t legacy) override
    {
        if (actions & ~7u || preferred & ~actions || (preferred && (preferred & (preferred - 1))) || legacy > 1) {
            client.fail(id, BadValue, "bad drag actions");
            return;
        }
        engine().actions(client, offer, actions, preferred, legacy);
    }
    void receive(uint32_t offer, std::string_view type, kdp::UniqueFd to) override
    {
        if (!client.m_desktop.locked()) {
            engine().receive(client, offer, type, std::move(to));
        }
    }
    void finish(uint32_t offer) override
    {
        if (!engine().finish(client, offer)) {
            client.fail(id, WrongOrder, "drag offer cannot be finished");
        }
    }
    void discard(uint32_t offer) override
    {
        engine().discard(client, offer);
    }

    void enter(uint32_t offer, uint32_t serial, LayerId layer, Point at, bool sourced, uint32_t actions, std::string_view types) override
    {
        kdp::drag_event::enter(client.m_channel, id, offer, serial, client.local(layer), at.x, at.y, sourced, actions, types);
        client.send();
    }
    void motion(Nanoseconds time, Point at) override
    {
        kdp::drag_event::motion(client.m_channel, id, static_cast<uint64_t>(time), at.x, at.y);
        client.send();
    }
    void leave() override
    {
        kdp::drag_event::leave(client.m_channel, id);
        client.send();
    }
    void drop(uint32_t offer) override
    {
        kdp::drag_event::drop(client.m_channel, id, offer);
        client.send();
    }
    void offerAction(uint32_t offer, uint32_t action) override
    {
        kdp::drag_event::offer_action(client.m_channel, id, offer, action);
        client.send();
    }
    void target(uint32_t source, std::string_view type) override
    {
        kdp::drag_event::source_target(client.m_channel, id, source, type);
        client.send();
    }
    void sourceAction(uint32_t source, uint32_t action) override
    {
        kdp::drag_event::source_action(client.m_channel, id, source, action);
        client.send();
    }
    void sourcePosition(uint32_t source, Point at, bool foreign) override
    {
        kdp::drag_event::source_position(client.m_channel, id, source, at.x, at.y, foreign);
        client.send();
    }
    void transfer(uint32_t source, std::string_view type, kdp::UniqueFd to) override
    {
        kdp::drag_event::send(client.m_channel, id, source, type, std::move(to));
        client.send();
    }
    void performed(uint32_t source) override
    {
        kdp::drag_event::drop_performed(client.m_channel, id, source);
        client.send();
    }
    void finished(uint32_t source) override
    {
        kdp::drag_event::finished(client.m_channel, id, source);
        client.send();
    }
    void cancelled(uint32_t source) override
    {
        kdp::drag_event::cancelled(client.m_channel, id, source);
        client.send();
    }
};

struct Client::SeatObject final : Object, kdp::SeatRequests {
    void watch_tablets() override
    {
        client.m_desktop.watchTablets(client);
    }
    void show_virtual_keyboard(uint32_t shown) override
    {
        if (client.allowed(shellRole, id) && shown <= 1) {
            client.m_desktop.showVirtualKeyboard(shown);
        }
    }

    static constexpr Kind own = Kind::Seat;

    SeatObject(Client &made, uint32_t number)
        : Object(made, number, own)
    {
    }
    bool take(kdp::Reader &message) override
    {
        return kdp::dispatch(static_cast<kdp::SeatRequests &>(*this), message);
    }
    void destroy() override
    {
        for (const auto &[object, info] : client.m_objects) {
            if (info->sort == Kind::Layer) {
                client.m_desktop.inhibitShortcuts(client.global(object), false);
            }
        }
        client.m_desktop.clearPointerConstraints(client);
        client.m_desktop.forgetTabletClient(client);
        client.m_seat = 0;
        client.remove(id);
    }
    void set_cursor(uint32_t serial, uint32_t layer, float hot_x, float hot_y) override
    {
        const LayerObject *picture = client.find<LayerObject>(layer);
        if (layer && (!picture || picture->window || picture->hasParent)) {
            client.fail(layer, BadValue, "the layer cannot be a cursor");
            return;
        }
        if (!between(hot_x, -1024, 1024) || !between(hot_y, -1024, 1024)) {
            client.fail(id, BadValue, "bad hot spot");
            return;
        }
        client.m_desktop.setCursor(client, serial, layer ? std::optional(client.global(layer)) : std::nullopt, {hot_x, hot_y});
    }
    void set_tablet_cursor(uint32_t tool, uint32_t serial, uint32_t layer, float hot_x, float hot_y) override
    {
        const LayerObject *picture = client.find<LayerObject>(layer);
        if (layer && (!picture || picture->window || picture->hasParent)) {
            client.fail(layer, BadValue, "the layer cannot be a cursor");
            return;
        }
        if (!between(hot_x, -1024, 1024) || !between(hot_y, -1024, 1024)) {
            client.fail(id, BadValue, "bad hot spot");
            return;
        }
        client.m_desktop.setTabletCursor(client, tool, serial, layer ? std::optional(client.global(layer)) : std::nullopt, {hot_x, hot_y});
    }
    void set_selection(uint32_t kind, uint32_t serial, uint32_t source) override;
    void receive(uint32_t kind, uint32_t number, std::string_view type, kdp::UniqueFd to) override
    {
        if (!Clipboard::known(kind)) {
            client.fail(id, BadValue, "bad kind of selection");
            return;
        }
        if (!client.m_desktop.locked()) {
            client.m_clipboard.receive(static_cast<Clipboard::Kind>(kind), number, type, std::move(to));
        }
    }
    void set_cursor_shape(uint32_t serial, uint32_t shape) override
    {
        if (!shape || shape > lastCursorShape) {
            client.fail(id, BadValue, "bad cursor shape");
            return;
        }
        client.m_desktop.setCursorShape(client, serial, shape);
    }
    void watch_selection(uint32_t on) override
    {
        if (!client.allowed(shellRole | bridgeRole, id)) {
            return;
        }
        if (on > 1) {
            client.fail(id, BadValue, "bad selection watch state");
            return;
        }
        client.m_watchesSelection = on != 0;
        if (on) {
            for (const auto kind : Clipboard::kinds) {
                client.showSelection(kind);
            }
        }
    }
    void constrain_pointer(uint32_t layer, uint32_t number, uint32_t kind, uint32_t lifetime, std::span<const std::byte> rects) override
    {
        if (number <= client.m_lastConstraint || (kind != 1 && kind != 2) || (lifetime != 1 && lifetime != 2)) {
            client.fail(id, BadValue, "bad pointer constraint");
            return;
        }
        if (auto area = client.pointerArea(id, layer, number, rects, 0, {})) {
            client.m_lastConstraint = number;
            if (!client.m_desktop.constrainPointer(client, std::move(*area), kind == 1, lifetime == 2)) {
                client.fail(id, WrongOrder, "the layer already has a pointer constraint");
            }
        }
    }
    void unconstrain_pointer(uint32_t layer, uint32_t number) override
    {
        if (!client.find<LayerObject>(layer) || !number) {
            client.fail(id, BadValue, "bad pointer constraint target");
            return;
        }
        client.m_desktop.unconstrainPointer(client, client.global(layer), number);
    }
    void set_layout(uint32_t group) override
    {
        if (client.allowed(shellRole, id) && client.m_seatInfo.selectLayout && group < 32 && !client.m_desktop.locked()) {
            client.m_seatInfo.selectLayout(group);
        }
    }
    void set_shortcuts_inhibited(uint32_t layer, uint32_t on) override
    {
        if (!client.find<LayerObject>(layer) || on > 1) {
            client.fail(id, BadValue, "bad shortcut inhibitor");
            return;
        }
        client.m_desktop.inhibitShortcuts(client.global(layer), on != 0);
    }
};

struct Client::DeskObject final : Object, DeskWatcher, kdp::DeskRequests {
    static constexpr Kind own = Kind::Desk;
    std::vector<VirtualDesktopInfo> stagedDesktops;

    DeskObject(Client &made, uint32_t number)
        : Object(made, number, own)
    {
    }
    ~DeskObject() override
    {
        client.m_desktop.holdKeys(client, KeyHold::None);
        client.m_desktop.freePointer(*this);
        client.m_desktop.stopPicking(*this);
        client.m_desktop.shortcuts().remove(*this);
        client.m_desktop.withdrawFrames(client);
        client.m_desktop.unwatch(*this);
    }
    bool take(kdp::Reader &message) override
    {
        return kdp::dispatch(static_cast<kdp::DeskRequests &>(*this), message);
    }

    void destroy() override
    {
        client.remove(id);
    }
    void activate(uint32_t window) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        client.m_desktop.activate(window);
    }
    void close(uint32_t window) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        client.m_desktop.askToClose(window);
    }
    void kill(uint32_t window) override
    {
        if (client.allowed(shellRole, id)) {
            client.m_desktop.kill(window);
        }
    }
    void set_state(uint32_t window, uint32_t state, uint32_t on) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (state != Maximised && state != MaximisedAcross && state != MaximisedAlong && state != FullScreen && state != Minimised && state != KeptAbove && state != KeptBelow) {
            client.fail(id, BadValue, "bad state");
            return;
        }
        client.m_desktop.setState(window, state, on != 0);
    }
    void show_desktop(uint32_t on) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        client.m_desktop.showDesktop(on != 0);
    }
    void offer_frames(float left, float top, float right, float bottom, float grip, float corner) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        for (const float side : {left, top, right, bottom, grip, corner}) {
            if (!between(side, 0, 256)) {
                client.fail(id, BadValue, "bad border");
                return;
            }
        }
        if (!client.m_desktop.offerFrames(client, {{left, top, right, bottom}, grip, corner})) {
            client.fail(id, WrongOrder, "someone else draws the frames");
        }
    }
    void set_frame(uint32_t window, uint32_t bar) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        const LayerObject *layer = client.find<LayerObject>(bar);
        if (bar && (!layer || layer->window || layer->hasParent)) {
            client.fail(bar, BadValue, "the layer cannot be a frame");
            return;
        }
        if (!client.m_desktop.setFrame(client, window, bar ? client.global(bar) : 0)) {
            client.fail(id, WrongOrder, "no frames were offered");
        }
    }
    void begin_move(uint32_t window, uint32_t serial) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        client.m_desktop.beginMove(client, window, serial);
    }
    void set_tile(uint32_t window, uint32_t edges) override
    {
        const uint32_t across = edges & (LeftEdge | RightEdge);
        const uint32_t along = edges & (TopEdge | BottomEdge);
        if (edges && (edges >= allEdges || !across || !along)) {
            client.fail(id, BadValue, "bad tile");
            return;
        }
        client.m_desktop.setTile(window, edges);
    }

    void shortcut_window_command(uint32_t window, uint32_t command) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        const uint32_t kind = command < 64 ? command : command - 64;
        const bool screens = kind == 5 || kind == 6 || (kind >= 9 && kind <= 12) || (kind >= 32 && kind <= 39);
        if (!screens && (command < 1 || command > 8)) {
            client.fail(id, BadValue, "bad shortcut window command");
            return;
        }
        client.m_desktop.shortcutWindowCommand(window, command);
    }

    bool placeOnScreen(float x, float y, float width, float height)
    {
        if (between(x, -farthest, farthest) && between(y, -farthest, farthest) && between(width, 0, farthest) && between(height, 0, farthest)) {
            return true;
        }
        client.fail(id, BadValue, "bad place");
        return false;
    }
    void set_icon_place(uint32_t window, uint32_t panel, float x, float y, float width, float height) override
    {
        if (client.allowed(shellRole, id) && placeOnScreen(x, y, width, height)) {
            const Rect place{x, y, width, height};
            client.m_desktop.setIconPlace(window, panel, place.empty() ? std::nullopt : std::optional(place));
        }
    }
    void set_art(uint32_t window, kdp::UniqueFd memory, uint32_t side) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        std::shared_ptr<Buffer> art = side ? artFrom(memory, side) : nullptr;
        if (side && !art) {
            client.fail(id, BadValue, "bad art");
            return;
        }
        client.m_desktop.theatre().setArt(window, std::move(art));
    }
    void launch(std::string_view app, float x, float y, float width, float height, kdp::UniqueFd memory, uint32_t side) override
    {
        if (!client.allowed(shellRole, id) || !placeOnScreen(x, y, width, height)) {
            return;
        }
        std::shared_ptr<Buffer> art = side ? artFrom(memory, side) : nullptr;
        if (app.size() > longestText || (side && !art)) {
            client.fail(id, BadValue, "bad launch");
            return;
        }
        client.m_desktop.theatre().prepare(std::string(app), effects::Box(Rect{x, y, width, height}), std::move(art));
    }
    void ripple(float red, float green, float blue) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (!between(red, 0, 1) || !between(green, 0, 1) || !between(blue, 0, 1)) {
            client.fail(id, BadValue, "bad colour");
            return;
        }
        client.m_desktop.theatre().ripple({red, green, blue, 1});
    }
    void hold_keys(uint32_t mode) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (mode > static_cast<uint32_t>(KeyHold::Everything)) {
            client.fail(id, BadValue, "bad way to hold the keys");
            return;
        }
        client.m_desktop.holdKeys(client, static_cast<KeyHold>(mode));
    }
    void hold_pointer(uint32_t on) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (on > 1) {
            client.fail(id, BadValue, "bad way to hold the pointer");
        } else if (on) {
            client.m_desktop.holdPointer(*this, client.m_process);
        } else {
            client.m_desktop.freePointer(*this);
        }
    }

    void set_tone(std::span<const std::byte> filter, uint32_t negative) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        Tone tone;
        tone.negative = negative;
        if (!filter.empty()) {
            std::array<float, 9> &values = tone.filter.emplace();
            if (filter.size() == sizeof values) {
                std::memcpy(values.data(), filter.data(), sizeof values);
            }
            if (filter.size() != sizeof values || !std::ranges::all_of(values, [](float value) { return between(value, -mostTone, mostTone); })) {
                client.fail(id, BadValue, "bad colour filter");
                return;
            }
        }
        if (negative > 1) {
            client.fail(id, BadValue, "bad negative");
            return;
        }
        client.m_desktop.setTone(tone);
    }
    void turn_window(uint32_t window, uint32_t on) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (on > 1) {
            client.fail(id, BadValue, "bad negative");
            return;
        }
        client.m_desktop.turnWindow(window, on);
    }
    void magnify(float zoom, uint32_t duration, uint32_t follow, uint32_t pointer, float grid) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (!between(zoom, 1, effects::mostZoom) || duration > longestZoom || follow > static_cast<uint32_t>(effects::Follow::Nothing)
            || pointer > static_cast<uint32_t>(LensPointer::Hidden) || !between(grid, 1, 2 * effects::mostZoom)) {
            client.fail(id, BadValue, "bad magnification");
            return;
        }
        client.m_desktop.magnify({zoom, Nanoseconds{duration} * 1000000, static_cast<effects::Follow>(follow), static_cast<LensPointer>(pointer), grid});
    }
    void watch_shakes(uint32_t on, uint32_t interval, float sensitivity, float growth, float more) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (on > 1 || interval > longestShake || !between(sensitivity, 1, 1000) || !between(growth, 1, effects::mostGrowth * 4) || !between(more, 0, effects::mostGrowth)) {
            client.fail(id, BadValue, "bad shaking");
            return;
        }
        client.m_desktop.watchShakes(on ? std::optional(effects::Shaking{Nanoseconds{interval} * 1000000, sensitivity, growth, more}) : std::nullopt);
    }
    void pan(float x, float y) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (!between(x, -10, 10) || !between(y, -10, 10)) {
            client.fail(id, BadValue, "bad pan");
            return;
        }
        client.m_desktop.pan({x, y});
    }

    void set_blurring(uint32_t kinds) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (kinds > anyBehind) {
            client.fail(id, BadValue, "bad blurring");
            return;
        }
        client.m_desktop.setBehind(kinds);
    }
    void reconfigure() override
    {
        if (client.allowed(shellRole, id)) {
            client.m_desktop.reconfigure();
        }
    }

    void set_rect(uint32_t window, float x, float y, float width, float height) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (!between(x, -farthest, farthest) || !between(y, -farthest, farthest) || !between(width, 1, farthest) || !between(height, 1, farthest)) {
            client.fail(id, BadValue, "bad place for a window");
            return;
        }
        client.m_desktop.setRect(window, {x, y, width, height});
    }
    void set_skipping(uint32_t window, uint32_t bar, uint32_t switcher) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (bar > 1 || switcher > 1) {
            client.fail(id, BadValue, "bad skipping");
            return;
        }
        client.m_desktop.setSkipping(window, bar, switcher);
    }
    void pick_window(uint32_t cursor) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (cursor < 1 || cursor > cursorShapes) {
            client.fail(id, BadValue, "bad cursor");
            return;
        }
        client.m_desktop.pickWindow(*this, cursor);
    }
    void windowPicked(WindowId window, Point at) override
    {
        kdp::desk_event::picked(client.m_channel, id, static_cast<uint32_t>(window), at.x, at.y);
        client.send();
    }
    void menuWanted(WindowId window, Point at) override
    {
        if (client.m_roles & shellRole) {
            kdp::desk_event::menu_wanted(client.m_channel, id, static_cast<uint32_t>(window), at.x, at.y);
            client.send();
        }
    }
    void pointed(Point at) override
    {
        kdp::desk_event::pointed(client.m_channel, id, at.x, at.y);
        client.send();
    }
    void set_opacity(uint32_t window, float opacity) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (!between(opacity, 0, 1)) {
            client.fail(id, BadValue, "bad opacity");
            return;
        }
        client.m_desktop.setOpacity(window, opacity, this);
    }

    void stage_desktop(std::string_view desktop, std::string_view name) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (stagedDesktops.size() >= maxDesktops || !validDesktopId(desktop) || name.size() > 512) {
            client.fail(id, BadValue, "bad desktop description");
            return;
        }
        stagedDesktops.push_back({std::string(desktop), std::string(name)});
    }

    void set_desktops(uint32_t rows, std::string_view current) override
    {
        if (client.allowed(shellRole, id) &&
            !client.m_desktop.configureDesktops(std::exchange(stagedDesktops, {}), rows, current)) {
            client.fail(id, BadValue, "bad desktop layout");
        }
    }

    void switch_desktop(std::string_view desktop) override
    {
        if (client.allowed(shellRole, id) && validDesktopId(desktop)) {
            client.m_desktop.switchDesktop(desktop);
        }
    }

    void set_window_desktops(uint32_t window, std::string_view desktops) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (auto ids = parseDesktopIds(desktops)) {
            client.m_desktop.setWindowDesktops(window, std::move(*ids));
        } else {
            client.fail(id, BadValue, "bad window desktop list");
        }
    }

    void set_desktop_slide(uint32_t duration, uint32_t horizontal_gap, uint32_t vertical_gap, uint32_t background) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (duration > 30000 || horizontal_gap > 4096 || vertical_gap > 4096 || background > 1) {
            client.fail(id, BadValue, "bad desktop slide settings");
            return;
        }
        client.m_desktop.setDesktopSlide(duration, horizontal_gap, vertical_gap, background);
    }

    void preview_desktop(std::string_view desktop, int32_t x, int32_t y, float progress) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        const bool direction = (x == 0 && (y == -1 || y == 1)) || (y == 0 && (x == -1 || x == 1));
        if ((!desktop.empty() && (!validDesktopId(desktop) || !direction)) || !between(progress, 0, 1)) {
            client.fail(id, BadValue, "bad desktop slide preview");
            return;
        }
        client.m_desktop.previewDesktop(desktop, {static_cast<float>(x), static_cast<float>(y)}, progress);
    }

    void push_tile(uint32_t window, uint32_t sides) override
    {
        if (!sides || sides > allEdges || opposite(sides)) {
            client.fail(id, BadValue, "bad tile");
            return;
        }
        client.m_desktop.pushTile(window, sides);
    }
    void take(uint32_t window, uint32_t resize) override
    {
        if (client.allowed(shellRole, id)) {
            client.m_desktop.take(window, resize != 0);
        }
    }
    void set_bare(uint32_t window, uint32_t bare) override
    {
        if (client.allowed(shellRole, id)) {
            client.m_desktop.setBare(window, bare != 0);
        }
    }

    void desktop_action(uint32_t action, uint32_t window, std::string_view desktop, uint32_t position, std::string_view name) override
    {
        if (!client.allowed(bridgeRole, id)) {
            return;
        }
        const bool windowAction = action >= 4 && action <= 7;
        if (action < 1 || action > 9 || windowAction != (window != 0) || position > maxDesktops
            || (action == 8 && position == 0) || (action == 9 && desktop.empty())
            || name.size() > 512 || (!desktop.empty() && !validDesktopId(desktop))) {
            client.fail(id, BadValue, "bad desktop action");
            return;
        }
        client.m_desktop.desktopAction(action, window, desktop, position, name);
    }

    void set_desktop_edges(uint32_t mode, uint32_t wrap, uint32_t delay, uint32_t cooldown, uint32_t pushback) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (mode > 2 || wrap > 1 || delay > 30000 || cooldown < delay + 50 || cooldown > 30050 || pushback > 256) {
            client.fail(id, BadValue, "bad desktop edge settings");
            return;
        }
        client.m_desktop.setDesktopEdges(mode, wrap, Nanoseconds{delay} * 1000000, Nanoseconds{cooldown} * 1000000, pushback);
    }

    void set_screen_edges(uint32_t pointer, uint32_t touch, uint32_t drag, uint32_t fullscreen, uint32_t corner_offset) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (pointer > 255 || (touch & ~0x55u) || (drag & ~pointer) || fullscreen > 1 || corner_offset > 256
            || !client.m_desktop.setScreenEdges(*this, pointer, touch, drag, fullscreen, corner_offset)) {
            client.fail(id, BadValue, "bad screen edge settings or screen edge desk already exists");
        }
    }

    void set_tiles(uint32_t output, std::span<const std::byte> tiles) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        struct Record {
            uint32_t id;
            float area[4];
            float gaps[4];
            uint32_t pulls;
            uint32_t anchors;
        };
        static_assert(sizeof(Record) == 44);
        std::vector<Record> records(tiles.size() / sizeof(Record));
        if (!records.empty()) {
            std::memcpy(records.data(), tiles.data(), records.size() * sizeof(Record));
        }
        std::set<uint32_t> met;
        const bool good = tiles.size() % sizeof(Record) == 0 && records.size() <= mostTiles && std::ranges::all_of(records, [&met](const Record &each) {
            return each.id && met.insert(each.id).second && between(each.area[0], -farthest, farthest) && between(each.area[1], -farthest, farthest)
                && between(each.area[2], 0, farthest) && between(each.area[3], 0, farthest) && std::ranges::all_of(each.gaps, [](float gap) { return between(gap, 0, farthest); })
                && each.pulls <= allEdges && each.anchors <= allEdges;
        });
        if (!good) {
            client.fail(id, BadValue, "bad tiles");
            return;
        }
        std::vector<FreeTile> made;
        for (const auto &[number, area, gaps, pulls, anchors] : records) {
            made.push_back({number, {area[0], area[1], area[2], area[3]}, {gaps[0], gaps[1], gaps[2], gaps[3]}, pulls, anchors});
        }
        client.m_desktop.setFreeTiles(*this, output, std::move(made));
    }
    void put_in_tile(uint32_t window, uint32_t tile) override
    {
        if (client.allowed(shellRole, id)) {
            client.m_desktop.putInTile(window, tile);
        }
    }
    void set_task_icon(uint32_t window, std::string_view name) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (name.size() > longestText) {
            client.fail(id, BadValue, "too long a text");
            return;
        }
        client.m_desktop.setIcon(window, {std::string(name), nullptr}, IconUse::Task);
    }
    void set_task_title(uint32_t window, std::string_view title) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (title.size() > longestText) {
            client.fail(id, BadValue, "too long a text");
            return;
        }
        client.m_desktop.setTaskTitle(window, std::string(title));
    }
    void set_window_keys(uint32_t window, std::string_view keys) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (keys.size() > longestType) {
            client.fail(id, BadValue, "too long a text");
            return;
        }
        client.m_desktop.setWindowShortcut(window, std::string(keys));
    }
    void press_bar(uint32_t window, uint32_t button, uint32_t serial, float x, float y) override
    {
        if (!client.allowed(shellRole, id) || !placeOnScreen(x, y, 0, 0)) {
            return;
        }
        if (!Manners::slotOf(button)) {
            client.fail(id, BadValue, "bad button");
            return;
        }
        client.m_desktop.pressBar(client, window, button, serial, {x, y});
    }
    void carry(uint32_t window, std::string_view desktop) override
    {
        if (client.allowed(shellRole, id) && validDesktopId(desktop)) {
            client.m_desktop.carry(window, desktop);
        }
    }
    void follow_pointer(uint32_t on) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (on > 1) {
            client.fail(id, BadValue, "neither on nor off");
            return;
        }
        client.m_desktop.followPointer(*this, on);
    }
    void flood_window(uint32_t window, uint32_t on, float red, float green, float blue) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        const auto share = [](float part) { return part >= 0 && part <= 1; };
        if (on > 1 || !share(red) || !share(green) || !share(blue)) {
            client.fail(id, BadValue, "bad colour");
            return;
        }
        client.m_desktop.flood(window, {red, green, blue, static_cast<float>(on)});
    }
    void blend(uint32_t delay) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (delay > longestDelay) {
            client.fail(id, BadValue, "bad delay");
            return;
        }
        client.m_desktop.blend(Nanoseconds{delay} * 1000000);
    }
    void set_task_pictures(uint32_t window, kdp::UniqueFd memory, std::span<const std::byte> sizes) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        if (auto pictures = picturesFrom(std::move(memory), sizes)) {
            client.m_desktop.setPictures(window, std::move(pictures), IconUse::Task);
        } else {
            client.fail(id, BadValue, "bad task pictures");
        }
    }
    template<typename Name, typename Shapes>
    void tellIcon(WindowId window, const WindowIcon &before, const WindowIcon &now, Name name, Shapes shapes)
    {
        const bool renamed = before.name != now.name || (before.pictures && !now.pictures);
        if (renamed) {
            name(client.m_channel, id, window, now.name);
        }
        if (now.pictures && (renamed || before.pictures != now.pictures)) {
            if (kdp::UniqueFd copy{fcntl(now.pictures->memory.get(), F_DUPFD_CLOEXEC, 3)}) {
                shapes(client.m_channel, id, window, std::move(copy), std::as_bytes(std::span(now.pictures->sizes)));
            }
        }
    }
    void tilePulled(uint32_t tile, uint32_t edges, Point to) override
    {
        kdp::desk_event::tile_pulled(client.m_channel, id, tile, edges, to.x, to.y);
        client.send();
    }

    void screenEdge(uint32_t border, bool touch) override
    {
        kdp::desk_event::screen_edge(client.m_channel, id, border, touch);
        client.send();
    }

    void desktopsChanged(const std::vector<VirtualDesktopInfo> &desktops, uint32_t rows, std::string_view current) override
    {
        for (const auto &desktop : desktops) {
            kdp::desk_event::desktop_info(client.m_channel, id, desktop.id, desktop.name);
        }
        kdp::desk_event::desktops_done(client.m_channel, id, rows, current);
        client.send();
    }

    void currentDesktopChanged(std::string_view desktop) override
    {
        kdp::desk_event::current_desktop(client.m_channel, id, desktop);
        client.send();
    }

    void desktopAction(uint32_t action, WindowId window, std::string_view desktop, uint32_t position, std::string_view name) override
    {
        if (client.m_roles & shellRole) {
            kdp::desk_event::desktop_action(client.m_channel, id, action, window, desktop, position, name);
            client.send();
        }
    }

    void set_shortcuts(std::span<const std::byte> table) override
    {
        if (!client.allowed(shellRole, id)) {
            return;
        }
        const auto &seat = client.m_seatInfo;
        if (!client.m_desktop.shortcuts().replace(*this, client.m_loop, seat.keymap, seat.keymapSize, seat.repeatDelay, seat.repeatInterval, table)) {
            client.fail(id, BadValue, "bad shortcut table or shortcut desk already exists");
        }
    }

    void shortcut(uint32_t token, uint32_t phase) override
    {
        kdp::desk_event::shortcut(client.m_channel, id, token, phase);
        client.send();
    }
    void pointerPressed(uint32_t button) override
    {
        kdp::desk_event::pressed(client.m_channel, id, button);
        client.send();
    }
    void behindChanged(uint32_t kinds) override
    {
        kdp::desk_event::blurring(client.m_channel, id, kinds);
        client.send();
    }
    void virtualKeyboardState(uint32_t mask) override
    {
        if (client.m_seat && (client.m_roles & shellRole)) {
            kdp::seat_event::virtual_keyboard_state(client.m_channel, client.m_seat, mask);
            client.send();
        }
    }
    bool wantsWorkspaceSwipes() const override
    {
        return client.m_seat && (client.m_roles & shellRole);
    }
    void workspaceSwipe(GesturePhase phase, uint32_t fingers, GestureDirection direction, float progress) override
    {
        if (wantsWorkspaceSwipes()) {
            kdp::seat_event::workspace_swipe(client.m_channel, client.m_seat, static_cast<uint32_t>(phase), fingers,
                                           static_cast<uint32_t>(direction), progress);
            client.send();
        }
    }
    void pointerTurned(float value, int32_t steps) override
    {
        kdp::desk_event::turned(client.m_channel, id, value, steps);
        client.send();
    }

    void windowChanged(WindowId window, const WindowInfo *before, const WindowInfo &now) override
    {
        kdp::Channel &channel = client.m_channel;
        if (!before || before->level != now.level || before->hints != now.hints) {
            kdp::desk_event::opened(channel, id, window, now.process, now.level, now.hints);
        }
        if (!before || before->title != now.title) {
            kdp::desk_event::title(channel, id, window, now.title);
        }
        if (!before || before->app != now.app) {
            kdp::desk_event::app(channel, id, window, now.app);
        }
        if (!before || before->identity != now.identity) {
            kdp::desk_event::class_of(channel, id, window, now.identity.name, now.identity.className, now.identity.role, now.identity.machine);
        }
        if (!before || before->parent != now.parent) {
            kdp::desk_event::parent(channel, id, window, now.parent);
        }
        if (!before || before->desktops != now.desktops) {
            std::string desktops;
            for (const auto &desktop : now.desktops) {
                if (!desktops.empty()) {
                    desktops += '\n';
                }
                desktops += desktop;
            }
            kdp::desk_event::window_desktops(channel, id, window, desktops);
        }
        if (!before || before->states != now.states) {
            kdp::desk_event::states(channel, id, window, now.states);
        }
        if (!before || before->place != now.place) {
            kdp::desk_event::place(channel, id, window, now.place.x, now.place.y, now.place.width, now.place.height);
        }
        if ((before ? before->opacity : 1) != now.opacity) {
            kdp::desk_event::opacity(channel, id, window, now.opacity);
        }
        const WindowIcon none;
        tellIcon(window, before ? before->icon : none, now.icon, kdp::desk_event::icon, kdp::desk_event::icon_pictures);
        tellIcon(window, before ? before->taskIcon : none, now.taskIcon, kdp::desk_event::task_icon, kdp::desk_event::task_pictures);
        if ((before ? before->taskTitle : std::string{}) != now.taskTitle) {
            kdp::desk_event::task_title(channel, id, window, now.taskTitle);
        }
        if ((!before && !now.colours.empty()) || (before && before->colours != now.colours)) {
            kdp::desk_event::colours(channel, id, window, now.colours);
        }
        if ((before ? before->tile : 0) != now.tile) {
            kdp::desk_event::tile(channel, id, window, now.tile);
        }
        if ((before ? before->shortcut : std::string{}) != now.shortcut || (before && before->shortcutFixed) != now.shortcutFixed) {
            kdp::desk_event::window_keys(channel, id, window, now.shortcut, now.shortcutFixed ? 1 : 0);
        }
        client.send();
    }
    void windowClosed(WindowId window) override
    {
        kdp::desk_event::closed(client.m_channel, id, window);
        client.send();
    }
    void stackChanged(const std::vector<WindowId> &stack) override
    {
        kdp::desk_event::stack(client.m_channel, id, std::as_bytes(std::span(stack)));
        client.send();
    }
    void desktopShown(bool on) override
    {
        kdp::desk_event::desktop_shown(client.m_channel, id, on ? 1 : 0);
        client.send();
    }
    void ruleChanged(const RuleChange &change) override
    {
        kdp::desk_event::rule_changed(client.m_channel, id, change.group, change.key, change.value);
        client.send();
    }
    void activeScreenChanged(uint32_t screen) override
    {
        kdp::desk_event::active_screen(client.m_channel, id, screen);
        client.send();
    }
    void pointerAt(Point point) override
    {
        kdp::desk_event::pointer_at(client.m_channel, id, point.x, point.y);
        client.send();
    }
    void rung(WindowId window) override
    {
        if (client.m_roles & shellRole) {
            kdp::desk_event::rung(client.m_channel, id, window);
            client.send();
        }
    }
    void launching(std::string_view app) override
    {
        kdp::desk_event::launching(client.m_channel, id, app);
        client.send();
    }
    void roomChanged(uint32_t screen, const Rect &room) override
    {
        kdp::desk_event::room(client.m_channel, id, screen, room.x, room.y, room.width, room.height);
        client.send();
    }
    void outlineChanged(WindowId window, const Rect &place) override
    {
        kdp::desk_event::outline(client.m_channel, id, window, place.x, place.y, place.width, place.height);
        client.send();
    }
};

struct Client::InputSettingsObject final : Object, InputDeviceWatch, kdp::InputSettingsRequests {
    static constexpr Kind own = Kind::InputSettings;

    InputSettingsObject(Client &made, uint32_t number)
        : Object(made, number, own)
    {
    }

    ~InputSettingsObject() override
    {
        client.m_seatInfo.devices->unwatch(*this);
    }

    bool take(kdp::Reader &message) override
    {
        return kdp::dispatch(static_cast<kdp::InputSettingsRequests &>(*this), message);
    }

    void destroy() override
    {
        client.remove(id);
    }

    void set(uint32_t serial, std::string_view sysname, uint32_t setting, float value) override
    {
        const bool accepted = validDeviceSysname(sysname) && client.m_seatInfo.devices->set(sysname, setting, value);
        kdp::input_settings_event::applied(client.m_channel, id, serial, accepted);
        client.send();
    }

    void set_text(uint32_t serial, std::string_view sysname, uint32_t which, std::string_view value) override
    {
        const bool accepted = validDeviceSysname(sysname) && client.m_seatInfo.devices->setText(sysname, which, value);
        kdp::input_settings_event::applied(client.m_channel, id, serial, accepted);
        client.send();
    }

    void reload_keyboard() override
    {
        if (client.m_seatInfo.reloadKeyboard) {
            client.m_seatInfo.reloadKeyboard();
        }
    }

    void added(const InputDevice &device) override
    {
        for (size_t index = 0; index < device.properties.size(); ++index) {
            property(device, index);
        }
        for (size_t index = 0; index < device.texts.size(); ++index) {
            text(device, index);
        }
        kdp::input_settings_event::details(client.m_channel, id, device.sysname, device.group, device.padButtons,
                                           device.millimetres.width, device.millimetres.height);
        kdp::input_settings_event::added(client.m_channel, id, device.sysname, device.name, device.vendor,
                                         device.product, device.capabilities, device.buttons, device.taps);
        client.send();
    }

    void removed(std::string_view sysname) override
    {
        kdp::input_settings_event::removed(client.m_channel, id, sysname);
        client.send();
    }

    void property(const InputDevice &device, size_t index) override
    {
        const auto &field = device.properties[index];
        kdp::input_settings_event::property(client.m_channel, id, device.sysname, index, field.value, field.fallback, field.supported);
        client.send();
    }

    void text(const InputDevice &device, size_t index) override
    {
        const auto &field = device.texts[index];
        kdp::input_settings_event::text(client.m_channel, id, device.sysname, index, field.value, field.fallback, field.supported);
        client.send();
    }

    void folded(bool on) override
    {
        kdp::input_settings_event::folded(client.m_channel, id, on);
        client.send();
    }
};

struct Client::LockObject final : Object, kdp::LockRequests {
    static constexpr Kind own = Kind::Lock;

    LockObject(Client &made, uint32_t number)
        : Object(made, number, own)
    {
    }

    ~LockObject() override { disconnect(); }

    bool observe()
    {
        watching = client.m_desktop.watchLock([this](uint32_t state) {
            kdp::lock_event::state(client.m_channel, id, state);
            client.send();
        });
        return watching;
    }

    void disconnect()
    {
        if (std::exchange(watching, false)) {
            client.m_desktop.stopWatchingLock();
        }
    }

    bool take(kdp::Reader &message) override { return kdp::dispatch(*this, message); }
    void destroy() override { client.remove(id); }

    void begin() override
    {
        if (client.m_desktop.locked()) {
            client.fail(id, WrongOrder, "the session is already locked");
            return;
        }
        greeter = false;
        client.m_desktop.beginLock();
    }

    void attach(kdp::UniqueFd socket) override
    {
        if (!client.m_desktop.locked()) {
            client.fail(id, WrongOrder, "lock the session before attaching a greeter");
            return;
        }
        if (!privateSocket(socket.get())) {
            client.fail(id, BadValue, "invalid greeter connection");
            return;
        }
        greeter = client.m_adopt(std::move(socket), greeterRole | shellRole, 0);
        if (!greeter) {
            client.fail(id, TooMuch, "cannot adopt the greeter connection");
        }
    }

    void end() override
    {
        if (client.m_desktop.lockState() != 2 || !greeter) {
            client.fail(id, WrongOrder, "unlock requires a covered session and a greeter");
            return;
        }
        greeter = false;
        client.m_desktop.endLock();
    }

    bool watching = false;
    bool greeter = false;
};

struct Client::IdleObject final : Object, kdp::IdleRequests {
    static constexpr Kind own = Kind::Idle;

    IdleObject(Client &made, uint32_t number)
        : Object(made, number, own)
    {
    }

    ~IdleObject() override
    {
        client.m_idle.remove(entry);
    }

    bool take(kdp::Reader &message) override { return kdp::dispatch(*this, message); }
    void destroy() override { client.remove(id); }
    void poke() override { client.m_idle.activity(); }

    void watch(uint32_t timeout, uint32_t inputOnly) override
    {
        if (entry || inputOnly > 1) {
            client.fail(id, entry ? WrongOrder : BadValue, "invalid idle watch");
            return;
        }
        entry = client.m_idle.watch(timeout, inputOnly != 0, [this](bool idle) {
            if (idle) {
                kdp::idle_event::idled(client.m_channel, id);
            } else {
                kdp::idle_event::resumed(client.m_channel, id);
            }
            client.send();
        });
    }

    void inhibit(uint32_t layer) override
    {
        if (entry || !client.find<LayerObject>(layer)) {
            client.fail(id, entry ? WrongOrder : UnknownObject, "invalid idle inhibitor");
            return;
        }
        entry = client.m_idle.inhibit(client.global(layer));
    }

    uint64_t entry = 0;
};

struct Client::ScreensObject final : Object, PanelWatcher, kdp::ScreensRequests {
    static constexpr Kind own = Kind::Screens;

    ScreensObject(Client &made, uint32_t number)
        : Object(made, number, own)
    {
        client.m_panels.watch(*this);
    }
    ~ScreensObject() override
    {
        client.m_panels.unwatch(*this);
        if (PanelKeeper *keeper = client.m_panels.keeper()) {
            for (const uint32_t screen : lit) {
                keeper->setBacklight(screen, Backlight::None, std::nullopt);
            }
        }
    }
    bool take(kdp::Reader &message) override
    {
        return kdp::dispatch(static_cast<kdp::ScreensRequests &>(*this), message);
    }

    void destroy() override
    {
        client.remove(id);
    }
    void set(uint32_t screen, uint32_t enabled, uint32_t mode, int32_t x, int32_t y, float scale, uint32_t priority, float brightness) override
    {
        constexpr auto widest = static_cast<int32_t>(farthest);
        if (enabled > 1 || x < -widest || x > widest || y < -widest || y > widest || !between(scale, 0.5f, 5) || !between(brightness, 0, 1)) {
            client.fail(id, BadValue, "bad screen settings");
            return;
        }
        if (wishes.size() >= mostPanels) {
            client.fail(id, TooMuch, "too many screens");
            return;
        }
        wishes.push_back({screen, {enabled == 1, mode, x, y, scale, priority, brightness}});
    }
    void turn(uint32_t screen, uint32_t turn) override
    {
        if (turn >= turns) {
            client.fail(id, BadValue, "bad turn");
            return;
        }
        if (turnWishes.size() >= mostPanels && !turnWishes.contains(screen)) {
            client.fail(id, TooMuch, "too many screens");
            return;
        }
        turnWishes.insert_or_assign(screen, static_cast<Turn>(turn));
    }
    void apply(uint32_t serial) override
    {
        auto answer = [owner = std::weak_ptr(client.m_self), number = id, serial](bool good) {
            const auto self = owner.lock();
            Client *live = self ? *self : nullptr;
            if (live && live->find<ScreensObject>(number)) {
                kdp::screens_event::applied(live->m_channel, number, serial, good ? 1 : 0);
                live->send();
            }
        };
        std::vector<PanelWish> all = std::exchange(wishes, {});
        for (const auto &[screen, turn] : std::exchange(turnWishes, {})) {
            auto wish = std::ranges::find(all, screen, &PanelWish::name);
            if (wish == all.end()) {
                const Panel *panel = client.m_panels.find(screen);
                wish = all.insert(wish, {screen, panel ? panel->state : PanelState{}});
            }
            wish->turn = turn;
        }
        if (PanelKeeper *keeper = client.m_panels.keeper()) {
            keeper->applyPanels(std::move(all), std::move(answer));
        } else {
            answer(false);
        }
    }
    void dim(uint32_t screen, float factor) override
    {
        if (!between(factor, 0, 1)) {
            client.fail(id, BadValue, "bad dimming");
            return;
        }
        if (PanelKeeper *keeper = client.m_panels.keeper()) {
            keeper->dimPanel(screen, factor);
        }
    }
    void set_backlight(uint32_t screen, uint32_t on, float level) override
    {
        if (on > static_cast<uint32_t>(Backlight::Glides) || !between(level, -1, 1)) {
            client.fail(id, BadValue, "bad backlight");
            return;
        }
        if (!client.m_panels.find(screen)) {
            return;
        }
        if (on) {
            lit.insert(screen);
        } else {
            lit.erase(screen);
        }
        if (PanelKeeper *keeper = client.m_panels.keeper()) {
            keeper->setBacklight(screen, static_cast<Backlight>(on), level < 0 ? std::nullopt : std::optional(level));
        }
    }
    void set_warmth(uint32_t kelvin, uint32_t duration) override
    {
        if (kelvin < 1000 || kelvin > coolest || duration > longestGlow) {
            client.fail(id, BadValue, "bad warmth");
            return;
        }
        if (PanelKeeper *keeper = client.m_panels.keeper()) {
            keeper->setWarmth(static_cast<int>(kelvin), Nanoseconds{duration} * 1000000);
        }
    }

    void set_power(uint32_t screen, uint32_t mode) override
    {
        if (mode > 3) {
            client.fail(id, BadValue, "bad screen power mode");
            return;
        }
        if (PanelKeeper *keeper = client.m_panels.keeper()) {
            keeper->powerPanel(screen, mode);
        }
    }

    void panelsChanged(const std::vector<Panel> &panels) override
    {
        for (const Panel &old : shown) {
            if (std::ranges::find(panels, old.name, &Panel::name) == panels.end()) {
                kdp::screens_event::gone(client.m_channel, id, old.name);
            }
        }
        for (const Panel &panel : panels) {
            const auto at = std::ranges::find(shown, panel.name, &Panel::name);
            const Panel *old = at == shown.end() ? nullptr : &*at;
            const Monitor &monitor = panel.monitor;
            const bool fresh = !old || old->monitor != monitor || old->modes != panel.modes;
            if (fresh) {
                kdp::screens_event::screen(client.m_channel, id, panel.name, monitor.connector, monitor.maker, monitor.model, std::as_bytes(std::span(monitor.edid)),
                                           static_cast<uint32_t>(std::max(monitor.millimetresWide, 0)), static_cast<uint32_t>(std::max(monitor.millimetresHigh, 0)),
                                           monitor.internal);
                for (size_t i = 0; i < panel.modes.size(); ++i) {
                    const Mode &mode = panel.modes[i];
                    kdp::screens_event::mode(client.m_channel, id, panel.name, static_cast<uint32_t>(i), static_cast<uint32_t>(mode.width),
                                             static_cast<uint32_t>(mode.height), mode.refresh, mode.preferred);
                }
            }
            if (fresh || old->state != panel.state || old->soft != panel.soft || old->turn != panel.turn) {
                const PanelState &state = panel.state;
                kdp::screens_event::state(client.m_channel, id, panel.name, state.enabled, state.mode, state.x, state.y, state.scale, state.priority, state.brightness,
                                          panel.soft);
                kdp::screens_event::turned(client.m_channel, id, panel.name, static_cast<uint32_t>(panel.turn));
            }
            if (fresh || old->power != panel.power || old->powerSupported != panel.powerSupported) {
                kdp::screens_event::power(client.m_channel, id, panel.name, panel.power, panel.powerSupported);
            }
        }
        kdp::screens_event::done(client.m_channel, id);
        shown = panels;
        client.send();
    }
    void panelLit(uint32_t name, float level) override
    {
        kdp::screens_event::light(client.m_channel, id, name, level);
        client.send();
    }

    std::vector<Panel> shown;
    std::vector<PanelWish> wishes;
    std::map<uint32_t, Turn> turnWishes;
    std::set<uint32_t> lit;
};

struct Client::CaptureObject final : Object, ContentWatcher, kdp::CaptureRequests {
    static constexpr Kind own = Kind::Capture;

    CaptureObject(Client &made, uint32_t number)
        : Object(made, number, own)
    {
        client.m_desktop.watchContent(*this);
    }
    ~CaptureObject() override
    {
        client.m_desktop.unwatchContent(*this);
    }
    bool take(kdp::Reader &message) override
    {
        return kdp::dispatch(static_cast<kdp::CaptureRequests &>(*this), message);
    }

    void destroy() override
    {
        client.remove(id);
    }
    void area(uint32_t number, kdp::UniqueFd memory, uint32_t width, uint32_t height, uint32_t stride, float x, float y, float scale, uint32_t options) override
    {
        if (!between(x, -farthest, farthest) || !between(y, -farthest, farthest) || options > withCursor) {
            client.fail(id, BadValue, "bad area");
            return;
        }
        if (const auto canvas = prepare(memory, width, height, stride, scale)) {
            const View view{{x, y, static_cast<float>(width) / scale, static_cast<float>(height) / scale}, scale};
            taken(number, client.m_desktop.takeArea(canvas, view, options & withCursor, answer(number)));
        }
    }
    void window(uint32_t number, kdp::UniqueFd memory, uint32_t width, uint32_t height, uint32_t stride, uint32_t window, float scale) override
    {
        if (const auto canvas = prepare(memory, width, height, stride, scale)) {
            waiting.erase(window);
            taken(number, client.m_desktop.takeWindow(canvas, window, scale, answer(number)));
        }
    }
    void stream(uint32_t made, uint32_t kind, uint32_t window, float x, float y, float width, float height, float scale, uint32_t options) override;
    void watch(uint32_t window, uint32_t on) override
    {
        if (on) {
            watched.insert(window);
        } else {
            watched.erase(window);
            waiting.erase(window);
        }
    }

    std::shared_ptr<SharedCanvas> prepare(const kdp::UniqueFd &memory, uint32_t width, uint32_t height, uint32_t stride, float scale)
    {
        if (!between(scale, 0.001f, 16)) {
            client.fail(id, BadValue, "bad scale");
            return nullptr;
        }
        if (*shots >= mostShots) {
            client.fail(id, TooMuch, "too many pictures at once");
            return nullptr;
        }
        auto canvas = SharedCanvas::map(memory, width, height, stride);
        if (!canvas) {
            client.fail(id, BadValue, "bad memory for a picture");
        }
        return canvas;
    }
    std::function<void(bool, Nanoseconds)> answer(uint32_t number)
    {
        ++*shots;
        return [owner = std::weak_ptr(client.m_self), count = std::weak_ptr(shots), capture = id, number](bool good, Nanoseconds time) {
            const auto alive = owner.lock();
            const auto left = count.lock();
            if (!alive || !left) {
                return;
            }
            --*left;
            Client &to = **alive;
            if (good) {
                kdp::capture_event::done(to.m_channel, capture, number, static_cast<uint64_t>(time));
            } else {
                kdp::capture_event::failed(to.m_channel, capture, number);
            }
            to.send();
        };
    }
    void taken(uint32_t number, bool begun)
    {
        if (!begun) {
            --*shots;
            kdp::capture_event::failed(client.m_channel, id, number);
            client.send();
        }
    }
    void contentChanged(const std::vector<WindowId> &windows) override
    {
        for (const WindowId window : windows) {
            if (watched.contains(window) && waiting.insert(window).second) {
                kdp::capture_event::changed(client.m_channel, id, window);
                client.send();
            }
        }
    }

    std::set<uint32_t> watched;
    std::set<uint32_t> waiting;
    std::shared_ptr<size_t> shots = std::make_shared<size_t>(0);
};

struct Client::StreamObject final : Object, kdp::StreamRequests, StreamSink {
    static constexpr Kind own = Kind::Stream;

    StreamObject(Client &made, uint32_t number)
        : Object(made, number, own)
    {
    }
    ~StreamObject() override
    {
        if (StreamKeeper *projector = client.m_desktop.projector()) {
            projector->close(name);
        }
    }
    bool take(kdp::Reader &message) override
    {
        return kdp::dispatch(static_cast<kdp::StreamRequests &>(*this), message);
    }
    void start(const StreamWish &wish)
    {
        if (StreamKeeper *projector = client.m_desktop.projector()) {
            name = projector->open(wish, *this);
        }
    }

    void destroy() override
    {
        client.remove(id);
    }
    void release(uint32_t index) override
    {
        StreamKeeper *projector = client.m_desktop.projector();
        if (projector && !projector->release(name, index)) {
            client.fail(id, WrongOrder, "this picture was not given");
        }
    }
    void pause(uint32_t on) override
    {
        if (StreamKeeper *projector = client.m_desktop.projector()) {
            projector->pause(name, on);
        }
    }
    void refresh() override
    {
        if (StreamKeeper *projector = client.m_desktop.projector()) {
            projector->refresh(name);
        }
    }

    void streamBuffer(uint32_t index, const DmaBuffer &buffer, bool dma) override
    {
        for (uint32_t i = 0; i < buffer.count; ++i) {
            const DmaPlane &plane = buffer.planes[i];
            kdp::stream_event::plane(client.m_channel, id, kdp::UniqueFd(fcntl(plane.fd.get(), F_DUPFD_CLOEXEC, 3)), plane.offset, plane.stride);
        }
        kdp::stream_event::buffer(client.m_channel, id, index, buffer.width, buffer.height, buffer.format, buffer.modifier, dma);
    }
    void streamForgets(uint32_t index) override
    {
        kdp::stream_event::forget(client.m_channel, id, index);
    }
    void streamFrame(uint32_t index, Nanoseconds time, const Rect &shown, Size size) override
    {
        kdp::stream_event::frame(client.m_channel, id, index, static_cast<uint64_t>(time), shown.x, shown.y, shown.width, shown.height, size.width, size.height);
        client.send();
    }
    void streamEnded() override
    {
        kdp::stream_event::ended(client.m_channel, id);
        client.send();
    }

    uint32_t name = 0;
};

void Client::CaptureObject::stream(uint32_t made, uint32_t kind, uint32_t window, float x, float y, float width, float height, float scale, uint32_t options)
{
    const bool area = kind == static_cast<uint32_t>(StreamWish::Kind::Area);
    if ((!area && kind != static_cast<uint32_t>(StreamWish::Kind::Window)) || options > (withCursor | sharedMemoryOfGpu | onlyContent | allPictures) || !(between(scale, 0.001f, 16) || (scale == 0 && !area))
        || (area && (!between(x, -farthest, farthest) || !between(y, -farthest, farthest) || !between(width * scale, 1, largestStream) || !between(height * scale, 1, largestStream)))) {
        client.fail(id, BadValue, "bad stream");
        return;
    }
    if (client.count(Kind::Stream) >= mostStreams) {
        client.fail(id, TooMuch, "too many streams");
        return;
    }
    if (StreamObject *object = client.make<StreamObject>(made)) {
        object->start({static_cast<StreamWish::Kind>(kind), window, {x, y, width, height}, scale, (options & withCursor) != 0, (options & sharedMemoryOfGpu) != 0,
                       !area && (options & onlyContent), (options & allPictures) != 0});
    }
}

struct Client::SourceObject final : Object, kdp::SourceRequests {
    static constexpr Kind own = Kind::Source;

    SourceObject(Client &made, uint32_t number)
        : Object(made, number, own)
    {
    }
    ~SourceObject() override
    {
        client.m_clipboard.forget(client, id);
    }
    bool take(kdp::Reader &message) override
    {
        return kdp::dispatch(static_cast<kdp::SourceRequests &>(*this), message);
    }
    void destroy() override
    {
        client.remove(id);
    }
    void add_type(std::string_view name) override
    {
        bytes += name.size() + 1;
        if (used) {
            client.fail(id, WrongOrder, "the source is in use");
        } else if (name.empty() || name.size() > longestType || name.find('\n') != std::string_view::npos) {
            client.fail(id, BadValue, "bad type");
        } else if (types.size() >= mostTypes || bytes > mostTypeBytes) {
            client.fail(id, TooMuch, "too many types");
        } else {
            types.emplace_back(name);
        }
    }

    std::vector<std::string> types;
    size_t bytes = 0;
    bool used = false;
};

void Client::SeatObject::set_selection(uint32_t kind, uint32_t serial, uint32_t source)
{
    SourceObject *from = client.find<SourceObject>(source);
    if (source && !from) {
        client.fail(source, UnknownObject, "no such source");
        return;
    }
    if (!Clipboard::known(kind) || (from && from->used)) {
        client.fail(id, BadValue, "bad kind of selection or a used source");
        return;
    }
    const bool allowed = !client.m_desktop.locked() && ((serial == 0 && client.m_watchesSelection)
        || (client.m_desktop.focusedOwner() == &client && client.remembers(serial)));
    if (from) {
        from->used = true;
    }
    if (!allowed) {
        if (from) {
            client.selectionCancelled(source);
        }
    } else if (from) {
        client.m_clipboard.set(static_cast<Clipboard::Kind>(kind), client, source, from->types);
    } else {
        client.m_clipboard.clear(static_cast<Clipboard::Kind>(kind));
    }
}

template<typename Made, typename... Arguments>
Made *Client::make(uint32_t id, Arguments &&...arguments)
{
    if (id <= connectionId || id > 0x7fffffff || m_objects.contains(id)) {
        fail(id, IdInUse, "the id is taken or not allowed");
        return nullptr;
    }
    auto object = std::make_unique<Made>(*this, id, std::forward<Arguments>(arguments)...);
    Made *made = object.get();
    m_objects.emplace(id, std::move(object));
    ++m_counts[Made::own];
    return made;
}

template<typename Wanted>
Wanted *Client::find(uint32_t id)
{
    const auto at = m_objects.find(id);
    return at != m_objects.end() && at->second->sort == Wanted::own ? static_cast<Wanted *>(at->second.get()) : nullptr;
}

void Client::remove(uint32_t id)
{
    if (find<LayerObject>(id)) {
        m_idle.layerGone(global(id));
    }
    const auto at = m_objects.find(id);
    if (at == m_objects.end()) {
        return;
    }
    const bool layer = at->second->sort == Kind::Layer;
    if (at->second->sort == Kind::Transaction) {
        m_submissions.transactionGone(id);
        m_subjects.erase(id);
    } else if (layer) {
        m_submissions.layerGone(global(id));
    }
    --m_counts[at->second->sort];
    std::unique_ptr<Object> object = std::move(at->second);
    m_objects.erase(at);
    std::erase_if(m_waiting, [id](const Shown &shown) {
        return shown.transaction == id;
    });
    std::erase_if(m_drawn, [id](const Shown &shown) {
        return shown.transaction == id;
    });
    std::erase_if(m_animations, [&](const auto &animation) {
        return animation.second == id || animation.first.first == global(id);
    });
    object.reset();
    kdp::connection_event::deleted(m_channel, connectionId, id);
    if (layer) {
        m_submissions.advance();
    }
}

size_t Client::count(Kind kind) const
{
    const auto at = m_counts.find(kind);
    return at == m_counts.end() ? 0 : at->second;
}

Client::Client(uint32_t number, kdp::UniqueFd socket, uint32_t roles, uint32_t process, Loop &loop, Desktop &desktop, Clipboard &clipboard, Panels &panels, Idle &idle,
               const SeatInfo &seat, const DmaBufFeedback *dmabuf, std::function<bool(kdp::UniqueFd, uint32_t, uint32_t)> adopt)
    : m_number(number)
    , m_channel(std::move(socket))
    , m_roles(roles)
    , m_process(process)
    , m_loop(loop)
    , m_desktop(desktop)
    , m_clipboard(clipboard)
    , m_panels(panels)
    , m_idle(idle)
    , m_adopt(std::move(adopt))
    , m_seatInfo(seat)
    , m_dmabuf(dmabuf)
    , m_submissions(
          loop,
          [](const Submission &submission) {
              for (const Change &change : submission.changes) {
                  if (const auto *set = std::get_if<SetBuffer>(&change); set && set->buffer) {
                      if (const int file = static_cast<const Attached &>(*set->buffer).unfinished(); file >= 0) {
                          return file;
                      }
                  }
              }
              return -1;
          },
          [this](Submission &submission) {
              return apply(submission);
          })
{
}

Client::~Client()
{
    m_dead = true;
    *m_self = nullptr;
    m_desktop.greeterGone(m_number);
    if (m_watched >= 0) {
        m_loop.forget(m_watched);
    }
    m_desktop.ownerGone(*this);
    m_clipboard.forget(*this);
    m_seat = 0;
    std::vector<uint32_t> windows;
    for (const auto &[id, object] : m_objects) {
        if (object->sort == Kind::Window) {
            windows.push_back(id);
        }
    }
    for (const uint32_t id : windows) {
        m_objects.erase(id);
    }
    m_objects.clear();
    m_desktop.forgetGreeter(m_number);
    m_desktop.changed();
}

bool Client::start(std::function<void()> gone)
{
    const int fd = m_channel.fd();
    if (!m_loop.watch(fd, EPOLLIN, [this](uint32_t) {
            ready();
        })) {
        return false;
    }
    m_gone = std::move(gone);
    m_watched = fd;
    return true;
}

void Client::die()
{
    if (m_dead) {
        return;
    }
    m_dead = true;
    m_desktop.greeterGone(m_number);
    for (const auto &[id, object] : m_objects) {
        if (object->sort == Kind::Lock) {
            static_cast<LockObject &>(*object).disconnect();
        }
    }
    if (m_watched >= 0) {
        m_loop.forget(std::exchange(m_watched, -1));
    }
    if (m_gone) {
        m_gone();
    }
}

bool Client::dead() const
{
    return m_dead;
}

uint32_t Client::number() const
{
    return m_number;
}

LayerId Client::global(uint32_t layer) const
{
    return LayerId{m_number} << 32 | layer;
}

uint32_t Client::local(LayerId layer) const
{
    return static_cast<uint32_t>(layer);
}

void Client::ready()
{
    if (m_dead) {
        return;
    }
    const bool open = m_channel.receive();
    while (!m_dead) {
        std::optional<kdp::Reader> message = m_channel.next();
        if (!message) {
            break;
        }
        handle(*message);
    }
    if (!open) {
        die();
    }
    send();
}

void Client::handle(kdp::Reader &message)
{
    const uint32_t id = message.object();
    if (id == connectionId) {
        if (!m_greeted && message.opcode() != kdp::ConnectionRequest::hello) {
            fail(connectionId, WrongOrder, "hello comes first");
        } else if (!kdp::dispatch(static_cast<kdp::ConnectionRequests &>(*this), message)) {
            fail(connectionId, BadMessage, "bad message");
        }
        return;
    }
    const auto at = m_objects.find(id);
    if (at == m_objects.end()) {
        fail(id, UnknownObject, "no such object");
    } else if (!at->second->take(message)) {
        fail(id, BadMessage, "bad message");
    }
}

void Client::send()
{
    if (m_channel.fd() < 0) {
        die();
    }
    if (m_sendPlanned || m_dead) {
        return;
    }
    m_sendPlanned = true;
    m_loop.later([self = m_self] {
        Client *client = *self;
        if (!client) {
            return;
        }
        client->m_sendPlanned = false;
        if (client->m_dead) {
            return;
        }
        if (!client->m_channel.flush()) {
            client->die();
            return;
        }
        const bool full = client->m_channel.pending();
        if (full != client->m_waitsForRoom) {
            client->m_waitsForRoom = full;
            client->m_loop.change(client->m_watched, full ? EPOLLIN | EPOLLOUT : EPOLLIN);
        }
    });
}

void Client::fail(uint32_t object, uint32_t code, std::string_view why)
{
    if (m_dead) {
        return;
    }
    kdp::connection_event::error(m_channel, connectionId, object, code, why);
    m_channel.flush();
    die();
}

void Client::hello(uint32_t, std::string_view name)
{
    if (m_greeted) {
        fail(connectionId, WrongOrder, "hello came twice");
        return;
    }
    if (name.size() > longestText) {
        fail(connectionId, BadValue, "the name is too long");
        return;
    }
    m_greeted = true;
    m_name = name;
    kdp::connection_event::welcome(m_channel, connectionId, kdp::kdp_version, m_roles, 0);
    if (m_dmabuf) {
        auto table = m_dmabuf->openTable();
        if (table) {
            kdp::connection_event::dmabuf(m_channel, connectionId, m_dmabuf->importer.device(), std::move(table),
                                          static_cast<uint32_t>(m_dmabuf->importer.formats().size()));
        } else {
            m_dmabuf = nullptr;
        }
    }
    for (const auto &[number, screen] : m_desktop.screens()) {
        showOutput(screen);
    }
}

void Client::sync(uint32_t serial)
{
    kdp::connection_event::done(m_channel, connectionId, serial);
}

void Client::create_layer(uint32_t id)
{
    if (count(Kind::Layer) >= mostLayers) {
        fail(id, TooMuch, "too many layers");
        return;
    }
    make<LayerObject>(id);
}

void Client::create_transaction(uint32_t id)
{
    if (count(Kind::Transaction) >= mostTransactions) {
        fail(id, TooMuch, "too many transactions");
        return;
    }
    make<TransactionObject>(id);
}

void Client::create_shm_buffer(uint32_t id, kdp::UniqueFd memory, uint32_t offset, uint32_t width, uint32_t height, uint32_t stride, uint32_t format)
{
    std::shared_ptr<SharedImage> image = SharedImage::map(std::move(memory), {offset, width, height, stride, format});
    if (!image) {
        fail(id, BadValue, "bad shared memory or shape");
        return;
    }
    if (m_sharedBuffers + m_dmaImages >= mostBuffers || m_sharedBytes + image->bytes() > mostSharedBytes) {
        fail(id, TooMuch, "too much shared memory");
        return;
    }
    make<BufferObject>(id, std::move(image));
}

void Client::create_dmabuf_buffer(uint32_t id, uint32_t width, uint32_t height, uint32_t format, uint64_t modifier, uint32_t planes)
{
    if (m_sharedBuffers + m_dmaImages >= mostBuffers || planes > 4) {
        fail(id, TooMuch, "too many buffers or dma-buf planes");
        return;
    }
    if (!width || !height || width > 16384 || height > 16384 || !planes ||
        (modifier == DRM_FORMAT_MOD_LINEAR && planes != 1) || !m_dmabuf ||
        !std::ranges::any_of(m_dmabuf->importer.formats(), [&](const DmaFormat &entry) {
            return entry.format == format && entry.modifier == modifier;
        })) {
        fail(id, BadValue, "bad dma-buf size, plane count, format or modifier");
        return;
    }
    auto release = [self = m_self](DmaBufImage *image) {
        delete image;
        if (Client *client = *self) {
            --client->m_dmaImages;
        }
    };
    ++m_dmaImages;
    auto image = std::shared_ptr<DmaBufImage>(new DmaBufImage({width, height, format, modifier, planes}), std::move(release));
    make<BufferObject>(id, std::move(image));
}

void Client::create_window(uint32_t id, uint32_t layer, uint32_t kind)
{
    LayerObject *root = find<LayerObject>(layer);
    if (!root) {
        fail(layer, UnknownObject, "no such layer");
        return;
    }
    if (root->window || root->hasParent || m_desktop.dataDrag().isIcon(global(layer))) {
        fail(layer, BadValue, "the layer is in use");
        return;
    }
    const auto wanted = static_cast<WindowKind>(kind);
    if (wanted == WindowKind::Docked && !allowed(shellRole, id)) {
        return;
    }
    if (wanted != WindowKind::Normal && wanted != WindowKind::Popup && wanted != WindowKind::Docked) {
        fail(id, BadValue, "bad kind of window");
        return;
    }
    if (count(Kind::Window) >= mostWindows) {
        fail(id, TooMuch, "too many windows");
        return;
    }
    if (WindowObject *window = make<WindowObject>(id, layer, wanted)) {
        root->window = id;
        window->window = m_desktop.open(*this, id, global(layer), wanted);
        if (const auto activation = std::exchange(root->activation, std::nullopt)) {
            m_desktop.activate(window->window, *activation);
        }
        if (m_roles & (shellRole | bridgeRole)) {
            kdp::window_event::number(m_channel, id, window->window);
            send();
        }
    }
}

void Client::allow_lock_overlay(uint32_t layer)
{
    if (!allowed(lockOverlayRole, layer)) {
        return;
    }
    if (const auto *root = find<LayerObject>(layer); !root || root->hasParent) {
        fail(layer, BadValue, "invalid lock overlay layer");
    } else if (!m_desktop.allowLockOverlay(global(layer))) {
        fail(layer, WrongOrder, "a mapped surface cannot become a lock overlay");
    }
}

void Client::get_lock(uint32_t id)
{
    if (!allowed(lockRole, id)) {
        return;
    }
    if (auto *lock = make<LockObject>(id); lock && !lock->observe()) {
        fail(id, NotAllowed, "a locker is already connected");
    }
}

void Client::get_input_settings(uint32_t id)
{
    if (!allowed(shellRole, id)) {
        return;
    }
    if (!m_seatInfo.devices || count(Kind::InputSettings)) {
        fail(id, WrongOrder, "input settings unavailable or already open");
        return;
    }
    if (auto *object = make<InputSettingsObject>(id)) {
        m_seatInfo.devices->watch(*object);
    }
}

void Client::get_idle(uint32_t id)
{
    if (count(Kind::Idle) >= 256) {
        fail(id, TooMuch, "too many idle objects");
        return;
    }
    make<IdleObject>(id);
}

void Client::get_drag(uint32_t id)
{
    if (count(Kind::Drag)) {
        fail(id, WrongOrder, "there is one drag endpoint");
        return;
    }
    make<DragObject>(id);
}

void Client::get_seat(uint32_t id)
{
    if (m_seat) {
        fail(id, WrongOrder, "there is one seat");
        return;
    }
    if (!make<SeatObject>(id)) {
        return;
    }
    m_seat = id;
    seatChanged();
    keyboardChanged();
    m_desktop.greet(*this);
}

void Client::create_source(uint32_t id)
{
    if (count(Kind::Source) >= mostSources) {
        fail(id, TooMuch, "too many sources");
        return;
    }
    make<SourceObject>(id);
}

void Client::create_activation(uint32_t id, uint32_t serial, uint32_t origin, std::string_view app)
{
    const LayerObject *layer = origin ? find<LayerObject>(origin) : nullptr;
    if (origin && !layer) {
        return;
    }
    if (count(Kind::Activation) >= 64) {
        fail(id, TooMuch, "too many activation objects");
        return;
    }
    if (!make<ActivationObject>(id)) {
        return;
    }
    const WindowObject *window = layer && layer->window ? find<WindowObject>(layer->window) : nullptr;
    kdp::activation_event::token(m_channel, id, m_desktop.grantActivation(window ? window->window : 0, serial, app, m_roles & (bridgeRole | launchRole | lockOverlayRole)));
    send();
}

void Client::activate_layer(uint32_t id, std::string_view token)
{
    if (LayerObject *layer = find<LayerObject>(id)) {
        const bool authorized = m_desktop.honoursActivation(token);
        if (layer->window) {
            if (const WindowObject *window = find<WindowObject>(layer->window)) {
                m_desktop.activate(window->window, authorized);
            }
        } else {
            layer->activation = authorized;
        }
    }
}

void Client::ring(uint32_t id)
{
    if (!id || find<LayerObject>(id)) {
        m_desktop.ring(*this, id ? std::optional(global(id)) : std::nullopt);
    }
}

void Client::open_connection(kdp::UniqueFd socket, uint32_t roles, uint32_t process)
{
    const uint32_t delegable = m_roles | (m_roles & bridgeRole ? lockOverlayRole | launchRole : 0);
    if (!m_roles || (m_roles & greeterRole) || roles & ~delegable) {
        fail(connectionId, NotAllowed, "this connection cannot give these roles");
        return;
    }
    if (!privateSocket(socket.get())) {
        fail(connectionId, BadValue, "this is not a socket for a connection");
        return;
    }
    m_adopt(std::move(socket), roles, process);
}

void Client::report_input_method(uint32_t state)
{
    if ((m_roles & (shellRole | bridgeRole)) != (shellRole | bridgeRole) || state > 15) {
        fail(connectionId, NotAllowed, "invalid input method status");
        return;
    }
    m_desktop.virtualKeyboardState(*this, state);
}

void Client::touching(bool on)
{
    kdp::connection_event::touching(m_channel, connectionId, on);
    send();
}

void Client::showVirtualKeyboard(bool shown)
{
    kdp::connection_event::virtual_keyboard_visibility(m_channel, connectionId, shown);
    send();
}

void Client::overhear(uint32_t mode, uint32_t buttons)
{
    if (!(m_roles & bridgeRole) || mode > static_cast<uint32_t>(Overhear::Everything) || buttons > 1) {
        fail(connectionId, NotAllowed, "this connection cannot listen in");
        return;
    }
    m_desktop.overhear(*this, static_cast<Overhear>(mode), buttons != 0);
}

void Client::overheardKey(uint32_t serial, Nanoseconds time, uint32_t code, bool pressed)
{
    kdp::connection_event::overheard_key(m_channel, connectionId, serial, static_cast<uint64_t>(time), code, pressed);
    send();
}

void Client::overheardModifiers(uint32_t serial, const Modifiers &modifiers)
{
    kdp::connection_event::overheard_modifiers(m_channel, connectionId, serial, modifiers.depressed, modifiers.latched, modifiers.locked, modifiers.group);
    send();
}

void Client::overheardButton(uint32_t serial, Nanoseconds time, uint32_t button, bool pressed)
{
    kdp::connection_event::overheard_button(m_channel, connectionId, serial, static_cast<uint64_t>(time), button, pressed);
    send();
}

void Client::get_desk(uint32_t id)
{
    if (!allowed(shellRole | bridgeRole, id)) {
        return;
    }
    if (count(Kind::Desk) > 0) {
        fail(id, TooMuch, "one desk is enough");
        return;
    }
    if (DeskObject *desk = make<DeskObject>(id)) {
        m_desktop.watch(*desk);
        desk->virtualKeyboardState(m_desktop.virtualKeyboardState());
    }
}

void Client::get_capture(uint32_t id)
{
    if (!allowed(captureRole, id)) {
        return;
    }
    if (count(Kind::Capture) > 0) {
        fail(id, TooMuch, "one capture is enough");
        return;
    }
    make<CaptureObject>(id);
}

void Client::get_screens(uint32_t id)
{
    if (!allowed(shellRole, id)) {
        return;
    }
    if (count(Kind::Screens) >= 2) {
        fail(id, TooMuch, "too many screen lists");
        return;
    }
    if (ScreensObject *screens = make<ScreensObject>(id)) {
        screens->panelsChanged(m_panels.all());
    }
}

bool Client::allowed(uint32_t role, uint32_t object)
{
    if (m_roles & role) {
        return true;
    }
    fail(object, NotAllowed, "this needs a role that the connection does not have");
    return false;
}

void Client::selectionWanted(uint32_t source, std::string_view type, kdp::UniqueFd to)
{
    m_channel.flush();
    if (!m_channel.pending()) {
        kdp::source_event::send(m_channel, source, type, std::move(to));
        m_channel.flush();
    }
    send();
}

void Client::selectionCancelled(uint32_t source)
{
    kdp::source_event::cancelled(m_channel, source);
    send();
}

void Client::showSelection(Clipboard::Kind kind)
{
    if (m_seat) {
        const Clipboard::Offer offer = m_desktop.locked() ? Clipboard::Offer{} : m_clipboard.offer(kind);
        kdp::seat_event::selection(m_channel, m_seat, kind, offer.number, offer.types);
        send();
    }
}

void Client::remember(uint32_t serial)
{
    m_inputs[m_nextInput++ % m_inputs.size()] = serial;
}

bool Client::remembers(uint32_t serial) const
{
    return serial && std::ranges::find(m_inputs, serial) != m_inputs.end();
}

std::optional<PointerArea> Client::pointerArea(uint32_t object, uint32_t layer, uint32_t number, std::span<const std::byte> rects,
                                                uint32_t hint, Point at)
{
    if (!find<LayerObject>(layer) || !number || hint > 1 || !between(at.x, -farthest, farthest) || !between(at.y, -farthest, farthest)
        || rects.size() % sizeof(Rect) || rects.size() > mostPanes * sizeof(Rect)) {
        fail(object, BadValue, "bad pointer constraint area");
        return std::nullopt;
    }
    PointerArea area{global(layer), number, std::vector<Rect>(rects.size() / sizeof(Rect)), hint ? std::optional(at) : std::nullopt};
    if (!rects.empty()) {
        std::memcpy(area.region.data(), rects.data(), rects.size());
    }
    for (const Rect rect : area.region) {
        if (!between(rect.x, 0, farthest) || !between(rect.y, 0, farthest)
            || !between(rect.width, 0, farthest) || !between(rect.height, 0, farthest)) {
            fail(object, BadValue, "bad pointer constraint rectangle");
            return std::nullopt;
        }
    }
    return area;
}

void Client::commit(uint32_t transaction, std::vector<Change> &changes, uint32_t serial, std::vector<PointerArea> *areas)
{
    Submission submission{transaction, serial, std::exchange(changes, {}), areas ? std::exchange(*areas, {}) : std::vector<PointerArea>{}};
    if (m_waiting.size() + m_submissions.count() >= mostWaiting || m_submissions.weight() + submission.weight() > mostChanges) {
        fail(transaction, TooMuch,
             "too much is waiting for a frame: " + std::to_string(m_waiting.size()) + " commits, " + std::to_string(m_submissions.count()) + " unfinished pictures with "
                 + std::to_string(m_submissions.weight()) + " changes, " + std::to_string(submission.weight()) + " more");
        return;
    }
    for (const Change &change : submission.changes) {
        if (const auto *attachment = std::get_if<SetBuffer>(&change); attachment && attachment->buffer) {
            static_cast<Attached &>(*attachment->buffer).commit(*this);
        }
    }
    m_submissions.add(std::move(submission));
}

void Client::unused(uint32_t transaction, uint32_t number)
{
    if (find<TransactionObject>(transaction)) {
        kdp::transaction_event::unused(m_channel, transaction, number);
        send();
    }
}

bool Client::apply(Submission &submission)
{
    if (m_dead) {
        return false;
    }
    for (const Change &change : submission.changes) {
        if (const auto *set = std::get_if<SetProperty>(&change)) {
            m_animations.erase({set->layer, set->property});
        } else if (const auto *spring = std::get_if<AnimateSpring>(&change)) {
            m_animations.insert_or_assign({spring->layer, spring->property}, submission.transaction);
        } else if (const auto *curve = std::get_if<AnimateCurve>(&change)) {
            m_animations.insert_or_assign({curve->layer, curve->property}, submission.transaction);
        } else if (const auto *content = std::get_if<SetBuffer>(&change)) {
            if (content->buffer) {
                static_cast<Attached &>(*content->buffer).begin();
            } else {
                m_desktop.emptying(content->layer);
            }
        }
    }
    if (!submission.changes.empty()) {
        m_subjects.insert_or_assign(submission.transaction, std::visit([](const auto &change) { return change.layer; }, submission.changes.front()));
    }
    m_desktop.scene().apply(submission.changes, m_desktop.frameTime());
    for (PointerArea &area : submission.areas) {
        m_desktop.updatePointerArea(*this, std::move(area));
    }
    if (submission.transaction && submission.serial) {
        const auto subject = m_subjects.find(submission.transaction);
        m_waiting.push_back({submission.transaction, submission.serial, 0, subject == m_subjects.end() ? 0 : subject->second});
    }
    m_desktop.committed(*this);
    return !m_dead;
}

void Client::keyboardChanged()
{
    if (m_seat) {
        kdp::seat_event::repeat(m_channel, m_seat, m_seatInfo.repeatDelay, m_seatInfo.repeatInterval);
        if (m_seatInfo.keymap >= 0) {
            kdp::seat_event::keymap(m_channel, m_seat, 1, kdp::UniqueFd(fcntl(m_seatInfo.keymap, F_DUPFD_CLOEXEC, 3)), m_seatInfo.keymapSize);
        }
        layoutsChanged();
        send();
    }
}

void Client::layoutsChanged()
{
    if (m_seat && (m_roles & shellRole)) {
        kdp::seat_event::layouts(m_channel, m_seat, m_seatInfo.layoutGroup, m_seatInfo.layoutNames);
        send();
    }
}

void Client::seatChanged()
{
    if (m_seat) {
        kdp::seat_event::capabilities(m_channel, m_seat, m_seatInfo.capabilities);
        send();
    }
}

void Client::showOutput(const Screen &screen)
{
    if (m_greeted) {
        kdp::connection_event::monitor(m_channel, connectionId, screen.name, screen.connector, screen.maker, screen.model, static_cast<uint32_t>(screen.millimetresWide),
                                       static_cast<uint32_t>(screen.millimetresHigh), screen.rank);
        kdp::connection_event::monitor_code(m_channel, connectionId, screen.name, screen.code);
        kdp::connection_event::output_turn(m_channel, connectionId, screen.name, static_cast<uint32_t>(screen.turn));
        const Rect area = screen.exact();
        kdp::connection_event::output(m_channel, connectionId, screen.name, area.x, area.y, area.width, area.height, screen.scale, screen.refresh);
        send();
    }
}

void Client::hideOutput(uint32_t name)
{
    if (m_greeted) {
        kdp::connection_event::output_gone(m_channel, connectionId, name);
        send();
    }
}

bool Client::answers(uint32_t output, const Shown &shown) const
{
    const uint32_t screen = shown.about ? m_desktop.pacing(shown.about) : 0;
    return !screen || screen == output;
}

bool Client::frameAwaited(uint32_t output) const
{
    return std::ranges::any_of(m_waiting, [&](const Shown &shown) { return answers(output, shown); });
}

void Client::frameDrawn(uint32_t output, Nanoseconds time)
{
    const auto rest = std::ranges::stable_partition(m_waiting, [&](const Shown &shown) { return answers(output, shown); });
    if (rest.begin() == m_waiting.begin()) {
        return;
    }
    for (auto shown = m_waiting.begin(); shown != rest.begin(); ++shown) {
        shown->output = output;
        kdp::transaction_event::drawn(m_channel, shown->transaction, shown->serial, static_cast<uint64_t>(time));
        m_drawn.push_back(*shown);
    }
    m_waiting.erase(m_waiting.begin(), rest.begin());
    send();
}

void Client::framePresented(uint32_t output, Nanoseconds time, uint32_t refresh)
{
    const auto rest = std::ranges::stable_partition(m_drawn, [output](const Shown &shown) {
        return shown.output == output;
    });
    if (rest.begin() == m_drawn.begin()) {
        return;
    }
    for (auto shown = m_drawn.begin(); shown != rest.begin(); ++shown) {
        kdp::transaction_event::presented(m_channel, shown->transaction, shown->serial, static_cast<uint64_t>(time), refresh);
    }
    m_drawn.erase(m_drawn.begin(), rest.begin());
    send();
}

void Client::animationFinished(const Finished &finished)
{
    const auto at = m_animations.find({finished.layer, finished.property});
    if (at != m_animations.end()) {
        if (at->second) {
            kdp::transaction_event::finished(m_channel, at->second, local(finished.layer), static_cast<uint32_t>(finished.property), finished.value);
            send();
        }
        m_animations.erase(at);
    }
}

void Client::configure(uint32_t window, uint32_t serial, Size size, uint32_t states, float scale)
{
    kdp::window_event::configure(m_channel, window, serial, size.width, size.height, states, scale);
    send();
}

void Client::close(uint32_t window)
{
    kdp::window_event::close(m_channel, window);
    send();
}

void Client::kill(uint32_t window)
{
    kdp::window_event::kill(m_channel, window);
    send();
}

void Client::bounds(uint32_t window, Size room)
{
    kdp::window_event::bounds(m_channel, window, room.width, room.height);
    send();
}

uint32_t Client::process() const
{
    return m_process;
}

void Client::contentPlace(uint32_t window, Point at)
{
    if (m_roles & (shellRole | bridgeRole)) {
        kdp::window_event::place(m_channel, window, at.x, at.y);
        send();
    }
}

void Client::borders(uint32_t window, const Borders &borders)
{
    if (m_roles & bridgeRole) {
        kdp::window_event::borders(m_channel, window, borders.left, borders.top, borders.right, borders.bottom);
        send();
    }
}

void Client::screens(uint32_t window, const WindowScreens &screens)
{
    kdp::window_event::screens(m_channel, window, screens.home, screens.main, std::as_bytes(std::span(screens.all)));
    send();
}

void Client::placed(uint32_t window, Point at)
{
    kdp::window_event::placed(m_channel, window, at.x, at.y);
    send();
}

void Client::pointerEnter(uint32_t serial, LayerId layer, Point at)
{
    if (m_seat) {
        kdp::seat_event::pointer_enter(m_channel, m_seat, serial, local(layer), at.x, at.y);
        send();
    }
}

void Client::pointerLeave(uint32_t serial, LayerId layer)
{
    if (m_seat) {
        kdp::seat_event::pointer_leave(m_channel, m_seat, serial, local(layer));
        send();
    }
}

void Client::pointerGesture(uint32_t serial, LayerId layer, const Gesture &event)
{
    if (m_seat) {
        kdp::seat_event::pointer_gesture(m_channel, m_seat, serial, static_cast<uint64_t>(event.time), local(layer),
                                         static_cast<uint32_t>(event.kind), static_cast<uint32_t>(event.phase),
                                         event.fingers, event.delta.x, event.delta.y, event.scale, event.angle);
        send();
    }
}

void Client::tabletDevice(const TabletDevice &device)
{
    if (m_seat) {
        kdp::seat_event::tablet_device(m_channel, m_seat, device.id, device.group, device.kind, device.vendor, device.product,
                                       device.buttons, device.name, device.path, std::as_bytes(std::span(device.padGroups)));
        send();
    }
}

void Client::tabletRemoved(uint32_t device)
{
    if (m_seat) {
        kdp::seat_event::tablet_removed(m_channel, m_seat, device);
        send();
    }
}

void Client::tabletTool(const TabletTool &tool)
{
    if (m_seat) {
        kdp::seat_event::tablet_tool(m_channel, m_seat, tool.id, tool.device, tool.type, tool.serial, tool.hardware, tool.capabilities);
        send();
    }
}

void Client::tabletInput(uint32_t serial, LayerId layer, const TabletEvent &event)
{
    if (m_seat) {
        kdp::seat_event::tablet_input(m_channel, m_seat, serial, static_cast<uint64_t>(event.time), local(layer), event.device,
                                      event.tool, static_cast<uint32_t>(event.phase), event.point.x, event.point.y, event.pressure,
                                      event.tiltX, event.tiltY, event.code, event.pressed, event.group, event.mode, event.value);
        send();
    }
}

void Client::relativePointer(Nanoseconds time, Point delta, Point raw)
{
    if (m_seat) {
        kdp::seat_event::relative_motion(m_channel, m_seat, static_cast<uint64_t>(std::max<Nanoseconds>(0, time) / 1000),
                                         delta.x, delta.y, raw.x, raw.y);
        send();
    }
}

void Client::pointerConstraint(uint32_t number, bool active)
{
    if (m_seat) {
        kdp::seat_event::pointer_constraint(m_channel, m_seat, number, active);
        send();
    }
}

void Client::pointerMotion(Nanoseconds time, Point at)
{
    if (m_seat) {
        kdp::seat_event::pointer_motion(m_channel, m_seat, static_cast<uint64_t>(time), at.x, at.y);
        send();
    }
}

void Client::pointerButton(uint32_t serial, Nanoseconds time, uint32_t button, bool pressed)
{
    remember(serial);
    if (m_seat) {
        kdp::seat_event::pointer_button(m_channel, m_seat, serial, static_cast<uint64_t>(time), button, pressed);
        send();
    }
}

void Client::pointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps, uint32_t source)
{
    if (m_seat) {
        kdp::seat_event::pointer_axis(m_channel, m_seat, static_cast<uint64_t>(time), horizontal, value, steps, source);
        send();
    }
}

void Client::invertedPointerAxis(Nanoseconds time, bool horizontal, float value, int32_t steps, uint32_t source)
{
    if (m_seat) {
        kdp::seat_event::pointer_axis_inverted(m_channel, m_seat, static_cast<uint64_t>(time), horizontal, value, steps, source);
        send();
    }
}

void Client::keyboardEnter(uint32_t serial, uint32_t window, const std::vector<uint32_t> &keys)
{
    remember(serial);
    for (const Clipboard::Kind kind : Clipboard::kinds) {
        showSelection(kind);
    }
    if (m_seat) {
        kdp::seat_event::keyboard_protected(m_channel, m_seat, m_desktop.locked());
        kdp::seat_event::keyboard_enter(m_channel, m_seat, serial, window, std::as_bytes(std::span(keys)));
        send();
    }
}

void Client::keyboardLeave(uint32_t serial, uint32_t window)
{
    if (m_seat) {
        kdp::seat_event::keyboard_leave(m_channel, m_seat, serial, window);
        send();
    }
}

void Client::key(uint32_t serial, Nanoseconds time, uint32_t code, bool pressed)
{
    remember(serial);
    if (m_seat) {
        kdp::seat_event::key(m_channel, m_seat, serial, static_cast<uint64_t>(time), code, pressed);
        send();
    }
}

void Client::modifiers(uint32_t serial, const Modifiers &modifiers)
{
    if (m_seat) {
        kdp::seat_event::modifiers(m_channel, m_seat, serial, modifiers.depressed, modifiers.latched, modifiers.locked, modifiers.group);
        send();
    }
}

void Client::touchDown(uint32_t serial, Nanoseconds time, LayerId layer, int32_t finger, Point at)
{
    remember(serial);
    if (m_seat) {
        kdp::seat_event::touch_down(m_channel, m_seat, serial, static_cast<uint64_t>(time), local(layer), finger, at.x, at.y);
        send();
    }
}

void Client::touchMotion(Nanoseconds time, int32_t finger, Point at)
{
    if (m_seat) {
        kdp::seat_event::touch_motion(m_channel, m_seat, static_cast<uint64_t>(time), finger, at.x, at.y);
        send();
    }
}

void Client::touchUp(uint32_t serial, Nanoseconds time, int32_t finger)
{
    if (m_seat) {
        kdp::seat_event::touch_up(m_channel, m_seat, serial, static_cast<uint64_t>(time), finger);
        send();
    }
}

void Client::touchCancel()
{
    if (m_seat) {
        kdp::seat_event::touch_cancel(m_channel, m_seat);
        send();
    }
}
}
