/*
    SPDX-FileCopyrightText: 2026 KDE Contributors
    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include "deepsearchselector.h"

#include "../dolphinquery.h"

#include <KLocalizedString>
#include <QCheckBox>
#include <QGridLayout>
#include <QLabel>
#include <QMenu>
#include <QWidgetAction>

using namespace Search;

DeepSearchSelector::DeepSearchSelector(std::shared_ptr<const DolphinQuery> dolphinQuery, QWidget *parent)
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

    // Checkboxes for Deep Search categories
    m_archivesCheckBox = new QCheckBox(i18nc("@option:check", "Archives"), menuWidget);
    m_archivesCheckBox->setToolTip(i18nc("@info:tooltip", "Search inside archive files (e.g., zip, tar, gz)."));
    layout->addWidget(m_archivesCheckBox, 1, 0);

    m_documentsCheckBox = new QCheckBox(i18nc("@option:check", "Documents"), menuWidget);
    m_documentsCheckBox->setToolTip(i18nc("@info:tooltip", "Search inside document files (e.g., pdf, docx)."));
    layout->addWidget(m_documentsCheckBox, 2, 0);

    m_multimediaCheckBox = new QCheckBox(i18nc("@option:check", "Multimedia"), menuWidget);
    m_multimediaCheckBox->setToolTip(i18nc("@info:tooltip", "Search inside multimedia files (e.g., subtitles, metadata)."));
    layout->addWidget(m_multimediaCheckBox, 3, 0);

    auto widgetAction = new QWidgetAction(menu);
    widgetAction->setDefaultWidget(menuWidget);
    menu->addAction(widgetAction);
    setMenu(menu);

    connect(m_archivesCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_searchConfiguration->deepSearchArchives() == checked)
            return;
        DolphinQuery copy = *m_searchConfiguration;
        copy.setDeepSearchArchives(checked);
        Q_EMIT configurationChanged(copy);
    });

    connect(m_documentsCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_searchConfiguration->deepSearchDocuments() == checked)
            return;
        DolphinQuery copy = *m_searchConfiguration;
        copy.setDeepSearchDocuments(checked);
        Q_EMIT configurationChanged(copy);
    });

    connect(m_multimediaCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_searchConfiguration->deepSearchMultimedia() == checked)
            return;
        DolphinQuery copy = *m_searchConfiguration;
        copy.setdeepSearchMultimedia(checked);
        Q_EMIT configurationChanged(copy);
    });

    updateStateToMatch(std::move(dolphinQuery));
}

void DeepSearchSelector::removeRestriction()
{
    DolphinQuery copy = *m_searchConfiguration;
    copy.setDeepSearchArchives(false);
    copy.setDeepSearchDocuments(false);
    copy.setdeepSearchMultimedia(false);
    Q_EMIT configurationChanged(copy);
}

void DeepSearchSelector::updateState(const std::shared_ptr<const DolphinQuery> &dolphinQuery)
{
    const QSignalBlocker b1(m_archivesCheckBox);
    const QSignalBlocker b2(m_documentsCheckBox);
    const QSignalBlocker b3(m_multimediaCheckBox);

    m_archivesCheckBox->setChecked(dolphinQuery->deepSearchArchives());
    m_documentsCheckBox->setChecked(dolphinQuery->deepSearchDocuments());
    m_multimediaCheckBox->setChecked(dolphinQuery->deepSearchMultimedia());

    updateButtonText();
}

void DeepSearchSelector::updateButtonText()
{
    setText(i18nc("@action:button", "Deep Search"));
}