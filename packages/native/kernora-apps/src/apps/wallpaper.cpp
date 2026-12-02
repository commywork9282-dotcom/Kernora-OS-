// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "host.h"

#include "appiconsync.h"

#include <QCache>
#include <QMutex>
#include <QMutexLocker>
#include <QQmlEngine>
#include <QQuickImageProvider>

namespace
{
class IconPreview : public QQuickImageProvider
{
public:
    IconPreview()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override
    {
        const QString key = id.section(QLatin1Char('?'), 0, 0);
        const QStringList parts = key.split(QLatin1Char('/'));
        QImage image;
        if (parts.size() == 4) {
            QMutexLocker lock(&m_mutex);
            if (QImage *cached = m_cache.object(id)) {
                image = *cached;
            } else {
                image = AppIconSync::preview(parts.at(3), parts.at(0), parts.at(1), parts.at(2) == QLatin1String("dark"));
                m_cache.insert(id, new QImage(image), std::max<qsizetype>(1, image.sizeInBytes() / 1024));
            }
        }
        if (size) {
            *size = image.size();
        }
        if (!image.isNull() && requestedSize.isValid() && !requestedSize.isEmpty() && requestedSize != image.size()) {
            image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        return image;
    }

private:
    QMutex m_mutex;
    QCache<QString, QImage> m_cache{32 * 1024};
};

void setup(QQmlEngine &engine)
{
    engine.addImageProvider(QStringLiteral("appicon"), new IconPreview);
}
}

static KLocalizedString displayName()
{
    return ki18nc("@title application name", "Wallpaper & style");
}

int main(int argc, char **argv)
{
    static const Kernora::Application application{"kernora-wallpaper", "org.kernora.wallpaper", "wallpaper", "preferences-desktop-wallpaper", true, setup};
    return Kernora::run(argc, argv, application, displayName);
}
