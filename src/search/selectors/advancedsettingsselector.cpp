/*
    SPDX-FileCopyrightText: 2026 KDE Contributors
    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include "advancedsettingsselector.h"

#include "../dolphinquery.h"

#include <KLocalizedString>
#include <QCheckBox>
#include <QGridLayout>
#include <QLabel>
#include <QMenu>
#include <QRadioButton>
#include <QWidgetAction>

using namespace Search;

AdvancedSettingsSelector::AdvancedSettingsSelector(std::shared_ptr<const DolphinQuery> dolphinQuery, QWidget *parent)
    : QToolButton{parent}
    , UpdatableStateInterface{dolphinQuery}
{
    setPopupMode(QToolButton::InstantPopup);
    setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    setIcon(QIcon::fromTheme(QStringLiteral("configure")));

    auto menu = new QMenu(this);
    auto menuWidget = new QWidget(menu);
    auto layout = new QGridLayout(menuWidget);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    // Match word
    m_matchWordCheckBox = new QCheckBox(i18nc("@option:check", "Match whole word"), menuWidget);
    m_matchWordCheckBox->setToolTip(
        i18nc("@info:tooltip", "Matches complete words only. \nExample: Searching for 'car' will match 'car' but ignore 'carpet'."));

    // Match case
    m_matchCaseCheckBox = new QCheckBox(i18nc("@option:check", "Match case"), menuWidget);
    m_matchCaseCheckBox->setToolTip(
        i18nc("@info:tooltip",
              "Distinguishes between uppercase and lowercase letters. \nExample: Searching for 'Alice' will find 'Alice' but ignore 'alice'."));

    // Regex
    m_regExCheckBox = new QCheckBox(i18nc("@option:check", "Regular expression"), menuWidget);
    m_regExCheckBox->setToolTip(i18nc("@info:tooltip",
                                      "Treats search terms as advanced pattern rules.\n\n"
                                      "Use Case Example (Finding family photos as .jpg or .jpeg):\n"
                                      "Search for: jpe?g\n"
                                      "• 'e?' makes the 'e' optional, so it matches both 'jpg' and 'jpeg'."));

    // Search hidden files/folders
    m_searchHiddenCheckBox = new QCheckBox(i18nc("@option:check", "Search hidden"), menuWidget);
    m_searchHiddenCheckBox->setToolTip(i18nc("@info:tooltip", "Search in hidden files and folders."));

    // AND and OR
    m_andSearchRadioButton = new QRadioButton(i18nc("@option:radio", "AND"), menuWidget);
    m_andSearchRadioButton->setToolTip(i18nc("@info:tooltip", "All search terms must be present in the file."));
    m_orSearchRadioButton = new QRadioButton(i18nc("@option:radio", "OR"), menuWidget);
    m_orSearchRadioButton->setToolTip(i18nc("@info:tooltip", "At least one search term must be present."));

    layout->addWidget(m_matchWordCheckBox, 0, 0);
    layout->addWidget(m_matchCaseCheckBox, 1, 0);
    layout->addWidget(m_regExCheckBox, 2, 0);
    layout->addWidget(m_searchHiddenCheckBox, 3, 0);

    // Add a label before the AND/OR radio buttons
    auto modeLabel = new QLabel(i18nc("@label:group", "Match mode:"), menuWidget);

    auto modeLayout = new QHBoxLayout();
    modeLayout->addWidget(modeLabel);
    modeLayout->addWidget(m_andSearchRadioButton);
    modeLayout->addWidget(m_orSearchRadioButton);
    layout->addLayout(modeLayout, 4, 0);

    auto widgetAction = new QWidgetAction(menu);
    widgetAction->setDefaultWidget(menuWidget);
    menu->addAction(widgetAction);
    setMenu(menu);

    connect(m_matchWordCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
        saveMatchWord(checked, true);
    });

    connect(m_matchCaseCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_searchConfiguration->matchCase() == checked)
            return;
        DolphinQuery copy = *m_searchConfiguration;
        copy.setMatchCase(checked);
        Q_EMIT configurationChanged(copy);
    });

    connect(m_regExCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_searchConfiguration->isRegEx() == checked)
            return;
        DolphinQuery copy = *m_searchConfiguration;
        copy.setIsRegEx(checked);
        Q_EMIT configurationChanged(copy);
    });

    connect(m_searchHiddenCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_searchConfiguration->isSearchHidden() == checked)
            return;
        DolphinQuery copy = *m_searchConfiguration;
        copy.setSearchHidden(checked);
        Q_EMIT configurationChanged(copy);
    });

    connect(m_andSearchRadioButton, &QRadioButton::clicked, this, [this]() {
        if (m_searchConfiguration->searchMode() == DolphinQuery::SearchMode::And)
            return;
        DolphinQuery copy = *m_searchConfiguration;
        copy.setSearchMode(DolphinQuery::SearchMode::And);
        Q_EMIT configurationChanged(copy);
    });

    connect(m_orSearchRadioButton, &QRadioButton::clicked, this, [this]() {
        if (m_searchConfiguration->searchMode() == DolphinQuery::SearchMode::Or)
            return;
        DolphinQuery copy = *m_searchConfiguration;
        copy.setSearchMode(DolphinQuery::SearchMode::Or);
        Q_EMIT configurationChanged(copy);
    });

    updateStateToMatch(std::move(dolphinQuery));
}

void AdvancedSettingsSelector::removeRestriction()
{
    if (m_searchConfiguration->matchWord()) {
        saveMatchWord(false, false);
    }

    DolphinQuery copy = *m_searchConfiguration;
    copy.setMatchWord(false);
    copy.setMatchCase(false);
    copy.setIsRegEx(false);
    copy.setSearchHidden(false);
    copy.setSearchMode(DolphinQuery::SearchMode::And);
    Q_EMIT configurationChanged(copy);
}

void AdvancedSettingsSelector::updateState(const std::shared_ptr<const DolphinQuery> &dolphinQuery)
{
    // Using QSignalBlocker before updating their states.
    // This prevents the UI updates from accidentally triggering click/toggle
    // signals and creating an infinite loop.
    const QSignalBlocker b1(m_matchWordCheckBox);
    const QSignalBlocker b2(m_matchCaseCheckBox);
    const QSignalBlocker b3(m_regExCheckBox);
    const QSignalBlocker b4(m_searchHiddenCheckBox);
    const QSignalBlocker b5(m_andSearchRadioButton);
    const QSignalBlocker b6(m_orSearchRadioButton);

    m_matchWordCheckBox->setChecked(dolphinQuery->matchWord());
    m_matchCaseCheckBox->setChecked(dolphinQuery->matchCase());
    m_regExCheckBox->setChecked(dolphinQuery->isRegEx());
    m_searchHiddenCheckBox->setChecked(dolphinQuery->isSearchHidden());
    m_andSearchRadioButton->setChecked(dolphinQuery->searchMode() == DolphinQuery::SearchMode::And);
    m_orSearchRadioButton->setChecked(dolphinQuery->searchMode() == DolphinQuery::SearchMode::Or);

    const bool isRegEx = dolphinQuery->isRegEx();
    m_matchWordCheckBox->setEnabled(!isRegEx);
    m_andSearchRadioButton->setEnabled(!isRegEx);
    m_orSearchRadioButton->setEnabled(!isRegEx);

    updateButtonText();
}

void AdvancedSettingsSelector::updateButtonText()
{
    // Display a clean label or summarize active custom states on the button chip
    setText(i18nc("@action:button", "Advanced Settings"));
}

void AdvancedSettingsSelector::saveMatchWord(bool checked, bool emit)
{
    if (m_searchConfiguration->matchWord() == checked) {
        return;
    }

    // Settings are loaded in dolphinquery.h.
    // Save persistent search preferences to disk if desired.
    // Not all options are saved to disk. Some like OR and regex are treated as
    // session-state rather than permanent global defaults.
    SearchSettings::setMatchWord(checked);

    // Rare case usage, most likely user don't want remembered next time.
    // SearchSettings::setMatchCase(query.matchCase());
    // SearchSettings::setRegEx(query.isRegEx());
    // SearchSettings::setSearchMode(query.searchMode() == DolphinQuery::SearchMode::Or ? QStringLiteral("Or") : QStringLiteral("And"));
    SearchSettings::self()->save();

    if (emit) {
        DolphinQuery copy = *m_searchConfiguration;
        copy.setMatchWord(checked);
        Q_EMIT configurationChanged(copy);
    }
}