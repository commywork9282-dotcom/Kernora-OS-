// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "keys.h"
#include "stage.h"

#include <KConfigGroup>

#include <QAbstractItemModel>
#include <QKeySequence>
#include <QMap>
#include <QPointer>
#include <QQmlEngine>
#include <QRect>
#include <QTimer>

#include <array>
#include <memory>
#include <optional>
#include <vector>

class QAction;
class QQuickWindow;
class QRasterWindow;

namespace KWin
{
class TabBox;

class SwitcherModel final : public QAbstractItemModel
{
    Q_OBJECT

public:
    enum Role {
        CaptionRole = Qt::UserRole + 1,
        DesktopNameRole,
        IconRole,
        MinimizedRole,
        WindowIdRole,
        CloseableRole,
    };

    explicit SwitcherModel(TabBox &box);
    QVariant data(const QModelIndex &index, int role) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    int rowCount(const QModelIndex &parent = {}) const override;
    QModelIndex parent(const QModelIndex &child) const override;
    QModelIndex index(int row, int column, const QModelIndex &parent = {}) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE QString longestCaption() const;
    Q_INVOKABLE void close(int row);
    Q_INVOKABLE void activate(int row);

    const QList<QPointer<Window>> &windows() const;
    void setWindows(const QList<Window *> &windows);

private:
    TabBox &m_box;
    QList<QPointer<Window>> m_windows;
};

class Switcher : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QAbstractItemModel *model READ model NOTIFY modelChanged)
    Q_PROPERTY(QRect screenGeometry READ screenGeometry NOTIFY screenGeometryChanged)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(bool allDesktops READ isAllDesktops NOTIFY allDesktopsChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(bool noModifierGrab READ noModifierGrab NOTIFY noModifierGrabChanged)
    Q_PROPERTY(bool compositing READ compositing CONSTANT)
    Q_PROPERTY(bool automaticallyHide READ automaticallyHide WRITE setAutomaticallyHide NOTIFY automaticallyHideChanged)
    Q_PROPERTY(QObject *item READ item WRITE setItem NOTIFY itemChanged)
    Q_CLASSINFO("DefaultProperty", "item")

public:
    explicit Switcher(QObject *parent = nullptr);

    QAbstractItemModel *model() const;
    void setModel(QAbstractItemModel *model);
    QRect screenGeometry() const;
    bool isVisible() const;
    void setVisible(bool visible);
    bool isAllDesktops() const;
    void setAllDesktops(bool all);
    int currentIndex() const;
    void setCurrentIndex(int index);
    bool noModifierGrab() const;
    void setNoModifierGrab(bool on);
    bool compositing() const;
    bool automaticallyHide() const;
    void setAutomaticallyHide(bool on);
    QObject *item() const;
    void setItem(QObject *item);

Q_SIGNALS:
    void modelChanged();
    void screenGeometryChanged();
    void visibleChanged();
    void allDesktopsChanged();
    void currentIndexChanged(int index);
    void noModifierGrabChanged();
    void automaticallyHideChanged();
    void itemChanged();
    void aboutToShow();
    void aboutToHide();

private:
    QAbstractItemModel *m_model = nullptr;
    QObject *m_item = nullptr;
    int m_index = 0;
    bool m_visible = false;
    bool m_all = false;
    bool m_noModifierGrab = false;
    bool m_hides = true;
};

class TabBox final : public QObject, private desk::KeyTaker
{
    Q_OBJECT

public:
    enum Mode {
        Windows,
        WindowsAlternative,
        Application,
        ApplicationAlternative,
    };

    TabBox(Stage &stage, QQmlEngine &engine);
    ~TabBox() override;
    static TabBox *get();

    void bind(Mode mode, bool forward, QAction *action);
    void walk(Mode mode, bool forward);
    void reconfigure();

    int index() const;
    void setIndex(int index);
    void choose(int index);

Q_SIGNALS:
    void indexChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class Direction {
        Steady,
        Forward,
        Backward,
    };
    enum Applications {
        AllWindows,
        OnePerApplication,
        CurrentApplication,
    };
    enum Minimised {
        MinimisedToo,
        NotMinimised,
        OnlyMinimised,
    };
    enum Screens {
        AnyScreen,
        ThisScreen,
        OtherScreens,
    };
    struct Config {
        int applications = AllWindows;
        int minimised = MinimisedToo;
        int screens = AnyScreen;
        bool minimisedLast = false;
        bool stackingOrder = false;
        bool desktop = false;
        bool shown = true;
        QString layout;
    };
    class Fence;

    static bool same(const Window &one, const Window &other);
    static bool wantsFocus(const Window &window);
    static Config read(const KConfigGroup &group);
    Config config() const;
    Window *addable(Window *window, const QList<Window *> &list) const;
    void learn(Window *window, bool first);
    void collect(bool again);
    void reset(bool again);
    void step(bool forward);
    int next(bool forward) const;
    void showSoon();
    void show();
    void hide();
    void close();
    void accept(bool closing);
    QObject *load(const QString &layout);
    QQuickWindow *window() const;
    Switcher *switcher() const;
    void raiseFences();
    void turnWheel(int delta);

    void key(QKeyEvent &event) override;
    void modifiers(Qt::KeyboardModifiers now) override;
    void keysLost() override;
    static Direction match(const QKeyEvent &event, const QKeySequence &forward, const QKeySequence &backward);
    QKeySequence sequence(Mode mode, bool forward) const;

    Stage &m_stage;
    QQmlEngine &m_engine;
    SwitcherModel m_model;
    QList<QPointer<Window>> m_used;
    std::array<std::array<QPointer<QAction>, 2>, 4> m_actions;
    Config m_main;
    Config m_other;
    Mode m_mode = Windows;
    QTimer m_delay;
    int m_delayTime = 90;
    int m_index = 0;
    int m_wheel = 0;
    bool m_held = false;
    bool m_waiting = false;
    bool m_shown = false;
    Qt::KeyboardModifiers m_needed;
    QMap<QString, QObject *> m_loaded;
    QPointer<QObject> m_item;
    std::vector<std::unique_ptr<Fence>> m_fences;
};
}
