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

#include "freedesktopnotificationbackend.h"

#include <QApplication>
#include <QDBusPendingReply>
#include <QImage>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

constexpr auto FreedesktopDbusService = "org.freedesktop.Notifications";
constexpr auto FreedesktopDbusPath    = "/org/freedesktop/Notifications";
constexpr auto NotificationIconName   = "org.fooyin.fooyin";
constexpr auto DefaultTimeoutMs       = 5000;

constexpr auto DefaultArtworkSize   = 128;
constexpr auto MinArtworkSize       = 32;
constexpr auto MaxArtworkSize       = 1024;
constexpr auto MinRenderSize        = 64;
constexpr auto MaxBackdropBlurSize  = 16;
constexpr qreal ArtworkRadius       = 0.18;
constexpr qreal ArtworkPadding      = 0.08;
constexpr qreal ArtworkInsetRadius  = 0.05;

namespace {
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
            const QRgb pixel = line[x];
            const int pixelAlpha = qAlpha(pixel);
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

QImage prepareNotificationImage(const QPixmap& cover, int maxSize)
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
        const qreal insetRadius = std::min(side * ArtworkInsetRadius,
                                           std::min(targetRect.width(), targetRect.height()) * 0.25);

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
} // namespace

namespace Fooyin::Notify {
FreedesktopNotificationBackend::FreedesktopNotificationBackend(QObject* parent)
    : NotificationBackend{parent}
    , m_notifications{new OrgFreedesktopNotificationsInterface(QString::fromLatin1(FreedesktopDbusService),
                                                               QString::fromLatin1(FreedesktopDbusPath),
                                                               QDBusConnection::sessionBus(), this)}
    , m_lastNotificationId{0}
{
    QObject::connect(m_notifications, &OrgFreedesktopNotificationsInterface::NotificationClosed, this,
                     &FreedesktopNotificationBackend::notificationClosed);
    QDBusConnection::sessionBus().connect(QString::fromLatin1(FreedesktopDbusService),
                                          QString::fromLatin1(FreedesktopDbusPath),
                                          QString::fromLatin1(FreedesktopDbusService), u"ActionInvoked"_s, this,
                                          // clang-format off
                                          SLOT(notificationActionInvoked(uint,QString)));
    // clang-format on

    if(m_notifications->isValid()) {
        m_capabilities.albumArt = true;
        m_capabilities.timeout  = true;
        queryCapabilities();
    }
}

bool FreedesktopNotificationBackend::isValid() const
{
    return m_notifications->isValid();
}

NotificationCapabilities FreedesktopNotificationBackend::capabilities() const
{
    return m_capabilities;
}

void FreedesktopNotificationBackend::sendNotification(const NotificationRequest& request)
{
    QStringList actions;
    actions.reserve(request.actions.size() * 2);

    for(const auto& action : request.actions) {
        actions << action.id << action.label;
    }

    QString appIcon = QString::fromLatin1(NotificationIconName);
    QVariantMap hints;

    if(!request.cover.isNull()) {
        const QImage image = prepareNotificationImage(request.cover, request.maxAlbumArtSize);
        if(!image.isNull()) {
            const QByteArray imageBytes{reinterpret_cast<const char*>(image.constBits()),
                                        static_cast<int>(image.sizeInBytes())};

            const ImageData imageData{
                .width         = image.width(),
                .height        = image.height(),
                .rowstride     = static_cast<int>(image.bytesPerLine()),
                .hasAlpha      = true,
                .bitsPerSample = 8,
                .channels      = 4,
                .data          = imageBytes,
            };

            hints[u"image-data"_s] = QVariant::fromValue(imageData);
            // Supplying the artwork as the notification icon keeps compact notifications
            // compact while still allowing daemons that show full artwork to use it.
            appIcon.clear();
        }
    }

    const uint32_t replacesId = m_notificationExpiryTimer.isActive() ? m_lastNotificationId : 0;

    auto* watcher
        = new QDBusPendingCallWatcher(m_notifications->Notify(QApplication::applicationDisplayName(), replacesId,
                                                              appIcon, request.title, request.body, actions, hints,
                                                              request.timeoutMs),
                                      this);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, this,
                     &FreedesktopNotificationBackend::notificationCallFinished);

    const int timeoutMs = request.timeoutMs >= 0 ? request.timeoutMs : DefaultTimeoutMs;
    if(timeoutMs > 0) {
        m_notificationExpiryTimer.start(timeoutMs, this);
    }
    else {
        clearActiveNotification();
    }
}

void FreedesktopNotificationBackend::resetIdentities()
{
    clearActiveNotification();
}

void FreedesktopNotificationBackend::timerEvent(QTimerEvent* event)
{
    if(event->timerId() == m_notificationExpiryTimer.timerId()) {
        clearActiveNotification();
        return;
    }

    NotificationBackend::timerEvent(event);
}

void FreedesktopNotificationBackend::clearActiveNotification()
{
    m_notificationExpiryTimer.stop();
    m_lastNotificationId = 0;
}

void FreedesktopNotificationBackend::queryCapabilities()
{
    auto* watcher = new QDBusPendingCallWatcher(m_notifications->asyncCall(u"GetCapabilities"_s), this);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, this,
                     &FreedesktopNotificationBackend::capabilitiesCallFinished);
}

void FreedesktopNotificationBackend::notificationClosed(uint id, uint /*reason*/)
{
    if(id == m_lastNotificationId) {
        clearActiveNotification();
    }
}

void FreedesktopNotificationBackend::notificationActionInvoked(uint id, const QString& actionKey)
{
    if(id != m_lastNotificationId) {
        return;
    }

    clearActiveNotification();
    Q_EMIT actionInvoked(actionKey);
}

void FreedesktopNotificationBackend::capabilitiesCallFinished(QDBusPendingCallWatcher* watcher)
{
    const QDBusPendingReply<QStringList> reply = *watcher;
    if(reply.isError()) {
        qCDebug(NOTIFY) << "Failed to query freedesktop notification capabilities:" << reply.error().message();
    }
    else {
        m_capabilities.playbackControls = reply.value().contains(u"actions"_s);
    }

    watcher->deleteLater();
}

void FreedesktopNotificationBackend::notificationCallFinished(QDBusPendingCallWatcher* watcher)
{
    const QDBusPendingReply<uint> reply = *watcher;
    if(reply.isError()) {
        qCWarning(NOTIFY) << "Failed to send freedesktop notification:" << reply.error().message();
        Q_EMIT notificationSent(false);
    }
    else {
        m_lastNotificationId = reply.value();
        Q_EMIT notificationSent(true);
    }

    watcher->deleteLater();
}
} // namespace Fooyin::Notify
