// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "scene.h"

#include <algorithm>
#include <cmath>
#include <span>

namespace kengine
{
namespace
{
constexpr std::array<double, propertyCount> restingValues = {0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0};
constexpr std::array<double, propertyCount> thresholds = {0.1, 0.1, 0.0005, 0.002, 0.1, 0.1, 0.1, 0.1, 0.002, 0.0005, 0.002};
constexpr float largest = 1 << 20;
constexpr size_t mostCompared = 32;
constexpr float aligning = 0.01f;
constexpr float widestGroup = 8192;

size_t slot(Property property)
{
    return static_cast<size_t>(property) - 1;
}

template<typename... Kinds>
struct Overloaded : Kinds... {
    using Kinds::operator()...;
};

float onGrid(float start, float distance)
{
    return std::round(start) + std::round(distance);
}

float pixels(float start, float length, float whole)
{
    return nearest(start + std::max(whole, length)) - nearest(start);
}

float bodyLength(float length, float whole, float drawn, float counted)
{
    return whole > 0 ? length * counted / std::max(whole, length) : drawn;
}

float bodyStart(float start, float lead, float whole, float counted)
{
    return lead > 0 ? nearest(start - lead) - nearest(start) + lead * counted / whole : 0;
}

std::pair<float, float> beyond(float at, float length, float outerAt, float outer, float whole, float scale)
{
    if (at - outerAt <= aligning && outerAt + outer - at - length <= aligning) {
        return {0, whole};
    }
    const float lead = nearest((at - outerAt) * scale);
    return {lead, std::max(whole, std::max(outer * scale, lead + length * scale))};
}

double exactly(float scale)
{
    return std::round(double{scale} * 1e5) / 1e5;
}

Rect snapped(const Rect &rect)
{
    const float left = std::round(rect.x);
    const float top = std::round(rect.y);
    return {left, top, std::round(rect.right()) - left, std::round(rect.bottom()) - top};
}

bool paints(const Item &item)
{
    return item.buffer || item.color.alpha > 0;
}

Look blended(const Looks &looks, float lit, float scale)
{
    const auto mix = [lit](float from, float to) {
        return from + (to - from) * lit;
    };
    const auto tint = [&](const Color &from, const Color &to) {
        return Color{mix(from.red, to.red), mix(from.green, to.green), mix(from.blue, to.blue), mix(from.alpha, to.alpha)};
    };
    const Look &from = looks.resting;
    const Look &to = looks.lit;
    return {mix(from.corner, to.corner) * scale, mix(from.line, to.line) * scale, tint(from.lineColor, to.lineColor), mix(from.reach, to.reach) * scale,
            tint(from.shade, to.shade)};
}

bool overlaps(const Rect &a, const Rect &b)
{
    return !a.intersected(b).empty();
}
}

std::optional<Property> propertyFrom(uint32_t number)
{
    if (number < 1 || number > clientPropertyCount) {
        return std::nullopt;
    }
    return static_cast<Property>(number);
}

bool acceptable(Property property, float value)
{
    if (!std::isfinite(value) || std::abs(value) > largest) {
        return false;
    }
    switch (property) {
    case Property::X:
    case Property::Y:
        return true;
    case Property::Alpha:
    case Property::Dim:
    case Property::Lit:
        return value >= 0 && value <= 1;
    case Property::Scale:
        return value >= 0 && value <= 64;
    case Property::Blur:
        return value >= 0 && value <= 256;
    case Property::Zoom:
        return value >= 0.5f && value <= 1;
    case Property::Corner:
    case Property::Width:
    case Property::Height:
        return value >= 0;
    }
    return false;
}

struct Scene::Layer {
    explicit Layer(LayerId number)
        : id(number)
    {
        for (size_t i = 0; i < propertyCount; ++i) {
            properties[i].jump(restingValues[i]);
        }
    }

    Motion &motion(Property property)
    {
        return properties[slot(property)];
    }

    float value(Property property, Nanoseconds now) const
    {
        const double at = properties[slot(property)].at(now).value;
        switch (property) {
        case Property::Alpha:
        case Property::Dim:
        case Property::Lit:
            return static_cast<float>(std::clamp(at, 0.0, 1.0));
        case Property::Zoom:
            return static_cast<float>(std::clamp(at, 0.5, 1.0));
        case Property::X:
        case Property::Y:
            return static_cast<float>(at);
        default:
            return static_cast<float>(std::max(at, 0.0));
        }
    }

    Size size(Nanoseconds now) const
    {
        Size result{value(Property::Width, now), value(Property::Height, now)};
        if (buffer && result.width <= 0 && result.height <= 0 && bufferScale > 0) {
            const Rect shown = part();
            result = {static_cast<float>(buffer->width()) * shown.width / bufferScale, static_cast<float>(buffer->height()) * shown.height / bufferScale};
        }
        return result;
    }

    Rect part() const
    {
        if (!buffer || !crop || buffer->width() == 0 || buffer->height() == 0) {
            return {0, 0, 1, 1};
        }
        const Size sheet{static_cast<float>(buffer->width()), static_cast<float>(buffer->height())};
        const Rect shown = crop->intersected({0, 0, sheet.width, sheet.height});
        return {shown.x / sheet.width, shown.y / sheet.height, shown.width / sheet.width, shown.height / sheet.height};
    }

