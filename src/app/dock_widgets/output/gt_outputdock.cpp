/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 13.08.2015
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include "gt_outputdock.h"

#include "gt_logmodel.h"
#include "gt_styledlogmodel.h"
#include "gt_filteredlogmodel.h"
#include "gt_tableview.h"
#include "gt_filterheaderview.h"
#include "gt_matchdelegate.h"
#include "gt_application.h"
#include "gt_logging.h"
#include "gt_outputtester.h"
#include "gt_searchwidget.h"
#include "gt_project.h"
#include "gt_colors.h"
#include "gt_icons.h"
#include "gt_statehandler.h"
#include "gt_state.h"
#include "gt_settings.h"

#include <QHeaderView>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QTabWidget>
#include <QComboBox>
#include <QPushButton>
#include <QScrollBar>
#include <QFileDialog>
#include <QDir>
#include <QMenu>
#include <QApplication>
#include <QClipboard>
#include <QTimer>
#include <QShortcut>

#ifdef QT_DEBUG
#include <QAbstractItemModelTester>
#endif

#include <algorithm>

struct LoggingLevel
{
    gt::log::Level level;
    QString name;
};

std::array<LoggingLevel, 4> const s_loggingLevels{
    LoggingLevel{gt::log::TraceLevel,   QStringLiteral("Trace")},
    LoggingLevel{gt::log::DebugLevel,   QStringLiteral("Debug")},
    LoggingLevel{gt::log::InfoLevel,    QStringLiteral("Default")},
    LoggingLevel{gt::log::WarningLevel, QStringLiteral("Warnings Only")}
};

struct GtOutputDock::Impl
{

/// setups a basic button for the output dock
static QPushButton* setupButton(QLayout* layout,
                                    QIcon const& icon = {},
                                    QString const& tooltip = {})
{
    auto* button = new QPushButton;
    button->setIcon(icon);
    button->setMaximumSize(QSize(20, 20));
    button->setFlat(true);
    button->setToolTip(tooltip);
    layout->addWidget(button);
    return button;
};


/// helper method for setting up an output action button
template<typename Reciever, typename Signal>
static QPushButton* setupActionButton(QLayout* layout,
                                      QIcon const& icon,
                                      QString const& tooltip,
                                      Reciever reciever,
                                      Signal signal)
{
    auto* button = setupButton(layout, icon, tooltip);
    QObject::connect(button, &QPushButton::clicked, reciever, signal);
    return button;
};

/// helper method for setting up an output toggle button
template<typename Reciever, typename Signal>
static QPushButton* setupToggleButton(QLayout* layout,
                                      GtObject* guardian,
                                      gt::gui::Icon const& icon,
                                      QString const& type,
                                      QString const& tooltip,
                                      Reciever reciever,
                                      Signal signal)
{
    using gt::gui::color::lighten;
    using gt::gui::color::disabled;
    using gt::gui::color::text;
    using gt::gui::colorize; // use custom colors for icon

    auto* button = setupButton(layout, icon, tooltip);
    button->setCheckable(true);

    // checked button do not use On/Off Icons, thus we have to update the
    // icon ourselfes
    auto const updateIconColor = [b = QPointer<QPushButton>(button)](){
        assert (b);
        return b->isChecked() ? text() : lighten(disabled(), 15);
    };
    button->setIcon(colorize(icon, gt::gui::SvgColorData{ updateIconColor }));

    QObject::connect(button, &QPushButton::toggled, reciever, signal);

    GtState* state =
        gtStateHandler->initializeState(GT_CLASSNAME(GtOutputDock),
                                        type, type.toLower(),
                                        QVariant::fromValue(true),
                                        guardian);

    // apply value from state
    bool isChecked = state->getValue().toBool();
    button->setChecked(isChecked);

    QObject::connect(button, &QPushButton::toggled, state, [=](bool checked){
        state->setValue(checked, false);
    });

    // trigger signal
    emit button->toggled(isChecked);

    return button;
};

/// returns the current logging level text
static QString const& currentLoggingLevel()
{
    // not using logging level setting here to get actual logging level
    gt::log::Level loggingLevelValue = gt::log::Logger::instance().loggingLevel();

    auto iter = std::find_if(std::begin(s_loggingLevels),
                             std::end(s_loggingLevels),
                             [=](auto const& entry){
        return loggingLevelValue <= entry.level;
    });

    if (iter != std::end(s_loggingLevels))
    {
        return iter->name;
    }

    return s_loggingLevels[0].name;
}

/// returns the logging level of the display text
static gt::log::Level loggingLevel(QString const& loggingLevelText)
{
    auto iter = std::find_if(std::begin(s_loggingLevels),
                             std::end(s_loggingLevels),
                             [&](auto const& entry){
        return loggingLevelText == entry.name;
    });

    if (iter != std::end(s_loggingLevels))
    {
        return iter->level;
    }

    return s_loggingLevels[0].level;
}

/// appends selection box for logging level to output dock
static void installLogLevelComboBox(GtOutputDock* dock,
                                    QGridLayout* layout)
{
    // order verbosity levels depending on their value
    QStringList loggingLevels;
    std::transform(std::begin(s_loggingLevels), std::end(s_loggingLevels),
                   std::back_inserter(loggingLevels), [](auto const& entry){
        return entry.name;
    });

    auto* loggingLevelLabel = new QLabel(QObject::tr("Logging Level:"));
    auto* loggingLevelSelection = new QComboBox;
    loggingLevelSelection->addItems(loggingLevels);

    // dummy widget for layout
    QWidget* dummy = new QWidget(dock);
    auto* loggingLayout = new QHBoxLayout(dummy);
    loggingLayout->setContentsMargins(0, 1, 0, 0);
    loggingLayout->addStretch();
    loggingLayout->addWidget(loggingLevelLabel);
    loggingLayout->addSpacing(2);
    loggingLayout->addWidget(loggingLevelSelection);

    // stack tabwidget and the logging level selection
    layout->addWidget(dummy, 0, 0, Qt::AlignTop | Qt::AlignRight);

    loggingLevelSelection->setCurrentText(currentLoggingLevel());

    // save new logging level
    QObject::connect(loggingLevelSelection, &QComboBox::currentTextChanged,
                     dock, [dock, loggingLevelSelection](){
        auto level = loggingLevel(loggingLevelSelection->currentText());
        gtApp->settings()->setLoggingLevel(level);
        gt::log::Logger::instance().setLoggingLevel(level);

        dock->updateFilterButtons();
    });
}

}; // struct Impl

