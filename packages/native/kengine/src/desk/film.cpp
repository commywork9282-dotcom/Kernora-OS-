// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "film.h"

#include "desk.h"

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QRunnable>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <drm_fourcc.h>
#include <sys/mman.h>

#include <array>
#include <utility>

namespace desk
{
namespace
{
Desk *theDesk = nullptr;
uint32_t theCamera = 0;

constexpr std::array<std::array<EGLint, 5>, 4> planeKeys{{
    {EGL_DMA_BUF_PLANE0_FD_EXT, EGL_DMA_BUF_PLANE0_OFFSET_EXT, EGL_DMA_BUF_PLANE0_PITCH_EXT, EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT},
    {EGL_DMA_BUF_PLANE1_FD_EXT, EGL_DMA_BUF_PLANE1_OFFSET_EXT, EGL_DMA_BUF_PLANE1_PITCH_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT},
    {EGL_DMA_BUF_PLANE2_FD_EXT, EGL_DMA_BUF_PLANE2_OFFSET_EXT, EGL_DMA_BUF_PLANE2_PITCH_EXT, EGL_DMA_BUF_PLANE2_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE2_MODIFIER_HI_EXT},
    {EGL_DMA_BUF_PLANE3_FD_EXT, EGL_DMA_BUF_PLANE3_OFFSET_EXT, EGL_DMA_BUF_PLANE3_PITCH_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_HI_EXT},
}};

bool drawsOnCard(EGLDisplay display)
{
    static const auto ofDisplay = reinterpret_cast<PFNEGLQUERYDISPLAYATTRIBEXTPROC>(eglGetProcAddress("eglQueryDisplayAttribEXT"));
    static const auto text = reinterpret_cast<PFNEGLQUERYDEVICESTRINGEXTPROC>(eglGetProcAddress("eglQueryDeviceStringEXT"));
    EGLAttrib device = 0;
    return ofDisplay && text && ofDisplay(display, EGL_DEVICE_EXT, &device) && device
        && text(reinterpret_cast<EGLDeviceEXT>(device), EGL_DRM_DEVICE_FILE_EXT);
}

std::shared_ptr<Slide> imported(const Stream::Picture &picture)
{
    using CreateImage = EGLImageKHR(EGLAPIENTRYP)(EGLDisplay, EGLContext, EGLenum, EGLClientBuffer, const EGLint *);
    using DestroyImage = EGLBoolean(EGLAPIENTRYP)(EGLDisplay, EGLImageKHR);
    using TargetTexture = void(EGLAPIENTRYP)(GLenum, void *);
    static const auto create = reinterpret_cast<CreateImage>(eglGetProcAddress("eglCreateImageKHR"));
    static const auto destroy = reinterpret_cast<DestroyImage>(eglGetProcAddress("eglDestroyImageKHR"));
    static const auto target = reinterpret_cast<TargetTexture>(eglGetProcAddress("glEGLImageTargetTexture2DOES"));
    QOpenGLContext *context = QOpenGLContext::currentContext();
    const EGLDisplay display = eglGetCurrentDisplay();
    if (!create || !destroy || !target || !context || display == EGL_NO_DISPLAY || !drawsOnCard(display) || picture.planes.empty() || picture.planes.size() > planeKeys.size()) {
        return nullptr;
    }
    std::vector<EGLint> attributes{EGL_WIDTH, picture.size.width(), EGL_HEIGHT, picture.size.height(), EGL_LINUX_DRM_FOURCC_EXT, static_cast<EGLint>(picture.format)};
    for (size_t i = 0; i < picture.planes.size(); ++i) {
        const Stream::Plane &plane = picture.planes[i];
        const auto &keys = planeKeys[i];
        attributes.insert(attributes.end(), {keys[0], plane.memory.get(), keys[1], static_cast<EGLint>(plane.offset), keys[2], static_cast<EGLint>(plane.stride)});
        if (picture.modifier != DRM_FORMAT_MOD_INVALID) {
            attributes.insert(attributes.end(), {keys[3], static_cast<EGLint>(static_cast<uint32_t>(picture.modifier)), keys[4], static_cast<EGLint>(static_cast<uint32_t>(picture.modifier >> 32))});
        }
    }
    attributes.push_back(EGL_NONE);
    const EGLImageKHR image = create(display, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, attributes.data());
    if (image == EGL_NO_IMAGE_KHR) {
        return nullptr;
    }
    QOpenGLFunctions *gl = context->functions();
    for (int i = 0; i < 16 && gl->glGetError() != GL_NO_ERROR; ++i) {
    }
    GLint before = 0;
    gl->glGetIntegerv(GL_TEXTURE_BINDING_2D, &before);
    GLuint texture = 0;
    gl->glGenTextures(1, &texture);
    gl->glBindTexture(GL_TEXTURE_2D, texture);
    target(GL_TEXTURE_2D, image);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    const bool good = gl->glGetError() == GL_NO_ERROR;
    gl->glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(before));
    destroy(display, image);
    auto slide = std::make_shared<Slide>(context, texture, picture.size);
    return good ? slide : nullptr;
}

QImage copied(const Stream::Picture &picture)
{
    if (picture.planes.size() != 1) {
        return {};
    }
    const Stream::Plane &plane = picture.planes.front();
    const size_t bytes = size_t{plane.stride} * static_cast<size_t>(picture.size.height());
    void *memory = mmap(nullptr, bytes, PROT_READ, MAP_SHARED, plane.memory.get(), 0);
    if (memory == MAP_FAILED) {
        return {};
    }
    const QImage image = QImage(static_cast<const uchar *>(memory), picture.size.width(), picture.size.height(), plane.stride, QImage::Format_ARGB32_Premultiplied).copy();
    munmap(memory, bytes);
    return image;
}

class Farewell final : public QRunnable
{
public:
    explicit Farewell(std::vector<std::shared_ptr<void>> kept)
        : m_kept(std::move(kept))
    {
    }
    void run() override
    {
        m_kept.clear();
    }

private:
    std::vector<std::shared_ptr<void>> m_kept;
};
}

