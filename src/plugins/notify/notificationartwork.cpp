/*
 * Fooyin
 * Copyright © 2026, Luke Taylor <luket@pm.me>
 *
 * Fooyin is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Fooyin is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Fooyin.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "notificationartwork.h"

#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

#include <algorithm>
#include <cmath>

namespace Fooyin::Notify {
namespace {
constexpr auto DefaultArtworkSize  = 128;
constexpr auto MinArtworkSize      = 32;
constexpr auto MaxArtworkSize      = 1024;
constexpr auto MinRenderSize       = 64;
constexpr auto MaxBackdropBlurSize = 16;
constexpr qreal ArtworkRadius      = 0.18;
constexpr qreal ArtworkPadding     = 0.08;
constexpr qreal ArtworkInsetRadius = 0.05;

QColor averageColour(const QImage& image)
{
    const QImage sample
        = image.scaled(32, 32, Qt::KeepAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32);

    quint64 red{0};
    quint64 green{0};
    quint64 blue{0};
    quint64 alpha{0};

    for(int y{0}; y < sample.height(); ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(sample.constScanLine(y));
        for(int x{0}; x < sample.width(); ++x) {
            const QRgb pixel      = line[x];
            const int pixelAlpha  = qAlpha(pixel);
            red += static_cast<quint64>(qRed(pixel)) * pixelAlpha;
            green += static_cast<quint64>(qGreen(pixel)) * pixelAlpha;
            blue += static_cast<quint64>(qBlue(pixel)) * pixelAlpha;
            alpha += static_cast<quint64>(pixelAlpha);
        }
    }

    if(alpha == 0) {
        return {64, 64, 68};
    }

    return {static_cast<int>(red / alpha), static_cast<int>(green / alpha), static_cast<int>(blue / alpha)};
}
} // namespace

QImage createNotificationArtwork(const QPixmap& cover, int maxSize)
{
    if(cover.isNull()) {
        return {};
    }

    QImage source = cover.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if(source.isNull()) {
        return {};
    }
    source.setDevicePixelRatio(1.0);

    const int artworkLimit
        = std::clamp(maxSize > 0 ? maxSize : DefaultArtworkSize, MinArtworkSize, MaxArtworkSize);
    const int sourceSize = std::max(source.width(), source.height());
    const int side       = std::clamp(sourceSize, std::min(MinRenderSize, artworkLimit), artworkLimit);

    QImage tile{side, side, QImage::Format_ARGB32_Premultiplied};
    tile.fill(Qt::transparent);

    QPainter painter{&tile};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    const QRectF tileRect{0.0, 0.0, static_cast<qreal>(side), static_cast<qreal>(side)};
    const qreal tileRadius = side * ArtworkRadius;

    QPainterPath tileClip;
    tileClip.addRoundedRect(tileRect, tileRadius, tileRadius);
    painter.setClipPath(tileClip);

    painter.fillRect(tileRect, averageColour(source));

    QImage backdrop = source.scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    const QRect backdropCrop{(backdrop.width() - side) / 2, (backdrop.height() - side) / 2, side, side};
    backdrop = backdrop.copy(backdropCrop.intersected(backdrop.rect()));

    const int blurSize = std::clamp(side / 10, 4, MaxBackdropBlurSize);
    const QImage blurred
        = backdrop.scaled(blurSize, blurSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
              .scaled(side, side, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    painter.drawImage(0, 0, blurred);
    painter.fillRect(tileRect, QColor{0, 0, 0, 36});

    const bool square = std::abs(source.width() - source.height()) <= std::max(source.width(), source.height()) / 50;
    const qreal padding = square ? 0.0 : side * ArtworkPadding;
    const QSizeF available{side - (2.0 * padding), side - (2.0 * padding)};
    const QSizeF fittedSize = QSizeF{source.size()}.scaled(available, Qt::KeepAspectRatio);
    const QRectF targetRect{(side - fittedSize.width()) / 2.0, (side - fittedSize.height()) / 2.0,
                            fittedSize.width(), fittedSize.height()};

    if(square) {
        painter.drawImage(targetRect, source);
    }
    else {
        const qreal insetRadius
            = std::min(side * ArtworkInsetRadius, std::min(targetRect.width(), targetRect.height()) * 0.25);

        QPainterPath foregroundClip;
        foregroundClip.addRoundedRect(targetRect, insetRadius, insetRadius);

        painter.save();
        painter.setClipPath(foregroundClip);
        painter.drawImage(targetRect, source);
        painter.restore();
    }

    painter.end();

    return tile.convertToFormat(QImage::Format_RGBA8888);
}
} // namespace Fooyin::Notify
