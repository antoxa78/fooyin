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

#include "playervisualiser.h"

#include <core/engine/enginecontroller.h>
#include <core/engine/levelframe.h>

#include <QAction>
#include <QActionGroup>
#include <QColor>
#include <QContextMenuEvent>
#include <QHideEvent>
#include <QJsonObject>
#include <QLinearGradient>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QPalette>
#include <QPen>
#include <QResizeEvent>
#include <QShowEvent>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace Fooyin {
namespace {
constexpr int VisualiserHeight      = 22;
constexpr int SeparatorPadding      = 4;
constexpr int MinVisualiserWidth    = 48;
constexpr int DefaultVisualiserWidth = 112;
constexpr int MaxVisualiserWidth    = 660;
constexpr int UpdateIntervalMs      = 33;

constexpr int SpectrumFftSize   = 4096;
constexpr double MinFrequencyHz = 50.0;
constexpr double MaxFrequencyHz = 16000.0;
constexpr int SpectrumBarWidth  = 2;
constexpr int SpectrumBarGap    = 1;
constexpr int SpectrumMinBands  = 8;
constexpr int SpectrumMaxBands  = 256;
constexpr int SpectrumPadding   = 2;
constexpr int VuBarCount        = 2;

constexpr float MinDb                      = -60.0F;
constexpr float MaxDb                      = 0.0F;
constexpr float DbRange                    = MaxDb - MinDb;
constexpr float SpectrumFalloffDbPerSecond = 42.0F;
constexpr float VuFalloffDbPerSecond       = 24.0F;

QColor mixColours(const QColor& from, const QColor& to, qreal amount)
{
    const qreal t = std::clamp(amount, 0.0, 1.0);
    return QColor::fromRgbF(from.redF() + ((to.redF() - from.redF()) * t),
                            from.greenF() + ((to.greenF() - from.greenF()) * t),
                            from.blueF() + ((to.blueF() - from.blueF()) * t),
                            from.alphaF() + ((to.alphaF() - from.alphaF()) * t));
}

float linearToScale(float linear)
{
    static constexpr float MinLinear = 1.0e-9F;
    const float db                   = 20.0F * std::log10(std::max(linear, MinLinear));
    return std::clamp((db - MinDb) / DbRange, 0.0F, 1.0F);
}
} // namespace

PlayerVisualiser::PlayerVisualiser(EngineController* engine, QWidget* parent)
    : FyWidget{parent}
    , m_engine{engine}
    , m_engineState{engine ? engine->engineState() : Engine::PlaybackState::Stopped}
{
    setObjectName(u"PlayerVisualiser"_s);
    setMinimumWidth(MinVisualiserWidth);
    setMaximumWidth(MaxVisualiserWidth);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    setToolTip(tr("Right-click to change visualisation"));

    m_updateTimer.setInterval(UpdateIntervalMs);
    m_updateTimer.setTimerType(Qt::PreciseTimer);
    QObject::connect(&m_updateTimer, &QTimer::timeout, this, &PlayerVisualiser::tick);

    if(m_engine) {
        QObject::connect(m_engine, &EngineController::engineStateChanged, this, &PlayerVisualiser::setEngineState);
    }
}

PlayerVisualiser::~PlayerVisualiser() = default;

QString PlayerVisualiser::name() const
{
    return tr("Visualisation");
}

QString PlayerVisualiser::layoutName() const
{
    return u"PlayerVisualiser"_s;
}

void PlayerVisualiser::saveLayoutData(QJsonObject& layout)
{
    layout["Mode"_L1] = static_cast<int>(m_mode);
}

void PlayerVisualiser::loadLayoutData(const QJsonObject& layout)
{
    if(!layout.contains("Mode"_L1)) {
        return;
    }

    const int mode = layout.value("Mode"_L1).toInt(static_cast<int>(Mode::Spectrum));
    if(mode == static_cast<int>(Mode::Spectrum) || mode == static_cast<int>(Mode::VuMeter)
       || mode == static_cast<int>(Mode::Off)) {
        setMode(static_cast<Mode>(mode));
    }
}

void PlayerVisualiser::populateContextMenu(QMenu* menu)
{
    auto* modeMenu  = menu->addMenu(tr("Visualisation"));
    auto* modeGroup = new QActionGroup(modeMenu);
    modeGroup->setExclusive(true);

    const auto addMode = [this, modeMenu, modeGroup](const QString& text, Mode mode) {
        auto* action = new QAction(text, modeGroup);
        action->setCheckable(true);
        action->setChecked(m_mode == mode);
        modeGroup->addAction(action);
        QObject::connect(action, &QAction::triggered, this, [this, mode] { setMode(mode); });
        modeMenu->addAction(action);
    };

    addMode(tr("Spectrum analyzer"), Mode::Spectrum);
    addMode(tr("2 VU meters"), Mode::VuMeter);
    addMode(tr("Off"), Mode::Off);
}

