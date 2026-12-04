// SPDX-FileCopyrightText: 2022-2025 The Android Open Source Project
// SPDX-FileCopyrightText: 2026 Kernora Developers
// SPDX-License-Identifier: Apache-2.0

#include "appicons.h"

#include <QBuffer>
#include <QHash>
#include <QImageReader>
#include <QPainter>
#include <QRegularExpression>
#include <QTransform>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

using namespace AppIcons;

namespace
{
constexpr qreal VisibleFactor = 0.92;
constexpr qreal ExtraInset = 0.25;
constexpr qreal BlurFactor = 1.68 / 48;
constexpr qreal KeyShadowDistance = 1.0 / 48;
constexpr int KeyShadowAlpha = 7;
constexpr int AmbientShadowAlpha = 25;
constexpr qreal PlateBleed = 1.02;
const qreal LegacyScale = std::sqrt(375.0 / 576) * 0.7 / (1 + 2 * ExtraInset);

struct ShapeSpec {
    Shape shape;
    const char *key;
    const char *path;
};

const std::array<ShapeSpec, 5> Shapes{{
    {Shape::Circle, "circle", "M50 0A50 50,0,1,1,50 100A50 50,0,1,1,50 0"},
    {Shape::Square,
     "square",
     "M53.689 0.82 L53.689 .82 C67.434 .82 74.306 .82 79.758 2.978 87.649 6.103 93.897 12.351 97.022 20.242 99.18 25.694 99.18 32.566 99.18 46.311 "
     "V53.689 C99.18 67.434 99.18 74.306 97.022 79.758 93.897 87.649 87.649 93.897 79.758 97.022 74.306 99.18 67.434 99.18 53.689 99.18 H46.311 "
     "C32.566 99.18 25.694 99.18 20.242 97.022 12.351 93.897 6.103 87.649 2.978 79.758 .82 74.306 .82 67.434 .82 53.689 L.82 46.311 C.82 32.566 "
     ".82 25.694 2.978 20.242 6.103 12.351 12.351 6.103 20.242 2.978 25.694 .82 32.566 .82 46.311 .82Z"},
    {Shape::FourSidedCookie,
     "four_sided_cookie",
     "M39.888,4.517C46.338 7.319 53.662 7.319 60.112 4.517L63.605 3C84.733 -6.176 106.176 15.268 97 36.395L95.483 39.888C92.681 46.338 92.681 "
     "53.662 95.483 60.112L97 63.605C106.176 84.732 84.733 106.176 63.605 97L60.112 95.483C53.662 92.681 46.338 92.681 39.888 95.483L36.395 "
     "97C15.267 106.176 -6.176 84.732 3 63.605L4.517 60.112C7.319 53.662 7.319 46.338 4.517 39.888L3 36.395C -6.176 15.268 15.267 -6.176 36.395 3Z"},
    {Shape::SevenSidedCookie,
     "seven_sided_cookie",
     "M 35.209 6.878 C 36.326 5.895 36.884 5.404 37.397 5.006 C 44.82 -0.742 55.18 -0.742 62.603 5.006 C 63.116 5.404 63.674 5.895 64.791 6.878 "
     "C 65.164 7.207 65.351 7.371 65.539 7.529 C 68.167 9.734 71.303 11.248 74.663 11.932 C 74.902 11.981 75.147 12.025 75.637 12.113 C 77.1 "
     "12.375 77.831 12.506 78.461 12.66 C 87.573 14.893 94.032 23.011 94.176 32.412 C 94.186 33.062 94.151 33.805 94.08 35.293 C 94.057 35.791 "
     "94.045 36.04 94.039 36.285 C 93.958 39.72 94.732 43.121 96.293 46.18 C 96.404 46.399 96.522 46.618 96.759 47.056 C 97.467 48.366 97.821 "
     "49.021 98.093 49.611 C 102.032 58.143 99.727 68.266 92.484 74.24 C 91.983 74.653 91.381 75.089 90.177 75.961 C 89.774 76.254 89.572 76.4 "
     "89.377 76.548 C 86.647 78.626 84.477 81.353 83.063 84.483 C 82.962 84.707 82.865 84.936 82.671 85.395 C 82.091 86.766 81.8 87.451 81.51 "
     "88.033 C 77.31 96.44 67.977 100.945 58.801 98.994 C 58.166 98.859 57.451 98.659 56.019 98.259 C 55.54 98.125 55.3 98.058 55.063 97.998 C "
     "51.74 97.154 48.26 97.154 44.937 97.998 C 44.699 98.058 44.46 98.125 43.981 98.259 C 42.549 98.659 41.834 98.859 41.199 98.994 C 32.023 "
     "100.945 22.69 96.44 18.49 88.033 C 18.2 87.451 17.909 86.766 17.329 85.395 C 17.135 84.936 17.038 84.707 16.937 84.483 C 15.523 81.353 "
     "13.353 78.626 10.623 76.548 C 10.428 76.4 10.226 76.254 9.823 75.961 C 8.619 75.089 8.017 74.653 7.516 74.24 C 0.273 68.266 -2.032 58.143 "
     "1.907 49.611 C 2.179 49.021 2.533 48.366 3.241 47.056 C 3.478 46.618 3.596 46.399 3.707 46.18 C 5.268 43.121 6.042 39.72 5.961 36.285 C "
     "5.955 36.04 5.943 35.791 5.92 35.293 C 5.849 33.805 5.814 33.062 5.824 32.412 C 5.968 23.011 12.427 14.893 21.539 12.66 C 22.169 12.506 "
     "22.9 12.375 24.363 12.113 C 24.853 12.025 25.098 11.981 25.337 11.932 C 28.697 11.248 31.833 9.734 34.461 7.529 C 34.649 7.371 34.836 "
     "7.207 35.209 6.878 Z"},
    {Shape::Arch,
     "arch",
     "M50 0C77.614 0 100 22.386 100 50C100 85.471 100 86.476 99.9 87.321 99.116 93.916 93.916 99.116 87.321 99.9 86.476 100 85.471 100 83.46 "
     "100H16.54C14.529 100 13.524 100 12.679 99.9 6.084 99.116 .884 93.916 .1 87.321 0 86.476 0 85.471 0 83.46L0 50C0 22.386 22.386 0 50 0Z"},
}};

using Mask = std::vector<float>;

QPainterPath parse(const char *data)
{
    static const QRegularExpression token(QStringLiteral("[MLHVCZ]|[-+]?(?:\\d+\\.?\\d*|\\.\\d+)(?:[eE][-+]?\\d+)?"));
    QPainterPath path;
    QChar command;
    std::vector<qreal> args;
    auto matches = token.globalMatch(QString::fromLatin1(data));
    while (matches.hasNext()) {
        const QString item = matches.next().captured(0);
        if (item.size() == 1 && item.at(0).isLetter()) {
            command = item.at(0);
            args.clear();
            if (command == QLatin1Char('Z')) {
                path.closeSubpath();
            }
            continue;
        }
        args.push_back(item.toDouble());
        const QPointF current = path.currentPosition();
        if (command == QLatin1Char('M') && args.size() == 2) {
            path.moveTo(args[0], args[1]);
            command = QLatin1Char('L');
        } else if (command == QLatin1Char('L') && args.size() == 2) {
            path.lineTo(args[0], args[1]);
        } else if (command == QLatin1Char('H') && args.size() == 1) {
            path.lineTo(args[0], current.y());
        } else if (command == QLatin1Char('V') && args.size() == 1) {
            path.lineTo(current.x(), args[0]);
        } else if (command == QLatin1Char('C') && args.size() == 6) {
            path.cubicTo(args[0], args[1], args[2], args[3], args[4], args[5]);
        } else {
            continue;
        }
        args.clear();
    }
    return path;
}

const ShapeSpec &spec(Shape shape)
{
    for (const ShapeSpec &item : Shapes) {
        if (item.shape == shape) {
            return item;
        }
    }
    return Shapes.front();
}

QRectF visibleRect()
{
    const qreal size = Size * VisibleFactor;
    return QRectF((Size - size) / 2, (Size - size) / 2, size, size);
}

QRectF layerRect()
{
    const QRectF visible = visibleRect();
    const qreal pad = visible.width() * ExtraInset;
    return visible.adjusted(-pad, -pad, pad, pad);
}

QImage canvas(int size = Size)
{
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    return image;
}

void begin(QPainter &painter)
{
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setPen(Qt::NoPen);
}

QImage shapeMask(Shape shape, const QRectF &rect, int size)
{
    QImage mask = canvas(size);
    QPainter painter(&mask);
    begin(painter);
    painter.setBrush(Qt::black);
    painter.drawPath(shapePath(shape, rect));
    painter.end();
    return mask;
}

Mask blur(const Mask &mask, int size, qreal sigma)
{
    const int radius = int(std::ceil(sigma * 3));
    std::vector<float> kernel(2 * radius + 1);
    float total = 0;
    for (int i = -radius; i <= radius; ++i) {
        kernel[i + radius] = float(std::exp(-0.5 * i * i / (sigma * sigma)));
        total += kernel[i + radius];
    }
    for (float &weight : kernel) {
        weight /= total;
    }
    Mask pass(mask.size(), 0.0f);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float value = 0;
            for (int i = std::max(-radius, -x); i <= std::min(radius, size - 1 - x); ++i) {
                value += kernel[i + radius] * mask[y * size + x + i];
            }
            pass[y * size + x] = value;
        }
    }
    Mask result(mask.size(), 0.0f);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float value = 0;
            for (int i = std::max(-radius, -y); i <= std::min(radius, size - 1 - y); ++i) {
                value += kernel[i + radius] * pass[(y + i) * size + x];
            }
            result[y * size + x] = value;
        }
    }
    return result;
}

