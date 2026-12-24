// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "window_icon.h"

#include <QKeySequence>
#include <QObject>
#include <QPointer>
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
    Undressed = 65536,
    InFreeTile = 131072,
    Moving = 4096,
    DemandsAttention = 8192,
    KeptAbove = 16384,
    KeptBelow = 32768,
    NotResponding = 262144,
    MaximisedAcross = 524288,
    MaximisedAlong = 1048576,
    NotClosable = 2097152,
    NotMovable = 4194304,
    NotMinimisable = 8388608,
    NotMaximisable = 16777216,
    NotFullScreenable = 33554432,
};
inline constexpr uint32_t anyMaximised = Maximised | MaximisedAcross | MaximisedAlong;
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
class VirtualDesktop;
class Window;

class Tile;

class SideTile final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QRectF relativeGeometry READ relativeGeometry NOTIFY absoluteGeometryChanged)
    Q_PROPERTY(QRectF absoluteGeometry READ absoluteGeometry NOTIFY absoluteGeometryChanged)
    Q_PROPERTY(QRectF absoluteGeometryInScreen READ absoluteGeometryInScreen NOTIFY absoluteGeometryChanged)

public:
    explicit SideTile(Window *window);
    QRectF relativeGeometry() const;
    QRectF absoluteGeometry() const;
    QRectF absoluteGeometryInScreen() const;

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
    Q_PROPERTY(QString windowRole READ windowRole NOTIFY windowRoleChanged)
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
    Q_PROPERTY(bool closeable READ isCloseable NOTIFY closeableChanged)
    Q_PROPERTY(bool minimizable READ isMinimizable NOTIFY minimizeableChanged)
    Q_PROPERTY(bool maximizable READ isMaximizable NOTIFY resizableChanged)
    Q_PROPERTY(bool resizeable READ isResizable NOTIFY resizableChanged)
    Q_PROPERTY(bool moveable READ isMovable NOTIFY fullScreenChanged)
    Q_PROPERTY(bool normalWindow READ isNormalWindow CONSTANT)
    Q_PROPERTY(bool dock READ isDock CONSTANT)
    Q_PROPERTY(bool desktopWindow READ isDesktop CONSTANT)
    Q_PROPERTY(bool specialWindow READ isSpecialWindow CONSTANT)
    Q_PROPERTY(bool toolbar READ isToolbar CONSTANT)
    Q_PROPERTY(bool menu READ isMenu CONSTANT)
    Q_PROPERTY(bool utility READ isUtility CONSTANT)
    Q_PROPERTY(bool splash READ isSplash CONSTANT)
    Q_PROPERTY(bool dropdownMenu READ isDropdownMenu CONSTANT)
    Q_PROPERTY(bool popupMenu READ isPopupMenu CONSTANT)
    Q_PROPERTY(bool tooltip READ isTooltip CONSTANT)
    Q_PROPERTY(bool notification READ isNotification CONSTANT)
    Q_PROPERTY(bool criticalNotification READ isCriticalNotification CONSTANT)
    Q_PROPERTY(bool comboBox READ isComboBox CONSTANT)
    Q_PROPERTY(bool dndIcon READ isDragIcon CONSTANT)
    Q_PROPERTY(bool onScreenDisplay READ isOnScreenDisplay CONSTANT)
    Q_PROPERTY(bool appletPopup READ isAppletPopup CONSTANT)
    Q_PROPERTY(bool popupWindow READ isPopupWindow CONSTANT)
    Q_PROPERTY(bool demandsAttention READ demandsAttention NOTIFY demandsAttentionChanged)
    Q_PROPERTY(QList<KWin::VirtualDesktop *> desktops READ desktops WRITE setDesktops NOTIFY desktopsChanged)
    Q_PROPERTY(bool onAllDesktops READ isOnAllDesktops WRITE setOnAllDesktops NOTIFY desktopsChanged)
    Q_PROPERTY(QStringList activities READ activities CONSTANT)
    Q_PROPERTY(int layer READ layer NOTIFY statesChanged)
    Q_PROPERTY(int maximizeMode READ maximizeMode NOTIFY maximizedChanged)
    Q_PROPERTY(bool noBorder READ noBorder WRITE setNoBorder NOTIFY statesChanged)
    Q_PROPERTY(bool fullScreenable READ isFullScreenable CONSTANT)
    Q_PROPERTY(bool moveableAcrossScreens READ isMovableAcrossScreens NOTIFY fullScreenChanged)
    Q_PROPERTY(bool resize READ isResizing NOTIFY moveResizedChanged)
    Q_PROPERTY(QString captionNormal READ captionNormal NOTIFY captionNormalChanged)
    Q_PROPERTY(bool unresponsive READ unresponsive NOTIFY unresponsiveChanged)
    Q_PROPERTY(qreal opacity READ opacity WRITE setOpacity NOTIFY opacityChanged)
    Q_PROPERTY(bool skipTaskbar READ skipTaskbar WRITE setSkipTaskbar NOTIFY skipTaskbarChanged)
    Q_PROPERTY(bool skipPager READ skipTaskbar NOTIFY skipTaskbarChanged)
    Q_PROPERTY(bool skipSwitcher READ skipSwitcher WRITE setSkipSwitcher NOTIFY skipSwitcherChanged)
    Q_PROPERTY(QRectF frameGeometry READ frameGeometry WRITE setFrameGeometry NOTIFY frameGeometryChanged)
    Q_PROPERTY(QRectF clientGeometry READ clientGeometry NOTIFY frameGeometryChanged)
    Q_PROPERTY(QRectF bufferGeometry READ clientGeometry NOTIFY frameGeometryChanged)
    Q_PROPERTY(QRectF rect READ rect NOTIFY frameGeometryChanged)
    Q_PROPERTY(QPointF pos READ pos NOTIFY frameGeometryChanged)
    Q_PROPERTY(QSizeF size READ size NOTIFY frameGeometryChanged)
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
    QString captionNormal() const;
    bool unresponsive() const;
    QString resourceName() const;
    QString resourceClass() const;
    QString windowRole() const;
    QString clientMachine() const;
    QString desktopFileName() const;
    QIcon icon() const;
    const desk::WindowIcon &chosenIcon() const;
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
    bool isX11() const;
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
    bool isMovableAcrossScreens() const;
    bool isNormalWindow() const;
    bool isDock() const;
    bool isDesktop() const;
    bool isSpecialWindow() const;
    bool isLayer() const;
    bool isToolbar() const;
    bool isMenu() const;
    bool isUtility() const;
    bool isSplash() const;
    bool isDropdownMenu() const;
    bool isPopupMenu() const;
    bool isTooltip() const;
    bool isComboBox() const;
    bool isDragIcon() const;
    bool isOnScreenDisplay() const;
    bool isAppletPopup() const;
    bool isPopupWindow() const;
    bool demandsAttention() const;
    QList<KWin::VirtualDesktop *> desktops() const;
    void setDesktops(const QList<KWin::VirtualDesktop *> &desktops);
    bool isOnDesktop(const KWin::VirtualDesktop *desktop) const;
    bool isOnAllDesktops() const;
    void setOnAllDesktops(bool on);
    QStringList activities() const;
    int layer() const;
    int maximizeMode() const;
    bool noBorder() const;
    bool mayBeBare() const;
    void setNoBorder(bool on);
    bool isFullScreenable() const;
    bool isResizing() const;
    qreal opacity() const;
    void setOpacity(qreal opacity);
    void updateOpacity(qreal opacity);
    bool skipTaskbar() const;
    void setSkipTaskbar(bool on);
    bool skipSwitcher() const;
    void setSkipSwitcher(bool on);
    QRectF frameGeometry() const;
    void setFrameGeometry(const QRectF &place);
    QRectF clientGeometry() const;
    QRectF rect() const;
    QPointF pos() const;
    QSizeF size() const;
    qreal x() const;
    qreal y() const;
    qreal width() const;
    qreal height() const;
    KWin::Window *transientFor() const;
    bool isTransient() const;
    bool isMoving() const;
    QObject *tile() const;
    void setTile(QObject *tile);
    void seat(KWin::Tile *tile);
    KWin::Tile *seatedIn() const;
    uint32_t tileEdges() const;
    uint32_t states() const;
    bool seen() const;

    Q_INVOKABLE void closeWindow();
    Q_INVOKABLE void setMaximize(bool vertically, bool horizontally);

    void update(uint32_t level, uint32_t hints);
    void setCaption(const QString &caption);
    void setApp(const QString &app);
    void setClass(const QString &name, const QString &className, const QString &role, const QString &machine);
    void setIconName(const QString &name);
    void setIconPictures(const QList<QImage> &pictures);
    QString colours() const;
    void setColours(const QString &colours);
    QKeySequence shortcut() const { return m_shortcut; }
    void setShortcut(const QKeySequence &shortcut);
    QString givenKeys() const { return m_givenKeys; }
    bool keysFixed() const { return m_keysFixed; }
    void setGivenKeys(const QString &keys, bool fixed);
    void setParentNumber(uint32_t parent);
    void setStates(uint32_t states);
    void setPlace(const QRectF &place);
    void markDeleted();

