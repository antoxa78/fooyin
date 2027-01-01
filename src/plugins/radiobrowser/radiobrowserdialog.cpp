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
#include "radioiconprovider.h"
#include <core/player/playercontroller.h>
#include <gui/guiutils.h>
#include <gui/widgets/elidedlabel.h>
#include <gui/widgets/slider.h>
#include <utils/audioutils.h>
#include <utils/stringutils.h>
#include <QButtonGroup>
#include <QComboBox>
#include <QMenu>
#include <QPainter>
#include "radiostationstore.h"

#include <core/coresettings.h>
#include <gui/guiconstants.h>
#include <gui/iconloader.h>
#include <gui/widgets/toolbutton.h>
#include <utils/settings/settingsmanager.h>

#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QLabel>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QShowEvent>
#include <QStackedWidget>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>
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
namespace {
class StationArtwork final : public QLabel
{
public:
    using QLabel::QLabel;

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        Gui::drawRoundedPixmap(painter, rect(), Qt::AlignCenter, pixmap(), 35);
    }
};
} // namespace

RadioBrowserDialog::RadioBrowserDialog(std::shared_ptr<NetworkAccessManager> network,
                                       std::shared_ptr<PlaylistLoader> playlistLoader, SettingsManager* settings,
                                       PlayerController* playerController, RadioStationStore* store,
                                       ActionManager* actionManager, TrackSelectionController* trackSelection,
                                       CoverRepository* coverRepository, QWidget* parent)
    : QDialog{parent}
    , m_settings{settings}
    , m_tabs{new QStackedWidget(this)}
    , m_searchFilterBar{new RadioSearch(settings, this)}
    , m_searchController{new RadioBrowserController(network, settings, playerController, playlistLoader, store, this, false)}
    , m_savedStationsController{new RadioBrowserController(std::move(network), settings, playerController,
                                                           std::move(playlistLoader), store, this, false)}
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
    layout->setContentsMargins({});
    layout->setSpacing(0);
    auto* body = new QHBoxLayout;
    body->setSpacing(0);
    layout->addLayout(body, 1);
    auto* sidebar = new QWidget(this);
    sidebar->setAutoFillBackground(true);
    sidebar->setBackgroundRole(QPalette::AlternateBase);
    auto* nav = new QVBoxLayout(sidebar);
    nav->setContentsMargins(8, 8, 8, 8);
    nav->setSpacing(3);
    auto* navigation = new QScrollArea(this);
    navigation->setWidgetResizable(true);
    navigation->setFrameShape(QFrame::NoFrame);
    navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation->setWidget(sidebar);
    body->addWidget(navigation);
    body->addWidget(m_tabs, 1);
    auto* group = new QButtonGroup(sidebar);
    const auto item = [&](const char* icon, const QString& text, bool page = false) {
        auto* button = new QToolButton(sidebar);
        button->setText(text);
        button->setToolTip(text);
        button->setAccessibleName(text);
        Gui::setThemeIcon(button, icon);
        button->setAutoRaise(true);
        button->setMinimumHeight(32);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        button->setStyleSheet(u"QToolButton {text-align:left; padding: 4px 8px; border-radius:6px;}"
                              "QToolButton:hover {background:palette(midlight);}"
                              "QToolButton:checked {background:palette(highlight);color:palette(highlighted-text);}"
                              "QToolButton:focus {border:1px solid palette(highlight);}"_s);
        if(page) {
            button->setCheckable(true);
            group->addButton(button);
        }
        nav->addWidget(button);
        return button;
    };
    auto* collapse = item(Constants::Icons::MainMenu, tr("Toggle sidebar"));
    collapse->setCheckable(true);
    auto* library = new QLabel(tr("LIBRARY"), sidebar);
    nav->addWidget(library);
    auto* saved = item("love", tr("My Stations"), true);
    auto* recent = item("view-log", tr("Recently Played"), true);
    auto* discover = new QLabel(tr("DISCOVER"), sidebar);
    nav->addWidget(discover);
    for(auto* label : {library, discover}) {
        label->setStyleSheet(u"font-weight:bold; padding: 6px 8px; color:palette(placeholder-text);"_s);
    }
    auto* search = item(Constants::Icons::Search, tr("Search"), true);
    auto* popular = item("favorite-favorited", tr("Popular"), true);
    auto* trending = item("go-up", tr("Trending"), true);
    nav->addStretch();
    auto* add = item(Constants::Icons::Add, tr("Add station…"));
    auto* transfer = item("document-save", tr("Import / Export"));
    auto* menu = new QMenu(transfer);
    transfer->setMenu(menu);
    transfer->setPopupMode(QToolButton::InstantPopup);
    connect(add, &QToolButton::clicked, this, [this, saved] {
        saved->click();
        m_savedStationsWidget->addCustomStation();
    });
    menu->addAction(tr("Import stations…"), this, [this, saved] {
        saved->click();
        m_savedStationsWidget->importSavedStations();
    });
    auto* exportAction = menu->addAction(tr("Export stations…"), m_savedStationsWidget,
                                         &RadioBrowserWidget::exportSavedStations);
    connect(menu, &QMenu::aboutToShow, this, [store, exportAction] {
        exportAction->setEnabled(!store->savedStations().empty());
    });
    const auto resizeNav = [=](bool small) {
        library->setVisible(!small);
        discover->setVisible(!small);
        navigation->setFixedWidth(small ? 60 : 180);
        for(auto* button : sidebar->findChildren<QToolButton*>()) {
            button->setToolButtonStyle(small || button == collapse ? Qt::ToolButtonIconOnly
                                                                   : Qt::ToolButtonTextBesideIcon);
        }
        settings->fileSet("RadioBrowser/Collapsed"_L1, small);
    };
    collapse->setChecked(settings->fileValue("RadioBrowser/Collapsed"_L1, false).toBool());
    resizeNav(collapse->isChecked());
    connect(collapse, &QToolButton::toggled, this, resizeNav);

    auto* savedStationsPage       = new QWidget(this);
    auto* savedStationsPageLayout = new QVBoxLayout(savedStationsPage);
    savedStationsPageLayout->setContentsMargins(PageMargin, PageMargin, PageMargin, PageMargin);
    savedStationsPageLayout->setSpacing(PageSpacing);

    auto* savedStationsToolbar  = new QHBoxLayout();
    savedStationsToolbar->setContentsMargins({});
    savedStationsToolbar->setSpacing(4);

    auto* title = new QLabel(savedStationsPage);
    auto titleFont = title->font();
    titleFont.setBold(true);
    titleFont.setPixelSize(fontMetrics().height());
    title->setFont(titleFont);
    savedStationsToolbar->addWidget(title);
    savedStationsToolbar->addStretch();
    connect(m_savedStationsController, &RadioBrowserController::stationsChanged, title,
            [this, title](const RadioStationList& stations) {
        title->setText((m_savedStationsController->browsingRecentStations() ? tr("Recently Played") : tr("My Stations"))
                       + u"  ·  %L1"_s.arg(stations.size()));
    });

    savedStationsPageLayout->addLayout(savedStationsToolbar);
    savedStationsPageLayout->addWidget(m_savedStationsWidget, 1);

    auto* searchPage       = new QWidget(this);
    auto* searchPageLayout = new QVBoxLayout(searchPage);
    searchPageLayout->setContentsMargins(PageMargin, PageMargin, PageMargin, PageMargin);
    searchPageLayout->setSpacing(PageSpacing);
    searchPageLayout->addWidget(m_searchFilterBar);
    searchPageLayout->addWidget(m_searchFilterBar->createFilterChips(searchPage));
    auto* tools = new QHBoxLayout;
    auto* count = new QLabel(tr("Stations"), searchPage);
    tools->addWidget(count);
    tools->addStretch();
    connect(m_searchController, &RadioBrowserController::stationsChanged, count,
            [this, count](const RadioStationList& stations) {
        count->setText(tr("Stations: %L1").arg(stations.size()));
    });
    auto* sort = new QComboBox(searchPage);
    sort->addItem(tr("Popular"), u"clickcount"_s);
    sort->addItem(tr("Trending"), u"clicktrend"_s);
    sort->addItem(tr("Most votes"), u"votes"_s);
    sort->addItem(tr("Name"), u"name"_s);
    sort->addItem(tr("Highest bitrate"), u"bitrate"_s);
    tools->addWidget(new QLabel(tr("Sort:"), searchPage));
    tools->addWidget(sort);
    searchPageLayout->addLayout(tools);
    searchPageLayout->addWidget(m_searchWidget, 1);

    m_savedStationsWidget->setApplySearchOnLoad(false);
    m_savedStationsWidget->setFilterBarAllowed(false);
    m_searchWidget->setSeparateSavedStationsViewStateAllowed(false);
    m_savedStationsWidget->setSeparateSavedStationsViewStateAllowed(false);
    m_searchWidget->setFilterBarToggleAllowed(false);
    m_searchWidget->connectFilterBar(m_searchFilterBar);

    m_tabs->addWidget(savedStationsPage);
    m_tabs->addWidget(searchPage);

    loadState();

    const auto density = [this, settings](int index) {
        settings->fileSet("RadioBrowser/Compact"_L1, index == 1);
        for(auto* widget : {m_searchWidget, m_savedStationsWidget}) {
            widget->setBrowserRows(index == 1);
        }
    };
    auto* first = new QComboBox(savedStationsPage);
    auto* second = new QComboBox(searchPage);
    for(auto* box : {first, second}) {
        box->addItems({tr("Comfortable"), tr("Compact")});
        box->setCurrentIndex(settings->fileValue("RadioBrowser/Compact"_L1, false).toBool());
        connect(box, &QComboBox::activated, this, [=](int index) {
            first->setCurrentIndex(index);
            second->setCurrentIndex(index);
            density(index);
        });
    }
    savedStationsToolbar->addWidget(first);
    tools->addWidget(second);
    connect(saved, &QToolButton::clicked, this, [this] {
        m_tabs->setCurrentIndex(MyStationsTabIndex);
        m_savedStationsWidget->browseSavedStations();
    });
    connect(recent, &QToolButton::clicked, this, [this] {
        m_tabs->setCurrentIndex(MyStationsTabIndex);
        m_savedStationsController->browseRecentStations();
    });
    connect(search, &QToolButton::clicked, this, [this] {
        m_tabs->setCurrentIndex(SearchTabIndex);
        m_searchFilterBar->focusSearch();
    });
    const auto orderBy = [this, sort](int index) {
        m_tabs->setCurrentIndex(SearchTabIndex);
        auto request = m_searchFilterBar->request(m_searchController->hideBroken());
        request.order = sort->itemData(index).toString();
        request.reverse = request.order != "name"_L1;
        m_searchController->searchStations(request);
    };
    connect(sort, &QComboBox::activated, this, [=](int index) {
        (index == 0 ? popular : index == 1 ? trending : search)->setChecked(true);
        orderBy(index);
    });
    connect(popular, &QToolButton::clicked, this, [orderBy] { orderBy(0); });
    connect(trending, &QToolButton::clicked, this, [orderBy] { orderBy(1); });
    connect(m_searchController, &RadioBrowserController::searchRequestActivated, this,
            [=, this](const RadioSearchRequest& request) {
        const int index = sort->findData(request.order);
        sort->setPlaceholderText(tr("Custom"));
        sort->setCurrentIndex(request.reverse == (request.order != "name"_L1) ? index : -1);
        if(m_tabs->currentIndex() == SearchTabIndex) {
            if(popular->isChecked() || trending->isChecked()) {
                (index == 0 ? popular : index == 1 ? trending : search)->setChecked(true);
            }
        }
    });
    connect(m_searchFilterBar, &RadioSearch::hideBrokenChanged, this, [this](bool hide) {
        auto config = m_searchWidget->currentConfig();
        config.hideBroken = hide;
        m_searchWidget->applyConfig(config);
    });
    const auto syncBroken = [this] { m_searchFilterBar->setHideBroken(m_searchWidget->currentConfig().hideBroken); };
    connect(m_searchWidget, &RadioBrowserWidget::configChanged, this, syncBroken);
    syncBroken();
    (m_tabs->currentIndex() == SearchTabIndex ? search : saved)->setChecked(true);

    auto* focusSearchShortcut = new QShortcut(QKeySequence::Find, this);
    connect(focusSearchShortcut, &QShortcut::activated, search, &QToolButton::click);

    m_searchFilterBar->finalise();
    m_searchWidget->finalise();
    m_searchWidget->showFilterBar();
    m_savedStationsWidget->finalise();

    m_savedStationsWidget->browseSavedStations();
    density(first->currentIndex());
    collapse->setToolTip(tr("Toggle sidebar · Right-click for playback options"));
    layout->addWidget(createPlaybackBar(playerController, sidebar));
}

