/*
 * Fooyin
 * Copyright © 2024, Luke Taylor <luket@pm.me>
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

#include "vumeterplugin.h"

#include "vumetercolours.h"
#include "vumeterwidget.h"

#include <gui/guiconstants.h>
#include <gui/widgetprovider.h>
#include <utils/actions/actioncontainer.h>
#include <utils/actions/actionmanager.h>
#include <utils/actions/command.h>

#include <QAction>
#include <QMenu>

using namespace Qt::StringLiterals;

namespace Fooyin::VuMeter {
void VuMeterPlugin::initialise(const CorePluginContext& context)
{
    m_playerController = context.playerController;
    m_engine           = context.engine;
    m_settings         = context.settingsManager;
}

void VuMeterPlugin::initialise(const GuiPluginContext& context)
{
    m_coverRepository = context.coverRepository;
    m_trackSelection  = context.trackSelection;
    m_widgetProvider  = context.widgetProvider;

    qRegisterMetaType<Colours>("Fooyin::VuMeter::Colours");

    const auto addWindowAction = [this, actionManager = context.actionManager](
                                     const QString& text, const QString& statusTip, const char* actionId,
                                     VuMeterWidget::Type type, const QString& title, const QString& stateKey) {
        auto* action = new QAction(text, this);
        action->setStatusTip(statusTip);
        auto* command = actionManager->registerAction(action, actionId);
        command->setCategories({tr("View"), tr("Visualisations")});
        actionManager->actionContainer(Constants::Menus::Visualisations)->addAction(command);
        QObject::connect(action, &QAction::triggered, this, [this, type, title, stateKey] {
            auto* window = new VuMeterWidget(type, m_engine, m_playerController, m_coverRepository, m_trackSelection,
                                             m_settings);
            window->setWindowFlags(Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint
                                   | Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint);
            window->setMinimumSize(200, 100);
            window->showStandaloneWindow(title, stateKey, false, QSize{640, 320});
        });
    };

    addWindowAction(tr("&VU Meter"), tr("Open a VU meter in a separate window"), "VUMeter.ShowWindow",
                    VuMeterWidget::Type::Rms, tr("VU Meter"), u"VUMeter/WindowState"_s);
    addWindowAction(tr("&Spectrum analyzer"), tr("Open a spectrum analyzer in a separate window"),
                    "SpectrumVisualiser.ShowWindow", VuMeterWidget::Type::Spectrum, tr("Spectrum analyzer"),
                    u"SpectrumAnalyzer/WindowState"_s);
    addWindowAction(tr("Spectrum analyzer (&level hold)"),
                    tr("Open a spectrum analyzer with held level markers in a separate window"),
                    "SpectrumVisualiserHold.ShowWindow", VuMeterWidget::Type::SpectrumHold,
                    tr("Spectrum analyzer with level hold"), u"SpectrumAnalyzerHold/WindowState"_s);

    m_widgetProvider->registerWidget(u"VUMeter"_s,
                                     [this] {
                                         return new VuMeterWidget(VuMeterWidget::Type::Rms, m_engine,
                                                                  m_playerController, m_coverRepository,
                                                                  m_trackSelection, m_settings);
                                     },
                                     u"VU Meter"_s, {.supportsToolbar = true, .toolbarAreas = Qt::AllToolBarAreas});
    m_widgetProvider->setSubMenus(u"VUMeter"_s, {tr("Visualisations")});

    m_widgetProvider->registerWidget(u"PeakMeter"_s,
                                     [this] {
                                         return new VuMeterWidget(VuMeterWidget::Type::Peak, m_engine,
                                                                  m_playerController, m_coverRepository,
                                                                  m_trackSelection, m_settings);
                                     },
                                     u"Peak Meter"_s, {.supportsToolbar = true, .toolbarAreas = Qt::AllToolBarAreas});
    m_widgetProvider->setSubMenus(u"PeakMeter"_s, {tr("Visualisations")});
}
} // namespace Fooyin::VuMeter

#include "moc_vumeterplugin.cpp"