float sample(const Mask &mask, int size, int x, qreal y)
{
    const int top = int(std::floor(y));
    const float t = float(y - top);
    const auto at = [&](int row) {
        return row < 0 || row >= size ? 0.0f : mask[row * size + x];
    };
    return at(top) * (1 - t) + at(top + 1) * t;
}

QImage shadowLayer(Shape shape)
{
    static QHash<int, QImage> cache;
    const auto cached = cache.constFind(int(shape));
    if (cached != cache.constEnd()) {
        return *cached;
    }
    const int offset = std::max(int(std::ceil(BlurFactor * Size)), int(std::lround(Size * (1 - VisibleFactor) / 2)));
    const qreal drawn = Size - offset * 2;
    const QImage outline = shapeMask(shape, QRectF(offset, offset, drawn, drawn), Size);
    Mask alpha(Size * Size);
    for (int y = 0; y < Size; ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(outline.constScanLine(y));
        for (int x = 0; x < Size; ++x) {
            alpha[y * Size + x] = qAlpha(line[x]) / 255.0f;
        }
    }
    const Mask blurred = blur(alpha, Size, 0.57735 * BlurFactor * Size + 0.5);
    const qreal shift = KeyShadowDistance * Size;
    QImage layer = canvas();
    for (int y = 0; y < Size; ++y) {
        auto *line = reinterpret_cast<QRgb *>(layer.scanLine(y));
        for (int x = 0; x < Size; ++x) {
            const float ambient = blurred[y * Size + x] * AmbientShadowAlpha / 255.0f;
            const float key = sample(blurred, Size, x, y - shift) * KeyShadowAlpha / 255.0f;
            const float value = key + ambient * (1 - key);
            line[x] = qRgba(0, 0, 0, std::clamp(int(std::lround(value * 255)), 0, 255));
        }
    }
    cache.insert(int(shape), layer);
    return layer;
}

