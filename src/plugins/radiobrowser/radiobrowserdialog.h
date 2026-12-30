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

#include <QDialog>

#include <memory>

class QShowEvent;
class QStackedWidget;

namespace Fooyin {
class ActionManager;
class CoverRepository;
class NetworkAccessManager;
class PlayerController;
class PlaylistLoader;
class SettingsManager;
class TrackSelectionController;

namespace RadioBrowser {
class RadioSearch;
class RadioBrowserController;
class RadioBrowserWidget;
class RadioStationStore;

class RadioBrowserDialog : public QDialog
{
    Q_OBJECT

public:
    RadioBrowserDialog(std::shared_ptr<NetworkAccessManager> network, std::shared_ptr<PlaylistLoader> playlistLoader,
                       SettingsManager* settings, PlayerController* playerController, RadioStationStore* store,
                       ActionManager* actionManager, TrackSelectionController* trackSelection,
                       CoverRepository* coverRepository, QWidget* parent = nullptr);

    [[nodiscard]] QSize sizeHint() const override;

    void done(int value) override;

protected:
    void showEvent(QShowEvent* event) override;

private:
    QWidget* createPlaybackBar(PlayerController* playerController, QWidget* sidebar);
    void saveState();
    void loadState();
    void focusCurrentPage();

    SettingsManager* m_settings;
    QStackedWidget* m_tabs;
    RadioSearch* m_searchFilterBar;
    RadioBrowserController* m_searchController;
    RadioBrowserController* m_savedStationsController;
    RadioBrowserWidget* m_searchWidget;
    RadioBrowserWidget* m_savedStationsWidget;
    bool m_initialShow;
    bool m_geometryRestored;
};
} // namespace RadioBrowser
} // namespace Fooyin
