/*
    This file is part of the KDE project
    SPDX-FileCopyrightText: 2024 Felix Ernst <felixernst@kde.org>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include "popup.h"

#include "config-dolphin.h"
#include "dolphinpackageinstaller.h"
#include "global.h"
#include "selectors/advancedsettingsselector.h"
#include "selectors/dateselector.h"
#include "selectors/deepsearchselector.h"
#include "selectors/filetypeselector.h"
#include "selectors/minimumratingselector.h"
#include "selectors/tagsselector.h"

#include <KContextualHelpButton>
#include <KDialogJobUiDelegate>
#include <KIO/ApplicationLauncherJob>
#include <KIO/CommandLauncherJob>
#include <KLocalizedString>
#include <KService>

#include <QButtonGroup>
#include <QCheckBox>
#include <QGroupBox>
#ifdef Q_OS_WIN
#include <QDesktopServices>
#endif
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QRadioButton>
#include <QStandardPaths>
#include <QToolButton>
#include <QVBoxLayout>

namespace
{
constexpr auto kFindDesktopName = "org.kde.kfind";
}

using namespace Search;

QString Search::filenamesearchUiName()
{
    // i18n: Localized name for the Filenamesearch search tool for use in user interfaces.
    return i18n("Normal search");
};

QString Search::balooUiName()
{
    // i18n: Localized name for the Baloo search tool for use in user interfaces.
    return i18n("File Indexing");
};

QString getDistributionInstallCommand()
{
    QString installerCmd = QStringLiteral("sudo apt install ripgrep-all ffmpeg pandoc poppler-utils"); // Default fallback
    QString distroName = QStringLiteral("Linux");

    QFile file(QStringLiteral("/etc/os-release"));
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&file);
        QString content = in.readAll();

        if (content.contains(QStringLiteral("ID=arch")) || content.contains(QStringLiteral("ID_LIKE=arch"))) {
            distroName = QStringLiteral("Arch Linux");
            installerCmd = QStringLiteral("sudo pacman -S ripgrep-all pandoc poppler ffmpeg");
        } else if (content.contains(QStringLiteral("ID=fedora")) || content.contains(QStringLiteral("ID_LIKE=fedora"))) {
            distroName = QStringLiteral("Fedora");
            installerCmd = QStringLiteral("sudo dnf install ripgrep-all pandoc poppler-utils ffmpeg");
        } else if (content.contains(QStringLiteral("ID=opensuse")) || content.contains(QStringLiteral("ID_LIKE=suse"))) {
            distroName = QStringLiteral("openSUSE");
            installerCmd = QStringLiteral("sudo zypper install ripgrep-all pandoc poppler-tools ffmpeg");
        } else if (content.contains(QStringLiteral("ID=ubuntu")) || content.contains(QStringLiteral("ID_LIKE=debian"))) {
            distroName = QStringLiteral("Ubuntu/Debian");
            installerCmd = QStringLiteral("sudo apt install ripgrep-all pandoc poppler-utils ffmpeg");
        }
    }
    return installerCmd;
}

Popup::Popup(std::shared_ptr<const DolphinQuery> dolphinQuery, QWidget *parent)
    : WidgetMenu{parent}
    , UpdatableStateInterface{std::move(dolphinQuery)}
{
}

QWidget *Popup::init()
{
    auto containerWidget = new QWidget{this};
    containerWidget->setContentsMargins(Dolphin::VERTICAL_SPACER_HEIGHT,
                                        Dolphin::VERTICAL_SPACER_HEIGHT,
                                        Dolphin::VERTICAL_SPACER_HEIGHT, // Using the same value for every spacing in this containerWidget looks nice.
                                        Dolphin::VERTICAL_SPACER_HEIGHT);
    auto verticalMainLayout = new QVBoxLayout{containerWidget};
    verticalMainLayout->setSpacing((2 * Dolphin::VERTICAL_SPACER_HEIGHT) / 3); // A bit less spacing between rows than when adding an explicit spacer.

    /// Add UI to switch between only searching in file names or also in contents.
    auto searchInLabel = new QLabel{i18nc("@title:group", "Search in:"), containerWidget};
    searchInLabel->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard | Qt::LinksAccessibleByKeyboard);
    verticalMainLayout->addWidget(searchInLabel);

    m_searchInFileNamesRadioButton = new QRadioButton{i18nc("@option:radio Search in:", "File names"), containerWidget};
    connect(m_searchInFileNamesRadioButton, &QAbstractButton::clicked, this, [this]() {
        if (m_searchConfiguration->searchThrough() == SearchThrough::FileNames) {
            return; // Already selected.
        }
        SearchSettings::setWhat(QStringLiteral("FileNames"));
        SearchSettings::self()->save();
        DolphinQuery searchConfigurationCopy = *m_searchConfiguration;
        searchConfigurationCopy.setSearchThrough(SearchThrough::FileNames);
        Q_EMIT configurationChanged(searchConfigurationCopy);
    });
    verticalMainLayout->addWidget(m_searchInFileNamesRadioButton);

    m_searchInFileContentsRadioButton = new QRadioButton{containerWidget};
    connect(m_searchInFileContentsRadioButton, &QAbstractButton::clicked, this, [this]() {
        if (m_searchConfiguration->searchThrough() == SearchThrough::FileContents) {
            return; // Already selected.
        }
        SearchSettings::setWhat(QStringLiteral("FileContents"));
        SearchSettings::self()->save();
        DolphinQuery searchConfigurationCopy = *m_searchConfiguration;
        searchConfigurationCopy.setSearchThrough(SearchThrough::FileContents);
        Q_EMIT configurationChanged(searchConfigurationCopy);
    });
    verticalMainLayout->addWidget(m_searchInFileContentsRadioButton);

    auto searchInButtonGroup = new QButtonGroup{this};
    searchInButtonGroup->addButton(m_searchInFileNamesRadioButton);
    searchInButtonGroup->addButton(m_searchInFileContentsRadioButton);

    /// Add UI to switch between search tools.
    // When we build without Baloo, there is only one search tool available, so we skip adding the UI to switch.
#if HAVE_BALOO
    verticalMainLayout->addSpacing(Dolphin::VERTICAL_SPACER_HEIGHT);

    auto searchUsingLabel = new QLabel{i18nc("@title:group", "Search using:"), containerWidget};
    searchUsingLabel->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard | Qt::LinksAccessibleByKeyboard);
    verticalMainLayout->addWidget(searchUsingLabel);

    /// Initialize the Filenamesearch row.
    m_filenamesearchRadioButton = new QRadioButton{filenamesearchUiName(), containerWidget};
    connect(m_filenamesearchRadioButton, &QAbstractButton::clicked, this, [this]() {
        if (m_searchConfiguration->searchTool() == SearchTool::Filenamesearch) {
            return; // Already selected.
        }
        SearchSettings::setSearchTool(QStringLiteral("Filenamesearch"));
        SearchSettings::self()->save();
        DolphinQuery searchConfigurationCopy = *m_searchConfiguration;
        searchConfigurationCopy.setSearchTool(SearchTool::Filenamesearch);
        Q_EMIT configurationChanged(std::move(searchConfigurationCopy));
    });

    m_filenamesearchContextualHelpButton = new KContextualHelpButton(
        xi18nc("@info about a search tool",
               "<para>For searching in file contents <application>%1</application> attempts to use third-party search tools if they are available on this "
               "system and are expected to lead to better or faster results. <application>ripgrep</application> and <application>ripgrep-all</application> "
               "might improve your search experience if they are installed. <application>ripgrep-all</application> in particular enables searches in more "
               "file types (e.g. pdf, docx, sqlite, jpg, movie subtitles (mkv, mp4)).</para><para>The manner in which these search tools are invoked can be "
               "configured by editing a script file. Copy it from <filename>%2</filename> to <filename>%3</filename> before modifying your copy. If any "
               "issues arise, delete your copy <filename>%3</filename> to revert your changes.</para>",
               filenamesearchUiName(),
               QStringLiteral("%1/kio_filenamesearch/kio-filenamesearch-grep").arg(KDE_INSTALL_FULL_DATADIR),
               QStringLiteral("%1/kio_filenamesearch/kio-filenamesearch-grep").arg(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation))),
        m_filenamesearchRadioButton,
        containerWidget);

    auto filenamesearchRowLayout = new QHBoxLayout;
    filenamesearchRowLayout->addWidget(m_filenamesearchRadioButton);
    filenamesearchRowLayout->addWidget(m_filenamesearchContextualHelpButton);
    filenamesearchRowLayout->addStretch(); // for left-alignment
    verticalMainLayout->addLayout(filenamesearchRowLayout);

    /// Initialize the Baloo row.
    m_balooRadioButton = new QRadioButton{balooUiName(), containerWidget};
    connect(m_balooRadioButton, &QAbstractButton::clicked, this, [this]() {
        if (m_searchConfiguration->searchTool() == SearchTool::Baloo) {
            return; // Already selected.
        }
        SearchSettings::setSearchTool(QStringLiteral("Baloo"));
        SearchSettings::self()->save();
        DolphinQuery searchConfigurationCopy = *m_searchConfiguration;
        searchConfigurationCopy.setSearchTool(SearchTool::Baloo);
        Q_EMIT configurationChanged(std::move(searchConfigurationCopy));
    });

    m_balooContextualHelpButton = new KContextualHelpButton(QString(), m_balooRadioButton, containerWidget);

    auto balooSettingsButton = new QToolButton{containerWidget};
    balooSettingsButton->setText(i18nc("@action:button %1 is software name", "Configure %1…", balooUiName()));
    balooSettingsButton->setIcon(QIcon::fromTheme("configure"));
    balooSettingsButton->setToolTip(balooSettingsButton->text());
    balooSettingsButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    balooSettingsButton->setAutoRaise(true);
    balooSettingsButton->setFixedHeight(m_balooRadioButton->sizeHint().height());
    connect(balooSettingsButton, &QToolButton::clicked, this, [containerWidget] {
        // Code taken from KCMLauncher::openSystemSettings() in the KCMUtil KDE framework.
        constexpr auto systemSettings = "systemsettings";
        KIO::CommandLauncherJob *openBalooSettingsJob;
        // Open in System Settings if it's available
        if (KService::serviceByDesktopName(systemSettings)) {
            openBalooSettingsJob = new KIO::CommandLauncherJob(systemSettings, {"kcm_baloofile"}, containerWidget);
            openBalooSettingsJob->setDesktopName(systemSettings);
        } else {
            openBalooSettingsJob = new KIO::CommandLauncherJob(QStringLiteral("kcmshell6"), {"kcm_baloofile"}, containerWidget);
        }
        openBalooSettingsJob->setUiDelegate(new KDialogJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, containerWidget));
        openBalooSettingsJob->start();
    });

    auto balooRowLayout = new QHBoxLayout;
    balooRowLayout->addWidget(m_balooRadioButton);
    balooRowLayout->addWidget(m_balooContextualHelpButton);
    balooRowLayout->addWidget(balooSettingsButton);
    balooRowLayout->addStretch(); // for left-alignment
    verticalMainLayout->addLayout(balooRowLayout);

    auto searchUsingButtonGroup = new QButtonGroup{this};
    searchUsingButtonGroup->addButton(m_filenamesearchRadioButton);
    searchUsingButtonGroup->addButton(m_balooRadioButton);

    verticalMainLayout->addSpacing(Dolphin::VERTICAL_SPACER_HEIGHT);

    /// Add extra search filters like date, tags, rating, etc.
    m_selectorsLayoutWidget = new QWidget{containerWidget};
    if (m_searchConfiguration->searchTool() == SearchTool::Filenamesearch) {
        m_selectorsLayoutWidget->hide();
    }
    auto selectorsLayout = new QGridLayout{m_selectorsLayoutWidget};
    selectorsLayout->setContentsMargins(0, 0, 0, 0);
    selectorsLayout->setSpacing(verticalMainLayout->spacing());

    auto typeSelectorTitle = new QLabel{i18nc("@title:group for filtering files based on their type", "File Type:"), containerWidget};
    typeSelectorTitle->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard | Qt::LinksAccessibleByKeyboard);
    selectorsLayout->addWidget(typeSelectorTitle, 1, 0);

    m_typeSelector = new FileTypeSelector{m_searchConfiguration, containerWidget};
    connect(m_typeSelector, &FileTypeSelector::configurationChanged, this, &Popup::configurationChanged);
    selectorsLayout->addWidget(m_typeSelector, 2, 0);

    auto dateSelectorTitle = new QLabel{i18nc("@title:group for filtering files by modified date", "Modified since:"), containerWidget};
    dateSelectorTitle->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard | Qt::LinksAccessibleByKeyboard);
    selectorsLayout->addWidget(dateSelectorTitle, 1, 1);

    m_dateSelector = new DateSelector{m_searchConfiguration, containerWidget};
    m_dateSelector->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed); // Make sure this button is as wide as the other button in this column.
    connect(m_dateSelector, &DateSelector::configurationChanged, this, &Popup::configurationChanged);
    selectorsLayout->addWidget(m_dateSelector, 2, 1);

    auto ratingSelectorTitle = new QLabel{i18nc("@title:group for selecting a minimum rating of search results", "Rating:"), containerWidget};
    ratingSelectorTitle->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard | Qt::LinksAccessibleByKeyboard);
    selectorsLayout->addWidget(ratingSelectorTitle, 3, 0);

    m_ratingSelector = new MinimumRatingSelector{m_searchConfiguration, containerWidget};
    connect(m_ratingSelector, &MinimumRatingSelector::configurationChanged, this, &Popup::configurationChanged);
    selectorsLayout->addWidget(m_ratingSelector, 4, 0);

    auto tagsSelectorTitle = new QLabel{i18nc("@title:group for selecting required tags for search results", "Tags:"), containerWidget};
    tagsSelectorTitle->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard | Qt::LinksAccessibleByKeyboard);
    selectorsLayout->addWidget(tagsSelectorTitle, 3, 1);

    m_tagsSelector = new TagsSelector{m_searchConfiguration, containerWidget};
    m_tagsSelector->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed); // Make sure this button is as wide as the other button in this column.
    connect(m_tagsSelector, &TagsSelector::configurationChanged, this, &Popup::configurationChanged);
    selectorsLayout->addWidget(m_tagsSelector, 4, 1);

    verticalMainLayout->addWidget(m_selectorsLayoutWidget);
#endif // HAVE_BALOO

    /// Add UI options for Match Word, Match Case, Regex, and Search Mode (AND/OR).
    // Create a container widget for advanced settings.
    m_advancedSearchContainerWidget = new QWidget{containerWidget};
    auto advancedSearchMainLayout = new QVBoxLayout{m_advancedSearchContainerWidget};
    advancedSearchMainLayout->setContentsMargins(0, 0, 0, 0);

    // Horizontal line before the section
    auto lineBefore = new QFrame(m_advancedSearchContainerWidget);
    lineBefore->setFrameShape(QFrame::HLine);
    lineBefore->setFrameShadow(QFrame::Sunken);
    advancedSearchMainLayout->addWidget(lineBefore);

    // Row layout for side-by-side columns
    auto columnsLayout = new QHBoxLayout();
    columnsLayout->setContentsMargins(0, 0, 0, 0);

    // --- Column 1: Search Settings ---
    auto col1Layout = new QVBoxLayout();
    col1Layout->setContentsMargins(0, 0, 0, 0);

    auto searchSettingsHeader = new QLabel(i18nc("@label:group", "Search Settings"), m_advancedSearchContainerWidget);
    QFont boldFont = searchSettingsHeader->font();
    boldFont.setBold(true);
    searchSettingsHeader->setFont(boldFont);
    col1Layout->addWidget(searchSettingsHeader);

    // Match word
    m_matchWordCheckBox = new QCheckBox(i18nc("@option:check", "Match whole word"), m_advancedSearchContainerWidget);
    m_matchWordCheckBox->setToolTip(
        i18nc("@info:tooltip", "Matches complete words only. \nExample: Searching for 'car' will match 'car' but ignore 'carpet'."));
    col1Layout->addWidget(m_matchWordCheckBox);

    // Match case
    m_matchCaseCheckBox = new QCheckBox(i18nc("@option:check", "Match case"), m_advancedSearchContainerWidget);
    m_matchCaseCheckBox->setToolTip(
        i18nc("@info:tooltip",
              "Distinguishes between uppercase and lowercase letters. \nExample: Searching for 'Alice' will find 'Alice' but ignore 'alice'."));
    col1Layout->addWidget(m_matchCaseCheckBox);

    // Regex
    m_regExCheckBox = new QCheckBox(i18nc("@option:check", "Regular expression"), m_advancedSearchContainerWidget);
    m_regExCheckBox->setToolTip(i18nc("@info:tooltip",
                                      "Treats search terms as advanced pattern rules.\n\n"
                                      "Use Case Example (Finding family photos as .jpg or .jpeg):\n"
                                      "Search for: jpe?g\n"
                                      "• 'e?' makes the 'e' optional, so it matches both 'jpg' and 'jpeg'."));
    col1Layout->addWidget(m_regExCheckBox);

    // Search hidden files/folders
    m_searchHiddenCheckBox = new QCheckBox(i18nc("@option:check", "Search hidden"), m_advancedSearchContainerWidget);
    m_searchHiddenCheckBox->setToolTip(i18nc("@info:tooltip", "Search in hidden files and folders."));
    col1Layout->addWidget(m_searchHiddenCheckBox);

    // AND and OR radio buttons
    m_andSearchRadioButton = new QRadioButton(i18nc("@option:radio", "AND"), m_advancedSearchContainerWidget);
    m_andSearchRadioButton->setToolTip(i18nc("@info:tooltip", "All search terms must be present in the file."));
    m_orSearchRadioButton = new QRadioButton(i18nc("@option:radio", "OR"), m_advancedSearchContainerWidget);
    m_orSearchRadioButton->setToolTip(i18nc("@info:tooltip", "At least one search term must be present."));

    auto modeLabel = new QLabel(i18nc("@label:group", "Mode:"), m_advancedSearchContainerWidget);
    auto modeLayout = new QHBoxLayout();
    modeLayout->addWidget(modeLabel);
    modeLayout->addWidget(m_andSearchRadioButton);
    modeLayout->addWidget(m_orSearchRadioButton);
    col1Layout->addLayout(modeLayout);

    columnsLayout->addLayout(col1Layout);

    // --- Vertical Separator Line ---
    auto verticalLine = new QFrame(m_advancedSearchContainerWidget);
    verticalLine->setFrameShape(QFrame::VLine);
    verticalLine->setFrameShadow(QFrame::Sunken);
    columnsLayout->addWidget(verticalLine);

    // --- Column 2: Deep Search ---
    auto col2Layout = new QVBoxLayout();
    col2Layout->setContentsMargins(0, 0, 0, 0);

    auto deepSearchHeader = new QLabel(i18nc("@label:group", "Deep Search"), m_advancedSearchContainerWidget);
    deepSearchHeader->setFont(boldFont);

    QString installCmd = getDistributionInstallCommand();
    auto deepSearchHelpButton = new KContextualHelpButton(
        xi18nc("@info about deep search requirements",
               "<para>Deep search utilizes third-party tools such as <application>rga</application> (ripgrep-all), <application>poppler</application>, "
               "<application>ffmpeg</application>, to inspect archives, documents, and multimedia files.</para>"
               "<para>To enable Deep Search, ensure they are installed using your package manager:<nl/><nl/>"
               "<icode>%1</icode></para>"
               "<para><emphasis>Note:</emphasis> Deep search is significantly slower than regular file search.</para>",
               installCmd),
        deepSearchHeader,
        m_advancedSearchContainerWidget);

    auto deepSearchHeaderLayout = new QHBoxLayout();
    deepSearchHeaderLayout->addWidget(deepSearchHeader);
    deepSearchHeaderLayout->addWidget(deepSearchHelpButton);
    deepSearchHeaderLayout->addStretch();
    col2Layout->addLayout(deepSearchHeaderLayout);

    // Create a container widget for the checkboxes so we can disable them all at once
    m_deepSearchContainer = new QWidget(m_advancedSearchContainerWidget);
    auto deepSearchCheckboxesLayout = new QVBoxLayout(m_deepSearchContainer);
    deepSearchCheckboxesLayout->setContentsMargins(0, 0, 0, 0);

    // Checkboxes for Deep Search categories
    m_archivesCheckBox = new QCheckBox(i18nc("@option:check", "Archives"), m_deepSearchContainer);
    m_archivesCheckBox->setToolTip(i18nc("@info:tooltip", "Search inside archive files (e.g., zip, tar, gz)."));
    deepSearchCheckboxesLayout->addWidget(m_archivesCheckBox);

    m_documentsCheckBox = new QCheckBox(i18nc("@option:check", "Documents"), m_deepSearchContainer);
    m_documentsCheckBox->setToolTip(i18nc("@info:tooltip", "Search inside document files (e.g., pdf, docx)."));
    deepSearchCheckboxesLayout->addWidget(m_documentsCheckBox);

    m_multimediaCheckBox = new QCheckBox(i18nc("@option:check", "Multimedia"), m_deepSearchContainer);
    m_multimediaCheckBox->setToolTip(i18nc("@info:tooltip", "Search inside multimedia files (e.g., subtitles, metadata)."));
    deepSearchCheckboxesLayout->addWidget(m_multimediaCheckBox);

    col2Layout->addWidget(m_deepSearchContainer);
    col2Layout->addStretch(); // Push checkboxes to top of column
    columnsLayout->addLayout(col2Layout);
    advancedSearchMainLayout->addLayout(columnsLayout);

    // Check if rga is installed and disable the container if missing
    bool isRgaInstalled = !QStandardPaths::findExecutable(QStringLiteral("rga")).isEmpty();
    if (!isRgaInstalled) {
        m_deepSearchContainer->setEnabled(false);
        const QString tooltipText = i18nc("@info:tooltip", "Deep Search is currently unavailable because ripgrep-all (rga) is not installed.");
        m_deepSearchContainer->setToolTip(tooltipText);
        deepSearchHeader->setToolTip(tooltipText);
    }

    // Horizontal line after the section
    auto lineAfter = new QFrame(m_advancedSearchContainerWidget);
    lineAfter->setFrameShape(QFrame::HLine);
    lineAfter->setFrameShadow(QFrame::Sunken);
    advancedSearchMainLayout->addWidget(lineAfter);

    advancedSearchMainLayout->addSpacing(Dolphin::VERTICAL_SPACER_HEIGHT);

    // --- Search Modifiers (Query Syntax) ---
    auto modifiersHeader = new QLabel(i18nc("@label:group", "Modifiers"), m_advancedSearchContainerWidget);
    modifiersHeader->setFont(boldFont);
    advancedSearchMainLayout->addWidget(modifiersHeader);

    auto excludeLabel = new QLabel(i18nc("@label", "Exclude word or folder"), m_advancedSearchContainerWidget);
    auto excludeHelpButton = new KContextualHelpButton(
        xi18nc("@info about excluding words or folders from search",
               "<para>Exclude items from results using prefix modifiers:</para>"
               "<list>"
               "<item><icode>-</icode> excludes a word (e.g. <icode>report -draft</icode>).</item>"
               "<item><icode>-/</icode> excludes a folder (e.g. <icode>cat -/excluded_folder</icode>).</item>"
               "</list>"
               "<para><emphasis>Tips:</emphasis></para>"
               "<list>"
               "<item>To search for a literal hyphen (<icode>-</icode>), surround it in double quotes (e.g. <icode>\"-draft\"</icode>).</item>"
               "<item>If a folder name contains spaces, replace the spaces with underscores (<icode>_</icode>).</item>"
               "</list>"),
        excludeLabel,
        m_advancedSearchContainerWidget);

    auto excludeRowLayout = new QHBoxLayout();
    excludeRowLayout->setContentsMargins(0, 0, 0, 0);
    excludeRowLayout->addWidget(excludeLabel);
    excludeRowLayout->addWidget(excludeHelpButton);
    excludeRowLayout->addStretch();
    advancedSearchMainLayout->addLayout(excludeRowLayout);

    // Horizontal line after info section
    // auto hrInfo = new QFrame(m_advancedSearchContainerWidget);
    // hrInfo->setFrameShape(QFrame::HLine);
    // hrInfo->setFrameShadow(QFrame::Sunken);
    // advancedSearchMainLayout->addWidget(hrInfo);

    verticalMainLayout->addWidget(m_advancedSearchContainerWidget);

    // Connections for advanced settings checkboxes/radios
    connect(m_matchWordCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_searchConfiguration->matchWord() == checked)
            return;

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

        DolphinQuery copy = *m_searchConfiguration;
        copy.setMatchWord(checked);
        Q_EMIT configurationChanged(copy);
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

    // Connections for Deep Search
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

    /**
     * Dolphin cannot provide every advanced search workflow, so here at the end we need to push users to more dedicated search tools if what Dolphin provides
     * turns out to be insufficient.
     */
    verticalMainLayout->addSpacing(Dolphin::VERTICAL_SPACER_HEIGHT);

    auto kfindLabel = new QLabel{i18nc("@label above 'Install KFind'/'Open KFind' button", "For more advanced searches:"), containerWidget};
    kfindLabel->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard | Qt::LinksAccessibleByKeyboard);
    verticalMainLayout->addWidget(kfindLabel);

    m_kFindButton = new QToolButton{containerWidget};
    m_kFindButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    connect(m_kFindButton, &QToolButton::clicked, this, &Popup::slotKFindButtonClicked);
    verticalMainLayout->addWidget(m_kFindButton);

    return containerWidget;
}