GtOutputDock::GtOutputDock()
{
    setObjectName(tr("Output"));

    auto* widget = new QWidget(this);
    widget->setObjectName("centralWidget");
    setWidget(widget);

    auto* layout = new QGridLayout;
    layout->setContentsMargins(0, 0, 0, 0);

    widget->setLayout(layout);

    // run model test only in debug mode
#ifdef QT_DEBUG
    new QAbstractItemModelTester(
                gtLogModel,
                QAbstractItemModelTester::FailureReportingMode::Fatal,
                this);
#endif

    GtStyledLogModel* styleModel = new GtStyledLogModel(this);
    styleModel->setSourceModel(gtLogModel);

    m_model = new GtFilteredLogModel(this);
    m_model->setSourceModel(styleModel);

    QTabWidget* tab = new QTabWidget;
    tab->setObjectName("tabWidget");

    layout->addWidget(tab, 0, 0);

    // default page
    QWidget* defaultPage = new QWidget(this);
    tab->addTab(defaultPage, tr("Application"));
    QVBoxLayout* defaultLayout = new QVBoxLayout;
    defaultLayout->setContentsMargins(0, 0, 0, 0);
    defaultLayout->setSpacing(0);
    defaultPage->setLayout(defaultLayout);

    QHBoxLayout* filterLayout = new QHBoxLayout;
    filterLayout->setContentsMargins(0, 0, 0, 0);
    filterLayout->setSpacing(0);

    m_searchWidget = new GtSearchWidget;
    filterLayout->addWidget(m_searchWidget);
    m_searchWidget->enableFindNextButtons();

    // Navigation shortcuts: F3 (next), Shift+F3 (previous)
    auto* m_nextShortcut = new QShortcut(
        gtApp->getShortCutSequence("jumpToNextElement"), this);
    m_nextShortcut->setContext(Qt::ApplicationShortcut);
    connect(m_nextShortcut, &QShortcut::activated, this,
            &GtOutputDock::goToNextMatch);
    auto* m_prevShortcut = new QShortcut(
        gtApp->getShortCutSequence("jumpToPreviousElement"), this);
    m_prevShortcut->setContext(Qt::ApplicationShortcut);
    connect(m_prevShortcut, &QShortcut::activated, this,
            &GtOutputDock::goToPrevMatch);

    // Connect search changes to editor highlighting
    connect(m_searchWidget, &GtSearchWidget::textChanged, this,
            &GtOutputDock::updateSearchResults);
    // Connect navigation button clicks
    connect(m_searchWidget, &GtSearchWidget::nextClicked, this,
            &GtOutputDock::goToNextMatch);
    connect(m_searchWidget, &GtSearchWidget::prevClicked, this,
            &GtOutputDock::goToPrevMatch);

    m_logView = new GtTableView;
    m_logView->setViewOptions(gt::gui::ConsumeCopyEvent);
    m_logView->setFrameStyle(QFrame::NoFrame);
    m_logView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_logView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_logView->setSizeAdjustPolicy(GtTableView::AdjustToContents);
    m_logView->setShowGrid(false);
    m_logView->setFrameStyle(QFrame::NoFrame);
    m_logView->setModel(m_model);
    
    auto* matchDelegate = new GtMatchDelegate(m_logView);
    m_logView->setItemDelegate(matchDelegate);
    
    auto* headerView = new GtFilterHeaderView(Qt::Horizontal, m_logView);
    headerView->setFilterModel(m_model);
    m_logView->setHorizontalHeader(headerView);

    // connect filter model changes to button updates
    connect(m_model, &GtFilteredLogModel::levelFilterChanged,
            this, &GtOutputDock::updateFilterButtons);
    connect(m_model, &GtFilteredLogModel::categoryFilterChanged,
            this, &GtOutputDock::onCategoryFilterChanged);
    connect(m_model, &QSortFilterProxyModel::modelReset,
            this, &GtOutputDock::updateFilterButtons);

    // stretch the last section
    headerView->setStretchLastSection(true);

    QFontMetrics metrics{QFont()};
    m_logView->verticalHeader()->setDefaultSectionSize(metrics.height());

    // resize the level and time columns as they wont change
    m_logView->resizeColumnToContents(
        GtLogModel::columnFromRole(GtLogModel::LevelRole));
    m_logView->resizeColumnToContents(
        GtLogModel::columnFromRole(GtLogModel::TimeRole));

    // timer to reduce the number of times the view auto resizes itself
    auto* rowResizeTimer = new QTimer{this};
    rowResizeTimer->setInterval(std::chrono::milliseconds{300});
    rowResizeTimer->setSingleShot(true);

    // update row spacing automatically
    connect(rowResizeTimer, &QTimer::timeout, this, [&](){
        m_logView->resizeRowsToContents();
    });

    // resize rows once the section was resized
    connect(m_logView->horizontalHeader(), &QHeaderView::sectionResized,
            this, [&,rowResizeTimer](int idx, int /*oldSize*/, int /*newSize*/){
        // (re-) start timer, which triggers the resize
        rowResizeTimer->start();
    });

    defaultLayout->addWidget(m_logView);

    filterLayout->addStretch(1);

    Impl::installLogLevelComboBox(this, layout);

    // clear log button
    Impl::setupActionButton(filterLayout,
                            gt::gui::icon::clear(),
                            tr("Clear Output"),
                            gtLogModel, &GtLogModel::clearLog);

    // export log button
    Impl::setupActionButton(filterLayout,
                            gt::gui::icon::export_(),
                            tr("Export Output to file"),
                            this, &GtOutputDock::exportLog);

    if (gtApp->devMode())
    {
        // test button
        auto* testButton = Impl::setupActionButton(filterLayout,
                                                   gt::gui::icon::bugPlay(),
                                                   tr("Test Output"),
                                                   this, &GtOutputDock::testOutput);

        testButton->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(testButton, &QWidget::customContextMenuRequested,
                this, &GtOutputDock::openTestCaseContextMenu);

        // ingore incoming messages button
        auto* ignoreButton = Impl::setupButton(filterLayout);
        ignoreButton->setCheckable(true);

        auto updateIgnoreButton = [=](bool isChecked){
            auto& model = GtLogModel::instance();
            model.setEnabled(!isChecked);
            ignoreButton->setIcon(isChecked ? gt::gui::icon::sleepOff() :
                                              gt::gui::icon::sleep());
            ignoreButton->setToolTip(isChecked ? tr("Enable log model") :
                                                 tr("Disable log model"));
        };

        updateIgnoreButton(false);

        connect(ignoreButton, &QPushButton::toggled, this, updateIgnoreButton);
    }

    // add spacer to distinguish filter buttons from the action buttons
    {
        auto frame = new QFrame;
        frame->setFrameStyle(QFrame::Raised);
        frame->setFrameShape(QFrame::VLine);
        filterLayout->addSpacing(2);
        filterLayout->addWidget(frame);
    }

    GtObject* guardian = new GtObject;
    guardian->setParent(this);

    // trace message button
    m_traceButton = Impl::setupToggleButton(
        filterLayout, guardian, gt::gui::icon::trace(),
        QStringLiteral("Trace"), tr("Show/Hide Trace Output"),
        m_model, &GtFilteredLogModel::filterTraceLevel);

    // debug message button
    m_debugButton = Impl::setupToggleButton(
        filterLayout, guardian, gt::gui::icon::bug(),
        QStringLiteral("Debug"), tr("Show/Hide Debug Output"),
        m_model, &GtFilteredLogModel::filterDebugLevel);

    // info message button
    m_infoButton = Impl::setupToggleButton(
        filterLayout, guardian, gt::gui::icon::info(),
        QStringLiteral("Info"), tr("Show/Hide Info Output"),
        m_model, &GtFilteredLogModel::filterInfoLevel);

    // warning message button
    m_warningButton = Impl::setupToggleButton(
        filterLayout, guardian, gt::gui::icon::warning(),
        QStringLiteral("Warning"), tr("Show/Hide Warning Output"),
        m_model, &GtFilteredLogModel::filterWarningLevel);

    // error message button
    m_errorButton = Impl::setupToggleButton(
        filterLayout, guardian,  gt::gui::icon::error(),
        QStringLiteral("Error"), tr("Show/Hide Error Output"),
        m_model, &GtFilteredLogModel::filterErrorLevel);

    defaultLayout->addLayout(filterLayout);

    registerShortCut("toggleTraceOutput", QKeySequence(Qt::CTRL | Qt::Key_T));
    registerShortCut("toggleDebugOutput", QKeySequence(Qt::CTRL | Qt::Key_D));
    registerShortCut("toggleInfoOutput", QKeySequence(Qt::CTRL | Qt::Key_I));
    registerShortCut("toggleWarningOutput", QKeySequence(Qt::CTRL | Qt::Key_W));
    registerShortCut("toggleErrorOutput", QKeySequence(Qt::CTRL | Qt::Key_E));
    registerShortCut("clearOutput", QKeySequence(Qt::CTRL | Qt::Key_L));

    m_logView->verticalHeader()->hide();

    QScrollBar* bar = m_logView->verticalScrollBar();
    assert(bar);

    bar->setTracking(false);
    connect(bar, &QScrollBar::valueChanged, this, [this, bar](int value) {
        this->m_autoScrollToBottom = bar->maximum() == value;
    });

    updateFilterButtons();

    // other connections
    connect(gtLogModel, &GtLogModel::rowsInserted,
            this, [this](QModelIndex const& parent, int start, int end){
        onRowsInserted(start, end);
    });
    connect(gtLogModel, &GtLogModel::rowsRemoved,
            this, &GtOutputDock::onRowsRemoved);
    connect(m_model, &GtFilteredLogModel::modelAboutToBeReset,
            this, &GtOutputDock::onModelAboutToBeReset);
    connect(m_model, &GtFilteredLogModel::modelReset,
            this, &GtOutputDock::onModelReset);
    connect(m_logView, &QWidget::customContextMenuRequested,
            this, &GtOutputDock::openContextMenu);
    connect(m_logView, &GtTableView::copyRequest,
            this, &GtOutputDock::onCopyRequest);
    connect(m_logView, &GtTableView::deleteRequest,
            this, &GtOutputDock::onDeleteRequest);
    connect(m_logView, &GtTableView::searchRequest,
            m_searchWidget, &GtSearchWidget::enableSearch);
    connect(m_model, &GtFilteredLogModel::levelFilterChanged,
            this, &GtOutputDock::updateSearchResults);
    connect(m_model, &GtFilteredLogModel::filterTextChanged,
            this, &GtOutputDock::updateSearchResults);

    connect(&m_delayFiltertimer, &QTimer::timeout,
            this, &GtOutputDock::onSearchTextChanged);

    m_delayFiltertimer.setSingleShot(true);
}