    bool moving(Property property) const
    {
        return properties[slot(property)].moving();
    }

    Rect box(Nanoseconds now, Size around) const
    {
        const Size own = size(now);
        Rect result{value(Property::X, now), value(Property::Y, now), own.width, own.height};
        if (hold & RightEdge) {
            if (hold & LeftEdge) {
                result.width = std::max(0.0f, around.width - result.x - value(Property::Width, now));
            } else {
                result.x = around.width - result.x - own.width;
            }
        }
        if (hold & BottomEdge) {
            if (hold & TopEdge) {
                result.height = std::max(0.0f, around.height - result.y - value(Property::Height, now));
            } else {
                result.y = around.height - result.y - own.height;
            }
        }
        return result;
    }

    std::optional<Point> enter(Point point, const Rect &box, Nanoseconds now) const
    {
        const float own = value(Property::Scale, now);
        if (own <= 0) {
            return std::nullopt;
        }
        return Point{(point.x - box.x - box.width * (1 - own) / 2) / own, (point.y - box.y - box.height * (1 - own) / 2) / own};
    }

    bool takes(Point point, bool covered) const
    {
        return input ? input->contains(point) : covered && (buffer || color.alpha > 0);
    }

    bool covers(Point point, Size around, Nanoseconds now) const
    {
        if (!Rect{0, 0, around.width, around.height}.contains(point)) {
            return false;
        }
        const bool left = point.x < around.width / 2;
        const bool above = point.y < around.height / 2;
        const float single = value(Property::Corner, now);
        const float wanted = single > 0 ? single : corners[above ? (left ? 0 : 1) : (left ? 3 : 2)];
        const float radius = std::min(wanted, std::min(around.width, around.height) / 2);
        const float across = radius - (left ? point.x : around.width - point.x);
        const float along = radius - (above ? point.y : around.height - point.y);
        return across <= 0 || along <= 0 || across * across + along * along <= radius * radius;
    }

