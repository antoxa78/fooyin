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

#include "notificationwindow.h"

#include "notificationartwork.h"

#include <core/coresettings.h>
#include <core/player/playercontroller.h>
#include <gui/guiconstants.h>
#include <gui/iconloader.h>
#include <gui/widgets/slider.h>
#include <utils/audioutils.h>
#include <utils/settings/settingsmanager.h>

#include <QApplication>
#include <QColor>
#include <QCursor>
#include <QFont>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QScreen>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace Fooyin::Notify {
namespace {
constexpr auto PreviousActionId  = "previous";
constexpr auto PlayPauseActionId = "play-pause";
constexpr auto NextActionId      = "next";

constexpr int WindowWidth    = 384;
constexpr int ArtworkSize    = 88;
constexpr int ControlSize    = 30;
constexpr int LabelWidth     = 254;
constexpr int DefaultTimeout = 5000;

QIcon symbolIcon(const QString& iconName)
{
    const QIcon source = Gui::iconFromTheme(iconName);
    if(source.isNull()) {
        return {};
    }

    const QPixmap pixmap = source.pixmap(64, 64);
    QPixmap tinted{pixmap.size()};
    tinted.fill(Qt::transparent);

    QPainter painter{&tinted};
    painter.drawPixmap(0, 0, pixmap);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(tinted.rect(), QColor{245, 245, 248});
    painter.end();

    return QIcon{tinted};
}

QIcon symbolIcon(const char* iconName)
{
    return symbolIcon(QString::fromLatin1(iconName));
}

QToolButton* createControlButton(QWidget* parent)
{
    auto* button = new QToolButton(parent);
    button->setFixedSize(ControlSize, ControlSize);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::NoFocus);
    button->setIconSize({16, 16});
    button->setStyleSheet(
        u"QToolButton { background-color: rgba(255, 255, 255, 36); border: 1px solid rgba(255, 255, 255, 24); "
        "border-radius: %1px; }"
        u"QToolButton:hover { background-color: rgba(255, 255, 255, 60); }"
        u"QToolButton:pressed { background-color: rgba(255, 255, 255, 82); }"
        u"QToolButton:disabled { background-color: rgba(255, 255, 255, 14); }"_s
            .arg(ControlSize / 2));
    return button;
}
} // namespace

class ArtworkWidget : public QWidget
{
public:
    explicit ArtworkWidget(QWidget* parent = nullptr)
        : QWidget{parent}
    {
        setFixedSize(ArtworkSize, ArtworkSize);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

    void setCover(const QPixmap& cover, int maxSize)
    {
        m_artwork = {};
        if(!cover.isNull()) {
            const QImage image = createNotificationArtwork(cover, maxSize);
            if(!image.isNull()) {
                m_artwork = QPixmap::fromImage(image);
            }
        }
        update();
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);

        const QRectF bounds{rect()};
        const QRectF artworkRect = bounds.adjusted(1.0, 1.0, -1.0, -1.0);

        QPainterPath circle;
        circle.addEllipse(artworkRect);

        if(!m_artwork.isNull()) {
            painter.save();
            painter.setClipPath(circle);
            painter.drawPixmap(artworkRect.toRect(), m_artwork);
            painter.restore();

            painter.setPen(QPen{QColor{255, 255, 255, 42}, 1.0});
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(artworkRect);
            return;
        }

        // Default disc artwork, shown when no cover is available.
        painter.setPen(Qt::NoPen);
        QRadialGradient disc{artworkRect.center(), artworkRect.width() / 2.0};
        disc.setColorAt(0.0, QColor{250, 250, 250});
        disc.setColorAt(0.62, QColor{236, 236, 236});
        disc.setColorAt(0.76, QColor{214, 214, 214});
        disc.setColorAt(0.90, QColor{232, 232, 232});
        disc.setColorAt(1.0, QColor{246, 246, 246});
        painter.setBrush(disc);
        painter.drawEllipse(artworkRect);

        const QRectF ringRect = artworkRect.adjusted(artworkRect.width() * 0.34, artworkRect.height() * 0.34,
                                                     -artworkRect.width() * 0.34, -artworkRect.height() * 0.34);
        painter.setBrush(QColor{108, 108, 112});
        painter.drawEllipse(ringRect);

        const QRectF holeRect = artworkRect.adjusted(artworkRect.width() * 0.39, artworkRect.height() * 0.39,
                                                     -artworkRect.width() * 0.39, -artworkRect.height() * 0.39);
        painter.setBrush(QColor{38, 38, 42});
        painter.drawEllipse(holeRect);
    }

private:
    QPixmap m_artwork;
};

