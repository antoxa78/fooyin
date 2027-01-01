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

#include <core/engine/enginedefs.h>
#include <core/engine/visualisationservice.h>
#include <gui/fywidget.h>

#include <QElapsedTimer>
#include <QMetaObject>
#include <QTimer>

#include <array>
#include <cstdint>
#include <vector>

class QContextMenuEvent;
class QHideEvent;
class QJsonObject;
class QMenu;
class QPainter;
class QPaintEvent;
class QResizeEvent;
class QShowEvent;

namespace Fooyin {
class EngineController;
struct LevelFrame;

class PlayerVisualiser : public FyWidget
{
    Q_OBJECT

public:
    enum class Mode : uint8_t
    {
        Spectrum = 0,
        VuMeter,
        Off
    };
    Q_ENUM(Mode)

    explicit PlayerVisualiser(EngineController* engine, QWidget* parent = nullptr);
    ~PlayerVisualiser() override;

    [[nodiscard]] QString name() const override;
    [[nodiscard]] QString layoutName() const override;
    void saveLayoutData(QJsonObject& layout) override;
    void loadLayoutData(const QJsonObject& layout) override;
    void populateContextMenu(QMenu* menu) override;

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void contextMenuEvent(QContextMenuEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void setMode(Mode mode);
    void setEngineState(Engine::PlaybackState state);
    void startAnalysis();
    void stopAnalysis();
    void startUpdateTimer();
    void tick();
    void ensureSpectrumSize();
    void updateSpectrumTargets();
    void handleLevelFrame(const LevelFrame& frame);

    [[nodiscard]] QRectF visualiserRect() const;
    void paintSpectrum(QPainter& painter, const QRectF& box) const;
    void paintVuMeters(QPainter& painter, const QRectF& box) const;

    EngineController* m_engine;
    Engine::PlaybackState m_engineState;
    Mode m_mode{Mode::Spectrum};
    // QWidget::isVisible() can remain true for a minimized window.
    bool m_shown{false};

    VisualisationSessionPtr m_session;
    QMetaObject::Connection m_levelConnection;

    QTimer m_updateTimer;
    QElapsedTimer m_elapsedTimer;

    struct SpectrumBandRange
    {
        size_t startBin{0};
        size_t endBin{0};
    };

    VisualisationSession::SpectrumWindow m_spectrumFrame;
    std::vector<float> m_spectrumLevels;
    std::vector<float> m_spectrumTargets;
    std::vector<SpectrumBandRange> m_spectrumBandRanges;
    int m_bandMapSampleRate{0};
    int m_bandMapFftSize{0};
    std::array<float, 2> m_vuLevels{};
};
} // namespace Fooyin
