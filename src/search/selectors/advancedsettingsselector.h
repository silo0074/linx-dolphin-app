/*
    SPDX-FileCopyrightText: 2026 KDE Contributors
    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#ifndef ADVANCEDSETTINGSSELECTOR_H
#define ADVANCEDSETTINGSSELECTOR_H

#include "../updatablestateinterface.h"

#include <QToolButton>

class QCheckBox;
class QRadioButton;

namespace Search
{

/**
View component that modifies and emits a DolphinQuery and creates a menu with search settings options.
*/
class AdvancedSettingsSelector : public QToolButton, public UpdatableStateInterface
{
    Q_OBJECT

public:
    explicit AdvancedSettingsSelector(std::shared_ptr<const DolphinQuery> dolphinQuery, QWidget *parent = nullptr);

    /** Causes configurationChanged() to be emitted with a DolphinQuery object resetting advanced options to defaults. */
    void removeRestriction();

Q_SIGNALS:
    /** Is emitted whenever settings have changed and a new search might be necessary. */
    void configurationChanged(const Search::DolphinQuery &dolphinQuery);

private:
    /**
    Update internal state from URL
    */
    void updateState(const std::shared_ptr<const DolphinQuery> &dolphinQuery) override;
    void updateButtonText();
    void saveMatchWord(bool checked, bool emit);

    QCheckBox *m_matchWordCheckBox = nullptr;
    QCheckBox *m_matchCaseCheckBox = nullptr;
    QCheckBox *m_regExCheckBox = nullptr;
    QCheckBox *m_searchHiddenCheckBox = nullptr;
    QRadioButton *m_andSearchRadioButton = nullptr;
    QRadioButton *m_orSearchRadioButton = nullptr;
};

}

#endif // ADVANCEDSETTINGSSELECTOR_H