NotificationWindow::NotificationWindow(PlayerController* player, SettingsManager* settings, QWidget* parent)
    : QWidget{parent}
    , m_player{player}
    , m_settings{settings}
    , m_artwork{new ArtworkWidget(this)}
    , m_titleLabel{new QLabel(this)}
    , m_artistLabel{new QLabel(this)}
    , m_controlsWidget{new QWidget(this)}
    , m_previousButton{createControlButton(m_controlsWidget)}
    , m_playPauseButton{createControlButton(m_controlsWidget)}
    , m_nextButton{createControlButton(m_controlsWidget)}
    , m_closeButton{new QToolButton(this)}
    , m_volumeIcon{new QLabel(this)}
    , m_volumeSlider{new Slider(Qt::Horizontal, this)}
    , m_hideTimer{new QTimer(this)}
    , m_playPauseActionId{QString::fromLatin1(PlayPauseActionId)}
    , m_canGoPrevious{false}
    , m_canGoNext{false}
    , m_canPlayPause{false}
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFixedWidth(WindowWidth);

    m_hideTimer->setSingleShot(true);
    QObject::connect(m_hideTimer, &QTimer::timeout, this, &QWidget::hide);

    QFont titleFont = m_titleLabel->font();
    titleFont.setPixelSize(16);
    titleFont.setBold(true);
    m_titleLabel->setFont(titleFont);
    m_titleLabel->setTextFormat(Qt::PlainText);
    m_titleLabel->setAlignment(Qt::AlignCenter);
    m_titleLabel->setFixedWidth(LabelWidth);
    m_titleLabel->setFixedHeight(22);
    m_titleLabel->setStyleSheet(u"color: #ffffff;"_s);

    QFont artistFont = m_artistLabel->font();
    artistFont.setPixelSize(12);
    m_artistLabel->setFont(artistFont);
    m_artistLabel->setTextFormat(Qt::PlainText);
    m_artistLabel->setAlignment(Qt::AlignCenter);
    m_artistLabel->setFixedWidth(LabelWidth);
    m_artistLabel->setFixedHeight(18);
    m_artistLabel->setStyleSheet(u"color: #bfc0c8;"_s);

    auto* controlsLayout = new QHBoxLayout(m_controlsWidget);
    controlsLayout->setContentsMargins(0, 2, 0, 2);
    controlsLayout->setSpacing(8);
    controlsLayout->addStretch();
    controlsLayout->addWidget(m_previousButton);
    controlsLayout->addWidget(m_playPauseButton);
    controlsLayout->addWidget(m_nextButton);
    controlsLayout->addStretch();

    m_previousButton->setIcon(symbolIcon(Constants::Icons::Prev));
    m_nextButton->setIcon(symbolIcon(Constants::Icons::Next));
    m_previousButton->setToolTip(tr("Previous track"));
    m_nextButton->setToolTip(tr("Next track"));
    m_closeButton->setToolTip(tr("Dismiss notification"));

    m_closeButton->setFixedSize(20, 20);
    m_closeButton->setIcon(symbolIcon(Constants::Icons::Close));
    m_closeButton->setIconSize({10, 10});
    m_closeButton->setCursor(Qt::PointingHandCursor);
    m_closeButton->setFocusPolicy(Qt::NoFocus);
    m_closeButton->setStyleSheet(
        u"QToolButton { background-color: rgba(255, 255, 255, 24); border: 1px solid rgba(255, 255, 255, 18); "
        "border-radius: 10px; }"
        u"QToolButton:hover { background-color: rgba(255, 255, 255, 52); }"
        u"QToolButton:pressed { background-color: rgba(255, 255, 255, 78); }"_s);
    m_closeButton->hide();
    QObject::connect(m_closeButton, &QToolButton::clicked, this, &NotificationWindow::reset);

    QObject::connect(m_previousButton, &QToolButton::clicked, this, [this] {
        reset();
        Q_EMIT actionInvoked(QString::fromLatin1(PreviousActionId));
    });
    QObject::connect(m_playPauseButton, &QToolButton::clicked, this, [this] {
        Q_EMIT actionInvoked(m_playPauseActionId);
    });
    QObject::connect(m_nextButton, &QToolButton::clicked, this, [this] {
        reset();
        Q_EMIT actionInvoked(QString::fromLatin1(NextActionId));
    });

    m_volumeIcon->setFixedSize(18, 18);
    m_volumeIcon->setAlignment(Qt::AlignCenter);

    m_volumeSlider->setRange(0, 1000);
    m_volumeSlider->setAccessibleName(tr("Volume"));
    QObject::connect(m_volumeSlider, &QSlider::sliderPressed, m_hideTimer, &QTimer::stop);
    QObject::connect(m_volumeSlider, &QSlider::sliderReleased, this, [this] {
        if(m_timeoutMs > 0 && !underMouse() && isVisible()) {
            m_hideTimer->start(m_timeoutMs);
        }
    });
    m_volumeSlider->setFocusPolicy(Qt::NoFocus);
    m_volumeSlider->setFixedHeight(20);
    m_volumeSlider->setCursor(Qt::PointingHandCursor);
    const QColor accent = palette().color(QPalette::Highlight);
    m_volumeSlider->setStyleSheet(
        u"QSlider::groove:horizontal { height: 4px; background: rgba(255, 255, 255, 46); border-radius: 2px; }"
        u"QSlider::sub-page:horizontal { background: %1; border-radius: 2px; }"
        u"QSlider::handle:horizontal { width: 14px; height: 14px; margin: -5px 0; border-radius: 7px; "
        u"background: #ffffff; }"
        u"QSlider::handle:horizontal:disabled { background: rgba(255, 255, 255, 110); }"
        u"QSlider::sub-page:horizontal:disabled { background: rgba(255, 255, 255, 70); }"_s
            .arg(accent.name()));

    QObject::connect(m_volumeSlider, &QSlider::valueChanged, this, [this](int value) {
        if(!m_settings->value<Settings::Core::VolumeControlEnabled>()) {
            return;
        }
        const double position = static_cast<double>(value) / static_cast<double>(m_volumeSlider->maximum());
        const double volume   = Audio::volumeFromPosition(position, Audio::VolumeCurve::LogarithmicDb);
        m_settings->set<Settings::Core::OutputVolume>(std::clamp(volume, 0.0, 1.0));
    });

    auto* volumeLayout = new QHBoxLayout();
    volumeLayout->setContentsMargins(0, 2, 0, 0);
    volumeLayout->setSpacing(6);
    volumeLayout->addWidget(m_volumeIcon);
    volumeLayout->addWidget(m_volumeSlider, 1);

    auto* rightWidget = new QWidget(this);
    rightWidget->setFixedWidth(LabelWidth);
    auto* rightLayout = new QVBoxLayout(rightWidget);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(2);
    rightLayout->addWidget(m_titleLabel, 0, Qt::AlignHCenter);
    rightLayout->addWidget(m_artistLabel, 0, Qt::AlignHCenter);
    rightLayout->addWidget(m_controlsWidget);
    rightLayout->addLayout(volumeLayout);

    auto* mainLayout = new QHBoxLayout(this);
    mainLayout->setContentsMargins(14, 12, 14, 12);
    mainLayout->setSpacing(14);
    mainLayout->addWidget(m_artwork, 0, Qt::AlignVCenter);
    mainLayout->addWidget(rightWidget, 1);

    if(m_player) {
        QObject::connect(m_player, &PlayerController::playStateChanged, this, [this] { updatePlayState(); });
    }
    if(m_settings) {
        m_settings->subscribe<Settings::Core::OutputVolume>(this, [this](double volume) { updateVolume(volume); });
        m_settings->subscribe<Settings::Core::VolumeControlEnabled>(
            this, [this](bool) { updateVolume(m_settings->value<Settings::Core::OutputVolume>()); });
        updateVolume(m_settings->value<Settings::Core::OutputVolume>());
    }

    updatePlayState();
    hide();
}