QRect bounds(const QImage &image, int threshold)
{
    int left = image.width();
    int top = image.height();
    int right = -1;
    int bottom = -1;
    for (int y = 0; y < image.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(line[x]) > threshold) {
                left = std::min(left, x);
                right = std::max(right, x);
                top = std::min(top, y);
                bottom = std::max(bottom, y);
            }
        }
    }
    return right < 0 ? QRect() : QRect(QPoint(left, top), QPoint(right, bottom));
}

bool squarish(const QRect &box)
{
    return !box.isEmpty() && qreal(std::min(box.width(), box.height())) / std::max(box.width(), box.height()) > 0.9;
}

bool isRound(const QImage &image, const QRect &box)
{
    if (!squarish(box)) {
        return false;
    }
    const qreal cx = box.width() / 2.0;
    const qreal cy = box.height() / 2.0;
    const qreal r = std::min(box.width(), box.height()) / 2.0;
    qreal inside = 0;
    qreal outside = 0;
    int insideCount = 0;
    int outsideCount = 0;
    for (int y = 0; y < box.height(); y += 2) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(box.top() + y));
        for (int x = 0; x < box.width(); x += 2) {
            const qreal distance = std::hypot(x + 0.5 - cx, y + 0.5 - cy);
            const qreal alpha = qAlpha(line[box.left() + x]) / 255.0;
            if (distance < r * 0.94) {
                inside += alpha;
                ++insideCount;
            } else if (distance > r * 1.04) {
                outside += alpha;
                ++outsideCount;
            }
        }
    }
    return inside / std::max(1, insideCount) > 0.97 && outside / std::max(1, outsideCount) < 0.08;
}

