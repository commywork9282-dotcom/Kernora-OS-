// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QIcon>
#include <QImage>
#include <QObject>
#include <QRectF>
#include <QUuid>

#include <memory>

namespace desk
{
class Desk;

enum State : uint32_t {
    Focused = 1,
    Maximised = 2,
    FullScreen = 4,
    Minimised = 16,
    Resizable = 32,
    Framed = 64,
    Unseen = 128,
    Moving = 4096,
    KeptAbove = 16384,
    KeptBelow = 32768,
};
inline constexpr uint32_t tileShift = 8;
inline constexpr uint32_t allEdges = 15;

enum Hint : uint32_t {
    NotInTaskBar = 1,
    NotInSwitcher = 2,
    IsDocked = 8,
};
}

namespace KWin
{
class Output;
class Window;

class Tile final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QRectF absoluteGeometry READ absoluteGeometry NOTIFY absoluteGeometryChanged)

public:
    explicit Tile(Window *window);
    QRectF absoluteGeometry() const;

Q_SIGNALS:
    void absoluteGeometryChanged();

private:
    Window *m_window;
};

class Window : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QUuid internalId READ internalId CONSTANT)
    Q_PROPERTY(int pid READ pid CONSTANT)
    Q_PROPERTY(QString caption READ caption NOTIFY captionChanged)
    Q_PROPERTY(QString resourceName READ resourceName NOTIFY windowClassChanged)
    Q_PROPERTY(QString resourceClass READ resourceClass NOTIFY windowClassChanged)
    Q_PROPERTY(QString desktopFileName READ desktopFileName NOTIFY desktopFileNameChanged)
    Q_PROPERTY(QIcon icon READ icon NOTIFY iconChanged)
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    Q_PROPERTY(bool minimized READ isMinimized WRITE setMinimized NOTIFY minimizedChanged)
    Q_PROPERTY(bool fullScreen READ isFullScreen WRITE setFullScreen NOTIFY fullScreenChanged)
    Q_PROPERTY(bool deleted READ isDeleted NOTIFY deletedChanged)
    Q_PROPERTY(bool hidden READ isHidden CONSTANT)
    Q_PROPERTY(bool keepAbove READ keepAbove WRITE setKeepAbove NOTIFY keepAboveChanged)
    Q_PROPERTY(bool keepBelow READ keepBelow WRITE setKeepBelow NOTIFY keepBelowChanged)
    Q_PROPERTY(KWin::Output *output READ output NOTIFY frameGeometryChanged)
    Q_PROPERTY(int stackingOrder READ stackingOrder NOTIFY stackingOrderChanged)
    Q_PROPERTY(bool modal READ isModal NOTIFY hintsChanged)
    Q_PROPERTY(bool managed READ isManaged CONSTANT)
    Q_PROPERTY(bool dialog READ isDialog CONSTANT)
    Q_PROPERTY(int windowType READ windowType CONSTANT)
    Q_PROPERTY(bool closeable READ isCloseable CONSTANT)
    Q_PROPERTY(bool minimizable READ isMinimizable CONSTANT)
    Q_PROPERTY(bool maximizable READ isMaximizable NOTIFY resizableChanged)
    Q_PROPERTY(bool resizeable READ isResizable NOTIFY resizableChanged)
    Q_PROPERTY(bool moveable READ isMovable NOTIFY fullScreenChanged)
    Q_PROPERTY(bool normalWindow READ isNormalWindow CONSTANT)
    Q_PROPERTY(bool dock READ isDock CONSTANT)
    Q_PROPERTY(bool desktopWindow READ isDesktop CONSTANT)
    Q_PROPERTY(bool specialWindow READ isSpecialWindow CONSTANT)
    Q_PROPERTY(bool skipTaskbar READ skipTaskbar NOTIFY hintsChanged)
    Q_PROPERTY(bool skipSwitcher READ skipSwitcher NOTIFY hintsChanged)
    Q_PROPERTY(QRectF frameGeometry READ frameGeometry NOTIFY frameGeometryChanged)
    Q_PROPERTY(qreal x READ x NOTIFY frameGeometryChanged)
    Q_PROPERTY(qreal y READ y NOTIFY frameGeometryChanged)
    Q_PROPERTY(qreal width READ width NOTIFY frameGeometryChanged)
    Q_PROPERTY(qreal height READ height NOTIFY frameGeometryChanged)
    Q_PROPERTY(KWin::Window *transientFor READ transientFor NOTIFY transientChanged)
    Q_PROPERTY(bool transient READ isTransient NOTIFY transientChanged)
    Q_PROPERTY(bool move READ isMoving NOTIFY moveChanged)
    Q_PROPERTY(QObject *tile READ tile WRITE setTile NOTIFY tileChanged)