void PlayerVisualiser::setMode(Mode mode)
{
    if(m_mode == mode) {
        return;
    }

    stopAnalysis();
    m_mode = mode;
    startAnalysis();
    update();
}

void PlayerVisualiser::startAnalysis()
{
    if(!m_shown || !m_engine) {
        return;
    }

    if(m_mode == Mode::Spectrum) {
        ensureSpectrumSize();

        if(auto* service = m_engine->visualisationService()) {
            m_session = service->createSession();
            if(m_session) {
                m_session->requestBacklog(1000);
                if(m_engineState == Engine::PlaybackState::Playing) {
                    startUpdateTimer();
                }
            }
        }
    }
    else if(m_mode == Mode::VuMeter) {
        m_levelConnection
            = QObject::connect(m_engine, &EngineController::levelReady, this, &PlayerVisualiser::handleLevelFrame);
    }
}

void PlayerVisualiser::stopAnalysis()
{
    m_updateTimer.stop();
    m_session.reset();
    if(m_levelConnection) {
        QObject::disconnect(m_levelConnection);
        m_levelConnection = {};
    }

    std::ranges::fill(m_spectrumLevels, 0.0F);
    std::ranges::fill(m_spectrumTargets, 0.0F);
    m_vuLevels.fill(0.0F);
}

QSize PlayerVisualiser::sizeHint() const
{
    return {DefaultVisualiserWidth, VisualiserHeight};
}

QSize PlayerVisualiser::minimumSizeHint() const
{
    return {MinVisualiserWidth, VisualiserHeight};
}

void PlayerVisualiser::ensureSpectrumSize()
{
    if(m_mode != Mode::Spectrum) {
        return;
    }

    const int availableWidth = std::max(1, width() - (SeparatorPadding * 2) - (SpectrumPadding * 2));
    const auto bandCount
        = static_cast<size_t>(std::clamp((availableWidth + SpectrumBarGap) / (SpectrumBarWidth + SpectrumBarGap),
                                         SpectrumMinBands, SpectrumMaxBands));
    if(m_spectrumLevels.size() != bandCount) {
        m_spectrumLevels.assign(bandCount, 0.0F);
        m_spectrumTargets.assign(bandCount, 0.0F);
    }
}

QRectF PlayerVisualiser::visualiserRect() const
{
    const qreal contentWidth = std::max(1, width() - (SeparatorPadding * 2));
    const qreal top          = std::max(0, (height() - VisualiserHeight) / 2);
    return {static_cast<qreal>(SeparatorPadding), top, contentWidth, VisualiserHeight};
}

void PlayerVisualiser::contextMenuEvent(QContextMenuEvent* event)
{
    QMenu menu{this};
    populateContextMenu(&menu);
    menu.exec(event->globalPos());
    event->accept();
}

void PlayerVisualiser::hideEvent(QHideEvent* event)
{
    m_shown = false;
    stopAnalysis();
    FyWidget::hideEvent(event);
}

void PlayerVisualiser::showEvent(QShowEvent* event)
{
    FyWidget::showEvent(event);
    if(!m_shown) {
        m_shown = true;
        startAnalysis();
    }
}

void PlayerVisualiser::resizeEvent(QResizeEvent* event)
{
    ensureSpectrumSize();
    FyWidget::resizeEvent(event);
    update();
}

void PlayerVisualiser::paintEvent(QPaintEvent* /*event*/)
{
    QPainter painter{this};

    const QRectF box = visualiserRect();
    const QRectF outerRect = box.adjusted(0.5, 0.5, -0.5, -0.5);

    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen{QColor{12, 14, 17}, 1.0});
    painter.setBrush(QColor{43, 48, 54});
    painter.drawRoundedRect(outerRect, 2.0, 2.0);

    switch(m_mode) {
        case Mode::Spectrum:
            paintSpectrum(painter, box);
            break;
        case Mode::VuMeter:
            paintVuMeters(painter, box);
            break;
        case Mode::Off:
            painter.setPen(QColor{181, 187, 194});
            painter.drawText(box, Qt::AlignCenter | Qt::TextSingleLine, tr("Off"));
            break;
    }
}

void PlayerVisualiser::setEngineState(Engine::PlaybackState state)
{
    m_engineState = state;

    if(m_session) {
        if(state == Engine::PlaybackState::Playing) {
            startUpdateTimer();
        }
        else {
            std::ranges::fill(m_spectrumTargets, 0.0F);
        }
    }
}

