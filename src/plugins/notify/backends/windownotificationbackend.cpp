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

#include "windownotificationbackend.h"

#include "../notificationwindow.h"

namespace Fooyin::Notify {
WindowNotificationBackend::WindowNotificationBackend(PlayerController* player, SettingsManager* settings,
                                                     QObject* parent)
    : NotificationBackend{parent}
    , m_window{std::make_unique<NotificationWindow>(player, settings)}
{
    QObject::connect(m_window.get(), &NotificationWindow::actionInvoked, this,
                     &WindowNotificationBackend::actionInvoked);
}

WindowNotificationBackend::~WindowNotificationBackend() = default;

bool WindowNotificationBackend::isValid() const
{
    return true;
}

NotificationCapabilities WindowNotificationBackend::capabilities() const
{
    return {
        .albumArt          = true,
        .playbackControls  = true,
        .timeout           = true,
    };
}

void WindowNotificationBackend::sendNotification(const NotificationRequest& request)
{
    m_window->showNotification(request);
    QMetaObject::invokeMethod(
        this,
        [this] {
            Q_EMIT notificationSent(true);
        },
        Qt::QueuedConnection);
}

void WindowNotificationBackend::resetIdentities()
{
    m_window->reset();
}
} // namespace Fooyin::Notify