public:
    Window(desk::Desk *desk, uint32_t number, uint32_t process, uint32_t level, uint32_t hints);

    uint32_t number() const;
    QUuid internalId() const;
    int pid() const;
    QString caption() const;
    QString resourceName() const;
    QString resourceClass() const;
    QString desktopFileName() const;
    QIcon icon() const;
    bool isActive() const;
    bool isMinimized() const;
    void setMinimized(bool on);
    bool isFullScreen() const;
    void setFullScreen(bool on);
    bool isMaximized() const;
    bool isDeleted() const;
    bool isHidden() const;
    bool keepAbove() const;
    void setKeepAbove(bool on);
    bool keepBelow() const;
    void setKeepBelow(bool on);
    KWin::Output *output() const;
    int stackingOrder() const;
    bool isDialog() const;
    bool isModal() const;
    bool isUnmanaged() const;
    bool isManaged() const;
    bool isClient() const;
    bool isNotification() const;
    bool isCriticalNotification() const;
    int windowType() const;
    bool isCloseable() const;
    bool isMinimizable() const;
    bool isMaximizable() const;
    bool isResizable() const;
    bool isMovable() const;
    bool isNormalWindow() const;
    bool isDock() const;
    bool isDesktop() const;
    bool isSpecialWindow() const;
    bool skipTaskbar() const;
    bool skipSwitcher() const;
    QRectF frameGeometry() const;
    qreal x() const;
    qreal y() const;
    qreal width() const;
    qreal height() const;
    KWin::Window *transientFor() const;
    bool isTransient() const;
    bool isMoving() const;
    QObject *tile() const;
    void setTile(QObject *tile);
    uint32_t tileEdges() const;
    uint32_t states() const;
    bool seen() const;

    Q_INVOKABLE void closeWindow();
    Q_INVOKABLE void setMaximize(bool vertically, bool horizontally);

    void update(uint32_t level, uint32_t hints);
    void setCaption(const QString &caption);
    void setApp(const QString &app);
    void setIconName(const QString &name);
    void setIconPicture(const QImage &picture);
    void setParentNumber(uint32_t parent);
    void setStates(uint32_t states);
    void setPlace(const QRectF &place);
    void markDeleted();

Q_SIGNALS:
    void captionChanged();
    void windowClassChanged();
    void desktopFileNameChanged();
    void iconChanged();
    void activeChanged();
    void minimizedChanged();
    void keepAboveChanged();
    void keepBelowChanged();
    void stackingOrderChanged();
    void maximizedChanged();
    void fullScreenChanged();
    void resizableChanged();
    void deletedChanged();
    void hintsChanged();
    void frameGeometryChanged(const QRectF &oldGeometry);
    void transientChanged();
    void tileChanged();
    void moveChanged();
    void statesChanged();

private:
    void ask(uint32_t state, bool on);

    desk::Desk *m_desk;
    uint32_t m_number;
    uint32_t m_process;
    uint32_t m_level;
    uint32_t m_hints;
    uint32_t m_states = desk::Unseen;
    uint32_t m_parent = 0;
    QString m_program;
    QString m_app;
    QString m_caption;
    void chooseIcon();

    QIcon m_icon;
    QString m_iconName;
    QImage m_iconPicture;
    QRectF m_place;
    std::unique_ptr<Tile> m_tile;
    bool m_deleted = false;
};
}
