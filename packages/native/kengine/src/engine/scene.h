// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "buffer.h"
#include "geometry.h"
#include "motion.h"
#include "optics.h"
#include "pose.h"
#include "region.h"
#include "wave.h"

#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <unordered_map>
#include <variant>
#include <vector>

namespace kengine
{
enum class Property : uint32_t {
    X = 1,
    Y,
    Scale,
    Alpha,
    Blur,
    Corner,
    Width,
    Height,
    Dim,
    Zoom,
    Lit,
};
inline constexpr size_t clientPropertyCount = 10;
inline constexpr size_t propertyCount = 11;

std::optional<Property> propertyFrom(uint32_t number);
bool acceptable(Property property, float value);

using LayerId = uint64_t;

struct Look {
    float corner = 0;
    float line = 0;
    Color lineColor{0, 0, 0, 0};
    float reach = 0;
    Color shade{0, 0, 0, 0};

    bool operator==(const Look &) const = default;
};

struct Looks {
    Look resting;
    Look lit;

    bool operator==(const Looks &) const = default;
};

struct SetParent {
    LayerId layer;
    std::optional<LayerId> parent;
};
struct SetOrder {
    LayerId layer;
    int32_t order;
};
struct SetBuffer {
    LayerId layer;
    std::shared_ptr<Buffer> buffer;
    float scale;
    std::optional<Region> changed{};
};
struct SetCrop {
    LayerId layer;
    std::optional<Rect> crop;
};
struct SetColor {
    LayerId layer;
    Color color;
};
struct SetCorners {
    LayerId layer;
    Corners corners;
};
struct SetClip {
    LayerId layer;
    bool clip;
};
struct SetInput {
    LayerId layer;
    std::optional<Rect> area;
};
struct SetLooks {
    LayerId layer;
    std::optional<Looks> looks;
    Size whole{};
};
struct SetHold {
    LayerId layer;
    uint32_t edges;
};
struct SetPanes {
    LayerId layer;
    std::vector<Rect> panes;
};
struct SetOpaque {
    LayerId layer;
    std::vector<Box> parts;
};
struct SetProperty {
    LayerId layer;
    Property property;
    float value;
};
struct AnimateSpring {
    LayerId layer;
    Property property;
    float target;
    Spring spring;
    std::optional<float> velocity;
    Nanoseconds delay;
};
struct AnimateCurve {
    LayerId layer;
    Property property;
    float target;
    Curve curve;
    Nanoseconds delay;
};
struct Veil {
    std::shared_ptr<Buffer> picture;
    Rect place;
    Size whole;
    Size body;
    Nanoseconds from = 0;
    Nanoseconds lasting = 0;

    float gone(Nanoseconds now) const;
};
using Change = std::variant<SetParent, SetOrder, SetBuffer, SetCrop, SetColor, SetCorners, SetClip, SetInput, SetLooks, SetHold, SetPanes, SetOpaque, SetProperty, AnimateSpring, AnimateCurve>;

struct Showing {
    Point by;
    Rect within;

    bool operator==(const Showing &) const = default;
};

struct Clip {
    Rect rect;
    Corners corners;
    int outer = -1;

    bool operator==(const Clip &) const = default;
};

struct Body {
    Rect rect;
    Look look;
    Rect core = rect;

    bool operator==(const Body &) const = default;
};

enum class Paint {
    Whole,
    Lowest,
    Cut,
    Around,
};

struct Item {
    LayerId layer = 0;
    Rect rect;
    Corners corners{};
    Color color;
    std::shared_ptr<Buffer> buffer;
    float alpha = 1;
    float blur = 0;
    float zoom = 1;
    float dim = 0;
    int clip = -1;
    Rect part{0, 0, 1, 1};
    int body = -1;
    Paint paint = Paint::Whole;
    std::vector<Rect> panes;
    float light = 1;
    int group = -1;
    bool negative = false;
    bool inward = false;
    std::vector<Box> opaque{};
    Color flood{0, 0, 0, 0};