Q_SIGNALS:
    void captionChanged();
    void captionNormalChanged();
    void unresponsiveChanged(bool unresponsive);
    void windowClassChanged();
    void windowRoleChanged();
    void closeableChanged(bool closeable);
    void minimizeableChanged(bool minimizeable);
    void desktopFileNameChanged();
    void iconChanged();
    void coloursChanged();
    void keysGiven();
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
    void skipTaskbarChanged();
    void opacityChanged(KWin::Window *window, qreal oldOpacity);
    void skipSwitcherChanged();
    void demandsAttentionChanged();
    void desktopsChanged();
    void moveResizedChanged();
    void interactiveMoveResizeStarted();
    void interactiveMoveResizeFinished();
    void closed();
    void frameGeometryChanged(const QRectF &oldGeometry);
    void transientChanged();
    void tileChanged(QObject *tile);
    void moveChanged();
    void statesChanged();

private:
    void ask(uint32_t state, bool on);
    uint32_t kind() const;
    void skip(uint32_t hint, bool on);

    desk::Desk *m_desk;
    uint32_t m_number;
    uint32_t m_process;
    uint32_t m_level;
    uint32_t m_hints;
    uint32_t m_states = desk::Unseen;
    uint32_t m_parent = 0;
    QString m_name;
    QString m_class;
    QString m_role;
    QString m_machine;
    QString m_app;
    QString m_caption;
    desk::WindowIcon chooseIcon() const;
    void refreshIcon();

    desk::WindowIcon m_icon;
    QString m_iconName;
    QList<QImage> m_pictures;
    QString m_colours;
    QKeySequence m_shortcut;
    QString m_givenKeys;
    bool m_keysFixed = false;
    QRectF m_place;
    std::unique_ptr<SideTile> m_side;
    QPointer<Tile> m_tile;
    bool m_deleted = false;
    qreal m_opacity = 1;
};
}