    LayerId id;
    Layer *parent = nullptr;
    std::vector<Layer *> children;
    int32_t order = 0;
    uint32_t hold = 0;
    std::vector<Rect> panes;
    std::vector<Box> opaque;
    bool clip = false;
    Corners corners{};
    Color color;
    std::shared_ptr<Buffer> buffer;
    float bufferScale = 1;
    std::optional<Rect> input;
    std::optional<Rect> crop;
    std::optional<Looks> looks;
    Size whole;
    std::shared_ptr<const Pose> pose;
    float light = 1;
    bool negative = false;
    Color flood{0, 0, 0, 0};
    bool loose = false;
    bool trimmed = false;
    std::optional<std::vector<Showing>> showings;
    std::optional<Veil> veil;
    LayerId veilId = 0;
    uint64_t drawn = 0;
    mutable uint64_t settledAt = 0;
    mutable float settledFor = 0;
    mutable Size settledSize;
    mutable Point settled;
    std::array<Motion, propertyCount> properties;
};

struct Scene::Place {
    float x = 0;
    float y = 0;
    float right = 0;
    float bottom = 0;
    Size size;
    float scale = 1;
    float alpha = 1;
    float light = 1;
    int clip = -1;
    int body = -1;
    int group = -1;
    Point ground;
    Point origin;
    bool still = true;
    bool bare = false;
    bool negative = false;
    Color flood{0, 0, 0, 0};
    bool blurs = true;
    bool trims = false;
    bool veils = true;
    const Guard *guard = nullptr;
};

float Veil::gone(Nanoseconds now) const
{
    if (now <= from) {
        return 0;
    }
    if (now - from >= lasting) {
        return 1;
    }
    const double share = static_cast<double>(now - from) / static_cast<double>(lasting);
    return static_cast<float>(share < 0.5 ? 4 * std::pow(share, 3) : 1 - 4 * std::pow(1 - share, 3));
}

Scene::Scene()
    : m_top(std::make_unique<Layer>(0))
{
}

Scene::~Scene() = default;

bool Scene::create(LayerId id)
{
    if (id == 0) {
        return false;
    }
    const auto [at, added] = m_layers.try_emplace(id);
    if (added) {
        at->second = std::make_unique<Layer>(id);
    }
    return added;
}

void Scene::destroy(LayerId id)
{
    Layer *layer = find(id);
    if (!layer) {
        return;
    }
    detach(*layer);
    for (Layer *child : layer->children) {
        child->parent = nullptr;
    }
    m_layers.erase(id);
}

LayerId Scene::copy(LayerId id)
{
    const Layer *layer = find(id);
    return layer ? copyOf(*layer)->id : 0;
}

Scene::Layer *Scene::copyOf(const Layer &layer)
{
    auto made = std::make_unique<Layer>(layer);
    Layer *copy = made.get();
    copy->id = ++m_lastCopy;
    copy->parent = nullptr;
    copy->children.clear();
    copy->input = Rect{};
    copy->showings.reset();
    copy->veilId = copy->veil ? ++m_lastCopy : 0;
    m_layers.emplace(copy->id, std::move(made));
    for (const Layer *child : layer.children) {
        Layer *below = copyOf(*child);
        below->parent = copy;
        copy->children.push_back(below);
    }
    return copy;
}

void Scene::destroyCopy(LayerId id)
{
    const Layer *layer = find(id);
    if (!layer) {
        return;
    }
    for (const std::vector<Layer *> children = layer->children; const Layer *child : children) {
        destroyCopy(child->id);
    }
    destroy(id);
}

void Scene::setPose(LayerId id, std::shared_ptr<const Pose> pose)
{
    if (Layer *layer = find(id)) {
        layer->pose = std::move(pose);
    }
}

void Scene::setLight(LayerId id, float light)
{
    if (Layer *layer = find(id)) {
        layer->light = light;
    }
}

void Scene::setNegative(LayerId id, bool on)
{
    if (Layer *layer = find(id)) {
        layer->negative = on;
    }
}

void Scene::setFlood(LayerId id, const Color &color)
{
    if (Layer *layer = find(id)) {
        layer->flood = color;
    }
}

bool Scene::within(LayerId id, LayerId whole) const
{
    const Layer *layer = find(id);
    while (layer && layer->id != whole) {
        layer = layer->parent;
    }
    return layer;
}

void Scene::setLoose(LayerId id, bool on)
{
    if (Layer *layer = find(id)) {
        layer->loose = on;
    }
}

void Scene::setTrimmed(LayerId id, bool on)
{
    if (Layer *layer = find(id)) {
        layer->trimmed = on;
    }
}

void Scene::setShowings(LayerId id, std::optional<std::vector<Showing>> showings)
{
    if (Layer *layer = find(id)) {
        layer->showings = std::move(showings);
    }
}

void Scene::setVeil(LayerId id, Veil veil)
{
    if (Layer *layer = find(id)) {
        layer->veil = std::move(veil);
        layer->veilId = ++m_lastCopy;
    }
}

void Scene::fitVeil(LayerId id, Size body)
{
    if (Layer *layer = find(id); layer && layer->veil) {
        layer->veil->body = body;
    }
}

void Scene::setBlurs(bool on)
{
    m_blurs = on;
}

bool Scene::exists(LayerId id) const
{
    return find(id) != nullptr;
}

void Scene::showAtTop(LayerId id)
{
    if (Layer *layer = find(id)) {
        attach(*layer, m_top.get());
    }
}

Scene::Layer *Scene::find(LayerId id) const
{
    const auto at = m_layers.find(id);
    return at == m_layers.end() ? nullptr : at->second.get();
}

void Scene::detach(Layer &layer)
{
    if (layer.parent) {
        std::erase(layer.parent->children, &layer);
        layer.parent = nullptr;
    }
}

void Scene::attach(Layer &layer, Layer *parent)
{
    for (const Layer *above = parent; above; above = above->parent) {
        if (above == &layer) {
            return;
        }
    }
    detach(layer);
    if (parent) {
        layer.parent = parent;
        parent->children.push_back(&layer);
        sort(*parent);
    }
}

void Scene::sort(Layer &parent)
{
    std::ranges::stable_sort(parent.children, {}, &Layer::order);
}

void Scene::apply(const std::vector<Change> &changes, Nanoseconds now)
{
    for (const Change &change : changes) {
        std::visit(Overloaded{
                       [&](const SetParent &set) {
                           Layer *layer = find(set.layer);
                           Layer *parent = set.parent ? find(*set.parent) : nullptr;
                           if (layer && (parent || !set.parent)) {
                               attach(*layer, parent);
                           }
                       },
                       [&](const SetOrder &set) {
                           if (Layer *layer = find(set.layer)) {
                               layer->order = set.order;
                               if (layer->parent) {
                                   sort(*layer->parent);
                               }
                           }
                       },
                       [&](const SetBuffer &set) {
                           if (Layer *layer = find(set.layer)) {
                               if (set.buffer && set.changed) {
                                   set.buffer->follow(layer->buffer, *set.changed);
                               }
                               layer->buffer = set.buffer;
                               layer->bufferScale = set.scale;
                               for (Layer *above = layer; above; above = above->parent) {
                                   ++above->drawn;
                               }
                           }
                       },
                       [&](const SetCrop &set) {
                           if (Layer *layer = find(set.layer)) {
                               layer->crop = set.crop;
                           }
                       },
                       [&](const SetColor &set) {
                           if (Layer *layer = find(set.layer)) {
                               layer->color = set.color;
                           }
                       },
                       [&](const SetCorners &set) {
                           if (Layer *layer = find(set.layer)) {
                               layer->corners = set.corners;
                           }
                       },
                       [&](const SetClip &set) {
                           if (Layer *layer = find(set.layer)) {
                               layer->clip = set.clip;
                           }
                       },
                       [&](const SetInput &set) {
                           if (Layer *layer = find(set.layer)) {
                               layer->input = set.area;
                           }
                       },
                       [&](const SetLooks &set) {
                           if (Layer *layer = find(set.layer)) {
                               layer->looks = set.looks;
                               layer->whole = set.whole;
                           }
                       },
                       [&](const SetHold &set) {
                           if (Layer *layer = find(set.layer)) {
                               layer->hold = set.edges;
                           }
                       },
                       [&](const SetPanes &set) {
                           if (Layer *layer = find(set.layer)) {
                               layer->panes = set.panes;
                           }
                       },
                       [&](const SetOpaque &set) {
                           if (Layer *layer = find(set.layer)) {
                               layer->opaque = set.parts;
                           }
                       },
                       [&](const SetProperty &set) {
                           if (Layer *layer = find(set.layer)) {
                               layer->motion(set.property).jump(set.value);
                           }
                       },
                       [&](const AnimateSpring &set) {
                           if (Layer *layer = find(set.layer)) {
                               layer->motion(set.property).spring(set.spring, set.target, set.velocity, now, set.delay);
                           }
                       },
                       [&](const AnimateCurve &set) {
                           if (Layer *layer = find(set.layer)) {
                               layer->motion(set.property).curve(set.curve, set.target, now, set.delay);
                           }
                       },
                   },
                   change);
    }
}

Rect Frame::seen(const Item &item, float width, float height) const
{
    Rect bounds = Rect{std::floor(item.rect.x) - 1, std::floor(item.rect.y) - 1, std::ceil(item.rect.width) + 3, std::ceil(item.rect.height) + 3}.intersected({0, 0, width, height});
    for (int at = item.clip; at >= 0; at = clips[at].outer) {
        const Rect &rect = clips[at].rect;
        bounds = bounds.intersected({std::floor(rect.x), std::floor(rect.y), std::ceil(rect.width) + 1, std::ceil(rect.height) + 1});
    }
    return bounds;
}

Frame Frame::part(size_t first, size_t count, Point by) const
{
    const auto move = [by](Rect &rect) {
        rect.x += by.x;
        rect.y += by.y;
    };
    Frame part;
    part.scale = scale;
    part.clips = clips;
    part.bodies = bodies;
    for (Clip &clip : part.clips) {
        move(clip.rect);
    }
    for (Body &body : part.bodies) {
        move(body.rect);
        move(body.core);
    }
    const auto from = items.begin() + static_cast<ptrdiff_t>(first);
    part.items.assign(from, from + static_cast<ptrdiff_t>(count));
    for (Item &item : part.items) {
        move(item.rect);
        for (Rect &pane : item.panes) {
            move(pane);
        }
    }
    return part;
}

Frame Scene::frame(const View &view, Nanoseconds now, const Guard &guard)
{
    Frame frame;
    frame.scale = view.scale;
    frame.room = {view.area.width * view.scale, view.area.height * view.scale};
    for (const auto &[id, layer] : m_layers) {
        if (layer->veil && now - layer->veil->from >= layer->veil->lasting) {
            layer->veil.reset();
        }
        frame.moving = frame.moving || layer->veil;
        for (size_t i = 0; i < propertyCount; ++i) {
            Motion &motion = layer->properties[i];
            if (!motion.moving()) {
                continue;
            }
            if (motion.settled(now, thresholds[i])) {
                motion.finish();
                frame.finished.push_back({id, static_cast<Property>(i + 1), static_cast<float>(motion.target())});
            } else {
                frame.moving = true;
            }
        }
    }
    std::ranges::sort(frame.finished, [](const Finished &a, const Finished &b) {
        return a.layer != b.layer ? a.layer < b.layer : a.property < b.property;
    });

    Place place = placeOf(view);
    place.guard = guard ? &guard : nullptr;
    place.blurs = m_blurs;
    place.trims = true;
    for (const Layer *child : m_top->children) {
        frame.tops.emplace_back(child->id, frame.items.size());
        collect(*child, place, now, frame);
    }
    return frame;
}

Frame Scene::picture(const std::vector<LayerId> &layers, const View &view, Nanoseconds now, bool bare) const
{
    Frame frame;
    frame.scale = view.scale;
    frame.room = {view.area.width * view.scale, view.area.height * view.scale};
    Place place = placeOf(view);
    place.bare = bare;
    place.blurs = m_blurs && !bare;
    place.veils = false;
    for (const LayerId id : layers) {
        if (const Layer *layer = find(id)) {
            frame.tops.emplace_back(id, frame.items.size());
            place.trims = !layer->trimmed;
            collectPlain(*layer, place, now, frame);
        }
    }
    return frame;
}

Frame Scene::look(LayerId id, const View &view, Nanoseconds now, Point &corner) const
{
    Frame frame;
    frame.scale = view.scale;
    frame.room = {view.area.width * view.scale, view.area.height * view.scale};
    const Layer *layer = find(id);
    const float alpha = layer ? layer->value(Property::Alpha, now) : 0;
    if (alpha <= 0 || layer->light <= 0) {
        return frame;
    }
    Place place = placeOf(view);
    place.alpha = 1 / alpha;
    place.light = 1 / layer->light;
    place.negative = layer->negative;
    place.blurs = false;
    place.trims = true;
    place.veils = false;
    const Rect shown = collectPlain(*layer, place, now, frame);
    corner = {shown.x, shown.y};
    return frame;
}

Scene::Place Scene::placeOf(const View &view)
{
    Place place;
    place.x = -view.area.x * view.scale;
    place.y = -view.area.y * view.scale;
    place.ground = {place.x, place.y};
    place.scale = view.scale;
    place.negative = view.negative;
    return place;
}

void Scene::collect(const Layer &layer, const Place &place, Nanoseconds now, Frame &frame)
{
    if (layer.showings) {
        collectShowings(layer, place, now, frame);
    } else if (layer.pose && place.group < 0) {
        collectPosed(layer, place, now, frame);
    } else {
        collectPlain(layer, place, now, frame);
    }
}

void Scene::collectShowings(const Layer &layer, const Place &place, Nanoseconds now, Frame &frame)
{
    for (const Showing &showing : *layer.showings) {
        const Rect &within = showing.within;
        const float left = onGrid(place.x, place.scale * within.x);
        const float top = onGrid(place.y, place.scale * within.y);
        const Rect cut{left, top, onGrid(place.x, place.scale * within.right()) - left, onGrid(place.y, place.scale * within.bottom()) - top};
        if (cut.intersected({0, 0, frame.room.width, frame.room.height}).empty()) {
            continue;
        }
        Place at = place;
        at.x += showing.by.x * place.scale;
        at.y += showing.by.y * place.scale;
        at.origin = {place.origin.x + showing.by.x, place.origin.y + showing.by.y};
        at.clip = static_cast<int>(frame.clips.size());
        frame.clips.push_back({cut, {}, place.clip});
        if (layer.pose && place.group < 0) {
            collectPosed(layer, at, now, frame);
        } else {
            collectPlain(layer, at, now, frame);
        }
    }
}

void Scene::collectPosed(const Layer &layer, const Place &place, Nanoseconds now, Frame &frame)
{
    const Pose &pose = *layer.pose;
    const Rect box = layer.box(now, place.size);
    Place own = place;
    own.alpha = 1;
    own.light = 1;
    own.clip = -1;
    own.body = -1;
    own.still = true;
    own.trims = false;
    own.group = static_cast<int>(frame.groups.size());
    const size_t first = frame.items.size();
    frame.groups.emplace_back();
    collectPlain(layer, own, now, frame);

    Group &group = frame.groups[own.group];
    group.first = first;
    group.items = frame.items.size() - first;
    group.pose = pose;
    group.unit = place.scale;
    group.light = place.light * layer.light;
    group.alpha = place.alpha;
    group.clip = place.clip;
    group.frame = {onGrid(place.x, place.scale * box.x), onGrid(place.y, place.scale * box.y), nearest(pose.frame.width * place.scale), nearest(pose.frame.height * place.scale)};
    group.origin = {group.frame.x + (pose.origin.x - box.x) * place.scale, group.frame.y + (pose.origin.y - box.y) * place.scale};
    Rect bounds = group.frame;
    for (const Item &item : std::span(frame.items).subspan(first)) {
        if (paints(item)) {
            bounds = bounds.united(item.rect);
        }
    }
    const Rect room{group.frame.x + group.frame.width / 2 - widestGroup / 2, group.frame.y + group.frame.height / 2 - widestGroup / 2, widestGroup, widestGroup};
    bounds = bounds.intersected(room);
    if (pose.scale > 0 && frame.room.width > 0 && frame.room.height > 0) {
        const float shift = std::max(0.0f, pose.shift) * place.scale;
        bounds = bounds.intersected({group.frame.x - group.origin.x / pose.scale, group.frame.y - group.origin.y / pose.scale - shift, frame.room.width / pose.scale,
                                     frame.room.height / pose.scale + shift});
    }
    if (bounds.empty()) {
        return;
    }
    const float left = std::floor(bounds.x) - 1;
    const float top = std::floor(bounds.y) - 1;
    group.bounds = {left, top, std::ceil(bounds.right()) + 1 - left, std::ceil(bounds.bottom()) + 1 - top};
}

Rect Scene::collectPlain(const Layer &layer, const Place &place, Nanoseconds now, Frame &frame)
{
    const float alpha = place.alpha * layer.value(Property::Alpha, now);
    const float own = layer.value(Property::Scale, now);
    if (alpha <= 0 || own <= 0) {
        return {};
    }
    const Rect box = layer.box(now, place.size);
    const Sight sight = place.guard ? (*place.guard)(layer.id) : Sight::Open;
    Place inside;
    inside.guard = sight == Sight::Open ? nullptr : place.guard;
    inside.bare = place.bare;
    inside.blurs = place.blurs;
    inside.trims = place.trims;
    inside.ground = place.ground;
    inside.origin = {place.origin.x + box.x, place.origin.y + box.y};
    if (layer.trimmed) {
        inside.origin = {std::round(inside.origin.x), std::round(inside.origin.y)};
    }
    inside.size = {box.width, box.height};
    inside.scale = place.scale * own;
    inside.x = place.x + place.scale * (box.x + box.width * (1 - own) / 2);
    inside.y = place.y + place.scale * (box.y + box.height * (1 - own) / 2);
    inside.alpha = alpha;
    inside.light = place.light * (place.group < 0 || !layer.pose ? layer.light : 1);
    inside.group = place.group;
    inside.clip = place.clip;
    inside.body = place.body;
    inside.negative = place.negative != layer.negative;
    inside.flood = layer.flood.alpha > 0 ? layer.flood : place.flood;
    inside.still = place.still && !layer.loose && own == 1 && !layer.moving(Property::X) && !layer.moving(Property::Y) && !layer.moving(Property::Scale)
        && !layer.moving(Property::Width) && !layer.moving(Property::Height);
    const size_t firstItem = frame.items.size();
    const size_t firstClip = frame.clips.size();

    Rect rect{inside.x, inside.y, box.width * inside.scale, box.height * inside.scale};
    const bool firm = inside.still && layer.hold == grounded;
    const bool dressed = layer.looks && !place.bare && inside.body < 0;
    Point ahead;
    Point inset;
    Size body{rect.width, rect.height};
    if (inside.still) {
        rect = {onGrid(place.x, place.scale * box.x), onGrid(place.y, place.scale * box.y), nearest(rect.width), nearest(rect.height)};
        if (layer.hold & RightEdge) {
            const float right = onGrid(place.right, -place.scale * (place.size.width - box.right()));
            (layer.hold & LeftEdge ? rect.width : rect.x) = right - (layer.hold & LeftEdge ? rect.x : rect.width);
        }
        if (layer.hold & BottomEdge) {
            const float bottom = onGrid(place.bottom, -place.scale * (place.size.height - box.bottom()));
            (layer.hold & TopEdge ? rect.height : rect.y) = bottom - (layer.hold & TopEdge ? rect.y : rect.height);
        }
        if (layer.hold & joined) {
            rect.width = onGrid(place.x, place.scale * box.right()) - rect.x;
            rect.height = onGrid(place.y, place.scale * box.bottom()) - rect.y;
        }
        if (firm) {
            rect = onScreen({0, 0, box.width, box.height}, inside);
        }
        body = {rect.width, rect.height};
        if (dressed) {
            const Size length{box.width * inside.scale, box.height * inside.scale};
            Size whole{layer.whole.width * inside.scale, layer.whole.height * inside.scale};
            Place logical;
            logical.size = place.size;
            const Rect around = reach(layer, logical, now).united(box);
            const Point start{place.x + place.scale * box.x, place.y + place.scale * box.y};
            const auto [leadX, wholeX] = beyond(box.x, box.width, around.x, around.width, whole.width, inside.scale);
            const auto [leadY, wholeY] = beyond(box.y, box.height, around.y, around.height, whole.height, inside.scale);
            const Point lead{leadX, leadY};
            whole = {wholeX, wholeY};
            const Size taken{pixels(start.x - lead.x, length.width, whole.width), pixels(start.y - lead.y, length.height, whole.height)};
            body = {bodyLength(length.width, whole.width, rect.width, taken.width), bodyLength(length.height, whole.height, rect.height, taken.height)};
            inset = {bodyStart(start.x, lead.x, whole.width, taken.width), bodyStart(start.y, lead.y, whole.height, taken.height)};
            const Point up{nearest(place.scale * box.x) - std::round(place.scale * box.x), nearest(place.scale * box.y) - std::round(place.scale * box.y)};
            if (layer.settledAt != layer.drawn || layer.settledFor != inside.scale || layer.settledSize != taken) {
                layer.settledAt = layer.drawn;
                layer.settledFor = inside.scale;
                layer.settledSize = taken;
                layer.settled = up;
            }
            ahead = layer.settled;
            rect.x += up.x - ahead.x;
            rect.y += up.y - ahead.y;
        }
        inside.x = rect.x;
        inside.y = rect.y;
    }
    inside.right = rect.right();
    inside.bottom = rect.bottom();

    const Corners corners = put(layer, place, inside, rect, sight != Sight::Hidden, now, frame);
    if (layer.clip) {
        frame.clips.push_back({rect, corners, place.clip});
        inside.clip = static_cast<int>(frame.clips.size()) - 1;
    }
    const bool shaped = dressed && !rect.empty();
    const size_t first = frame.items.size();
    if (shaped) {
        inside.body = static_cast<int>(frame.bodies.size());
        frame.bodies.push_back({{rect.x + ahead.x + inset.x, rect.y + ahead.y + inset.y, body.width, body.height}, blended(*layer.looks, layer.value(Property::Lit, now), inside.scale)});
    }
    for (const Layer *child : layer.children) {
        collect(*child, inside, now, frame);
    }
    if (shaped) {
        finish(layer, inside, first, frame);
    } else if (layer.trimmed && place.trims && inside.still) {
        trim(layer, place, now, firstItem, firstClip, frame);
    }
    if (layer.veil && place.veils && sight != Sight::Hidden) {
        cover(layer, place, inside, rect, firstItem, now, frame);
    }
    return rect;
}

Corners Scene::put(const Layer &layer, const Place &place, const Place &inside, const Rect &rect, bool drawn, Nanoseconds now, Frame &frame)
{
    const float single = layer.value(Property::Corner, now);
    Corners corners = layer.corners;
    if (single > 0) {
        corners.fill(single);
    }
    const float limit = std::min(rect.width, rect.height) / 2;
    for (float &corner : corners) {
        corner = std::clamp(corner * inside.scale, 0.0f, std::max(limit, 0.0f));
    }

    const float blur = place.blurs ? layer.value(Property::Blur, now) * inside.scale : 0;
    const float dim = layer.value(Property::Dim, now);
    if (drawn && !rect.empty() && (layer.buffer || layer.color.alpha > 0 || blur > 0 || dim > 0)) {
        frame.items.push_back({layer.id, rect, corners, layer.color, layer.buffer, inside.alpha, blur, layer.value(Property::Zoom, now), dim, place.clip, layer.part(), place.body,
                               Paint::Whole, blur > 0 ? panesOf(layer, inside) : std::vector<Rect>{}, inside.light, inside.group, inside.negative, false,
                               layer.buffer ? layer.opaque : std::vector<Box>{}, inside.flood});
    }
    return corners;
}

void Scene::cover(const Layer &layer, const Place &place, const Place &inside, const Rect &rect, size_t first, Nanoseconds now, Frame &frame)
{
    const Veil &veil = *layer.veil;
    const float gone = veil.gone(now);
    if (gone >= 1 || veil.whole.width <= 0 || veil.whole.height <= 0) {
        return;
    }
    if (gone <= 0) {
        const auto start = frame.items.begin() + static_cast<std::ptrdiff_t>(first);
        frame.items.erase(std::remove_if(start, frame.items.end(), [](const Item &item) { return item.blur <= 0; }), frame.items.end());
        for (Item &item : std::span(frame.items).subspan(first)) {
            item.buffer.reset();
            item.color = {0, 0, 0, 0};
            item.dim = 0;
            item.opaque.clear();
        }
    }
    const Size body{veil.body.width * inside.scale, veil.body.height * inside.scale};
    const float across = (inside.still ? nearest(body.width) : body.width) / veil.whole.width;
    const float along = (inside.still ? nearest(body.height) : body.height) / veil.whole.height;
    Item item;
    item.layer = layer.veilId;
    item.rect = {rect.x + veil.place.x * across, rect.y + veil.place.y * along, veil.place.width * across, veil.place.height * along};
    item.color = {0, 0, 0, 0};
    item.buffer = veil.picture;
    item.alpha = inside.alpha * (1 - gone);
    item.clip = place.clip;
    item.light = inside.light;
    item.group = inside.group;
    item.negative = inside.negative;
    item.flood = inside.flood;
    frame.items.push_back(std::move(item));
}

Rect Scene::onScreen(const Rect &area, const Place &place)
{
    const double unit = exactly(place.scale);
    const auto edge = [unit](float ground, double at) {
        return std::round(ground) + static_cast<float>(std::round(at * unit));
    };
    const float left = edge(place.ground.x, place.origin.x + area.x);
    const float top = edge(place.ground.y, place.origin.y + area.y);
    return {left, top, edge(place.ground.x, place.origin.x + area.right()) - left, edge(place.ground.y, place.origin.y + area.bottom()) - top};
}

std::vector<Rect> Scene::panesOf(const Layer &layer, const Place &inside)
{
    std::vector<Rect> panes;
    for (const Rect &pane : layer.panes) {
        const Rect shown{inside.x + pane.x * inside.scale, inside.y + pane.y * inside.scale, pane.width * inside.scale, pane.height * inside.scale};
        panes.push_back(!inside.still ? shown : layer.hold == grounded ? onScreen(pane, inside) : snapped(shown));
    }
    return panes;
}

void Scene::trim(const Layer &layer, const Place &place, Nanoseconds now, size_t item, size_t clip, Frame &frame)
{
    Place logical;
    logical.x = place.origin.x;
    logical.y = place.origin.y;
    logical.size = place.size;
    const Rect whole = reach(layer, logical, now);
    const float left = std::floor(whole.x + aligning) - place.origin.x;
    const float top = std::floor(whole.y + aligning) - place.origin.y;
    const Rect kept = onScreen({left, top, std::ceil(whole.right() - aligning) - place.origin.x - left, std::ceil(whole.bottom() - aligning) - place.origin.y - top}, place);
    const int outer = place.clip;
    const auto items = std::span(frame.items).subspan(item);
    if (std::ranges::all_of(items, [&](const Item &one) { return one.rect.intersected(kept) == one.rect; })) {
        return;
    }
    const int number = static_cast<int>(frame.clips.size());
    for (Clip &one : std::span(frame.clips).subspan(clip)) {
        one.outer = one.outer == outer ? number : one.outer;
    }
    for (Item &one : items) {
        one.clip = one.clip == outer ? number : one.clip;
    }
    frame.clips.push_back({kept, {}, outer});
}

void Scene::finish(const Layer &layer, const Place &inside, size_t first, Frame &frame)
{
    const auto items = std::span(frame.items).subspan(first);
    if (items.empty()) {
        return;
    }
    Body &body = frame.bodies[inside.body];
    Look &look = body.look;
    const Rect core = body.rect.intersected({inside.x, inside.y, inside.right - inside.x, inside.bottom - inside.y});
    body.core = core;
    bool shadowed = false;
    float across = 0;
    float along = 0;
    for (size_t i = 0; i < items.size(); ++i) {
        Item &item = items[i];
        if (!paints(item)) {
            continue;
        }
        across = std::max(across, body.rect.x - item.rect.x);
        along = std::max(along, body.rect.y - item.rect.y);
        const Rect within = item.rect.intersected(body.rect);
        const auto next = items.subspan(i + 1, std::min(items.size() - i - 1, mostCompared));
        if (within != item.rect && !within.empty() && std::ranges::any_of(next, [&](const Item &above) {
                return paints(above) && above.rect.intersected(core) == core;
            })) {
            item.paint = Paint::Around;
            shadowed = true;
            continue;
        }
        item.inward = shadowed && !within.empty();
        if (i <= mostCompared && std::ranges::none_of(items.first(i), [&](const Item &below) {
                       return paints(below) && below.paint != Paint::Around && overlaps(below.rect, within);
                   })) {
            item.paint = Paint::Lowest;
        }
    }
    look.reach = across >= 1 && along >= 1 ? std::min(look.reach, std::hypot(across, along)) : 0;
    if (look.reach <= 0 || look.shade.alpha <= 0) {
        look.reach = 0;
        return;
    }
    Item corners;
    corners.layer = layer.id;
    corners.rect = body.rect;
    corners.alpha = inside.alpha;
    corners.clip = inside.clip;
    corners.body = inside.body;
    corners.paint = Paint::Cut;
    corners.group = inside.group;
    corners.negative = inside.negative;
    corners.flood = inside.flood;
    frame.items.insert(frame.items.begin() + static_cast<std::ptrdiff_t>(first), std::move(corners));
}

std::optional<Rect> Scene::bounds(LayerId id, Nanoseconds now) const
{
    const Layer *layer = find(id);
    const Layer *top = layer;
    while (top && top->parent) {
        top = top->parent;
    }
    if (!layer || top != m_top.get()) {
        return std::nullopt;
    }
    const std::vector<LayerId> way = path(id);
    Rect rect;
    float scale = 1;
    Size around;
    for (auto step = way.rbegin(); step != way.rend(); ++step) {
        const Layer *at = find(*step);
        const Rect box = at->box(now, around);
        const float own = at->value(Property::Scale, now);
        rect.x += scale * (box.x + box.width * (1 - own) / 2);
        rect.y += scale * (box.y + box.height * (1 - own) / 2);
        scale *= own;
        around = {box.width, box.height};
    }
    rect.width = around.width * scale;
    rect.height = around.height * scale;
    return rect;
}

Rect Scene::reach(LayerId id, Nanoseconds now) const
{
    const Layer *layer = find(id);
    return layer ? reach(*layer, {}, now) : Rect{};
}

Rect Scene::reach(const Layer &layer, const Place &place, Nanoseconds now)
{
    const float own = layer.value(Property::Scale, now);
    if (own <= 0 || layer.value(Property::Alpha, now) <= 0) {
        return {};
    }
    const Rect box = layer.box(now, place.size);
    Place inside;
    inside.size = {box.width, box.height};
    inside.scale = place.scale * own;
    inside.x = place.x + place.scale * (box.x + box.width * (1 - own) / 2);
    inside.y = place.y + place.scale * (box.y + box.height * (1 - own) / 2);
    const Rect rect{inside.x, inside.y, box.width * inside.scale, box.height * inside.scale};
    Rect whole = layer.buffer || layer.color.alpha > 0 ? rect : Rect{};
    for (const Layer *child : layer.children) {
        whole = whole.united(reach(*child, inside, now));
    }
    return layer.clip ? whole.intersected(rect) : whole;
}

std::optional<Size> Scene::size(LayerId id, Nanoseconds now) const
{
    if (!find(id)) {
        return std::nullopt;
    }
    const std::vector<LayerId> way = path(id);
    Size around;
    for (auto step = way.rbegin(); step != way.rend(); ++step) {
        const Rect box = find(*step)->box(now, around);
        around = {box.width, box.height};
    }
    return around;
}

std::vector<LayerId> Scene::path(LayerId id) const
{
    std::vector<LayerId> result;
    for (const Layer *at = find(id); at && at != m_top.get(); at = at->parent) {
        result.push_back(at->id);
    }
    return result;
}

std::optional<Point> Scene::inside(LayerId id, Point point, Nanoseconds now) const
{
    Size around;
    return inside(id, point, around, now);
}

std::optional<Point> Scene::inside(LayerId id, Point point, Size &around, Nanoseconds now) const
{
    if (!find(id)) {
        return std::nullopt;
    }
    const std::vector<LayerId> way = path(id);
    around = {};
    for (auto step = way.rbegin(); step != way.rend(); ++step) {
        const Layer *layer = find(*step);
        const Rect box = layer->box(now, around);
        const std::optional<Point> next = layer->enter(point, box, now);
        if (!next) {
            return std::nullopt;
        }
        point = *next;
        around = {box.width, box.height};
    }
    return point;
}

LayerId Scene::hit(LayerId below, Point point, Nanoseconds now) const
{
    const Layer *layer = find(below);
    if (!layer) {
        return 0;
    }
    Size around;
    if (layer->parent && layer->parent != m_top.get()) {
        const std::optional<Point> start = inside(layer->parent->id, point, around, now);
        if (!start) {
            return 0;
        }
        point = *start;
    }
    return hit(*layer, point, around, now);
}

LayerId Scene::hit(const Layer &layer, Point point, Size around, Nanoseconds now)
{
    const Rect box = layer.box(now, around);
    const std::optional<Point> here = layer.enter(point, box, now);
    if (!here || layer.value(Property::Alpha, now) <= 0) {
        return 0;
    }
    const Size size{box.width, box.height};
    const bool covered = layer.covers(*here, size, now);
    if (layer.clip && !covered) {
        return 0;
    }
    for (auto child = layer.children.rbegin(); child != layer.children.rend(); ++child) {
        if (const LayerId found = hit(**child, *here, size, now)) {
            return found;
        }
    }
    return layer.takes(*here, covered) ? layer.id : 0;
}
}