NotificationWindow::~NotificationWindow()
{
    reset();
}

void NotificationWindow::showNotification(const NotificationRequest& request)
{
    m_hideTimer->stop();

    m_timeoutMs = request.timeoutMs < 0 ? DefaultTimeout : request.timeoutMs;
    setElidedText(m_titleLabel, request.title, LabelWidth - 32);
    setElidedText(m_artistLabel, request.body, LabelWidth - 4);
    m_artistLabel->setVisible(!request.body.trimmed().isEmpty());
    m_artwork->setCover(request.cover, request.maxAlbumArtSize);
    m_closeButton->show();

    m_playPauseActionId = QString::fromLatin1(PlayPauseActionId);
    m_playPauseIconName.clear();
    m_canGoPrevious     = false;
    m_canPlayPause      = false;
    m_canGoNext         = false;

    for(const NotificationAction& action : request.actions) {
        if(action.id == "previous"_L1) {
            m_canGoPrevious = true;
        }
        else if(action.id == m_playPauseActionId) {
            m_canPlayPause = true;
        }
        else if(action.id == "next"_L1) {
            m_canGoNext = true;
        }
    }

    m_controlsWidget->setVisible(!request.actions.isEmpty());
    m_previousButton->setEnabled(m_canGoPrevious);
    m_playPauseButton->setEnabled(m_canPlayPause);
    m_nextButton->setEnabled(m_canGoNext);
    updatePlayState();

    adjustSize();
    m_closeButton->move(width() - m_closeButton->width() - 6, 6);
    m_closeButton->raise();

    const QScreen* targetScreen = QGuiApplication::screenAt(QCursor::pos());
    if(!targetScreen) {
        targetScreen = QGuiApplication::primaryScreen();
    }
    if(targetScreen) {
        const QRect available = targetScreen->availableGeometry();
        move(available.right() - width() - 20, available.bottom() - height() - 20);
    }

    show();
    raise();

    if(m_timeoutMs > 0 && !underMouse() && !m_volumeSlider->isSliderDown()) {
        m_hideTimer->start(m_timeoutMs);
    }
}