    bool operator==(const Item &) const = default;
};

struct Group {
    size_t first = 0;
    size_t items = 0;
    Rect bounds;
    Rect frame;
    Point origin;
    float unit = 1;
    float light = 1;
    float alpha = 1;
    int clip = -1;
    Pose pose;
};

struct Finished {
    LayerId layer;
    Property property;
    float value;
};

struct Frame {
    std::vector<Item> items;
    std::vector<Clip> clips;
    std::vector<Body> bodies;
    std::vector<Group> groups;
    std::vector<Finished> finished;
    std::vector<std::pair<LayerId, size_t>> tops;
    std::optional<Wave> wave;
    size_t cursorAt = std::numeric_limits<size_t>::max();
    Tone tone;
    Lens lens;
    Region beyond;
    Size room;
    float scale = 1;
    bool moving = false;

    Rect seen(const Item &item, float width, float height) const;
    Frame part(size_t first, size_t count, Point by) const;
};

struct View {
    Rect area;
    float scale = 1;
    bool negative = false;
};

enum class Sight {
    Hidden,
    Shown,
    Open,
};
using Guard = std::function<Sight(LayerId)>;

class Scene
{
public:
    Scene();
    ~Scene();

    bool create(LayerId id);
    void destroy(LayerId id);
    bool exists(LayerId id) const;
    void showAtTop(LayerId id);
    void apply(const std::vector<Change> &changes, Nanoseconds now);
    LayerId copy(LayerId id);
    void destroyCopy(LayerId id);
    void setPose(LayerId id, std::shared_ptr<const Pose> pose);
    void setLight(LayerId id, float light);
    void setNegative(LayerId id, bool on);
    void setFlood(LayerId id, const Color &color);
    bool within(LayerId id, LayerId whole) const;
    void setLoose(LayerId id, bool on);
    void setTrimmed(LayerId id, bool on);
    void setShowings(LayerId id, std::optional<std::vector<Showing>> showings);
    void setVeil(LayerId id, Veil veil);
    void fitVeil(LayerId id, Size body);
    void setBlurs(bool on);
    Frame frame(const View &view, Nanoseconds now, const Guard &guard = {});
    Frame picture(const std::vector<LayerId> &layers, const View &view, Nanoseconds now, bool bare = false) const;
    Frame look(LayerId id, const View &view, Nanoseconds now, Point &corner) const;
    std::optional<Rect> bounds(LayerId id, Nanoseconds now) const;
    Rect reach(LayerId id, Nanoseconds now) const;
    std::optional<Point> inside(LayerId id, Point point, Nanoseconds now) const;
    std::optional<Size> size(LayerId id, Nanoseconds now) const;
    LayerId hit(LayerId below, Point point, Nanoseconds now) const;
    std::vector<LayerId> path(LayerId id) const;

private:
    struct Layer;
    struct Place;

    Layer *find(LayerId id) const;
    void attach(Layer &layer, Layer *parent);
    void detach(Layer &layer);
    static void sort(Layer &parent);
    static Rect reach(const Layer &layer, const Place &place, Nanoseconds now);
    static void collect(const Layer &layer, const Place &place, Nanoseconds now, Frame &frame);
    static void collectShowings(const Layer &layer, const Place &place, Nanoseconds now, Frame &frame);
    static void collectPosed(const Layer &layer, const Place &place, Nanoseconds now, Frame &frame);
    static Rect collectPlain(const Layer &layer, const Place &place, Nanoseconds now, Frame &frame);
    static Corners put(const Layer &layer, const Place &place, const Place &inside, const Rect &rect, bool drawn, Nanoseconds now, Frame &frame);
    static void cover(const Layer &layer, const Place &place, const Place &inside, const Rect &rect, size_t first, Nanoseconds now, Frame &frame);
    Layer *copyOf(const Layer &layer);
    static void finish(const Layer &layer, const Place &inside, size_t first, Frame &frame);
    static void trim(const Layer &layer, const Place &place, Nanoseconds now, size_t item, size_t clip, Frame &frame);
    static Rect onScreen(const Rect &area, const Place &place);
    static std::vector<Rect> panesOf(const Layer &layer, const Place &inside);
    static Place placeOf(const View &view);
    std::optional<Point> inside(LayerId id, Point point, Size &around, Nanoseconds now) const;
    static LayerId hit(const Layer &layer, Point point, Size around, Nanoseconds now);

    std::unordered_map<LayerId, std::unique_ptr<Layer>> m_layers;
    std::unique_ptr<Layer> m_top;
    LayerId m_lastCopy = LayerId{1} << 63;
    bool m_blurs = true;
};
}