QWidget* RadioBrowserDialog::createPlaybackBar(PlayerController* playerController, QWidget* sidebar)
{
    auto* settings = m_settings;
    auto titleFont = font();
    titleFont.setBold(true);
    titleFont.setPixelSize(fontMetrics().height());
    auto* bar = new QWidget(this);
    bar->setObjectName(u"radioPlaybackBar"_s);
    bar->setAutoFillBackground(true);
    bar->setPalette(palette());
    bar->setBackgroundRole(QPalette::AlternateBase);
    auto* showBar = new QAction(tr("Show now-playing bar"), this);
    showBar->setCheckable(true);
    showBar->setChecked(settings->fileValue("RadioBrowser/ShowPlayer"_L1, true).toBool());
    sidebar->setContextMenuPolicy(Qt::ActionsContextMenu);
    sidebar->addAction(showBar);
    auto* outer = new QVBoxLayout(bar);
    outer->setContentsMargins({});
    outer->setSpacing(0);
    auto* topBorder = new QFrame(bar);
    topBorder->setFixedHeight(1);
    topBorder->setAutoFillBackground(true);
    topBorder->setBackgroundRole(QPalette::Mid);
    outer->addWidget(topBorder);
    auto* content = new QWidget(bar);
    content->setAutoFillBackground(true);
    content->setPalette(palette());
    content->setBackgroundRole(QPalette::AlternateBase);
    outer->addWidget(content, 1);
    auto* controls = new QGridLayout(content);
    controls->setContentsMargins(12, 12, 12, 12);
    controls->setHorizontalSpacing(8);
    controls->setColumnStretch(0, 1);
    controls->setColumnStretch(2, 1);
    auto* art = new StationArtwork(bar);
    art->setFixedSize(48, 48);
    auto* metadata = new QVBoxLayout;
    metadata->setSpacing(3);
    auto* stationName = new ElidedLabel(bar);
    stationName->setFont(titleFont);
    auto* streamTitle = new ElidedLabel(bar);
    auto* info = new ElidedLabel(bar);
    for(auto* label : {stationName, streamTitle, info}) {
        label->setTextFormat(Qt::PlainText);
        label->setMultilineEnabled(false);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        metadata->addWidget(label);
    }
    streamTitle->hide();
    metadata->setAlignment(Qt::AlignVCenter);
    auto* trackInfo = new QWidget(bar);
    trackInfo->setMinimumWidth(218);
    trackInfo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* trackInfoLayout = new QHBoxLayout(trackInfo);
    trackInfoLayout->setContentsMargins({});
    trackInfoLayout->setSpacing(8);
    trackInfoLayout->addWidget(art);
    trackInfoLayout->addLayout(metadata, 1);
    auto* status = new QLabel(bar);
    status->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto* elapsed = new QLabel(bar);
    elapsed->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    elapsed->setFont(titleFont);
    elapsed->setMinimumWidth(elapsed->fontMetrics().horizontalAdvance(u"00:00"_s));
    auto* timing = new QVBoxLayout;
    timing->setSpacing(2);
    timing->addWidget(elapsed);
    timing->addWidget(status);
    timing->setAlignment(Qt::AlignVCenter);
    auto* levelLabel = new QLabel(bar);
    levelLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    levelLabel->setMinimumWidth(levelLabel->fontMetrics().horizontalAdvance(u"100%"_s));
    auto muted = bar->palette().color(QPalette::WindowText);
    muted.setAlphaF(0.76);
    for(auto* label : {static_cast<QLabel*>(info), status, levelLabel}) {
        auto colours = label->palette();
        colours.setColor(QPalette::WindowText, muted);
        label->setPalette(colours);
    }
    elapsed->setToolTip(tr("Elapsed playing time"));
    elapsed->setAccessibleName(elapsed->toolTip());
    const auto makeNavigationButton = [bar](const char* icon, const QString& tooltip) {
        auto* button = new QToolButton(bar);
        button->setFixedSize(36, 36);
        button->setIconSize({18, 18});
        button->setCursor(Qt::PointingHandCursor);
        button->setToolTip(tooltip);
        button->setAccessibleName(tooltip);
        button->setStyleSheet(u"QToolButton {background:transparent; border:1px solid transparent; border-radius:18px;}"
                              "QToolButton:hover {background:palette(midlight);}"
                              "QToolButton:focus {border:1px solid palette(highlight);}"
                              "QToolButton:pressed {background:palette(mid);}"
                              "QToolButton:disabled {background:transparent; border-color:transparent;}"_s);
        Gui::setThemeIcon(button, icon);
        return button;
    };
    auto* previous = makeNavigationButton(Constants::Icons::Prev, tr("Previous station"));
    auto* next = makeNavigationButton(Constants::Icons::Next, tr("Next station"));
    auto* play = new QToolButton(bar);
    play->setFixedSize(42, 42);
    play->setIconSize({22, 22});
    play->setCursor(Qt::PointingHandCursor);
    play->setStyleSheet(u"QToolButton {background:palette(highlight); border-radius:21px;}"
                         "QToolButton:hover, QToolButton:focus {border:2px solid palette(highlighted-text);}"
                         "QToolButton:pressed {background:palette(mid);}"_s);
    auto* transport = new QHBoxLayout;
    transport->setContentsMargins({});
    transport->setSpacing(4);
    transport->addWidget(previous);
    transport->addWidget(play);
    transport->addWidget(next);
    controls->addWidget(trackInfo, 0, 0);
    controls->addLayout(transport, 0, 1);
    auto* rightContent = new QWidget(bar);
    rightContent->setMinimumWidth(218);
    rightContent->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* divider = new QFrame(bar);
    divider->setFixedSize(1, 30);
    divider->setStyleSheet(u"background:palette(mid);"_s);
    auto* speaker = new QLabel(bar);
    auto* volume = new Slider(Qt::Horizontal, bar);
    volume->setRange(0, 1000);
    volume->setFixedWidth(90);
    auto* right = new QHBoxLayout(rightContent);
    right->setContentsMargins({});
    right->setSpacing(6);
    right->addStretch();
    right->addLayout(timing);
    right->addWidget(divider);
    right->addWidget(speaker);
    right->addWidget(volume);
    right->addWidget(levelLabel);
    controls->addWidget(rightContent, 0, 2);
    auto* icons = m_searchController->iconProvider();
    const auto updateElapsed = [bar, elapsed, playerController] {
        if(!bar->isHidden()) {
            elapsed->setText(Fooyin::Utils::msToString(playerController->currentPosition()));
        }
    };
    const auto updateDetails = [this, bar, info, stationName, streamTitle, status, playerController] {
        if(bar->isHidden()) {
            return;
        }
        const auto station = m_searchController->currentStation();
        const auto track = playerController->currentTrack();
        const bool playing = playerController->playState() == Player::PlayState::Playing;
        status->setText(playing ? tr("Playing") : tr("Paused"));
        QStringList details;
        const auto codec = track.codec().isEmpty() ? station.codec : track.codec();
        const int bitrate = track.bitrate() > 0 ? track.bitrate() : station.bitrate;
        if(!codec.isEmpty()) {
            details << codec;
        }
        if(bitrate > 0) {
            details << tr("%1 kbps").arg(bitrate);
        }
        if(track.sampleRate() > 0) {
            details << tr("%1 kHz").arg(track.sampleRate() / 1000.0);
        }
        if(track.bitDepth() > 0) {
            details << tr("%1-bit").arg(track.bitDepth());
        }
        stationName->setText(station.name);
        stationName->setToolTip(Qt::convertFromPlainText(station.name));
        QString streamTitleText;
        for(const QString& tag : {u"STREAMTITLE"_s, u"ICY_TITLE"_s}) {
            const QString value = track.extraTag(tag).join(u" / "_s).trimmed();
            if(!value.isEmpty()) {
                streamTitleText = value;
                break;
            }
        }
        streamTitle->setText(streamTitleText);
        streamTitle->setToolTip(Qt::convertFromPlainText(streamTitleText));
        streamTitle->setVisible(!streamTitleText.isEmpty());
        info->setText(details.join(u"  ·  "_s));
        info->setToolTip(Qt::convertFromPlainText(info->text()));
        info->setVisible(!details.empty());
    };
    const auto adjacentStation = [this](int step) -> const RadioStation* {
        const bool searchPage = m_tabs->currentIndex() == SearchTabIndex;
        const RadioBrowserController* controller = searchPage ? m_searchController : m_savedStationsController;
        const RadioStationList& stations = controller->stations();
        if(stations.empty()) {
            return nullptr;
        }
        const RadioStation& current = m_searchController->currentStation();
        const auto currentIt
            = std::find_if(stations.cbegin(), stations.cend(),
                           [&current](const RadioStation& station) { return station.sameCurrentStationIdentity(current); });
        if(stations.size() == 1 && currentIt != stations.cend()) {
            return nullptr;
        }
        if(currentIt == stations.cend()) {
            return step > 0 ? &stations.front() : &stations.back();
        }
        const auto index = static_cast<size_t>(std::distance(stations.cbegin(), currentIt));
        const size_t count = stations.size();
        const size_t target = step > 0 ? (index + 1) % count : (index + count - 1) % count;
        return &stations[target];
    };
    const auto updateNavigation = [=, this] {
        previous->setEnabled(adjacentStation(-1) != nullptr);
        next->setEnabled(adjacentStation(1) != nullptr);
    };
    const auto updateBar = [=, this] {
        const auto station = m_searchController->currentStation();
        bar->setVisible(showBar->isChecked() && !station.effectiveStreamUrl().isEmpty());
        if(bar->isHidden()) {
            return;
        }
        const bool playing = playerController->playState() == Player::PlayState::Playing;
        Gui::setThemeIcon(play, playing ? Constants::Icons::Pause : Constants::Icons::Play);
        play->setToolTip(playing ? tr("Pause") : tr("Play"));
        updateDetails();
        updateElapsed();
        updateNavigation();
        icons->requestIcon(station, art->width());
        art->setPixmap(m_searchWidget->stationIcon(station).pixmap(art->size(), art->devicePixelRatioF()));
    };
    const auto playAdjacent = [this, adjacentStation](int step) {
        const RadioStation* station = adjacentStation(step);
        if(!station) {
            return;
        }
        if(m_tabs->currentIndex() == SearchTabIndex) {
            m_searchWidget->playStation(*station);
        }
        else {
            m_savedStationsWidget->playStation(*station);
        }
    };
    connect(previous, &QToolButton::clicked, this, [playAdjacent] { playAdjacent(-1); });
    connect(next, &QToolButton::clicked, this, [playAdjacent] { playAdjacent(1); });
    connect(m_tabs, &QStackedWidget::currentChanged, this, updateNavigation);
    connect(m_searchController, &RadioBrowserController::stationsChanged, this, updateNavigation);
    connect(m_savedStationsController, &RadioBrowserController::stationsChanged, this, updateNavigation);
    connect(showBar, &QAction::toggled, bar, [settings, updateBar](bool visible) {
        settings->fileSet("RadioBrowser/ShowPlayer"_L1, visible);
        updateBar();
    });
    connect(icons, &RadioIconProvider::iconLoaded, this, [=, this](const QString& url) {
        const auto station = m_searchController->currentStation();
        if(station.favicon == url) {
            art->setPixmap(m_searchWidget->stationIcon(station).pixmap(art->size(), art->devicePixelRatioF()));
        }
    });
    connect(play, &QToolButton::clicked, playerController, &PlayerController::playPause);
    connect(playerController, &PlayerController::playStateChanged, this, updateBar);
    connect(playerController, &PlayerController::positionChangedSeconds, bar, updateElapsed);
    connect(playerController, &PlayerController::currentTrackUpdated, bar, updateDetails);
    connect(m_searchController, &RadioBrowserController::currentStationChanged, this, updateBar);
    updateBar();
    const auto updateVolume = [=] {
        const QSignalBlocker block{volume};
        const bool enabled = settings->value<Settings::Core::VolumeControlEnabled>();
        const double level = enabled ? settings->value<Settings::Core::OutputVolume>() : 1.0;
        volume->setEnabled(enabled);
        volume->setValue(qRound(1000 * Audio::volumeToPosition(level, Audio::VolumeCurve::LogarithmicDb)));
        volume->setToolTip(enabled ? tr("Volume: %1%").arg(qRound(level * 100)) : tr("Volume control disabled"));
        levelLabel->setText(tr("%1%").arg(qRound(level * 100)));
        levelLabel->setToolTip(volume->toolTip());
        speaker->setToolTip(volume->toolTip());
        const auto icon = level <= 0.001 ? Constants::Icons::VolumeMute : level < 0.2 ? Constants::Icons::VolumeLow
                        : level < 0.4 ? Constants::Icons::VolumeMed : Constants::Icons::VolumeHigh;
        speaker->setPixmap(Gui::iconFromTheme(icon).pixmap(18));
    };
    settings->subscribe<Settings::Core::OutputVolume>(bar, [updateVolume](double) { updateVolume(); });
    settings->subscribe<Settings::Core::VolumeControlEnabled>(bar, [updateVolume](bool) { updateVolume(); });
    connect(volume, &QSlider::valueChanged, bar, [settings](int value) {
        if(settings->value<Settings::Core::VolumeControlEnabled>()) {
            settings->set<Settings::Core::OutputVolume>(Audio::volumeFromPosition(value / 1000.0, Audio::VolumeCurve::LogarithmicDb));
        }
    });
    updateVolume();
    return bar;
}

QSize RadioBrowserDialog::sizeHint() const
{
    return {1000, 650};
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