void Popup::updateState(const std::shared_ptr<const DolphinQuery> &dolphinQuery)
{
    m_searchInFileNamesRadioButton->setChecked(dolphinQuery->searchThrough() == SearchThrough::FileNames);
    m_searchInFileContentsRadioButton->setChecked(dolphinQuery->searchThrough() == SearchThrough::FileContents);

    // Show when filenamesearch is used, hide when Baloo is used.
    const bool isFilenameSearch = (dolphinQuery->searchTool() == SearchTool::Filenamesearch);
    m_advancedSearchContainerWidget->setVisible(isFilenameSearch);
    if (isFilenameSearch) {
        const QSignalBlocker b1(m_matchWordCheckBox);
        const QSignalBlocker b2(m_matchCaseCheckBox);
        const QSignalBlocker b3(m_regExCheckBox);
        const QSignalBlocker b4(m_searchHiddenCheckBox);
        const QSignalBlocker b5(m_andSearchRadioButton);
        const QSignalBlocker b6(m_orSearchRadioButton);
        // Update Deep Search checkboxes state
        const QSignalBlocker b7(m_archivesCheckBox);
        const QSignalBlocker b8(m_documentsCheckBox);
        const QSignalBlocker b9(m_multimediaCheckBox);

        m_archivesCheckBox->setChecked(dolphinQuery->deepSearchArchives());
        m_documentsCheckBox->setChecked(dolphinQuery->deepSearchDocuments());
        m_multimediaCheckBox->setChecked(dolphinQuery->deepSearchMultimedia());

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
    }

    // When we build without Baloo, there is only one search tool available and no UI to switch.
#if HAVE_BALOO
    m_filenamesearchRadioButton->setChecked(dolphinQuery->searchTool() == SearchTool::Filenamesearch);
    m_filenamesearchContextualHelpButton->setVisible(dolphinQuery->searchThrough() == SearchThrough::FileContents);

    if (dolphinQuery->searchLocations() != SearchLocations::Everywhere && !isIndexingEnabledIn(dolphinQuery->searchPath())) {
        m_balooRadioButton->setToolTip(
            xi18nc("@info:tooltip",
                   "<para>Searching in <filename>%1</filename> using <application>%2</application> is currently not possible because "
                   "<application>%2</application> is configured to never create a search index of that location.</para>",
                   dolphinQuery->searchPath().adjusted(QUrl::RemoveUserInfo | QUrl::StripTrailingSlash).toString(QUrl::PreferLocalFile),
                   balooUiName()));
        m_balooRadioButton->setDisabled(true);
    } else if (dolphinQuery->searchThrough() == SearchThrough::FileContents && !isContentIndexingEnabled()) {
        m_balooRadioButton->setToolTip(xi18nc("@info:tooltip",
                                              "<para>Searching through file contents using <application>%1</application> is currently not possible because "
                                              "<application>%1</application> is configured to never create a search index for file contents.</para>",
                                              balooUiName()));
        m_balooRadioButton->setDisabled(true);
    } else {
        m_balooRadioButton->setToolTip(QString());
        m_balooRadioButton->setEnabled(true);
    }
    m_balooContextualHelpButton->setContextualHelpText(
        i18nc("@info make a warning paragraph bold before other paragraphs", "<b>%1</b>", m_balooRadioButton->toolTip())
        + xi18nc(
            "@info about a search tool",
            "<para><application>%1</application> uses a database for searching. The database is created by indexing your files in the background based on "
            "how <application>%1</application> is configured.<list><item><application>%1</application> provides results extremely "
            "quickly.</item><item>Allows searching for file types, dates, tags, etc.</item><item>Only searches in indexed folders. Configure which folders "
            "should be indexed in <application>System Settings</application>.</item><item>When the searched locations contain links to other files or "
            "folders, those will not be searched or show up in search results.</item><item>Hidden files and folders and their contents might also not be "
            "searched depending on how <application>%1</application> is configured.</item></list></para>",
            balooUiName()));

    m_balooRadioButton->setChecked(dolphinQuery->searchTool() == SearchTool::Baloo);
    m_balooRadioButton->setChecked(false);

    if (m_balooRadioButton->isChecked()) {
        m_searchInFileContentsRadioButton->setText(i18nc("@option:radio Search in:", "File names and contents"));
        m_typeSelector->updateStateToMatch(dolphinQuery);
        m_dateSelector->updateStateToMatch(dolphinQuery);
        m_ratingSelector->updateStateToMatch(dolphinQuery);
        m_tagsSelector->updateStateToMatch(dolphinQuery);
    } else {
#endif // HAVE_BALOO
        m_searchInFileContentsRadioButton->setText(i18nc("@option:radio Search in:", "File names and contents"));
#if HAVE_BALOO
    }

    /// Show/Hide Baloo-specific selectors.
    // Should only be called when the Baloo selectors container actually changes its visibility
    // (i.e., when switching between Filenamesearch and Baloo).
    // The if() check fixes a creeping window bug where popup window moves to right everytime
    // resizeToFitContents() is called.
    const bool shouldShowSelectors = m_balooRadioButton->isChecked();
    if (m_selectorsLayoutWidget->isVisible() != shouldShowSelectors) {
        m_selectorsLayoutWidget->setVisible(m_balooRadioButton->isChecked());

        // Force immediate layout calculation so hidden child selectors
        // compute correct size hints on their very first appearance.
        m_selectorsLayoutWidget->adjustSize();

        const int columnWidth = std::max(
            {m_typeSelector->sizeHint().width(), m_dateSelector->sizeHint().width(), m_ratingSelector->sizeHint().width(), m_tagsSelector->sizeHint().width()});
        static_cast<QGridLayout *>(m_selectorsLayoutWidget->layout())->setColumnMinimumWidth(0, columnWidth);
        static_cast<QGridLayout *>(m_selectorsLayoutWidget->layout())->setColumnMinimumWidth(1, columnWidth);
        resizeToFitContents();
    }
#endif // HAVE_BALOO

    KService::Ptr kFind = KService::serviceByDesktopName(kFindDesktopName);
    if (kFind) {
        m_kFindButton->setText(i18nc("@action:button 1 is KFind app name", "Open %1", kFind->name()));
        m_kFindButton->setIcon(QIcon::fromTheme(kFind->icon()));
    } else {
        m_kFindButton->setText(i18nc("@action:button", "Install KFind…"));
        m_kFindButton->setIcon(QIcon::fromTheme(QStringLiteral("kfind"), QIcon::fromTheme(QStringLiteral("install"))));
    }
}

