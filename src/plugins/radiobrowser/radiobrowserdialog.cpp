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

#include "radiobrowserdialog.h"

#include "radiobrowsercontroller.h"
#include "radiobrowserwidget.h"
#include "radiosearch.h"
#include "radiostationstore.h"

#include <core/coresettings.h>
#include <gui/guiconstants.h>
#include <gui/iconloader.h>
#include <gui/widgets/toolbutton.h>
#include <utils/settings/settingsmanager.h>

#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QLabel>
#include <QScreen>
#include <QShortcut>
#include <QShowEvent>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

constexpr auto DialogState    = "RadioBrowser/DialogState"_L1;
constexpr auto MyStationsPage = "MyStations"_L1;
constexpr auto SearchPage     = "Search"_L1;

constexpr int MyStationsTabIndex = 0;
constexpr int SearchTabIndex     = 1;
constexpr int PageMargin         = 10;
constexpr int PageSpacing        = 8;

namespace Fooyin::RadioBrowser {
RadioBrowserDialog::RadioBrowserDialog(std::shared_ptr<NetworkAccessManager> network,
                                       std::shared_ptr<PlaylistLoader> playlistLoader, SettingsManager* settings,
                                       PlayerController* playerController, RadioStationStore* store,
                                       ActionManager* actionManager, TrackSelectionController* trackSelection,
                                       CoverRepository* coverRepository, QWidget* parent)
    : QDialog{parent}
    , m_settings{settings}
    , m_tabs{new QTabWidget(this)}
    , m_searchFilterBar{new RadioSearch(settings, this)}
    , m_searchController{new RadioBrowserController(network, settings, playerController, playlistLoader, store, this)}
    , m_savedStationsController{new RadioBrowserController(std::move(network), settings, playerController,
                                                           std::move(playlistLoader), store, this)}
    , m_searchWidget{new RadioBrowserWidget(m_searchController, actionManager, trackSelection, settings,
                                            playerController, coverRepository, true, this)}
    , m_savedStationsWidget{new RadioBrowserWidget(m_savedStationsController, actionManager, trackSelection, settings,
                                                   playerController, coverRepository, false, this)}
    , m_initialShow{true}
    , m_geometryRestored{false}
{
    setWindowTitle(tr("Radio Browser"));
    setWindowIcon(Gui::applicationIcon());
    setWindowFlags(Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint | Qt::WindowMinMaxButtonsHint
                   | Qt::WindowCloseButtonHint);
    setMinimumSize(600, 400);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(0);
    layout->addWidget(m_tabs);

    m_tabs->setMovable(false);
    m_tabs->setElideMode(Qt::ElideRight);
    m_tabs->setUsesScrollButtons(false);
    m_tabs->tabBar()->setExpanding(false);

    auto* savedStationsPage       = new QWidget(this);
    auto* savedStationsPageLayout = new QVBoxLayout(savedStationsPage);
    savedStationsPageLayout->setContentsMargins(PageMargin, PageMargin, PageMargin, PageMargin);
    savedStationsPageLayout->setSpacing(PageSpacing);

    auto* savedStationsToolbar  = new QHBoxLayout();
    savedStationsToolbar->setContentsMargins({});
    savedStationsToolbar->setSpacing(4);

    auto* addStationButton = new ToolButton(settings, savedStationsPage);
    addStationButton->setText(tr("Add custom station…"));
    addStationButton->setToolTip(tr("Add a custom station to My Stations"));
    addStationButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    Gui::setThemeIcon(addStationButton, Constants::Icons::Add);
    QObject::connect(addStationButton, &QToolButton::clicked, this, [this] { m_savedStationsWidget->addCustomStation(); });

    auto* importButton = new ToolButton(settings, savedStationsPage);
    importButton->setText(tr("Import stations…"));
    importButton->setToolTip(tr("Import saved stations from a playlist file"));
    importButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    Gui::setThemeIcon(importButton, "document-open");
    QObject::connect(importButton, &QToolButton::clicked, this, [this] { m_savedStationsWidget->importSavedStations(); });

    auto* exportButton = new ToolButton(settings, savedStationsPage);
    exportButton->setText(tr("Export stations…"));
    exportButton->setToolTip(tr("Export My Stations to a playlist file"));
    exportButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    Gui::setThemeIcon(exportButton, "document-save");
    exportButton->setEnabled(!m_savedStationsController->savedStations().empty());
    QObject::connect(exportButton, &QToolButton::clicked, this, [this] { m_savedStationsWidget->exportSavedStations(); });
    QObject::connect(m_savedStationsController, &RadioBrowserController::savedStationsChanged, exportButton,
                     [this, exportButton] {
                         exportButton->setEnabled(!m_savedStationsController->savedStations().empty());
                     });

    auto* stationCount = new QLabel(savedStationsPage);
    const auto updateStationCount = [this, stationCount] {
        stationCount->setText(tr("Saved: %L1").arg(m_savedStationsController->savedStations().size()));
    };
    updateStationCount();
    QObject::connect(m_savedStationsController, &RadioBrowserController::savedStationsChanged, stationCount,
                     updateStationCount);
    savedStationsToolbar->addWidget(addStationButton);
    savedStationsToolbar->addStretch();
    savedStationsToolbar->addWidget(stationCount);
    savedStationsToolbar->addSpacing(12);
    savedStationsToolbar->addWidget(importButton);
    savedStationsToolbar->addWidget(exportButton);

    savedStationsPageLayout->addLayout(savedStationsToolbar);
    savedStationsPageLayout->addWidget(m_savedStationsWidget, 1);

    auto* searchPage       = new QWidget(this);
    auto* searchPageLayout = new QVBoxLayout(searchPage);
    searchPageLayout->setContentsMargins(PageMargin, PageMargin, PageMargin, PageMargin);
    searchPageLayout->setSpacing(PageSpacing);
    searchPageLayout->addWidget(m_searchFilterBar);
    searchPageLayout->addWidget(m_searchWidget, 1);

    m_savedStationsWidget->setApplySearchOnLoad(false);
    m_savedStationsWidget->setFilterBarAllowed(false);
    m_searchWidget->setSeparateSavedStationsViewStateAllowed(false);
    m_savedStationsWidget->setSeparateSavedStationsViewStateAllowed(false);
    m_searchWidget->setFilterBarToggleAllowed(false);
    m_searchWidget->connectFilterBar(m_searchFilterBar);

    m_tabs->addTab(savedStationsPage, Gui::iconFromTheme(Constants::Icons::Bookmarks), tr("My Stations"));
    m_tabs->addTab(searchPage, Gui::iconFromTheme(Constants::Icons::Search), tr("Search"));

    loadState();

    QObject::connect(m_tabs, &QTabWidget::currentChanged, this, [this] { focusCurrentPage(); });

    auto* focusSearchShortcut = new QShortcut(QKeySequence::Find, this);
    QObject::connect(focusSearchShortcut, &QShortcut::activated, this, [this] {
        m_tabs->setCurrentIndex(SearchTabIndex);
        m_searchFilterBar->focusSearch();
    });

    m_searchFilterBar->finalise();
    m_searchWidget->finalise();
    m_searchWidget->showFilterBar();
    m_savedStationsWidget->finalise();

    m_savedStationsWidget->browseSavedStations();
}

QSize RadioBrowserDialog::sizeHint() const
{
    return {900, 560};
}

void RadioBrowserDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);

    if(std::exchange(m_initialShow, false)) {
        if(!m_geometryRestored) {
            QSize targetSize = sizeHint();
            if(const QScreen* dialogScreen = screen()) {
                targetSize = targetSize.boundedTo(dialogScreen->availableGeometry().size() - QSize{96, 96});
            }
            resize(targetSize.expandedTo(minimumSize()));

            if(QWidget* parent = parentWidget()) {
                QRect targetRect{frameGeometry()};
                targetRect.moveCenter(parent->window()->frameGeometry().center());

                if(const QScreen* dialogScreen = screen()) {
                    const QRect available = dialogScreen->availableGeometry();
                    targetRect.moveLeft(std::clamp(targetRect.left(), available.left(),
                                                   available.right() - targetRect.width() + 1));
                    targetRect.moveTop(std::clamp(targetRect.top(), available.top(),
                                                  available.bottom() - targetRect.height() + 1));
                }
                move(targetRect.topLeft());
            }
        }
        focusCurrentPage();
    }
}