bool uniformEdge(const QImage &crop, Plate kind, QColor &colour)
{
    std::vector<QRgb> samples;
    const int w = crop.width();
    const int h = crop.height();
    for (int y = 0; y < h; y += 2) {
        const auto *line = reinterpret_cast<const QRgb *>(crop.constScanLine(y));
        for (int x = 0; x < w; x += 2) {
            if (qAlpha(line[x]) < 220) {
                continue;
            }
            bool edge = false;
            if (kind == Plate::Circle) {
                const qreal distance = std::hypot(x - w / 2.0, y - h / 2.0) / (std::min(w, h) / 2.0);
                edge = distance > 0.8 && distance < 0.92;
            } else {
                const qreal margin = qreal(std::min({x, y, w - 1 - x, h - 1 - y})) / std::min(w, h);
                edge = margin > 0.04 && margin < 0.1;
            }
            if (edge) {
                samples.push_back(line[x]);
            }
        }
    }
    if (samples.empty()) {
        return false;
    }
    qreal mean[3] = {0, 0, 0};
    for (QRgb item : samples) {
        mean[0] += qRed(item);
        mean[1] += qGreen(item);
        mean[2] += qBlue(item);
    }
    for (qreal &channel : mean) {
        channel /= samples.size();
    }
    qreal spread = 0;
    for (QRgb item : samples) {
        spread += std::sqrt(std::pow(qRed(item) - mean[0], 2) + std::pow(qGreen(item) - mean[1], 2) + std::pow(qBlue(item) - mean[2], 2));
    }
    if (spread / samples.size() >= 40) {
        return false;
    }
    colour = QColor(qRound(mean[0]), qRound(mean[1]), qRound(mean[2]));
    return true;
}

QImage solid(const QColor &colour)
{
    QImage layer(LayerSize, LayerSize, QImage::Format_ARGB32_Premultiplied);
    layer.fill(colour);
    return layer;
}

QImage centred(const QImage &image, qreal target)
{
    const qreal scale = target / std::max(image.width(), image.height());
    const QSizeF size(image.width() * scale, image.height() * scale);
    QImage layer = canvas(LayerSize);
    QPainter painter(&layer);
    begin(painter);
    painter.drawImage(QRectF(QPointF((LayerSize - size.width()) / 2, (LayerSize - size.height()) / 2), size), image);
    painter.end();
    return layer;
}

QImage tint(const QImage &mono, const QColor &colour)
{
    const QImage alpha = mono.convertToFormat(QImage::Format_Alpha8);
    QImage result(alpha.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < alpha.height(); ++y) {
        const uchar *source = alpha.constScanLine(y);
        auto *line = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 0; x < alpha.width(); ++x) {
            const int a = source[x];
            line[x] = qRgba(colour.red() * a / 255, colour.green() * a / 255, colour.blue() * a / 255, a);
        }
    }
    return result;
}