void Popup::slotKFindButtonClicked()
{
    /// Open KFind if it is installed.
    KService::Ptr kFind = KService::serviceByDesktopName(kFindDesktopName);
    if (kFind) {
        auto *job = new KIO::ApplicationLauncherJob(kFind);
        job->setUrls({m_searchConfiguration->searchPath()});

        // must hide the parent pop, so the focus switches correctly
        hide();

        job->start();
        return;
    }

    /// Otherwise, install KFind.
#ifdef Q_OS_WIN
    QDesktopServices::openUrl(QUrl("https://apps.kde.org/kfind"));
#else
    auto packageInstaller = new DolphinPackageInstaller(
        KFIND_PACKAGE_NAME,
        QUrl("appstream://org.kde.kfind"),
        []() {
            return KService::serviceByDesktopName(kFindDesktopName);
        },
        this);
    connect(packageInstaller, &KJob::result, this, [this](KJob *job) {
        Q_EMIT showInstallationProgress(QString(), 100); // Hides the progress information in the status bar.
        if (job->error()) {
            Q_EMIT showMessage(job->errorString(), KMessageWidget::Error);
        } else {
            Q_EMIT showMessage(xi18nc("@info", "<application>KFind</application> installed successfully."), KMessageWidget::Positive);
            updateStateToMatch(m_searchConfiguration); // Updates m_kfindButton from an "Install KFind…" to an "Open KFind" button.
        }
    });
    const auto installationTaskText{i18nc("@info:status", "Installing KFind")};
    Q_EMIT showInstallationProgress(installationTaskText, -1);
    connect(packageInstaller, &KJob::percentChanged, this, [this, installationTaskText](KJob * /* job */, long unsigned int percent) {
        if (percent < 100) { // Ignore some weird reported values.
            Q_EMIT showInstallationProgress(installationTaskText, percent);
        }
    });
    packageInstaller->start();
#endif
}