Qt::DockWidgetArea
GtOutputDock::getDockWidgetArea()
{
    return Qt::BottomDockWidgetArea;
}

void
GtOutputDock::projectChangedEvent(GtProject* /*project*/) { }

void
GtOutputDock::copyToClipboard(const QModelIndexList& indexes)
{
    auto* mimeData = gtLogModel->mimeData(indexes);
    QApplication::clipboard()->setMimeData(mimeData);
}

void
GtOutputDock::removeItems(const QModelIndexList& indexes)
{
    gtLogModel->removeElementList(indexes);
}

void
GtOutputDock::updateFilterButtons()
{
    auto& logger = gt::log::Logger::instance();

    // Get current filter state from unified GtFilteredLogModel
    gt::LogLevelFlags activeLevels = m_model->levelFilter();

    auto const updateLevel = [this, &logger, &activeLevels](QPushButton* btn,
                                                            gt::log::Level level)
    {
        if (!btn) return;

        bool hideBtn = logger.loggingLevel() > level;
        // if btn is visible and if it should be hidden check if the model
        // contains old messages with that logging level
        if (btn->isVisible() && hideBtn)
        {
            hideBtn = !gtLogModel->containsLogLevel(level);
        }
        btn->setHidden(hideBtn);

        // update checked state based on current filter
        bool checked = false;
        switch (level)
        {
        case gt::log::TraceLevel:
            checked = activeLevels.testFlag(gt::TraceLevelFlag);
            break;
        case gt::log::DebugLevel:
            checked = activeLevels.testFlag(gt::DebugLevelFlag);
            break;
        case gt::log::InfoLevel:
            checked = activeLevels.testFlag(gt::InfoLevelFlag);
            break;
        case gt::log::WarningLevel:
            checked = activeLevels.testFlag(gt::WarningLevelFlag);
            break;
        case gt::log::ErrorLevel:
            checked = activeLevels.testFlag(gt::ErrorLevelFlag);
            break;
        case gt::log::FatalLevel:
            checked = activeLevels.testFlag(gt::FatalLevelFlag);
            break;
        default:
            break;
        }

        btn->setChecked(checked);
    };

    updateLevel(m_traceButton, gt::log::TraceLevel);
    updateLevel(m_debugButton, gt::log::DebugLevel);
    updateLevel(m_infoButton, gt::log::InfoLevel);
    updateLevel(m_warningButton, gt::log::WarningLevel);
    updateLevel(m_errorButton, gt::log::ErrorLevel);
}

