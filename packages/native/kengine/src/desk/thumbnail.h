// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "film.h"
#include "window.h"
#include "workspace.h"

#include <QPointer>
#include <QQuickItem>

namespace KWin
{
class Print;

class WindowThumbnail : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QUuid wId READ wId WRITE setWId NOTIFY wIdChanged)
    Q_PROPERTY(KWin::Window *client READ client WRITE setClient NOTIFY clientChanged)

public:
    explicit WindowThumbnail(QQuickItem *parent = nullptr);
    ~WindowThumbnail() override;

    QUuid wId() const;
    void setWId(const QUuid &wId);
    KWin::Window *client() const;
    void setClient(KWin::Window *client);

    bool isTextureProvider() const override;
    QSGTextureProvider *textureProvider() const override;

Q_SIGNALS:
    void wIdChanged();
    void clientChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *before, UpdatePaintNodeData *) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void releaseResources() override;

private:
    void readSize();
    void openFilm();
    void dropPrint();
    QRectF paintedRect(const desk::Film::Shot &shot) const;

    QUuid m_wId;
    QPointer<Window> m_client;
    std::shared_ptr<desk::Film> m_film;
    mutable Print *m_print = nullptr;
};

class DesktopBackground : public WindowThumbnail
{
    Q_OBJECT
    Q_PROPERTY(QString outputName READ outputName WRITE setOutputName NOTIFY outputChanged)
    Q_PROPERTY(KWin::Output *output READ output WRITE setOutput NOTIFY outputChanged)
    Q_PROPERTY(QString activity READ activity WRITE setActivity NOTIFY activityChanged)
    Q_PROPERTY(KWin::VirtualDesktop *desktop READ desktop WRITE setDesktop NOTIFY desktopChanged)

public:
    explicit DesktopBackground(QQuickItem *parent = nullptr);

    QString outputName() const;
    void setOutputName(const QString &name);
    KWin::Output *output() const;
    void setOutput(KWin::Output *output);
    QString activity() const;
    void setActivity(const QString &activity);
    KWin::VirtualDesktop *desktop() const;
    void setDesktop(KWin::VirtualDesktop *desktop);

Q_SIGNALS:
    void outputChanged();
    void activityChanged();
    void desktopChanged();

protected:
    void componentComplete() override;

private:
    void findWindow();

    QPointer<Output> m_output;
    QPointer<VirtualDesktop> m_desktop;
    QString m_activity;
};
}