QImage finish(QImage content, Shape shape)
{
    {
        QPainter painter(&content);
        painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        painter.drawImage(0, 0, shapeMask(shape, visibleRect(), Size));
    }
    QImage result = shadowLayer(shape);
    {
        QPainter painter(&result);
        painter.drawImage(0, 0, content);
    }
    return result.convertToFormat(QImage::Format_ARGB32);
}
}

QStringList AppIcons::shapeKeys()
{
    QStringList keys;
    for (const ShapeSpec &item : Shapes) {
        keys << QLatin1String(item.key);
    }
    return keys;
}

Shape AppIcons::shapeFromKey(const QString &key)
{
    for (const ShapeSpec &item : Shapes) {
        if (key == QLatin1String(item.key)) {
            return item.shape;
        }
    }
    return Shape::Circle;
}

QString AppIcons::shapeKey(Shape shape)
{
    return QLatin1String(spec(shape).key);
}

QPainterPath AppIcons::shapePath(Shape shape, const QRectF &rect)
{
    if (shape == Shape::Circle) {
        QPainterPath circle;
        circle.addEllipse(rect);
        return circle;
    }
    static QHash<int, QPainterPath> parsed;
    auto found = parsed.find(int(shape));
    if (found == parsed.end()) {
        found = parsed.insert(int(shape), parse(spec(shape).path));
    }
    QTransform transform;
    transform.translate(rect.x(), rect.y());
    transform.scale(rect.width() / 100, rect.height() / 100);
    return transform.map(*found);
}