void
GtOutputDock::keyPressEvent(QKeyEvent* event)
{
    if (!m_model) return;

    QString cat = staticMetaObject.className();

    if (gtApp->compareKeyEvent(event, "toggleTraceOutput", cat))
    {
        bool isChecked = m_traceButton->isChecked();
        m_traceButton->setChecked(!isChecked);
        m_model->filterDebugLevel(!isChecked);
        return;
    }
    if (gtApp->compareKeyEvent(event, "toggleDebugOutput", cat))
    {
        bool isChecked = m_debugButton->isChecked();
        m_debugButton->setChecked(!isChecked);
        m_model->filterDebugLevel(!isChecked);
        return;
    }
    if (gtApp->compareKeyEvent(event, "toggleInfoOutput", cat))
    {
        bool isChecked = m_infoButton->isChecked();
        m_infoButton->setChecked(!isChecked);
        m_model->filterDebugLevel(!isChecked);
        return;
    }
    if (gtApp->compareKeyEvent(event, "toggleWarningOutput", cat))
    {
        bool isChecked = m_warningButton->isChecked();
        m_warningButton->setChecked(!isChecked);
        m_model->filterWarningLevel(!isChecked);
        return;
    }
    if (gtApp->compareKeyEvent(event, "toggleErrorOutput", cat))
    {
        bool isChecked = m_errorButton->isChecked();
        m_errorButton->setChecked(!isChecked);
        m_model->filterErrorLevel(!isChecked);
        return;
    }
    if (gtApp->compareKeyEvent(event, "clearOutput", cat))
    {
        return gtLogModel->clearLog();
    }
    if (gtApp->compareKeyEvent(event, "openContextMenu"))
    {
        return openContextMenu();
    }
    // TODO: fix and remove with #1175
    if (gtApp->compareKeyEvent(event, "copy"))
    {
        return onCopyRequest();
    }

    return GtDockWidget::keyPressEvent(event);
}