Slide::Slide(QOpenGLContext *context, unsigned name, QSize extent)
    : texture(name)
    , size(extent)
    , m_context(context)
{
}

Slide::~Slide()
{
    if (QOpenGLContext *current = QOpenGLContext::currentContext(); current && current == m_context) {
        current->functions()->glDeleteTextures(1, &texture);
    }
}

struct Film::Leaving {
    uint32_t index = 0;
    int turn = 0;
    GLsync fence = nullptr;
    QOpenGLContext *context = nullptr;

    ~Leaving()
    {
        if (QOpenGLContext *current = QOpenGLContext::currentContext(); fence && current && current == context) {
            current->extraFunctions()->glDeleteSync(fence);
        }
    }
};

void Film::use(Desk &desk, uint32_t camera)
{
    theDesk = &desk;
    theCamera = camera;
}

std::shared_ptr<Film> Film::of(QQuickWindow *view, uint32_t window)
{
    using Key = std::pair<QQuickWindow *, uint32_t>;
    static std::map<Key, std::weak_ptr<Film>> all;
    std::erase_if(all, [](const auto &entry) {
        return entry.second.expired();
    });
    std::weak_ptr<Film> &found = all[Key(view, window)];
    if (std::shared_ptr<Film> film = found.lock()) {
        return film;
    }
    auto film = std::make_shared<Film>(view, window);
    found = film;
    return film;
}

Film::Film(QQuickWindow *view, uint32_t window)
    : m_view(view)
    , m_window(window)
    , m_gpu(QQuickWindow::graphicsApi() == QSGRendererInterface::OpenGL)
{
    open();
}

Film::~Film()
{
    std::vector<std::shared_ptr<void>> kept{m_shot.slide};
    for (auto &[index, slide] : m_slides) {
        kept.push_back(std::move(slide));
    }
    for (auto &leaving : m_leaving) {
        kept.push_back(std::move(leaving));
    }
    m_shot = {};
    if (m_view) {
        m_view->scheduleRenderJob(new Farewell(std::move(kept)), QQuickWindow::AfterSynchronizingStage);
    }
}

void Film::open()
{
    m_scale = m_view ? m_view->effectiveDevicePixelRatio() : 1;
    ++m_turn;
    m_stream.reset();
    if (!theDesk) {
        return;
    }
    m_stream = std::make_unique<Stream>(*theDesk, theCamera, m_window, m_scale, m_gpu);
    connect(m_stream.get(), &Stream::changed, this, [this] {
        m_ready = true;
        Q_EMIT changed();
    });
}

bool Film::ready() const
{
    return m_ready;
}

void Film::rescale()
{
    if (m_view && m_view->effectiveDevicePixelRatio() != m_scale) {
        open();
    }
}

void Film::letGo(uint32_t index, int turn)
{
    if (m_stream && turn == m_turn) {
        m_stream->release(index);
    }
}

void Film::useMemory(int turn)
{
    if (m_gpu && turn == m_turn) {
        m_gpu = false;
        open();
    }
}

const Film::Shot &Film::develop()
{
    if (std::optional<Stream::Frame> frame = m_stream ? m_stream->take() : std::nullopt) {
        put(*frame);
    }
    sweep();
    return m_shot;
}

void Film::put(const Stream::Frame &frame)
{
    const int turn = m_turn;
    Shot next;
    next.shown = frame.shown;
    next.window = frame.window;
    next.count = m_shot.count + 1;
    if (!frame.picture->gpu) {
        next.image = copied(*frame.picture);
        QMetaObject::invokeMethod(
            this,
            [this, index = frame.index, turn] {
                letGo(index, turn);
            },
            Qt::QueuedConnection);
        if (!next.image.isNull()) {
            m_shot = std::move(next);
        }
        return;
    }
    if (std::exchange(m_slidesTurn, turn) != turn) {
        m_slides.clear();
        m_index = 0;
    }
    std::erase_if(m_slides, [this](const auto &entry) {
        return !m_stream->knows(entry.first);
    });
    std::shared_ptr<Slide> &slide = m_slides[frame.index];
    if (!slide) {
        slide = imported(*frame.picture);
    }
    if (!slide) {
        m_slides.erase(frame.index);
        QMetaObject::invokeMethod(
            this,
            [this, turn] {
                useMemory(turn);
            },
            Qt::QueuedConnection);
        return;
    }
    next.slide = slide;
    if (m_index) {
        auto leaving = std::make_shared<Leaving>();
        leaving->index = m_index;
        leaving->turn = turn;
        leaving->context = QOpenGLContext::currentContext();
        leaving->fence = leaving->context->extraFunctions()->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        m_leaving.push_back(std::move(leaving));
    }
    m_index = frame.index;
    m_shot = std::move(next);
}

void Film::sweep()
{
    QOpenGLContext *context = QOpenGLContext::currentContext();
    std::erase_if(m_leaving, [&](const std::shared_ptr<Leaving> &leaving) {
        if (context && leaving->context == context && context->extraFunctions()->glClientWaitSync(leaving->fence, 0, 0) == GL_TIMEOUT_EXPIRED) {
            return false;
        }
        QMetaObject::invokeMethod(
            this,
            [this, index = leaving->index, turn = leaving->turn] {
                letGo(index, turn);
            },
            Qt::QueuedConnection);
        return true;
    });
}
}