void NotificationWindow::enterEvent(QEnterEvent* event)
{
    m_hideTimer->stop();
    QWidget::enterEvent(event);
}

void NotificationWindow::leaveEvent(QEvent* event)
{
    QWidget::leaveEvent(event);
    if(m_timeoutMs > 0 && !m_volumeSlider->isSliderDown() && isVisible()) {
        m_hideTimer->start(m_timeoutMs);
    }
}

void NotificationWindow::reset()
{
    m_timeoutMs = 0;
    m_hideTimer->stop();
    hide();
}

void NotificationWindow::paintEvent(QPaintEvent* /*event*/)
{
    QPainter painter{this};
    painter.setRenderHint(QPainter::Antialiasing);

    const QRectF bounds = QRectF{rect()}.adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal radius  = 18.0;

    painter.setPen(QPen{QColor{255, 255, 255, 28}, 1.0});
    painter.setBrush(QColor{32, 33, 37, 244});
    painter.drawRoundedRect(bounds, radius, radius);
}

void NotificationWindow::updatePlayState()
{
    const bool playing    = m_player && m_player->playState() == Player::PlayState::Playing;
    const QString iconName = QString::fromLatin1(playing ? Constants::Icons::Pause : Constants::Icons::Play);
    if(m_playPauseIconName == iconName) {
        return;
    }

    m_playPauseIconName = iconName;
    m_playPauseButton->setIcon(symbolIcon(iconName));
    m_playPauseButton->setToolTip(playing ? tr("Pause") : tr("Play"));
}

void NotificationWindow::updateVolume(double volume)
{
    const bool enabled   = m_settings->value<Settings::Core::VolumeControlEnabled>();
    const double clamped = std::clamp(volume, 0.0, 1.0);
    const double shown   = enabled ? clamped : 1.0;
    const int value      = static_cast<int>(
        std::lround(Audio::volumeToPosition(shown, Audio::VolumeCurve::LogarithmicDb) * m_volumeSlider->maximum()));

    const QSignalBlocker blocker{m_volumeSlider};
    m_volumeSlider->setValue(value);
    m_volumeSlider->setEnabled(enabled);

    const QString tooltip = enabled ? tr("Volume: %1%").arg(qRound(shown * 100)) : tr("Volume control disabled");
    m_volumeSlider->setToolTip(tooltip);
    m_volumeIcon->setToolTip(tooltip);
    updateVolumeIcon(shown);
}

void NotificationWindow::updateVolumeIcon(double volume)
{
    QString iconName;
    if(volume <= 0.001) {
        iconName = QString::fromLatin1(Constants::Icons::VolumeMute);
    }
    else if(volume >= 0.4) {
        iconName = QString::fromLatin1(Constants::Icons::VolumeHigh);
    }
    else if(volume >= 0.2) {
        iconName = QString::fromLatin1(Constants::Icons::VolumeMed);
    }
    else {
        iconName = QString::fromLatin1(Constants::Icons::VolumeLow);
    }

    if(m_volumeIconName == iconName) {
        return;
    }

    m_volumeIconName = iconName;
    m_volumeIcon->setPixmap(symbolIcon(iconName).pixmap(16, 16));
}

void NotificationWindow::setElidedText(QLabel* label, const QString& text, int maxWidth)
{
    const QString singleLine = QString{text}.replace(u'\n', u' ').simplified();
    const QString elided     = label->fontMetrics().elidedText(singleLine, Qt::ElideRight, maxWidth);
    label->setText(elided);
    label->setToolTip(elided == singleLine ? QString{} : singleLine.toHtmlEscaped());
}
} // namespace Fooyin::Notify