QImage AppIcons::load(const QString &path)
{
    QImageReader reader(path);
    const QSize natural = reader.size();
    if (natural.isValid() && !natural.isEmpty()) {
        reader.setScaledSize(natural.scaled(Size, Size, Qt::KeepAspectRatio));
    }
    QImage image = reader.read();
    if (image.isNull()) {
        return {};
    }
    if (image.width() != Size && image.height() != Size) {
        image = image.scaled(Size, Size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    QImage result = canvas();
    {
        QPainter painter(&result);
        begin(painter);
        painter.drawImage(QPointF((Size - image.width()) / 2, (Size - image.height()) / 2), image);
    }
    return result.convertToFormat(QImage::Format_ARGB32);
}

Plate AppIcons::plate(const QImage &icon)
{
    const QRect box = bounds(icon, 24);
    if (isRound(icon, box)) {
        return Plate::Circle;
    }
    if (squarish(box)) {
        int filled = 0;
        for (int y = box.top(); y <= box.bottom(); ++y) {
            const auto *line = reinterpret_cast<const QRgb *>(icon.constScanLine(y));
            for (int x = box.left(); x <= box.right(); ++x) {
                filled += qAlpha(line[x]) > 200;
            }
        }
        if (qreal(filled) / (box.width() * box.height()) > 0.86) {
            return Plate::Square;
        }
    }
    return Plate::Free;
}

bool AppIcons::plateEdge(const QImage &icon, Plate &kind, QRect &box, QColor &colour)
{
    kind = plate(icon);
    if (kind == Plate::Free) {
        return false;
    }
    box = bounds(icon, 24);
    return uniformEdge(icon.copy(box), kind, colour);
}

Layers AppIcons::wrap(const QImage &icon)
{
    const Plate kind = plate(icon);
    if (kind != Plate::Free) {
        const QImage crop = icon.copy(bounds(icon, 24));
        const QImage foreground = centred(crop, Size * PlateBleed);
        QColor edge;
        if (uniformEdge(crop, kind, edge)) {
            return {solid(edge), foreground, {}, Kind::Adaptive};
        }
    }
    return {solid(Qt::white), centred(icon, LayerSize * LegacyScale), {}, Kind::Legacy};
}

Layers AppIcons::own(const QByteArray &data)
{
    static const QRegularExpression root(QStringLiteral("<svg\\b[^>]*>"));
    static const QRegularExpression disc(QStringLiteral("<circle cx=\"24\" cy=\"24\" r=\"22\" fill=\"(#[0-9A-Fa-f]{6})\"\\s*/>"));
    static const QRegularExpression frame(QStringLiteral("\\s(?:width|height|viewBox)=\"[^\"]*\""));
    QString text = QString::fromUtf8(data);
    const QRegularExpressionMatch opening = root.match(text);
    const QRegularExpressionMatch plate = disc.match(text);
    if (!opening.hasMatch() || !plate.hasMatch() || !opening.captured(0).contains(QLatin1String("viewBox=\"0 0 48 48\""))) {
        return {};
    }
    const QColor container(plate.captured(1));
    QString tag = opening.captured(0);
    tag.remove(frame);
    tag.insert(4, QStringLiteral(" width=\"%1\" height=\"%1\" viewBox=\"-9 -9 66 66\"").arg(LayerSize));
    text.replace(plate.capturedStart(0), plate.capturedLength(0), QString());
    text.replace(opening.capturedStart(0), opening.capturedLength(0), tag);
    QByteArray bytes = text.toUtf8();
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "svg");
    reader.setScaledSize(QSize(LayerSize, LayerSize));
    QImage glyph = reader.read();
    if (glyph.isNull() || !container.isValid()) {
        return {};
    }
    glyph = glyph.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    return {solid(container), glyph, glyph.convertToFormat(QImage::Format_Alpha8), Kind::Adaptive};
}

QImage AppIcons::monochrome(const Layers &layers)
{
    const int size = qRound(Size * 2 / (1 + 2 * ExtraInset));
    QImage flat(size, size, QImage::Format_RGB32);
    flat.fill(Qt::black);
    {
        QPainter painter(&flat);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(QRect(0, 0, size, size), layers.background);
        painter.drawImage(QRect(0, 0, size, size), layers.foreground);
    }
    std::vector<int> pixels(size * size);
    int low = 0xFF;
    int high = 0;
    for (int y = 0; y < size; ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(flat.constScanLine(y));
        for (int x = 0; x < size; ++x) {
            const int value = std::clamp(int(std::lround(0.3333f * (qRed(line[x]) + qGreen(line[x]) + qBlue(line[x])))), 0, 255);
            pixels[y * size + x] = value;
            low = std::min(low, value);
            high = std::max(high, value);
        }
    }
    if (low < high) {
        const float range = float(high - low);
        for (int &p : pixels) {
            p = int(std::lround((p - low) * 0xFF / range));
        }
        for (int &p : pixels) {
            int next;
            if (p > 128) {
                const double coefficient = 1 - double(p - 128) / 128;
                next = 255 - int(coefficient * (255 - p));
            } else {
                const double coefficient = 1 - double(128 - p) / 128;
                next = int(coefficient * p);
            }
            p = std::clamp(next, 0, 255);
        }
    }
    QImage mono(size, size, QImage::Format_Alpha8);
    for (int y = 0; y < size; ++y) {
        uchar *line = mono.scanLine(y);
        for (int x = 0; x < size; ++x) {
            line[x] = uchar(pixels[y * size + x]);
        }
    }
    return mono;
}

QImage AppIcons::standard(const Layers &layers, Shape shape)
{
    QImage content = canvas();
    {
        QPainter painter(&content);
        begin(painter);
        painter.drawImage(layerRect(), layers.background);
        painter.drawImage(layerRect(), layers.foreground);
    }
    return finish(content, shape);
}

QImage AppIcons::themed(const Layers &layers, Shape shape, const Palette &palette)
{
    const QImage mono = layers.monochrome.isNull() ? monochrome(layers) : layers.monochrome;
    QImage content = canvas();
    content.fill(palette.background);
    {
        QPainter painter(&content);
        begin(painter);
        painter.drawImage(layerRect(), tint(mono, palette.foreground));
    }
    return finish(content, shape);
}

QByteArray AppIcons::svg(const QImage &icon)
{
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    icon.save(&buffer, "PNG");
    return QByteArrayLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                             "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" "
                             "width=\"48\" height=\"48\" viewBox=\"0 0 48 48\">\n"
                             "  <image width=\"48\" height=\"48\" xlink:href=\"data:image/png;base64,")
        + png.toBase64() + QByteArrayLiteral("\"/>\n</svg>\n");
}
