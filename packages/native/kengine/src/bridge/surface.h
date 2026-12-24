// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "connection.h"
#include "image.h"
#include "region.h"
#include "screens.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bridge
{
class Surface;
class SurfaceBlur;
class SurfaceShadow;

enum class RoleKind {
    None,
    Cursor,
    Child,
    Toplevel,
    Popup,
    DragIcon,
    Layer,
    Xwayland,
    InputPanel,
};

class Role
{
public:
    virtual ~Role() = default;
    virtual bool mayCommit(bool content) = 0;
    virtual void applied() = 0;
    virtual bool waits() const = 0;
    virtual bool hidden() const = 0;
    virtual void surfaceGone() = 0;
    virtual uint32_t window() const
    {
        return 0;
    }
    virtual uint32_t root(uint32_t node) const
    {
        return node;
    }
    virtual uint32_t number() const
    {
        return 0;
    }
    virtual std::optional<std::pair<float, float>> screenPosition() const
    {
        return std::nullopt;
    }
    virtual void framingChanged()
    {
    }
    virtual void mannerChanged()
    {
    }
    virtual void coloursChanged()
    {
    }
};

struct Framing {
    std::optional<bool> modern;
    std::optional<bool> classic;
};

struct Part {
    double x = 0;
    double y = 0;
    double width = 0;
    double height = 0;
    bool operator==(const Part &) const = default;
};

struct Extent {
    int32_t width = 0;
    int32_t height = 0;
    bool operator==(const Extent &) const = default;
};

struct State {
    std::optional<std::shared_ptr<Image>> image;
    int32_t shiftX = 0;
    int32_t shiftY = 0;
    std::vector<Box> surfaceDamage;
    std::vector<Box> imageDamage;
    std::optional<std::optional<std::vector<Box>>> input;
    std::optional<std::vector<Box>> opaque;
    std::optional<int32_t> scale;
    std::optional<int32_t> transform;
    std::optional<std::optional<Part>> source;
    std::optional<std::optional<Extent>> destination;
    std::optional<double> alpha;
    Point ready;
    Point last;
    std::unique_ptr<LastUse> use;
    std::vector<Link<FrameAnswer>> answers;

    void take(State newer);
};

class Child final : public Role
{
public:
    Child(wl_resource *resource, Surface &surface, Surface &parent);
    ~Child() override;

    void set_position(int32_t x, int32_t y);
    void place_above(wl_resource *sibling);
    void place_below(wl_resource *sibling);
    void set_sync();
    void set_desync();

    bool mayCommit(bool content) override;
    void applied() override;
    bool waits() const override;
    bool hidden() const override;
    void surfaceGone() override;

    void parentGone();
    void parentCommitted();
    void place();
    void setPresent();
    int32_t x() const;
    int32_t y() const;
    const Surface *parent() const;

private:
    struct Spot {
        int32_t x = 0;
        int32_t y = 0;
        bool operator==(const Spot &) const = default;
    };
    void restack(wl_resource *sibling, bool above);

    wl_resource *m_resource;
    Surface *m_surface;
    Surface *m_parent;
    Spot m_pending;
    Spot m_cached;
    Spot m_spot;
    std::optional<std::pair<float, float>> m_shown;
    bool m_sync = true;
    bool m_present = false;
    bool m_hung = false;
};

class Surface final : public Linked<Surface>
{
public:
    static void announce(wl_display *display);
    explicit Surface(wl_resource *resource);
    ~Surface();

    void attach(wl_resource *buffer, int32_t x, int32_t y);
    void damage(int32_t x, int32_t y, int32_t width, int32_t height);
    void frame(uint32_t callback);
    void set_opaque_region(wl_resource *region);
    void set_input_region(wl_resource *region);
    void commit();
    void set_buffer_transform(int32_t transform);
    void set_buffer_scale(int32_t scale);
    void damage_buffer(int32_t x, int32_t y, int32_t width, int32_t height);
    void offset(int32_t x, int32_t y);

    wl_resource *resource() const;
    wl_resource *shortcutInhibitor = nullptr;
    class PointerConstraint *constraint = nullptr;
    const std::optional<std::vector<Box>> &inputRegion() const { return m_input; }
    Client &client() const;
    uint32_t node() const;
    uint32_t root() const;
    uint32_t picture() const;
    struct Remains {
        uint32_t node = 0;
        uint32_t picture = 0;
    };
    Remains leave();
    State &pending();
    SurfaceShadow &shadow();
    SurfaceBlur &blur();

    bool take(RoleKind kind);
    RoleKind kind() const;
    void setRole(Role *role);
    Role *role() const;

    bool content() const;
    bool everUsed() const;
    bool hidden() const;
    Box bounds() const;
    Extent size() const;
    void setOrigin(int64_t x, int64_t y);
    int64_t originX() const;
    int64_t originY() const;
    void setFraming(std::optional<bool> wanted, std::optional<bool> Framing::*way);
    bool framed() const;
    void setColours(std::string colours);
    const std::string &colours() const;
    void prefer(float scale);
    void preferTurn(uint32_t turn);
    void setScreens(const Whereabouts &screens);
    void followPointer();
    void leaveScreen(uint32_t name);
    const Whereabouts &screens() const;
    float preferred() const;
    void applyCached();
    void rescale();

    std::vector<Surface *> &nextStack();
    void addChild(Surface &child);
    void dropChild(Surface &child);

    Link<class Viewport> viewport;
    Link<class Transparency> transparency;
    Link<class Fraction> fraction;
    Link<class Manner> manner;
    Link<class Sync> sync;

private:
    bool applyState(std::vector<Link<FrameAnswer>> &answers);
    bool measure();
    const std::vector<Surface *> &nextOrCurrent() const;
    void sendInput();
    void sendOrigin();
    void sendOpaque();
    double onImage(double at, bool wide) const;
    std::vector<Box> damaged(const State &state, const Image &image) const;

    wl_resource *m_resource;
    Client &m_client;
    uint32_t m_node;
    uint32_t m_picture;
    RoleKind m_kind = RoleKind::None;
    Role *m_role = nullptr;
    State m_pending;
    State m_cached;
    bool m_waiting = false;
    bool m_content = false;
    bool m_used = false;
    Copies m_copies;
    std::unique_ptr<SurfaceShadow> m_shadow;
    std::unique_ptr<SurfaceBlur> m_blur;
    Framing m_framing;
    std::string m_colours;

    int32_t m_imageWidth = 0;
    int32_t m_imageHeight = 0;
    int32_t m_scale = 1;
    int32_t m_transform = 0;
    std::optional<Part> m_source;
    std::optional<Extent> m_destination;
    std::optional<std::vector<Box>> m_input;
    std::vector<Box> m_opaque;
    std::vector<int32_t> m_solid;
    Extent m_size;
    Part m_crop;
    double m_alpha = 1;
    int64_t m_originX = 0;
    int64_t m_originY = 0;
    float m_preferred;
    std::optional<uint32_t> m_preferredTurn;
    Whereabouts m_screens;

    std::vector<Surface *> m_stack;
    std::optional<std::vector<Surface *>> m_stackPending;
    std::optional<std::vector<Surface *>> m_stackCached;
};
}