void PlayerVisualiser::startUpdateTimer()
{
    if(!m_updateTimer.isActive()) {
        m_elapsedTimer.restart();
        m_updateTimer.start();
    }
}

void PlayerVisualiser::tick()
{
    const auto elapsedMs = static_cast<float>(m_elapsedTimer.restart());
    const float dt       = std::clamp(elapsedMs / 1000.0F, 0.001F, 0.25F);
    bool changed{false};
    bool keepUpdating{false};

    if(m_mode == Mode::Spectrum) {
        keepUpdating = m_engineState == Engine::PlaybackState::Playing;
        if(keepUpdating) {
            updateSpectrumTargets();
        }

        const float falloff = (SpectrumFalloffDbPerSecond / DbRange) * dt;

        for(size_t band{0}; band < m_spectrumLevels.size(); ++band) {
            float& level               = m_spectrumLevels[band];
            const float next           = std::max(m_spectrumTargets[band], level - falloff);
            const float displayedLevel = next >= 0.0005F ? next : 0.0F;
            changed |= displayedLevel != level;
            keepUpdating |= displayedLevel > 0.0F;
            level = displayedLevel;
        }
    }
    else if(m_mode == Mode::VuMeter) {
        const float falloff = (VuFalloffDbPerSecond / DbRange) * dt;
        for(float& level : m_vuLevels) {
            if(level > 0.0F) {
                const float next = level - falloff;
                level            = next >= 0.0005F ? next : 0.0F;
                changed          = true;
                keepUpdating |= level > 0.0F;
            }
        }
    }

    if(changed) {
        update();
    }

    if(!keepUpdating) {
        m_updateTimer.stop();
    }
}

void PlayerVisualiser::updateSpectrumTargets()
{
    const uint64_t currentTimeMs = m_session->currentTimeMs();
    if(currentTimeMs == 0
       || !m_session->getSpectrumWindow(m_spectrumFrame, currentTimeMs, SpectrumFftSize,
                                        VisualisationSession::SpectrumWindowFunction::Hann)
       || !m_spectrumFrame.isValid()) {
        std::ranges::fill(m_spectrumTargets, 0.0F);
        return;
    }

    const auto bins = m_spectrumFrame.bins();
    if(bins.size() < 2) {
        std::ranges::fill(m_spectrumTargets, 0.0F);
        return;
    }

    const double maxFrequency = std::min(MaxFrequencyHz, static_cast<double>(m_spectrumFrame.sampleRate) * 0.5);
    if(maxFrequency <= MinFrequencyHz) {
        std::ranges::fill(m_spectrumTargets, 0.0F);
        return;
    }

    const double binWidth
        = static_cast<double>(m_spectrumFrame.sampleRate) / static_cast<double>(m_spectrumFrame.fftSize);
    const double frequencyRatio = maxFrequency / MinFrequencyHz;
    const int bandCount         = static_cast<int>(m_spectrumTargets.size());

    if(m_bandMapSampleRate != m_spectrumFrame.sampleRate || m_bandMapFftSize != m_spectrumFrame.fftSize
       || static_cast<int>(m_spectrumBandRanges.size()) != bandCount) {
        m_spectrumBandRanges.resize(static_cast<size_t>(bandCount));

        for(int band{0}; band < bandCount; ++band) {
            const double lowFrequency
                = MinFrequencyHz * std::pow(frequencyRatio, static_cast<double>(band) / bandCount);
            const double highFrequency
                = MinFrequencyHz * std::pow(frequencyRatio, static_cast<double>(band + 1) / bandCount);

            const auto startBin
                = std::clamp(static_cast<size_t>(std::floor(lowFrequency / binWidth)), size_t{1}, bins.size() - 1);
            const auto endBin
                = std::clamp(static_cast<size_t>(std::ceil(highFrequency / binWidth)), startBin + 1, bins.size());

            m_spectrumBandRanges[static_cast<size_t>(band)] = {.startBin = startBin, .endBin = endBin};
        }

        m_bandMapSampleRate = m_spectrumFrame.sampleRate;
        m_bandMapFftSize    = m_spectrumFrame.fftSize;
    }

    for(int band{0}; band < bandCount; ++band) {
        const auto [startBin, endBin] = m_spectrumBandRanges[static_cast<size_t>(band)];

        float maxMagnitude{0.0F};
        for(size_t bin{startBin}; bin < endBin; ++bin) {
            maxMagnitude = std::max(maxMagnitude, bins[bin]);
        }

        m_spectrumTargets[static_cast<size_t>(band)] = linearToScale(maxMagnitude);
    }
}

