// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "thumbnail.h"

#include "virtualdesktop.h"

#include <QRunnable>
#include <QSGImageNode>
#include <QSGTextureProvider>

#include <utility>

namespace KWin
{
class Print final : public QSGTextureProvider
{
public:
    QSGTexture *texture() const override
    {
        return m_texture.get();
    }

    void show(QQuickWindow *view, const desk::Film::Shot &shot)
    {
        if (shot.count == m_count) {
            return;
        }
        m_count = shot.count;
        if (!shot.slide) {
            m_texture.reset(view->createTextureFromImage(shot.image, QQuickWindow::TextureHasAlphaChannel));
            m_slide.reset();
        } else if (shot.slide != m_slide) {
            m_texture.reset(QNativeInterface::QSGOpenGLTexture::fromNative(shot.slide->texture, view, shot.slide->size, QQuickWindow::TextureHasAlphaChannel));
            m_slide = shot.slide;
        }
        if (m_texture) {
            m_texture->setFiltering(QSGTexture::Linear);
            m_texture->setHorizontalWrapMode(QSGTexture::ClampToEdge);
            m_texture->setVerticalWrapMode(QSGTexture::ClampToEdge);
        }
        Q_EMIT textureChanged();
    }

private:
    std::shared_ptr<desk::Slide> m_slide;
    std::unique_ptr<QSGTexture> m_texture;
    quint64 m_count = 0;
};

namespace
{
class DropPrint final : public QRunnable
{
public:
    explicit DropPrint(Print *print)
        : m_print(print)
    {
    }
    void run() override
    {
        m_print.reset();
    }

private:
    std::unique_ptr<Print> m_print;
};
}

WindowThumbnail::WindowThumbnail(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
}

WindowThumbnail::~WindowThumbnail()
{
    dropPrint();
}

void WindowThumbnail::dropPrint()
{
    if (Print *print = std::exchange(m_print, nullptr)) {
        if (window()) {
            window()->scheduleRenderJob(new DropPrint(print), QQuickWindow::AfterSynchronizingStage);
        } else {
            print->deleteLater();
        }
    }
}

void WindowThumbnail::releaseResources()
{
    dropPrint();
}

void WindowThumbnail::itemChange(ItemChange change, const ItemChangeData &value)
{
    if (change == ItemSceneChange) {
        openFilm();
    } else if (change == ItemDevicePixelRatioHasChanged && m_film) {
        m_film->rescale();
    }
    QQuickItem::itemChange(change, value);
}

bool WindowThumbnail::isTextureProvider() const
{
    return true;
}

QSGTextureProvider *WindowThumbnail::textureProvider() const
{
    if (QQuickItem::isTextureProvider()) {
        return QQuickItem::textureProvider();
    }
    if (!m_print) {
        m_print = new Print;
    }
    return m_print;
}

void WindowThumbnail::openFilm()
{
    if (m_film) {
        disconnect(m_film.get(), nullptr, this, nullptr);
    }
    m_film = window() && m_client && !m_client->isDeleted() ? desk::Film::of(window(), m_client->number()) : nullptr;
    if (m_film) {
        connect(m_film.get(), &desk::Film::changed, this, &QQuickItem::update);
        update();
    }
}

QSGNode *WindowThumbnail::updatePaintNode(QSGNode *before, UpdatePaintNodeData *)
{
    if (!m_film) {
        return before;
    }
    const desk::Film::Shot &shot = m_film->develop();
    if (!shot.count) {
        return before;
    }
    if (!m_print) {
        m_print = new Print;
    }
    m_print->show(window(), shot);
    if (!m_print->texture()) {
        return before;
    }
    auto *node = static_cast<QSGImageNode *>(before);
    if (!node) {
        node = window()->createImageNode();
        node->setFiltering(QSGTexture::Linear);
    }
    node->setTexture(m_print->texture());
    node->setTextureCoordinatesTransform(QSGImageNode::NoTransform);
    node->setRect(paintedRect(shot));
    return node;
}

QRectF WindowThumbnail::paintedRect(const desk::Film::Shot &shot) const
{
    if (shot.window.isEmpty()) {
        return {};
    }
    const QRectF room = boundingRect();
    const QSizeF fitted = shot.window.scaled(room.size(), Qt::KeepAspectRatio);
    const qreal across = fitted.width() / shot.window.width();
    const qreal along = fitted.height() / shot.window.height();
    return QRectF(room.x() + (room.width() - fitted.width()) / 2 + shot.shown.x() * across, room.y() + (room.height() - fitted.height()) / 2 + shot.shown.y() * along,
                  shot.shown.width() * across, shot.shown.height() * along);
}

QUuid WindowThumbnail::wId() const
{
    return m_wId;
}

void WindowThumbnail::setWId(const QUuid &wId)
{
    if (m_wId == wId) {
        return;
    }
    m_wId = wId;
    if (!m_wId.isNull()) {
        setClient(findWindow(wId));
    } else if (m_client) {
        m_client = nullptr;
        openFilm();
        readSize();
        Q_EMIT clientChanged();
    }
    Q_EMIT wIdChanged();
}

Window *WindowThumbnail::client() const
{
    return m_client;
}

void WindowThumbnail::setClient(Window *client)
{
    if (m_client == client) {
        return;
    }
    if (m_client) {
        disconnect(m_client, &Window::frameGeometryChanged, this, &WindowThumbnail::readSize);
    }
    m_client = client;
    if (m_client) {
        connect(m_client, &Window::frameGeometryChanged, this, &WindowThumbnail::readSize);
        setWId(m_client->internalId());
    } else {
        setWId({});
    }
    openFilm();
    readSize();
    Q_EMIT clientChanged();
}

void WindowThumbnail::readSize()
{
    const QSize size = m_client ? m_client->frameGeometry().toAlignedRect().size() : QSize(0, 0);
    setImplicitSize(size.width(), size.height());
}

DesktopBackground::DesktopBackground(QQuickItem *parent)
    : WindowThumbnail(parent)
{
}

void DesktopBackground::componentComplete()
{
    WindowThumbnail::componentComplete();
    findWindow();
}

QString DesktopBackground::outputName() const
{
    return m_output ? m_output->connector() : QString();
}

void DesktopBackground::setOutputName(const QString &name)
{
    setOutput(findOutput(name));
}

Output *DesktopBackground::output() const
{
    return m_output;
}

void DesktopBackground::setOutput(Output *output)
{
    if (m_output != output) {
        m_output = output;
        findWindow();
        Q_EMIT outputChanged();
    }
}

QString DesktopBackground::activity() const
{
    return m_activity;
}

void DesktopBackground::setActivity(const QString &activity)
{
    if (m_activity != activity) {
        m_activity = activity;
        findWindow();
        Q_EMIT activityChanged();
    }
}

VirtualDesktop *DesktopBackground::desktop() const
{
    return m_desktop;
}

void DesktopBackground::setDesktop(VirtualDesktop *desktop)
{
    if (m_desktop != desktop) {
        m_desktop = desktop;
        findWindow();
        Q_EMIT desktopChanged();
    }
}

void DesktopBackground::findWindow()
{
    if (!isComponentComplete() || !m_output) {
        return;
    }
    Window *found = nullptr;
    for (Window *window : allWindows()) {
        if (window->isDesktop() && window->output() == m_output && (!found || window->frameGeometry().size() == m_output->geometry().size())) {
            found = window;
        }
    }
    setClient(found);
}
}
