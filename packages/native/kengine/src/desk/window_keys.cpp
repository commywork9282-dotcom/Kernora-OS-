// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-3.0-or-later
#include "window_keys.h"

#include "desk.h"
#include "server/ornament.h"
#include "stage.h"

#include <KGlobalAccel>
#include <KGlobalShortcutInfo>
#include <KLocalizedString>

#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace desk
{
namespace
{
constexpr qsizetype mostChoices = 128;
constexpr QLatin1String ownPrefix("_k_session:");
constexpr QSize usualSize(200, 100);

QList<KGlobalShortcutInfo> others(const QKeySequence &keys)
{
    QList<KGlobalShortcutInfo> known = KGlobalAccel::globalShortcutsByKey(keys);
    known.removeIf([](const KGlobalShortcutInfo &info) { return info.uniqueName().startsWith(ownPrefix); });
    return known;
}

bool typing(const QKeySequence &keys)
{
    const QKeyCombination first = keys[0];
    const bool alone = !(first.keyboardModifiers() & ~Qt::KeypadModifier);
    return alone && !(first.key() >= Qt::Key_F1 && first.key() <= Qt::Key_F35) && first.key() < Qt::Key_Back;
}

QList<QKeySequence> choicesOf(const QString &text)
{
    if (!text.contains(QLatin1Char('(')) && !text.contains(QLatin1Char(')')) && !text.contains(QLatin1String(" - "))) {
        return {QKeySequence(text)};
    }
    static const QRegularExpression many(QStringLiteral("(.*\\+)\\((.*)\\)"));
    QList<QKeySequence> choices;
    const auto add = [&](const QString &one) {
        if (const QKeySequence keys(one); !keys.isEmpty() && choices.size() < mostChoices) {
            choices.append(keys);
        }
    };
    const QStringList groups = text.split(QStringLiteral(" - "));
    for (const QString &group : groups) {
        if (const QRegularExpressionMatch match = many.match(group); match.hasMatch()) {
            const QString letters = match.captured(2);
            for (const QChar letter : letters) {
                add(match.captured(1) + letter);
            }
        } else {
            add(group);
        }
    }
    return choices;
}
}

class KeyChooser final : public QDialog
{
public:
    explicit KeyChooser(const QKeySequence &keys)
        : m_keys(keys)
        , m_edit(new QKeySequenceEdit(keys))
        , m_warning(new QLabel)
        , m_buttons(new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Ok))
    {
        auto *clear = new QToolButton;
        clear->setIcon(QIcon::fromTheme(QStringLiteral("edit-clear-locationbar-rtl")));
        auto *row = new QHBoxLayout;
        row->addWidget(m_edit);
        row->addWidget(clear);
        auto *column = new QVBoxLayout(this);
        column->addLayout(row);
        column->addWidget(m_warning);
        column->addWidget(m_buttons);
        m_warning->hide();
        connect(m_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(m_edit, &QKeySequenceEdit::editingFinished, this, &KeyChooser::changed);
        connect(clear, &QToolButton::clicked, this, [this] {
            m_keys = {};
            m_edit->clear();
        });
        m_edit->setFocus();
        setWindowFlags(Qt::Popup);
        setAttribute(Qt::WA_TranslucentBackground);
        resize(usualSize);
    }

    const QKeySequence &keys() const
    {
        return m_keys;
    }

    void accept() override
    {
        if (!m_keys.isEmpty() && m_keys[0] == QKeyCombination(Qt::Key_Escape)) {
            reject();
            return;
        }
        if (!m_keys.isEmpty() && typing(m_keys)) {
            m_keys = {};
        }
        QDialog::accept();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto ornament = kengine::Ornament::read(kengine::Settings::read(kengine::Settings::places("kwinrc")));
        const kengine::Look look = ornament.on ? ornament.looks.resting : kengine::Look();
        const auto shape = [&](qreal inset) {
            QPainterPath path;
            const qreal corner = std::max(look.corner - inset, 0.0);
            path.addRoundedRect(QRectF(rect()).adjusted(inset, inset, -inset, -inset), corner, corner);
            return path;
        };
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillPath(shape(0), palette().window());
        painter.fillPath(shape(0) - shape(look.line), QColor::fromRgbF(look.lineColor.red, look.lineColor.green, look.lineColor.blue, look.lineColor.alpha));
    }

private:
    void changed()
    {
        QKeySequence keys = m_edit->keySequence();
        if (keys == m_keys) {
            return;
        }
        if (keys.isEmpty()) {
            m_keys = keys;
            return;
        }
        if (keys.count() > 1) {
            keys = QKeySequence(keys[0]);
            m_edit->setKeySequence(keys);
        }
        if (const QList<KGlobalShortcutInfo> known = others(keys); !known.isEmpty()) {
            const QString name = keys.toString();
            const KGlobalShortcutInfo &first = known.first();
            m_warning->setText(ki18ndc("kwin", "'%1' is a keyboard shortcut like 'ctrl+w'", "<b>%1</b> is already in use").subs(name).toString());
            m_warning->setToolTip(ki18ndc("kwin", "keyboard shortcut '%1' is used by action '%2' in application '%3'", "<b>%1</b> is used by %2 in %3")
                                      .subs(name)
                                      .subs(first.friendlyName())
                                      .subs(first.componentFriendlyName())
                                      .toString());
            m_warning->show();
            m_edit->setKeySequence(m_keys);
            return;
        }
        m_warning->hide();
        m_buttons->button(QDialogButtonBox::Ok)->setFocus();
        m_keys = keys;
    }

    QKeySequence m_keys;
    QKeySequenceEdit *m_edit;
    QLabel *m_warning;
    QDialogButtonBox *m_buttons;
};

WindowKeys::WindowKeys(Desk &desk)
    : m_desk(desk)
{
    connect(&desk, &Desk::windowKnown, this, [this](KWin::Window *window) {
        connect(window, &KWin::Window::keysGiven, this, [this, window] { give(*window, window->givenKeys()); });
        if (!window->givenKeys().isEmpty()) {
            give(*window, window->givenKeys());
        }
    });
    connect(&desk, &Desk::windowRemoved, this, [this](const KWin::Window *window) {
        drop(window->number());
        if (window == m_window) {
            close();
        }
    });
    connect(&desk, &Desk::virtualDesktopChanged, this, &WindowKeys::close);
    connect(&desk, &Desk::activeChanged, this, [this] {
        if (m_window && !m_window->isActive()) {
            close();
        }
    }, Qt::QueuedConnection);
}

WindowKeys::~WindowKeys() = default;

void WindowKeys::ask(KWin::Window &window)
{
    if (m_chooser) {
        return;
    }
    m_window = &window;
    m_chooser = std::make_unique<KeyChooser>(window.shortcut());
    connect(m_chooser.get(), &QDialog::finished, this, [this](int result) { finish(result == QDialog::Accepted); });
    QPointF at = window.clientGeometry().topLeft();
    const QSize size = m_chooser->sizeHint();
    if (const KWin::Output *output = window.output()) {
        const QRectF screen = output->geometry();
        at.setX(std::min(at.x(), screen.right() - size.width()));
        at.setY(std::min(at.y(), screen.bottom() - size.height()));
    }
    m_chooser->move(at.toPoint());
    m_chooser->show();
}

void WindowKeys::close()
{
    if (m_chooser) {
        m_chooser->reject();
    }
}

void WindowKeys::finish(bool good)
{
    KeyChooser *chooser = m_chooser.release();
    if (good && m_window && !m_window->isDeleted()) {
        give(*m_window, chooser->keys().toString());
        kdp::desk::set_window_keys(m_desk.channel(), m_desk.id(), m_window->number(), m_window->shortcut().toString().toStdString());
        m_desk.flushLater();
    }
    m_window = nullptr;
    chooser->deleteLater();
}

bool WindowKeys::free(const QKeySequence &keys, const KWin::Window &window) const
{
    if (!others(keys).isEmpty()) {
        return false;
    }
    const QList<uint32_t> taken = m_actions.keys();
    return std::ranges::none_of(taken, [&](uint32_t number) {
        const KWin::Window *each = m_desk.window(number);
        return each && each != &window && each->shortcut() == keys;
    });
}

void WindowKeys::give(KWin::Window &window, const QString &keys)
{
    if (keys.isEmpty()) {
        set(window, {});
        return;
    }
    const QList<QKeySequence> choices = choicesOf(keys);
    if (!window.shortcut().isEmpty() && choices.contains(window.shortcut())) {
        return;
    }
    const auto chosen = std::ranges::find_if(choices, [&](const QKeySequence &each) { return !each.isEmpty() && free(each, window); });
    set(window, chosen == choices.end() ? QKeySequence() : *chosen);
}

void WindowKeys::set(KWin::Window &window, const QKeySequence &keys)
{
    if (window.shortcut() == keys) {
        return;
    }
    window.setShortcut(keys);
    if (keys.isEmpty()) {
        drop(window.number());
        return;
    }
    QAction *&action = m_actions[window.number()];
    if (!action) {
        action = new QAction(this);
        action->setProperty("componentName", QStringLiteral("kwin"));
        action->setObjectName(ownPrefix + window.internalId().toString());
        action->setText(ki18nd("kwin", "Activate Window (%1)").subs(window.caption()).toString());
        connect(action, &QAction::triggered, &window, [this, &window] { m_desk.activate(window); });
    }
    KGlobalAccel::self()->setShortcut(action, {keys}, KGlobalAccel::NoAutoloading);
}

void WindowKeys::drop(uint32_t window)
{
    if (QAction *action = m_actions.take(window)) {
        KGlobalAccel::self()->removeAllShortcuts(action);
        delete action;
    }
}
}
