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

#include "radiosearch.h"

#include "radioguideconfig.h"

#include <gui/guiconstants.h>
#include <gui/iconloader.h>
#include <gui/widgets/multicolumncombobox.h>
#include <gui/widgets/toolbutton.h>
#include <utils/async.h>
#include <utils/settings/settingsmanager.h>
#include <utils/stringcollator.h>
#include <utils/utils.h>

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QScreen>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QToolButton>
#include <QToolTip>
#include <QWidget>

#include <unordered_set>

using namespace Qt::StringLiterals;

constexpr auto ShowFilterTextKey = "ShowFilterText"_L1;
constexpr auto FilterSettingsKey = "RadioBrowser/FilterSettings"_L1;
constexpr auto RetryCategoryData = "__radio_browser_retry_category__"_L1;
constexpr int RetryCategoryRole  = Qt::UserRole + 1;

namespace Fooyin::RadioBrowser {
namespace {
struct TagComboData
{
    std::vector<std::unique_ptr<QStandardItem>> items;
    std::unordered_map<QString, QString> names;
};

void syncComboValue(QComboBox* target, const QString& value)
{
    const int index = value.isEmpty() ? 0 : target->findData(value);
    target->setCurrentIndex(index >= 0 ? index : 0);
}

void ensureComboValue(QComboBox* target, const QString& label, const QString& value)
{
    if(!value.isEmpty() && target->findData(value) < 0) {
        target->addItem(label, value);
    }
}

void updatePinButtonIcon(QToolButton* button, const bool pinned)
{
    if(button) {
        button->setIcon(Gui::iconFromTheme(pinned ? Constants::Icons::WindowUnpin : Constants::Icons::WindowPin));
    }
}

void updateFilterComboWidth(QComboBox* combo)
{
    combo->setMinimumContentsLength(std::max(1, static_cast<int>(combo->currentText().size())));
    combo->updateGeometry();
}

void setupFilterCombo(MultiColumnComboBox* combo)
{
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    updateFilterComboWidth(combo);

    QObject::connect(combo, &QComboBox::currentTextChanged, combo, [combo] { updateFilterComboWidth(combo); });
}

QStringList uniqueTagList(const QStringList& tags)
{
    QStringList result;
    for(const QString& tag : tags) {
        const QString trimmed = tag.trimmed();
        if(!trimmed.isEmpty() && !result.contains(trimmed)) {
            result.emplace_back(trimmed);
        }
    }
    return result;
}
} // namespace

RadioSearch::RadioSearch(SettingsManager* settings, QWidget* parent)
    : RadioWidget{parent}
    , m_mainLayout{new QHBoxLayout(this)}
    , m_searchEdit{new QLineEdit(this)}
    , m_countryCombo{nullptr}
    , m_languageCombo{nullptr}
    , m_genreCombo{nullptr}
    , m_tagCombo{nullptr}
    , m_codecCombo{nullptr}
    , m_minBitrate{nullptr}
    , m_maxBitrate{nullptr}
    , m_settings{settings}
    , m_popupCountryCombo{new MultiColumnComboBox(this)}
    , m_popupLanguageCombo{new MultiColumnComboBox(this)}
    , m_popupGenreCombo{new MultiColumnComboBox(this)}
    , m_popupTagCombo{new MultiColumnComboBox(this)}
    , m_popupCodecCombo{new MultiColumnComboBox(this)}
    , m_popupMinBitrate{new QSpinBox(this)}
    , m_popupMaxBitrate{new QSpinBox(this)}
    , m_popupBitrateWidget{new QWidget(this)}
    , m_filterButton{new ToolButton(settings, this)}
    , m_saveFiltersButton{new ToolButton(settings, this)}
    , m_saveFiltersAction{new QAction(tr("Save filter settings"), this)}
    , m_resetFiltersAction{new QAction(tr("Reset filters"), this)}
    , m_popupActions{new QWidget(this)}
    , m_popupSaveFiltersButton{new ToolButton(settings, m_popupActions)}
    , m_popupResetFiltersButton{new ToolButton(settings, m_popupActions)}
    , m_filterPopup{new QFrame(this, Qt::Popup)}
    , m_popupFiltersLayout{new QGridLayout(m_filterPopup)}
    , m_showFilterButtonText{true}
    , m_tagPopulationGeneration{0}
{
    m_mainLayout->setContentsMargins({});
    m_mainLayout->setSpacing(6);
    m_filterPopup->setFrameShape(QFrame::StyledPanel);
    m_popupFiltersLayout->setContentsMargins(14, 12, 14, 12);
    m_popupFiltersLayout->setHorizontalSpacing(8);
    m_popupFiltersLayout->setVerticalSpacing(8);
    m_popupFiltersLayout->setColumnStretch(1, 1);
    auto* heading = new QLabel(tr("Station filters"), m_filterPopup);
    auto headingFont = heading->font();
    headingFont.setBold(true);
    heading->setFont(headingFont);
    m_popupFiltersLayout->addWidget(heading, 0, 0, 1, 4);
    auto* close = new QToolButton(m_filterPopup);
    close->setAutoRaise(true);
    close->setToolTip(tr("Close filters"));
    close->setIcon(Gui::iconFromTheme(Constants::Icons::Close));
    m_popupFiltersLayout->addWidget(close, 0, 3);
    connect(close, &QToolButton::clicked, m_filterPopup, &QWidget::hide);

    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setPlaceholderText(tr("Search stations"));
    m_searchEdit->setAccessibleName(tr("Search stations"));
    m_searchEdit->setMinimumHeight(30);
    m_mainLayout->addWidget(m_searchEdit, 1);

    m_popupCountryCombo->addItem(tr("Any country"), QString{});
    setupFilterCombo(m_popupCountryCombo);

    m_popupLanguageCombo->addItem(tr("Any language"), QString{});
    setupFilterCombo(m_popupLanguageCombo);

    m_popupGenreCombo->addItem(tr("Any genre"), QString{});
    setupFilterCombo(m_popupGenreCombo);
    populateGenreCombo();

    m_popupTagCombo->addItem(tr("Any tag"), QString{});
    setupFilterCombo(m_popupTagCombo);

    m_popupCodecCombo->addItem(tr("Any codec"), QString{});
    setupFilterCombo(m_popupCodecCombo);

    m_popupMinBitrate->setRange(0, 1000);
    m_popupMinBitrate->setSingleStep(32);
    m_popupMinBitrate->setSuffix(u" kbps"_s);
    m_popupMinBitrate->setSpecialValueText(tr("Min"));
    m_popupMinBitrate->setAccessibleName(tr("Minimum bitrate"));
    m_popupMinBitrate->setToolTip(tr("Minimum bitrate"));

    m_popupMaxBitrate->setRange(0, 1000);
    m_popupMaxBitrate->setSingleStep(32);
    m_popupMaxBitrate->setSuffix(u" kbps"_s);
    m_popupMaxBitrate->setSpecialValueText(tr("Max"));
    m_popupMaxBitrate->setAccessibleName(tr("Maximum bitrate"));
    m_popupMaxBitrate->setToolTip(tr("Maximum bitrate"));

    auto* popupBitrateLayout = new QHBoxLayout(m_popupBitrateWidget);
    popupBitrateLayout->setContentsMargins({});
    popupBitrateLayout->addWidget(m_popupMinBitrate);
    popupBitrateLayout->addWidget(m_popupMaxBitrate);

    const auto setupFilterGroup = [this, settings](FilterControl control, const QString& label) {
        auto& group = filterGroup(control);

        group.label = new QLabel(label + u":"_s, m_filterPopup);

        group.clearButton = new ToolButton(settings, m_filterPopup);
        group.clearButton->setAccessibleName(tr("Clear %1").arg(label));
        group.clearButton->setToolTip(tr("Clear filter"));

        group.pinButton = new ToolButton(settings, m_filterPopup);
        group.pinButton->setAccessibleName(tr("Pin %1 to bar").arg(label));
        group.pinButton->setCheckable(true);
        group.pinButton->setToolTip(tr("Pin filter to bar"));

        QObject::connect(group.clearButton, &QToolButton::clicked, this, [this, control] { clearFilter(control); });
        QObject::connect(group.pinButton, &QToolButton::toggled, this,
                         [this, control](const bool checked) { setFilterPinned(control, checked); });
    };

    setupFilterGroup(FilterControl::Country, tr("Country"));
    setupFilterGroup(FilterControl::Language, tr("Language"));
    setupFilterGroup(FilterControl::Genre, tr("Genre"));
    setupFilterGroup(FilterControl::Tag, tr("Tag"));
    setupFilterGroup(FilterControl::Codec, tr("Codec"));
    setupFilterGroup(FilterControl::Bitrate, tr("Bitrate"));

    auto* popupActionsLayout = new QHBoxLayout(m_popupActions);
    popupActionsLayout->setContentsMargins(0, 0, 0, 0);
    popupActionsLayout->setSpacing(4);

    m_popupSaveFiltersButton->setText(tr("Save filter settings"));
    m_popupSaveFiltersButton->setToolTip(tr("Restore these filters next time. Search text is excluded."));
    m_popupSaveFiltersButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_popupSaveFiltersButton->setAutoRaise(false);

    m_popupResetFiltersButton->setText(tr("Reset filters"));
    m_popupResetFiltersButton->setToolTip(tr("Clear the search, active filters and saved filter settings"));
    m_popupResetFiltersButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_popupResetFiltersButton->setAutoRaise(true);

    popupActionsLayout->addWidget(m_popupResetFiltersButton);
    popupActionsLayout->addStretch();
    popupActionsLayout->addWidget(m_popupSaveFiltersButton);
    auto* separator = new QFrame(m_filterPopup);
    separator->setFrameShape(QFrame::HLine);
    separator->setFrameShadow(QFrame::Sunken);
    const int footerRow = static_cast<int>(FilterControl::Count) + 2;
    m_hideBroken = new QCheckBox(tr("Hide broken stations"), m_filterPopup);
    m_hideBroken->hide();
    m_popupFiltersLayout->addWidget(m_hideBroken, footerRow - 1, 0, 1, 4);
    connect(m_hideBroken, &QCheckBox::toggled, this, &RadioSearch::hideBrokenChanged);
    m_popupFiltersLayout->addWidget(separator, footerRow, 0, 1, 4);
    m_popupFiltersLayout->addWidget(m_popupActions, footerRow + 1, 0, 1, 4);

    QObject::connect(m_popupSaveFiltersButton, &QToolButton::clicked, this, [this] {
        m_filterPopup->hide();
        QMetaObject::invokeMethod(this, &RadioSearch::saveFilterSettings, Qt::QueuedConnection);
    });
    QObject::connect(m_popupResetFiltersButton, &QToolButton::clicked, this, [this] {
        m_filterPopup->hide();
        QMetaObject::invokeMethod(this, [this] { Q_EMIT resetTriggered(); }, Qt::QueuedConnection);
    });

    m_filterButton->setText(tr("Filters"));
    m_filterButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_filterButton->setToolTip(tr("Show filters"));
    m_filterButton->setContextMenuPolicy(Qt::CustomContextMenu);
    m_mainLayout->addWidget(m_filterButton);

    m_saveFiltersAction->setToolTip(tr("Save filter settings"));
    m_saveFiltersAction->setStatusTip(tr("Save the current filter settings"));
    m_saveFiltersButton->setDefaultAction(m_saveFiltersAction);
    m_mainLayout->addWidget(m_saveFiltersButton);

    m_resetFiltersButton = new ToolButton(settings, this);
    m_resetFiltersAction->setToolTip(m_popupResetFiltersButton->toolTip());
    m_resetFiltersAction->setStatusTip(m_popupResetFiltersButton->toolTip());
    m_resetFiltersButton->setDefaultAction(m_resetFiltersAction);
    m_mainLayout->addWidget(m_resetFiltersButton);

    QObject::connect(m_searchEdit, &QLineEdit::textEdited, this, [this](const QString& text) {
        auto state{m_state};
        state.searchText = text;
        setState(state, true);
    });
    QObject::connect(m_popupCountryCombo, &QComboBox::currentIndexChanged, this, [this] {
        if(handleCategoryRetry(m_popupCountryCombo, RadioCategoryType::Country)) {
            return;
        }

        auto state{m_state};
        state.countryCode = m_popupCountryCombo->currentData().toString();
        setState(state, true);
    });
    QObject::connect(m_popupLanguageCombo, &QComboBox::currentIndexChanged, this, [this] {
        if(handleCategoryRetry(m_popupLanguageCombo, RadioCategoryType::Language)) {
            return;
        }

        auto state{m_state};
        state.language = m_popupLanguageCombo->currentData().toString();
        setState(state, true);
    });
    QObject::connect(m_popupGenreCombo, &QComboBox::currentIndexChanged, this, [this] {
        auto state{m_state};
        state.genreTag = m_popupGenreCombo->currentData().toString();
        setState(state, true);
    });
    QObject::connect(m_popupTagCombo, &QComboBox::currentIndexChanged, this, [this] {
        if(handleCategoryRetry(m_popupTagCombo, RadioCategoryType::Tag)) {
            return;
        }

        auto state{m_state};
        state.tag = m_popupTagCombo->currentData().toString();
        setState(state, true);
    });
    QObject::connect(m_popupCodecCombo, &QComboBox::currentIndexChanged, this, [this] {
        if(handleCategoryRetry(m_popupCodecCombo, RadioCategoryType::Codec)) {
            return;
        }

        auto state{m_state};
        state.codec = m_popupCodecCombo->currentData().toString();
        setState(state, true);
    });
    QObject::connect(m_popupMinBitrate, &QSpinBox::valueChanged, this, [this](int value) {
        auto state{m_state};
        state.minBitrate = value;
        setState(state, true);
    });
    QObject::connect(m_popupMaxBitrate, &QSpinBox::valueChanged, this, [this](int value) {
        auto state{m_state};
        state.maxBitrate = value;
        setState(state, true);
    });

    QObject::connect(m_filterButton, &QToolButton::clicked, this, &RadioSearch::showFilterPopup);
    QObject::connect(m_filterButton, &QWidget::customContextMenuRequested, this,
                     &RadioSearch::showFilterButtonContextMenu);
    QObject::connect(m_saveFiltersAction, &QAction::triggered, this, &RadioSearch::saveFilterSettings);
    QObject::connect(m_resetFiltersAction, &QAction::triggered, this, &RadioSearch::resetTriggered);

    loadFilterSettings();
    updateFilterPlacement();
    updateFilterButton();
    refreshThemeIcons();
}

QString RadioSearch::name() const
{
    return tr("Radio Search");
}

QString RadioSearch::layoutName() const
{
    return u"RadioSearch"_s;
}

void RadioSearch::saveLayoutData(QJsonObject& layout)
{
    layout[ShowFilterTextKey] = m_showFilterButtonText;

    for(size_t i{0}; i < filterIndex(FilterControl::Count); ++i) {
        const auto control = static_cast<FilterControl>(i);
        layout.insert(pinLayoutKey(control), filterPinned(control));
    }
}

void RadioSearch::loadLayoutData(const QJsonObject& layout)
{
    m_showFilterButtonText = layout.value(ShowFilterTextKey).toBool(m_showFilterButtonText);

    for(size_t i{0}; i < filterIndex(FilterControl::Count); ++i) {
        const auto control          = static_cast<FilterControl>(i);
        filterGroup(control).pinned = layout.value(pinLayoutKey(control)).toBool(false);
    }

    renderControlsFromState();
    updateFilterPlacement();
    updateFilterButton();
}

RadioSearchRequest RadioSearch::request(bool hideBroken) const
{
    RadioSearchRequest filterRequest;

    filterRequest.displayText = m_state.searchText;
    filterRequest.text        = filterRequest.displayText.trimmed();
    filterRequest.countryCode = m_state.countryCode;
    filterRequest.language    = m_state.language;
    filterRequest.tag         = uniqueTagList({m_state.genreTag, m_state.tag}).join(u","_s);
    filterRequest.order       = u"clickcount"_s;
    filterRequest.bitrateMin  = m_state.minBitrate;
    filterRequest.bitrateMax  = m_state.maxBitrate;
    filterRequest.hideBroken  = hideBroken;

    if(filterRequest.bitrateMax > 0 && filterRequest.bitrateMin > filterRequest.bitrateMax) {
        filterRequest.bitrateMax = filterRequest.bitrateMin;
    }

    filterRequest.codec = m_state.codec;

    return filterRequest;
}

void RadioSearch::setRequest(const RadioSearchRequest& request)
{
    FilterState state;

    state.searchText  = request.displayText.isNull() ? request.text : request.displayText;
    state.countryCode = request.countryCode.trimmed().toUpper();
    state.language    = request.language.trimmed();
    state.codec       = request.codec.trimmed();
    state.minBitrate  = std::max(0, request.bitrateMin);
    state.maxBitrate  = std::max(0, request.bitrateMax);

    QStringList remainingTags;
    const auto splitTags = splitStationTags(request.tag);
    for(const QString& tag : splitTags) {
        if(state.genreTag.isEmpty() && m_popupGenreCombo->findData(tag) >= 0) {
            state.genreTag = tag;
        }
        else {
            remainingTags.emplace_back(tag);
        }
    }
    state.tag = uniqueTagList(remainingTags).join(u","_s);

    setState(state, false);
}

void RadioSearch::setSearchText(const QString& text)
{
    auto state{m_state};
    state.searchText = text;
    setState(state, false);
}

void RadioSearch::focusSearch()
{
    m_searchEdit->setFocus(Qt::OtherFocusReason);
}

void RadioSearch::reset()
{
    m_settings->fileRemove(FilterSettingsKey);
    setState({}, false);
}

void RadioSearch::setCountryCategories(const RadioCategoryList& categories)
{
    m_countryCategories = categories;
    setCategories(m_popupCountryCombo, m_countryCombo, tr("Any country"), categories, FilterControl::Country);
}

void RadioSearch::setLanguageCategories(const RadioCategoryList& categories)
{
    m_languageCategories = categories;
    setCategories(m_popupLanguageCombo, m_languageCombo, tr("Any language"), categories, FilterControl::Language);
}

void RadioSearch::setTagCategories(const RadioCategoryList& categories)
{
    m_tagCategories = categories;
    populateTagCombo();
}

void RadioSearch::setCodecCategories(const RadioCategoryList& categories)
{
    m_codecCategories = categories;
    setCategories(m_popupCodecCombo, m_codecCombo, tr("Any codec"), categories, FilterControl::Codec);
}

void RadioSearch::setCountryCategoriesFailed(const QString& error)
{
    setCategoriesFailed(m_popupCountryCombo, m_countryCombo, tr("Any country"),
                        error.isEmpty() ? tr("Countries unavailable — select to retry")
                                        : tr("Countries unavailable: %1 — select to retry").arg(error),
                        FilterControl::Country);
}

void RadioSearch::setLanguageCategoriesFailed(const QString& error)
{
    setCategoriesFailed(m_popupLanguageCombo, m_languageCombo, tr("Any language"),
                        error.isEmpty() ? tr("Languages unavailable — select to retry")
                                        : tr("Languages unavailable: %1 — select to retry").arg(error),
                        FilterControl::Language);
}

void RadioSearch::setTagCategoriesFailed(const QString& error)
{
    ++m_tagPopulationGeneration;
    setCategoriesFailed(m_popupTagCombo, m_tagCombo, tr("Any tag"),
                        error.isEmpty() ? tr("Tags unavailable — select to retry")
                                        : tr("Tags unavailable: %1 — select to retry").arg(error),
                        FilterControl::Tag);
}

void RadioSearch::setCodecCategoriesFailed(const QString& error)
{
    setCategoriesFailed(m_popupCodecCombo, m_codecCombo, tr("Any codec"),
                        error.isEmpty() ? tr("Codecs unavailable — select to retry")
                                        : tr("Codecs unavailable: %1 — select to retry").arg(error),
                        FilterControl::Codec);
}

QString RadioSearch::countryName(const QString& countryCode) const
{
    const int index = m_popupCountryCombo->findData(countryCode.trimmed());
    return index >= 0 ? m_popupCountryCombo->itemText(index) : countryCode.trimmed();
}

QString RadioSearch::tagName(const QString& tag) const
{
    QStringList names;
    const auto splitTags = splitStationTags(tag);
    for(const QString& entry : splitTags) {
        if(m_genreNames.contains(entry)) {
            names.emplace_back(m_genreNames.at(entry));
        }
        else if(m_tagNames.contains(entry)) {
            names.emplace_back(m_tagNames.at(entry));
        }
        else {
            names.emplace_back(entry);
        }
    }
    return names.join(u", "_s);
}

void RadioSearch::saveFilterSettings()
{
    QVariantMap settings;
    settings[u"countryCode"_s] = m_state.countryCode;
    settings[u"language"_s]    = m_state.language;
    settings[u"genreTag"_s]    = m_state.genreTag;
    settings[u"tag"_s]         = m_state.tag;
    settings[u"codec"_s]       = m_state.codec;
    settings[u"minBitrate"_s]  = m_state.minBitrate;
    settings[u"maxBitrate"_s]  = m_state.maxBitrate;

    m_settings->fileSet(FilterSettingsKey, settings);

    auto* anchor = m_saveFiltersButton->isVisible() ? m_saveFiltersButton : m_filterButton;
    QToolTip::showText(anchor->mapToGlobal(QPoint{0, anchor->height()}), tr("Filter settings saved"), anchor, {}, 1500);
}

void RadioSearch::refreshThemeIcons()
{
    m_filterButton->setIcon(Gui::iconFromTheme(Constants::Icons::Filter));

    for(size_t i{0}; i < m_filterGroups.size(); ++i) {
        updatePinButtonIcon(m_filterGroups.at(i).pinButton, filterPinned(static_cast<FilterControl>(i)));
    }

    updateFilterClearButtons();
    Gui::setThemeIcon(m_saveFiltersAction, "document-save");
    if(m_popupSaveFiltersButton) {
        Gui::setThemeIcon(m_popupSaveFiltersButton, "document-save");
    }
    Gui::setThemeIcon(m_resetFiltersAction, Constants::Icons::Clear);
    if(m_popupResetFiltersButton) {
        Gui::setThemeIcon(m_popupResetFiltersButton, Constants::Icons::Clear);
    }
}

void RadioSearch::loadFilterSettings()
{
    const QVariantMap settings = m_settings->fileValue(FilterSettingsKey).toMap();
    if(settings.isEmpty()) {
        return;
    }

    FilterState state{m_state};
    state.countryCode = settings.value(u"countryCode"_s).toString();
    state.language    = settings.value(u"language"_s).toString();
    state.genreTag    = settings.value(u"genreTag"_s).toString();
    state.tag         = settings.value(u"tag"_s).toString();
    state.codec       = settings.value(u"codec"_s).toString();
    state.minBitrate  = settings.value(u"minBitrate"_s).toInt();
    state.maxBitrate  = settings.value(u"maxBitrate"_s).toInt();

    setState(state, false);
}

void RadioSearch::setCategories(MultiColumnComboBox* popupCombo, MultiColumnComboBox* pinnedCombo,
                                const QString& anyLabel, const RadioCategoryList& categories, FilterControl control)
{
    const QSignalBlocker popupBlocker{popupCombo};
    std::optional<QSignalBlocker> pinnedBlocker;
    if(pinnedCombo) {
        pinnedBlocker.emplace(pinnedCombo);
    }

    std::vector combos{popupCombo};
    if(pinnedCombo) {
        combos.push_back(pinnedCombo);
    }

    for(auto* combo : combos) {
        combo->clear();
        combo->addItem(anyLabel, QString{});
    }

    RadioCategoryList sorted{categories};
    std::ranges::sort(sorted, [](const RadioCategory& lhs, const RadioCategory& rhs) {
        return QString::localeAwareCompare(lhs.name, rhs.name) < 0;
    });

    for(const auto& category : sorted) {
        for(auto* combo : combos) {
            combo->addItem(category.name, category.value);
        }
    }

    renderControlFromState(control);
    updateFilterButton();
}

void RadioSearch::setCategoriesFailed(MultiColumnComboBox* popupCombo, MultiColumnComboBox* pinnedCombo,
                                      const QString& anyLabel, const QString& failureLabel, FilterControl control)
{
    const QSignalBlocker popupBlocker{popupCombo};
    std::optional<QSignalBlocker> pinnedBlocker;
    if(pinnedCombo) {
        pinnedBlocker.emplace(pinnedCombo);
    }

    std::vector combos{popupCombo};
    if(pinnedCombo) {
        combos.push_back(pinnedCombo);
    }

    for(auto* combo : combos) {
        combo->clear();
        combo->addItem(anyLabel, QString{});
        combo->addItem(failureLabel, QString{});
        combo->setItemData(1, RetryCategoryData, RetryCategoryRole);
    }

    renderControlFromState(control);
    updateFilterButton();
}

bool RadioSearch::handleCategoryRetry(QComboBox* combo, const RadioCategoryType type)
{
    if(!combo || combo->itemData(combo->currentIndex(), RetryCategoryRole).toString() != RetryCategoryData) {
        return false;
    }

    const QSignalBlocker blocker{combo};
    combo->setCurrentIndex(0);
    Q_EMIT categoryRetryRequested(type);
    return true;
}

void RadioSearch::populateGenreCombo()
{
    const QSignalBlocker popupBlocker{m_popupGenreCombo};
    std::optional<QSignalBlocker> pinnedBlocker;
    if(m_genreCombo) {
        pinnedBlocker.emplace(m_genreCombo);
    }

    std::vector combos{m_popupGenreCombo};
    if(m_genreCombo) {
        combos.push_back(m_genreCombo);
    }

    for(auto* combo : combos) {
        combo->clear();
        combo->addItem(tr("Any genre"), QString{});
    }

    m_genreNames.clear();

    RadioGuideTagList genreTags = RadioGuideConfigStore::defaultGenreTags();
    std::ranges::sort(genreTags, [](const RadioGuideTag& lhs, const RadioGuideTag& rhs) {
        return QString::localeAwareCompare(lhs.name, rhs.name) < 0;
    });

    std::unordered_set<QString> seenTags;

    for(const RadioGuideTag& tag : genreTags) {
        const QString value = tag.tag.trimmed();
        if(value.isEmpty() || seenTags.contains(value)) {
            continue;
        }

        seenTags.emplace(value);

        for(auto* combo : combos) {
            combo->addItem(tag.name, value);
        }

        m_genreNames.emplace(value, tag.name);
    }

    if(m_filterGroups.at(filterIndex(FilterControl::Genre)).label) {
        renderControlFromState(FilterControl::Genre);
        updateFilterButton();
    }
}

void RadioSearch::populateTagCombo()
{
    const uint64_t generation = ++m_tagPopulationGeneration;

    Utils::asyncExec([categories = m_tagCategories, anyTag = tr("Any tag")] mutable {
        StringCollator collator;
        collator.setCaseSensitivity(Qt::CaseInsensitive);

        std::ranges::sort(categories, [&collator](const RadioCategory& lhs, const RadioCategory& rhs) {
            return collator.compare(lhs.name, rhs.name) < 0;
        });

        auto comboData = std::make_unique<TagComboData>();
        comboData->items.reserve(categories.size() + 1);
        comboData->names.reserve(categories.size());

        const auto appendItem = [&comboData](const QString& name, const QString& value) {
            auto item = std::make_unique<QStandardItem>(name);
            item->setData(value, Qt::UserRole);
            comboData->items.push_back(std::move(item));
        };

        appendItem(anyTag, {});
        for(const auto& tag : categories) {
            appendItem(tag.name, tag.value);
            comboData->names.emplace(tag.value, tag.name);
        }

        return comboData;
    }).then(this, [this, generation](std::unique_ptr<TagComboData> comboData) {
        if(generation != m_tagPopulationGeneration) {
            return;
        }

        const QSignalBlocker popupBlocker{m_popupTagCombo};
        std::optional<QSignalBlocker> pinnedBlocker;
        if(m_tagCombo) {
            pinnedBlocker.emplace(m_tagCombo);
        }

        auto* model = qobject_cast<QStandardItemModel*>(m_popupTagCombo->model());
        model->clear();

        QList<QStandardItem*> items;
        items.reserve(static_cast<qsizetype>(comboData->items.size()));
        for(auto& item : comboData->items) {
            items.push_back(item.release());
        }
        model->invisibleRootItem()->appendRows(items);

        m_tagNames = std::move(comboData->names);

        renderControlFromState(FilterControl::Tag);
        updateFilterButton();
    });
}

void RadioSearch::setState(const FilterState& state, const bool notify)
{
    auto normalised{state};
    normalised.minBitrate
        = std::clamp(normalised.minBitrate, m_popupMinBitrate->minimum(), m_popupMinBitrate->maximum());
    normalised.maxBitrate
        = std::clamp(normalised.maxBitrate, m_popupMaxBitrate->minimum(), m_popupMaxBitrate->maximum());
    const bool changed = m_state.searchText != normalised.searchText || m_state.countryCode != normalised.countryCode
                      || m_state.language != normalised.language || m_state.genreTag != normalised.genreTag
                      || m_state.tag != normalised.tag || m_state.codec != normalised.codec
                      || m_state.minBitrate != normalised.minBitrate || m_state.maxBitrate != normalised.maxBitrate;

    m_state = normalised;
    renderControlsFromState();
    updateFilterButton();

    if(changed && notify) {
        Q_EMIT filterChanged();
    }
}

void RadioSearch::renderControlsFromState()
{
    if(m_searchEdit->text() != m_state.searchText) {
        const QSignalBlocker blocker{m_searchEdit};
        m_searchEdit->setText(m_state.searchText);
    }

    renderControlFromState(FilterControl::Country);
    renderControlFromState(FilterControl::Language);
    renderControlFromState(FilterControl::Genre);
    renderControlFromState(FilterControl::Tag);
    renderControlFromState(FilterControl::Codec);
    renderControlFromState(FilterControl::Bitrate);
}

void RadioSearch::renderControlFromState(FilterControl control)
{
    switch(control) {
        case FilterControl::Country: {
            const QSignalBlocker popupBlocker{m_popupCountryCombo};
            syncComboValue(m_popupCountryCombo, m_state.countryCode);
            updateFilterComboWidth(m_popupCountryCombo);
            if(m_countryCombo) {
                const QSignalBlocker pinnedBlocker{m_countryCombo};
                syncComboValue(m_countryCombo, m_state.countryCode);
                updateFilterComboWidth(m_countryCombo);
            }
        } break;
        case FilterControl::Language: {
            const QSignalBlocker popupBlocker{m_popupLanguageCombo};
            syncComboValue(m_popupLanguageCombo, m_state.language);
            updateFilterComboWidth(m_popupLanguageCombo);
            if(m_languageCombo) {
                const QSignalBlocker pinnedBlocker{m_languageCombo};
                syncComboValue(m_languageCombo, m_state.language);
                updateFilterComboWidth(m_languageCombo);
            }
        } break;
        case FilterControl::Genre: {
            const QSignalBlocker popupBlocker{m_popupGenreCombo};
            syncComboValue(m_popupGenreCombo, m_state.genreTag);
            updateFilterComboWidth(m_popupGenreCombo);
            if(m_genreCombo) {
                const QSignalBlocker pinnedBlocker{m_genreCombo};
                syncComboValue(m_genreCombo, m_state.genreTag);
                updateFilterComboWidth(m_genreCombo);
            }
        } break;
        case FilterControl::Tag: {
            const QSignalBlocker popupBlocker{m_popupTagCombo};
            ensureComboValue(m_popupTagCombo, tagName(m_state.tag), m_state.tag);
            syncComboValue(m_popupTagCombo, m_state.tag);
            updateFilterComboWidth(m_popupTagCombo);
            if(m_tagCombo) {
                const QSignalBlocker pinnedBlocker{m_tagCombo};
                ensureComboValue(m_tagCombo, tagName(m_state.tag), m_state.tag);
                syncComboValue(m_tagCombo, m_state.tag);
                updateFilterComboWidth(m_tagCombo);
            }
        } break;
        case FilterControl::Codec: {
            const QSignalBlocker popupBlocker{m_popupCodecCombo};
            syncComboValue(m_popupCodecCombo, m_state.codec);
            updateFilterComboWidth(m_popupCodecCombo);
            if(m_codecCombo) {
                const QSignalBlocker pinnedBlocker{m_codecCombo};
                syncComboValue(m_codecCombo, m_state.codec);
                updateFilterComboWidth(m_codecCombo);
            }
        } break;
        case FilterControl::Bitrate: {
            const QSignalBlocker minPopupBlocker{m_popupMinBitrate};
            const QSignalBlocker maxPopupBlocker{m_popupMaxBitrate};
            m_popupMinBitrate->setValue(m_state.minBitrate);
            m_popupMaxBitrate->setValue(m_state.maxBitrate);
            if(m_minBitrate) {
                const QSignalBlocker minPinnedBlocker{m_minBitrate};
                m_minBitrate->setValue(m_state.minBitrate);
            }
            if(m_maxBitrate) {
                const QSignalBlocker maxPinnedBlocker{m_maxBitrate};
                m_maxBitrate->setValue(m_state.maxBitrate);
            }
        } break;
        case FilterControl::Count:
            break;
    }
}

int RadioSearch::activeFilterCount() const
{
    int count{0};

    if(filterActive(FilterControl::Country)) {
        ++count;
    }
    if(filterActive(FilterControl::Language)) {
        ++count;
    }
    if(filterActive(FilterControl::Genre)) {
        ++count;
    }
    if(filterActive(FilterControl::Tag)) {
        ++count;
    }
    if(filterActive(FilterControl::Codec)) {
        ++count;
    }
    if(filterActive(FilterControl::Bitrate)) {
        ++count;
    }

    return count;
}

bool RadioSearch::filterActive(FilterControl control) const
{
    switch(control) {
        case FilterControl::Country:
            return !m_state.countryCode.trimmed().isEmpty();
        case FilterControl::Language:
            return !m_state.language.trimmed().isEmpty();
        case FilterControl::Genre:
            return !m_state.genreTag.trimmed().isEmpty();
        case FilterControl::Tag:
            return !m_state.tag.trimmed().isEmpty();
        case FilterControl::Codec:
            return !m_state.codec.trimmed().isEmpty();
        case FilterControl::Bitrate:
            return m_state.minBitrate > 0 || m_state.maxBitrate > 0;
        case FilterControl::Count:
            break;
    }

    return false;
}

void RadioSearch::setHideBroken(bool hide)
{
    const QSignalBlocker blocker{m_hideBroken};
    m_hideBroken->setChecked(hide);
    m_hideBroken->show();
}

void RadioSearch::showCountries()
{
    showFilterPopup();
    m_popupCountryCombo->showPopup();
}

void RadioSearch::showLanguages()
{
    showFilterPopup();
    m_popupLanguageCombo->showPopup();
}

void RadioSearch::showGenres()
{
    showFilterPopup();
    m_popupGenreCombo->showPopup();
}

QWidget* RadioSearch::createFilterChips(QWidget* parent)
{
    m_saveFiltersButton->hide();
    m_resetFiltersButton->hide();
    m_searchEdit->addAction(Gui::iconFromTheme(Constants::Icons::Search), QLineEdit::LeadingPosition)
        ->setEnabled(false);
    m_chips = new QWidget(parent);
    auto* layout = new QHBoxLayout(m_chips);
    layout->setContentsMargins({});
    layout->setSpacing(6);
    for(size_t i = 0; i < filterIndex(FilterControl::Count); ++i) {
        const auto control = static_cast<FilterControl>(i);
        auto* chip = new QToolButton(m_chips);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        chip->setMinimumWidth(36);
        chip->setStyleSheet(u"QToolButton {background: palette(alternate-base); color: palette(text);"
                            "border: 1px solid palette(mid); border-radius: 11px; padding: 4px 10px;}"
                            "QToolButton:hover {background: palette(highlight); color: palette(highlighted-text);}"_s);
        filterGroup(control).chip = chip;
        layout->addWidget(chip);
        connect(chip, &QToolButton::clicked, this, [this, control] { clearFilter(control); });
    }
    auto* clear = new QToolButton(m_chips);
    clear->setText(tr("Clear all"));
    clear->setAutoRaise(true);
    clear->setToolTip(tr("Clear active filters and keep your saved settings"));
    connect(clear, &QToolButton::clicked, this, [this] {
        FilterState state;
        state.searchText = m_state.searchText;
        setState(state, true);
    });
    layout->addWidget(clear);
    layout->addStretch();
    updateFilterButton();
    return m_chips;
}

void RadioSearch::updateFilterButton()
{
    const int count = activeFilterCount();
    if(m_chips) {
        m_chips->setVisible(count > 0);
    }
    if(count > 0) {
        m_filterButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        //: %1 is the number of active search filters
        m_filterButton->setText(m_showFilterButtonText ? tr("Filters (%1)").arg(count) : u"(%1)"_s.arg(count));
        QStringList summary;
        for(size_t i{0}; i < filterIndex(FilterControl::Count); ++i) {
            const auto control = static_cast<FilterControl>(i);
            auto* chip = filterGroup(control).chip.data();
            if(chip) {
                chip->setVisible(filterActive(control));
            }
            if(!filterActive(control)) {
                continue;
            }
            QString value;
            switch(control) {
                case FilterControl::Country: value = countryName(m_state.countryCode); break;
                case FilterControl::Language: value = m_state.language; break;
                case FilterControl::Genre: value = m_popupGenreCombo->currentText(); break;
                case FilterControl::Tag: value = tagName(m_state.tag); break;
                case FilterControl::Codec: value = m_state.codec; break;
                case FilterControl::Bitrate:
                    if(m_state.minBitrate && m_state.maxBitrate) {
                        value = tr("%1–%2 kbps").arg(m_state.minBitrate).arg(std::max(m_state.minBitrate, m_state.maxBitrate));
                    }
                    else {
                        value = m_state.minBitrate ? tr("≥ %1 kbps").arg(m_state.minBitrate)
                                                   : tr("≤ %1 kbps").arg(m_state.maxBitrate);
                    }
                    break;
                case FilterControl::Count: break;
            }
            summary.append(filterGroup(control).label->text() + u' ' + value);
            if(chip) {
                chip->setText(chip->fontMetrics().elidedText(value, Qt::ElideRight, 130).replace(u"&"_s, u"&&"_s)
                              + u"  ×"_s);
                chip->setToolTip(tr("Remove %1").arg(summary.back()));
                chip->setAccessibleName(chip->toolTip());
            }
        }
        m_filterButton->setToolTip(summary.join(u'\n'));
    }
    else {
        m_filterButton->setToolButtonStyle(m_showFilterButtonText ? Qt::ToolButtonTextBesideIcon
                                                                  : Qt::ToolButtonIconOnly);
        m_filterButton->setText(m_showFilterButtonText ? tr("Filters") : QString{});
        m_filterButton->setToolTip(tr("Show filters"));
    }

    updateFilterClearButtons();
}

void RadioSearch::updateFilterClearButtons()
{
    const QIcon clearIcon = Gui::iconFromTheme(Constants::Icons::Close);
    for(size_t i{0}; i < filterIndex(FilterControl::Count); ++i) {
        const auto control = static_cast<FilterControl>(i);
        auto& group        = filterGroup(control);

        if(!group.clearButton) {
            continue;
        }

        const bool active = filterActive(control);
        auto font = group.label->font();
        font.setBold(active);
        group.label->setFont(font);
        group.clearButton->setEnabled(active);
        group.clearButton->setIcon(active ? clearIcon : QIcon{});
        group.clearButton->setToolTip(active ? tr("Clear filter") : QString{});
    }
}

void RadioSearch::clearFilter(FilterControl control)
{
    auto state{m_state};

    switch(control) {
        case FilterControl::Country:
            state.countryCode.clear();
            break;
        case FilterControl::Language:
            state.language.clear();
            break;
        case FilterControl::Genre:
            state.genreTag.clear();
            break;
        case FilterControl::Tag:
            state.tag.clear();
            break;
        case FilterControl::Codec:
            state.codec.clear();
            break;
        case FilterControl::Bitrate:
            state.minBitrate = 0;
            state.maxBitrate = 0;
            break;
        case FilterControl::Count:
            break;
    }

    setState(state, true);
}

void RadioSearch::ensurePinnedControls(FilterControl control)
{
    if(!m_pinnedFiltersWidget || !m_pinnedFiltersLayout) {
        m_pinnedFiltersWidget = new QWidget(this);
        m_pinnedFiltersLayout = new QHBoxLayout(m_pinnedFiltersWidget);
        m_pinnedFiltersLayout->setContentsMargins({});
        m_mainLayout->insertWidget(1, m_pinnedFiltersWidget);
    }

    const auto copyComboItems = [](const QComboBox* source, QComboBox* target) {
        target->clear();
        for(int i{0}; i < source->count(); ++i) {
            target->addItem(source->itemIcon(i), source->itemText(i), source->itemData(i));
            target->setItemData(i, source->itemData(i, RetryCategoryRole), RetryCategoryRole);
        }
    };

    switch(control) {
        case FilterControl::Country: {
            if(m_countryCombo) {
                return;
            }

            m_countryCombo = new MultiColumnComboBox(m_pinnedFiltersWidget);
            setupFilterCombo(m_countryCombo);

            if(!m_countryCategories.empty()) {
                setCategories(m_popupCountryCombo, m_countryCombo, tr("Any country"), m_countryCategories, control);
            }
            else {
                copyComboItems(m_popupCountryCombo, m_countryCombo);
            }
            syncComboValue(m_countryCombo, m_state.countryCode);
            updateFilterComboWidth(m_countryCombo);

            QObject::connect(m_countryCombo, &QComboBox::currentIndexChanged, this, [this] {
                if(handleCategoryRetry(m_countryCombo, RadioCategoryType::Country)) {
                    return;
                }

                auto state{m_state};
                state.countryCode = m_countryCombo->currentData().toString();
                setState(state, true);
            });
            break;
        }
        case FilterControl::Language: {
            if(m_languageCombo) {
                return;
            }

            m_languageCombo = new MultiColumnComboBox(m_pinnedFiltersWidget);
            setupFilterCombo(m_languageCombo);

            if(!m_languageCategories.empty()) {
                setCategories(m_popupLanguageCombo, m_languageCombo, tr("Any language"), m_languageCategories, control);
            }
            else {
                copyComboItems(m_popupLanguageCombo, m_languageCombo);
            }
            syncComboValue(m_languageCombo, m_state.language);
            updateFilterComboWidth(m_languageCombo);

            QObject::connect(m_languageCombo, &QComboBox::currentIndexChanged, this, [this] {
                if(handleCategoryRetry(m_languageCombo, RadioCategoryType::Language)) {
                    return;
                }

                auto state{m_state};
                state.language = m_languageCombo->currentData().toString();
                setState(state, true);
            });
            break;
        }
        case FilterControl::Genre: {
            if(m_genreCombo) {
                return;
            }

            m_genreCombo = new MultiColumnComboBox(m_pinnedFiltersWidget);
            setupFilterCombo(m_genreCombo);
            populateGenreCombo();
            syncComboValue(m_genreCombo, m_state.genreTag);
            updateFilterComboWidth(m_genreCombo);

            QObject::connect(m_genreCombo, &QComboBox::currentIndexChanged, this, [this] {
                auto state{m_state};
                state.genreTag = m_genreCombo->currentData().toString();
                setState(state, true);
            });
            break;
        }
        case FilterControl::Tag: {
            if(m_tagCombo) {
                return;
            }

            m_tagCombo = new MultiColumnComboBox(m_pinnedFiltersWidget);
            m_tagCombo->setModel(m_popupTagCombo->model());
            setupFilterCombo(m_tagCombo);
            syncComboValue(m_tagCombo, m_state.tag);
            updateFilterComboWidth(m_tagCombo);

            QObject::connect(m_tagCombo, &QComboBox::currentIndexChanged, this, [this] {
                if(handleCategoryRetry(m_tagCombo, RadioCategoryType::Tag)) {
                    return;
                }

                auto state{m_state};
                state.tag = m_tagCombo->currentData().toString();
                setState(state, true);
            });
            break;
        }
        case FilterControl::Codec: {
            if(m_codecCombo) {
                return;
            }

            m_codecCombo = new MultiColumnComboBox(m_pinnedFiltersWidget);
            setupFilterCombo(m_codecCombo);

            if(!m_codecCategories.empty()) {
                setCategories(m_popupCodecCombo, m_codecCombo, tr("Any codec"), m_codecCategories, control);
            }
            else {
                copyComboItems(m_popupCodecCombo, m_codecCombo);
            }
            syncComboValue(m_codecCombo, m_state.codec);
            updateFilterComboWidth(m_codecCombo);

            QObject::connect(m_codecCombo, &QComboBox::currentIndexChanged, this, [this] {
                if(handleCategoryRetry(m_codecCombo, RadioCategoryType::Codec)) {
                    return;
                }

                auto state{m_state};
                state.codec = m_codecCombo->currentData().toString();
                setState(state, true);
            });
            break;
        }
        case FilterControl::Bitrate: {
            if(m_minBitrate && m_maxBitrate) {
                return;
            }

            m_minBitrate = new QSpinBox(m_pinnedFiltersWidget);
            m_minBitrate->setRange(0, 1000);
            m_minBitrate->setSingleStep(32);
            m_minBitrate->setSuffix(u" kbps"_s);
            m_minBitrate->setSpecialValueText(tr("Min bitrate"));
            m_minBitrate->setValue(m_state.minBitrate);

            m_maxBitrate = new QSpinBox(m_pinnedFiltersWidget);
            m_maxBitrate->setRange(0, 1000);
            m_maxBitrate->setSingleStep(32);
            m_maxBitrate->setSuffix(u" kbps"_s);
            m_maxBitrate->setSpecialValueText(tr("Max bitrate"));
            m_maxBitrate->setValue(m_state.maxBitrate);

            QObject::connect(m_minBitrate, &QSpinBox::valueChanged, this, [this](int value) {
                auto state{m_state};
                state.minBitrate = value;
                setState(state, true);
            });
            QObject::connect(m_maxBitrate, &QSpinBox::valueChanged, this, [this](int value) {
                auto state{m_state};
                state.maxBitrate = value;
                setState(state, true);
            });
            break;
        }
        case FilterControl::Count:
            break;
    }

    renderControlFromState(control);
}

void RadioSearch::showFilterPopup()
{
    renderControlsFromState();
    updateFilterPlacement();

    m_filterPopup->adjustSize();
    const QPoint popupPosition = m_filterButton->mapToGlobal(QPoint{0, m_filterButton->height()});

    int popupX = layoutDirection() == Qt::RightToLeft ? popupPosition.x()
                                                      : popupPosition.x() + m_filterButton->width() - m_filterPopup->width();
    int popupY = popupPosition.y();
    if(const QScreen* searchScreen = screen()) {
        const QRect available = searchScreen->availableGeometry();
        popupX = std::clamp(popupX, available.left(),
                            std::max(available.left(), available.right() - m_filterPopup->width() + 1));
        if(popupY + m_filterPopup->height() - 1 > available.bottom()) {
            popupY = std::max(available.top(), m_filterButton->mapToGlobal(QPoint{0, 0}).y() - m_filterPopup->height());
        }
    }

    m_filterPopup->move(popupX, popupY);
    m_filterPopup->show();
}

void RadioSearch::showFilterButtonContextMenu(const QPoint& pos)
{
    auto* menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    Utils::forwardMenuStatusTips(menu);

    auto* saveFiltersAction = menu->addAction(m_saveFiltersAction->icon(), m_saveFiltersAction->text());
    saveFiltersAction->setEnabled(m_saveFiltersAction->isEnabled());
    saveFiltersAction->setStatusTip(m_saveFiltersAction->statusTip());
    QObject::connect(saveFiltersAction, &QAction::triggered, this, &RadioSearch::saveFilterSettings,
                     Qt::QueuedConnection);

    auto* resetFiltersAction = menu->addAction(m_resetFiltersAction->icon(), tr("Reset filters"));
    resetFiltersAction->setStatusTip(m_resetFiltersAction->statusTip());
    QObject::connect(resetFiltersAction, &QAction::triggered, this, &RadioSearch::resetTriggered);

    menu->addSeparator();

    auto* showLabelAction = new QAction(tr("Show label"), menu);
    showLabelAction->setCheckable(true);
    showLabelAction->setChecked(m_showFilterButtonText);
    QObject::connect(showLabelAction, &QAction::triggered, this, [this](bool checked) {
        m_showFilterButtonText = checked;
        updateFilterButton();
    });

    menu->addAction(showLabelAction);
    menu->popup(m_filterButton->mapToGlobal(pos));
}

void RadioSearch::updateFilterPlacement()
{
    int pinnedCount{0};
    int popupRow{1};
    updateFilterClearButtons();

    const auto removePinnedControl = [this](FilterControl control) {
        switch(control) {
            case FilterControl::Country:
                if(m_countryCombo) {
                    m_pinnedFiltersLayout->removeWidget(m_countryCombo);
                }
                break;
            case FilterControl::Language:
                if(m_languageCombo) {
                    m_pinnedFiltersLayout->removeWidget(m_languageCombo);
                }
                break;
            case FilterControl::Genre:
                if(m_genreCombo) {
                    m_pinnedFiltersLayout->removeWidget(m_genreCombo);
                }
                break;
            case FilterControl::Tag:
                if(m_tagCombo) {
                    m_pinnedFiltersLayout->removeWidget(m_tagCombo);
                }
                break;
            case FilterControl::Codec:
                if(m_codecCombo) {
                    m_pinnedFiltersLayout->removeWidget(m_codecCombo);
                }
                break;
            case FilterControl::Bitrate:
                if(m_minBitrate) {
                    m_pinnedFiltersLayout->removeWidget(m_minBitrate);
                }
                if(m_maxBitrate) {
                    m_pinnedFiltersLayout->removeWidget(m_maxBitrate);
                }
                break;
            case FilterControl::Count:
                break;
        }
    };

    const auto deletePinnedControl = [this, &removePinnedControl](FilterControl control) {
        removePinnedControl(control);

        switch(control) {
            case FilterControl::Country:
                delete m_countryCombo;
                break;
            case FilterControl::Language:
                delete m_languageCombo;
                break;
            case FilterControl::Genre:
                delete m_genreCombo;
                break;
            case FilterControl::Tag:
                delete m_tagCombo;
                break;
            case FilterControl::Codec:
                delete m_codecCombo;
                break;
            case FilterControl::Bitrate:
                delete m_minBitrate;
                delete m_maxBitrate;
                break;
            case FilterControl::Count:
                break;
        }
    };

    const auto addPinnedControl = [this](FilterControl control) {
        switch(control) {
            case FilterControl::Country:
                m_pinnedFiltersLayout->addWidget(m_countryCombo);
                break;
            case FilterControl::Language:
                m_pinnedFiltersLayout->addWidget(m_languageCombo);
                break;
            case FilterControl::Genre:
                m_pinnedFiltersLayout->addWidget(m_genreCombo);
                break;
            case FilterControl::Tag:
                m_pinnedFiltersLayout->addWidget(m_tagCombo);
                break;
            case FilterControl::Codec:
                m_pinnedFiltersLayout->addWidget(m_codecCombo);
                break;
            case FilterControl::Bitrate:
                m_pinnedFiltersLayout->addWidget(m_minBitrate);
                m_pinnedFiltersLayout->addWidget(m_maxBitrate);
                break;
            case FilterControl::Count:
                break;
        }
    };

    for(size_t i{0}; i < filterIndex(FilterControl::Count); ++i) {
        const auto control = static_cast<FilterControl>(i);
        auto& group        = filterGroup(control);

        m_popupFiltersLayout->removeWidget(group.label);
        m_popupFiltersLayout->removeWidget(group.clearButton);
        m_popupFiltersLayout->removeWidget(group.pinButton);

        switch(control) {
            case FilterControl::Country:
                m_popupFiltersLayout->removeWidget(m_popupCountryCombo);
                break;
            case FilterControl::Language:
                m_popupFiltersLayout->removeWidget(m_popupLanguageCombo);
                break;
            case FilterControl::Genre:
                m_popupFiltersLayout->removeWidget(m_popupGenreCombo);
                break;
            case FilterControl::Tag:
                m_popupFiltersLayout->removeWidget(m_popupTagCombo);
                break;
            case FilterControl::Codec:
                m_popupFiltersLayout->removeWidget(m_popupCodecCombo);
                break;
            case FilterControl::Bitrate:
                m_popupFiltersLayout->removeWidget(m_popupBitrateWidget);
                break;
            case FilterControl::Count:
                break;
        }

        const bool pinned = filterPinned(control);
        {
            const QSignalBlocker blocker{group.pinButton};
            group.pinButton->setChecked(pinned);
        }

        const QString tooltip = pinned ? tr("Unpin filter") : tr("Pin filter to bar");
        group.pinButton->setToolTip(tooltip);
        updatePinButtonIcon(group.pinButton, pinned);

        if(pinned) {
            removePinnedControl(control);
            ensurePinnedControls(control);
            addPinnedControl(control);

            ++pinnedCount;
        }
        else {
            deletePinnedControl(control);
        }

        m_popupFiltersLayout->addWidget(group.label, popupRow, 0);

        switch(control) {
            case FilterControl::Country:
                m_popupFiltersLayout->addWidget(m_popupCountryCombo, popupRow, 1);
                break;
            case FilterControl::Language:
                m_popupFiltersLayout->addWidget(m_popupLanguageCombo, popupRow, 1);
                break;
            case FilterControl::Genre:
                m_popupFiltersLayout->addWidget(m_popupGenreCombo, popupRow, 1);
                break;
            case FilterControl::Tag:
                m_popupFiltersLayout->addWidget(m_popupTagCombo, popupRow, 1);
                break;
            case FilterControl::Codec:
                m_popupFiltersLayout->addWidget(m_popupCodecCombo, popupRow, 1);
                break;
            case FilterControl::Bitrate:
                m_popupFiltersLayout->addWidget(m_popupBitrateWidget, popupRow, 1);
                break;
            case FilterControl::Count:
                break;
        }

        m_popupFiltersLayout->addWidget(group.clearButton, popupRow, 2);
        m_popupFiltersLayout->addWidget(group.pinButton, popupRow, 3);
        ++popupRow;
    }

    if(m_pinnedFiltersWidget && pinnedCount <= 0) {
        m_pinnedFiltersWidget->deleteLater();
    }
}

void RadioSearch::setFilterPinned(FilterControl control, bool pinned)
{
    auto& group = filterGroup(control);
    if(std::exchange(group.pinned, pinned) == pinned) {
        return;
    }

    updateFilterPlacement();

    if(m_filterPopup->isVisible()) {
        m_filterPopup->adjustSize();
    }
}

bool RadioSearch::filterPinned(FilterControl control) const
{
    return filterGroup(control).pinned;
}

size_t RadioSearch::filterIndex(FilterControl control)
{
    return static_cast<size_t>(control);
}

RadioSearch::FilterGroup& RadioSearch::filterGroup(FilterControl control)
{
    return m_filterGroups.at(filterIndex(control));
}

const RadioSearch::FilterGroup& RadioSearch::filterGroup(FilterControl control) const
{
    return m_filterGroups.at(filterIndex(control));
}

QString RadioSearch::pinLayoutKey(FilterControl control)
{
    switch(control) {
        case FilterControl::Country:
            return u"CountryFilterPinned"_s;
        case FilterControl::Language:
            return u"LanguageFilterPinned"_s;
        case FilterControl::Genre:
            return u"GenreFilterPinned"_s;
        case FilterControl::Tag:
            return u"TagFilterPinned"_s;
        case FilterControl::Codec:
            return u"CodecFilterPinned"_s;
        case FilterControl::Bitrate:
            return u"BitrateFilterPinned"_s;
        case FilterControl::Count:
            break;
    }

    return {};
}
} // namespace Fooyin::RadioBrowser

#include "moc_radiosearch.cpp"