void
GtOutputDock::scrollToBottom()
{
    if (m_autoScrollToBottom)
    {
        m_logView->scrollToBottom();
    }
}

void
GtOutputDock::onRowsInserted(int start, int last)
{
    assert(start < (last + 1));
    for (auto idx : gt::range(start, last + 1))
    {
        m_logView->resizeRowToContents(idx);
    }

    scrollToBottom();
    m_model->updateCategoryFilter();

    // Update search matches without changing the current selection.
    m_selectFirstMatchAfterSearchUpdate = false;
    m_delayFiltertimer.start(0);
}

void
GtOutputDock::onModelAboutToBeReset()
{
    m_model->saveAndPreserveDeactivatedCategories(m_model->categoryFilter());
}

void
GtOutputDock::onCategoryFilterChanged()
{
    m_model->setCategoryFilterWithSave(m_model->categoryFilter());

    updateSearchResults();
}

void
GtOutputDock::onModelReset()
{
    scrollToBottom();
    updateFilterButtons();
    m_model->resetCategoryFilter();

    updateSearchResults();
}

void
GtOutputDock::onRowsRemoved()
{
    updateFilterButtons();

    updateSearchResults();
}

void
GtOutputDock::updateSearchResults()
{
    m_selectFirstMatchAfterSearchUpdate = true;
    m_delayFiltertimer.start(0);
}