void PlayerVisualiser::handleLevelFrame(const LevelFrame& frame)
{
    if(!m_levelConnection || m_mode != Mode::VuMeter || frame.channelCount <= 0) {
        return;
    }

    bool changed{false};
    for(size_t channel{0}; channel < m_vuLevels.size(); ++channel) {
        const size_t sourceChannel = frame.channelCount == 1 ? 0 : channel;
        const float level          = linearToScale(frame.rms[sourceChannel]);
        if(level > m_vuLevels[channel]) {
            m_vuLevels[channel] = level;
            changed             = true;
        }
    }

    if(changed) {
        startUpdateTimer();
        update();
    }
}

void PlayerVisualiser::paintSpectrum(QPainter& painter, const QRectF& box) const
{
    const int bandCount      = static_cast<int>(m_spectrumLevels.size());
    if(bandCount <= 0) {
        return;
    }

    const int innerLeft   = static_cast<int>(box.left()) + SpectrumPadding;
    const int innerTop    = static_cast<int>(box.top()) + SpectrumPadding;
    const int innerWidth  = static_cast<int>(box.width()) - (SpectrumPadding * 2);
    const int innerHeight = VisualiserHeight - (SpectrumPadding * 2);
    const int totalBarsWidth = (bandCount * SpectrumBarWidth) + ((bandCount - 1) * SpectrumBarGap);
    const int xOffset        = innerLeft + ((innerWidth - totalBarsWidth) / 2);
    const int bottom         = innerTop + innerHeight;

    QColor highlight = palette().color(QPalette::Highlight);
    if(!highlight.isValid()) {
        highlight = QColor{48, 140, 198};
    }

    const QColor bottomColour = mixColours(QColor{93, 148, 201}, highlight, 0.12);
    const QColor topColour    = mixColours(QColor{224, 231, 238}, highlight, 0.08);

    QLinearGradient gradient{0.0, static_cast<qreal>(bottom), 0.0, static_cast<qreal>(innerTop)};
    gradient.setColorAt(0.0, bottomColour);
    gradient.setColorAt(1.0, topColour);

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(Qt::NoPen);
    painter.setBrush(gradient);

    for(int band{0}; band < bandCount; ++band) {
        const float level = m_spectrumLevels[static_cast<size_t>(band)];
        int barHeight     = static_cast<int>(std::round(level * static_cast<float>(innerHeight)));
        if(level > 0.0F) {
            barHeight = std::max(1, barHeight);
        }
        if(barHeight <= 0) {
            continue;
        }
        barHeight = std::min(barHeight, innerHeight);

        const int x = xOffset + (band * (SpectrumBarWidth + SpectrumBarGap));
        painter.drawRect(QRect{x, bottom - barHeight, SpectrumBarWidth, barHeight});
    }

    painter.restore();
}

void PlayerVisualiser::paintVuMeters(QPainter& painter, const QRectF& box) const
{
    const int innerLeft   = static_cast<int>(box.left()) + SpectrumPadding;
    const int innerTop    = static_cast<int>(box.top()) + SpectrumPadding;
    const int innerWidth  = static_cast<int>(box.width()) - (SpectrumPadding * 2);
    const int innerHeight = VisualiserHeight - (SpectrumPadding * 2);
    constexpr int BarGap  = 2;
    const int barHeight   = (innerHeight - BarGap) / VuBarCount;
    const qreal barWidth  = static_cast<qreal>(innerWidth);

    QLinearGradient gradient{static_cast<qreal>(innerLeft), 0.0, innerLeft + barWidth, 0.0};
    gradient.setColorAt(0.0, QColor{47, 180, 91});
    gradient.setColorAt(0.55, QColor{74, 193, 92});
    gradient.setColorAt(0.72, QColor{224, 181, 50});
    gradient.setColorAt(0.87, QColor{234, 137, 45});
    gradient.setColorAt(1.0, QColor{222, 71, 60});

    for(int channel{0}; channel < VuBarCount; ++channel) {
        const qreal y
            = static_cast<qreal>(innerTop + (channel * (barHeight + BarGap)));
        const QRectF track{static_cast<qreal>(innerLeft), y, barWidth, static_cast<qreal>(barHeight)};

        painter.save();
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor{18, 21, 25});
        painter.drawRoundedRect(track, 1.0, 1.0);

        const float level = m_vuLevels[channel];
        if(level > 0.0F) {
            const qreal fillWidth = std::max<qreal>(1.0, track.width() * static_cast<qreal>(level));

            QPainterPath clipPath;
            clipPath.addRoundedRect(track, 1.0, 1.0);
            painter.setClipPath(clipPath);
            painter.fillRect(QRectF{track.left(), track.top(), fillWidth, track.height()}, gradient);
        }

        painter.restore();
    }
}
} // namespace Fooyin

#include "moc_playervisualiser.cpp"
