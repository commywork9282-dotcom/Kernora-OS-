// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <KConfigWatcher>
#include <QJSValue>
#include <QObject>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

#include <QHash>

#include <functional>
#include <memory>

class QProcess;

class Appearance : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool dark READ dark NOTIFY darkChanged)
    Q_PROPERTY(QString generation READ generation NOTIFY generationChanged)
    Q_PROPERTY(QString colour READ colour NOTIFY colourChanged)
    Q_PROPERTY(QString colourSource READ colourSource NOTIFY colourChanged)
    Q_PROPERTY(QString contrast READ contrast NOTIFY contrastChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(int customHue READ customHue NOTIFY customHueChanged)

public:
    explicit Appearance(QObject *parent = nullptr);

    bool dark() const;
    QString generation() const;
    QString colour() const;
    QString colourSource() const;
    QString contrast() const;
    bool busy() const { return m_busy; }
    int customHue() const;

    Q_INVOKABLE void setDark(bool dark, const QJSValue &callback = QJSValue());
    Q_INVOKABLE void setGeneration(const QString &generation, const QJSValue &callback = QJSValue());
    Q_INVOKABLE void apply(const QString &generation, bool dark, const QJSValue &callback = QJSValue());
    Q_INVOKABLE void setColour(const QString &colour, const QJSValue &callback = QJSValue());
    Q_INVOKABLE void setStyle(const QString &colour, bool dark, const QJSValue &callback = QJSValue());
    Q_INVOKABLE void setContrast(const QString &contrast, const QJSValue &callback = QJSValue());
    Q_INVOKABLE QVariantList colours() const;
    Q_INVOKABLE QStringList wallpaperColours(const QString &wallpaper) const;
    Q_INVOKABLE void setWallpaperColour(const QString &colour, const QJSValue &callback = QJSValue());
    Q_INVOKABLE void followWallpaper(const QString &wallpaper, const QJSValue &callback = QJSValue());
    Q_INVOKABLE QStringList fontFamilies(bool monospace) const;
    Q_INVOKABLE QVariantMap customColour(int hue) const;
    Q_INVOKABLE void setCustomHue(int hue);

Q_SIGNALS:
    void darkChanged();
    void generationChanged();
    void colourChanged();
    void contrastChanged();
    void busyChanged();
    void customHueChanged();

private:
    struct Switch;
    void writeTerminalColours(const QString &colour, bool dark) const;
    void setColourSource(const QString &source);
    void applyTheme(const QString &colour, const QString &generation, bool dark, const QJSValue &callback);
    void applyPrepared(const QString &colour, const QString &generation, bool dark, const QJSValue &callback);
    void prepareColour(const QString &colour, const std::function<void(bool)> &done);
    void runGenerator();
    void generatorDone(QProcess *process, const QString &target, bool success);
    QString wantedColour() const;
    QString wantedGeneration() const;
    bool wantedDark() const;
    void runStep(const std::shared_ptr<Switch> &state, int index);

    KConfigWatcher::Ptr m_watcher;
    bool m_busy = false;
    bool m_pending = false;
    QString m_targetColour;
    QString m_targetGeneration;
    bool m_targetDark = true;
    QString m_pendingColour;
    QString m_pendingGeneration;
    bool m_pendingDark = true;
    QJSValue m_pendingCallback;
    QString m_generating;
    QStringList m_generateQueue;
    QHash<QString, QList<std::function<void(bool)>>> m_waiters;
};