void
GtOutputDock::exportLog()
{
    QString fileName = QFileDialog::getSaveFileName(this, tr("Save Log Output"),
                                                    QDir::homePath(),
                                                    tr("Text (*.txt)"));

    if (!fileName.isEmpty())
    {
        gtLogModel->exportLogToFile(fileName);
    }
}

void
GtOutputDock::openContextMenu()
{
    const QModelIndexList rawIndexes =
            m_logView->selectionModel()->selectedIndexes();

    if (rawIndexes.isEmpty())
    {
        return;
    }

    QModelIndexList indexes;

    for (const QModelIndex& index : rawIndexes)
    {
        indexes << mapToRootSource(m_model, index);
    }

    std::sort(std::begin(indexes), std::end(indexes));

    QMenu menu(this);

    QAction* actionCopy = menu.addAction(gt::gui::icon::copy(), tr("Copy"));

    QAction* actionRemove = menu.addAction(gt::gui::icon::delete_(),
                                           tr("Delete"));

    QAction* a = menu.exec(QCursor::pos());

    if (a == actionCopy)
    {
        return copyToClipboard(indexes);
    }
    if (a == actionRemove)
    {
        return removeItems(indexes);
    }
}

void
GtOutputDock::openTestCaseContextMenu()
{
    QMenu menu(this);
    QVector<QAction*> actions;

    auto const createTestCase = [&](const char* test){
        actions << menu.addAction(tr(test));
    };

    createTestCase("Test log Levels");
    createTestCase("Test custom Ids");
    createTestCase("Test Lorem Ipsum");
    createTestCase("Test message spam");

    QAction* a = menu.exec(QCursor::pos());

    int testCase = 1;
    for (auto* action : qAsConst(actions))
    {
        if (a == action)
        {
            return testOutput(testCase);
        }
        ++testCase;
    }
}

void
GtOutputDock::onCopyRequest()
{
    const QModelIndexList rawIndexes =
            m_logView->selectionModel()->selectedIndexes();

    if (rawIndexes.isEmpty())
    {
        return;
    }

    QModelIndexList indexes;

    for (const QModelIndex& index : rawIndexes)
    {
        indexes << mapToRootSource(m_model, index);
    }

    std::sort(std::begin(indexes), std::end(indexes));

    copyToClipboard(indexes);
}

QModelIndex
GtOutputDock::mapToRootSource(QAbstractItemModel* model, QModelIndex index)
{
    while (auto* proxy = qobject_cast<QAbstractProxyModel*>(model))
    {
        index = proxy->mapToSource(index);
        model = proxy->sourceModel();
    }

    return index;
}