void RadioBrowserDialog::done(const int value)
{
    saveState();
    QDialog::done(value);
}

void RadioBrowserDialog::saveState()
{
    QJsonObject layout;
    QJsonObject search;
    QJsonObject savedStations;

    m_searchWidget->saveLayoutData(search);
    m_searchFilterBar->saveLayoutData(search);
    m_savedStationsWidget->saveLayoutData(savedStations);

    layout["Geometry"_L1]    = QString::fromUtf8(saveGeometry().toBase64());
    layout["CurrentPage"_L1] = QString{m_tabs->currentIndex() == SearchTabIndex ? SearchPage : MyStationsPage};
    layout["Search"_L1]      = search;
    layout["MyStations"_L1]  = savedStations;
    const QByteArray state   = QJsonDocument{layout}.toJson(QJsonDocument::Compact).toBase64();

    FyStateSettings stateSettings;
    stateSettings.setValue(DialogState, state);
}

void RadioBrowserDialog::loadState()
{
    const FyStateSettings stateSettings;
    const QByteArray state = stateSettings.value(DialogState).toByteArray();
    if(state.isEmpty()) {
        return;
    }

    const QJsonObject layout = QJsonDocument::fromJson(QByteArray::fromBase64(state)).object();
    if(layout.isEmpty()) {
        return;
    }

    if(layout.contains("Search"_L1)) {
        const QJsonObject search = layout.value("Search"_L1).toObject();
        m_searchWidget->loadLayoutData(search);
        m_searchFilterBar->loadLayoutData(search);
    }
    if(layout.contains("MyStations"_L1)) {
        m_savedStationsWidget->loadLayoutData(layout.value("MyStations"_L1).toObject());
    }
    if(layout.contains("CurrentPage"_L1)) {
        m_tabs->setCurrentIndex(layout.value("CurrentPage"_L1).toString() == SearchPage ? SearchTabIndex
                                                                                        : MyStationsTabIndex);
    }
    if(layout.contains("Geometry"_L1)) {
        m_geometryRestored
            = restoreGeometry(QByteArray::fromBase64(layout.value("Geometry"_L1).toString().toUtf8()));
    }
}

void RadioBrowserDialog::focusCurrentPage()
{
    QTimer::singleShot(0, this, [this] {
        if(m_tabs->currentIndex() == SearchTabIndex) {
            m_searchFilterBar->focusSearch();
        }
        else {
            m_savedStationsWidget->focusStations();
        }
    });
}
} // namespace Fooyin::RadioBrowser

#include "moc_radiobrowserdialog.cpp"
