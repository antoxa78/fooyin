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

#pragma once

#include "notificationbackend.h"

#include <QWidget>

class QLabel;
class QSlider;
class QTimer;
class QToolButton;

namespace Fooyin {
class PlayerController;
class SettingsManager;
}

namespace Fooyin::Notify {
class ArtworkWidget;

class NotificationWindow : public QWidget
{
    Q_OBJECT

public:
    explicit NotificationWindow(PlayerController* player, SettingsManager* settings, QWidget* parent = nullptr);
    ~NotificationWindow() override;

    void showNotification(const NotificationRequest& request);
    void reset();

Q_SIGNALS:
    void actionInvoked(const QString& actionKey);

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void updatePlayState();
    void updateVolume(double volume);
    void updateVolumeIcon(double volume);
    void setElidedText(QLabel* label, const QString& text, int maxWidth);

    PlayerController* m_player;
    SettingsManager* m_settings;

    ArtworkWidget* m_artwork;
    QLabel* m_titleLabel;
    QLabel* m_artistLabel;
    QWidget* m_controlsWidget;
    QToolButton* m_previousButton;
    QToolButton* m_playPauseButton;
    QToolButton* m_nextButton;
    QToolButton* m_closeButton;
    QLabel* m_volumeIcon;
    QSlider* m_volumeSlider;
    QTimer* m_hideTimer;
    int m_timeoutMs{0};
    QString m_playPauseActionId;
    QString m_playPauseIconName;
    QString m_volumeIconName;
    bool m_canGoPrevious;
    bool m_canGoNext;
    bool m_canPlayPause;
};
} // namespace Fooyin::Notify