void
GtOutputDock::onDeleteRequest()
{
    const QModelIndexList rawIndexes =
            m_logView->selectionModel()->selectedIndexes();

    if (rawIndexes.isEmpty())
    {
        return;
    }

    QModelIndexList indexes;

    for (const QModelIndex& index : rawIndexes)
    {
        indexes << mapToRootSource(m_model, index);
    }

    std::sort(std::begin(indexes), std::end(indexes));

    removeItems(indexes);
}

void
GtOutputDock::onSearchTextChanged()
{
    if (!m_logView || !m_searchWidget  || !m_model) return;

    QString text = m_searchWidget->text();

    // cleanup of old results
    m_matches.clear();
    m_matchesForDelegates.clear();
    m_currentMatch = -1;

    int rowCount = m_model->rowCount();

    for (int row = 0; row < rowCount; ++row)
    {
        QModelIndex proxyIndex = m_model->index(row, 3);

        QString itemText = m_model->data(proxyIndex, Qt::DisplayRole).toString();

        if (text.isEmpty())
        {
            continue;
        }

        Matches matchesElement;

        int pos = 0;
        while ((pos = itemText.indexOf(text, pos, Qt::CaseInsensitive)) != -1)
        {
            matchesElement.push_back({pos, text.length()});
            ++pos;
        }

        if (!matchesElement.isEmpty())
        {
            m_matchesForDelegates.insert(proxyIndex, std::move(matchesElement));

            m_matches.push_back(proxyIndex);
        }
    }

    auto* matchDelegate = qobject_cast<GtMatchDelegate*>(
        m_logView->itemDelegate());

    if (matchDelegate)
    {
        matchDelegate->setMatches(m_matchesForDelegates);
    }

    if (m_selectFirstMatchAfterSearchUpdate)
    {
        if (text.isEmpty() || m_matches.isEmpty())
        {
            // Clear selection when the search itself changes.
            m_logView->clearSelection();
        }
        else
        {
            m_currentMatch = 0;

            // Select the first match when starting a new search.
            m_logView->selectRow(m_matches.first().row());
            m_logView->scrollTo(m_matches.first());
        }
    }

    m_logView->viewport()->update();
}

void
GtOutputDock::goToNextMatch()
{
    if (m_matches.isEmpty() || !m_logView) return;

    // Move to next match
    m_currentMatch = (m_currentMatch + 1) % m_matches.size();
    m_logView->selectRow(m_matches.at(m_currentMatch).row());
    m_logView->scrollTo(m_matches.at(m_currentMatch));
        
    m_logView->viewport()->update();
}

void
GtOutputDock::goToPrevMatch()
{
    if (m_matches.isEmpty() || !m_logView) return;

    // Move to previous match
    m_currentMatch = (m_currentMatch - 1 + m_matches.size()) % m_matches.size();
    m_logView->selectRow(m_matches.at(m_currentMatch).row());
    m_logView->scrollTo(m_matches.at(m_currentMatch));
        
    m_logView->viewport()->update();
}

void
GtOutputDock::testOutput(int testCase)
{
    switch (testCase)
    {
    default:
    case 1:
    {
        gtTrace()   << "Trace!";
        gtDebug()   << "Debug!";
        gtInfo()    << "Info!";
        gtWarning() << "Warning!";
        gtError()   << "Error!";
        gtFatal()   << "Fatal!";
        break;
    }
    case 2:
    {
        gtTraceId("Trace Id")     << "My Trace Log!";
        gtDebugId("Debug Id")     << "My Debug Log!";
        gtInfoId("Info Id")       << "My Info Log!";
        gtWarningId("Warning Id") << "My Warning Log!";
        gtErrorId("Error Id")     << "My Error Log!";
        gtFatalId("Fatal Id")     << "My Fatal Log!";
        break;
    }
    case 3:
    {
        gtInfo() << "Lorem ipsum dolor sit amet, consetetur sadipscing elitr, "
                    "sed diam nonumy eirmod tempor invidunt ut labore et "
                    "dolore magna aliquyam erat, sed diam voluptua.\n"
                    "At vero eos et accusam et justo duo dolores et ea rebum.\n"
                    "Stet clita kasd gubergren, no sea takimata sanctus est "
                    "Lorem ipsum dolor sit amet.";
        break;
    }
    case 4:
    {
        GtOutputTester* tester = new GtOutputTester;
        connect(tester, &GtOutputTester::finished,
                tester, &GtOutputTester::deleteLater);
        tester->start();
        break;
    }
    }
}

