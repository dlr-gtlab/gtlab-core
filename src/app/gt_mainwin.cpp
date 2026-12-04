/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 06.08.2015
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include "gt_mainwin.h"

#include "ui_gt_mainwin.h"
#include "gt_application.h"
#include "gt_preferencesdialog.h"
#include "gt_abstractobjectfactory.h"
#include "gt_guilauncher.h"
#include "gt_guifactory.h"
#include "gt_collectionregistry.h"
#include "gt_dockwidget.h"
#include "gt_projectwizard.h"
#include "gt_projectprovider.h"
#include "gt_datamodel.h"
#include "gt_project.h"
#include "gt_projectexecutionguard.h"
#include "gt_processexecutormanager.h"
#include "gt_filedialog.h"
#include "gt_perspectiveswitchwidget.h"
#include "gt_aboutdialog.h"
#include "gt_logging.h"
#include "gt_projectui.h"
#include "gt_settings.h"
#include "gt_checkforupdatesdialog.h"
#include "gt_cornerwidget.h"
#include "gt_updatechecker.h"
#include "gt_simpleloadingwidget.h"
#include "gt_abstractloadinghelper.h"
#include "gt_processqueuemodel.h"
#include "gt_processqueuewidget.h"
#include "gt_saveprojectmessagebox.h"
#include "gt_icons.h"
#include "gt_palette.h"
#include "gt_algorithms.h"
#include "gt_maintoolbar.h"
#include "gt_iconbrowser.h"
#include "gt_guitablayoutadapter.h"

// gui items
#include "gt_mementoviewer.h"
#include "gt_templateviewer.h"
#include "gt_labelusageviewer.h"
#include "gt_sessionviewer.h"
#include "gt_stateviewer.h"
#include "gt_collectioneditor.h"
#include "gt_startuppage.h"
#include "gt_examplesmdiwidget.h"

// dock widgets
#include "gt_outputdock.h"
#include "gt_explorerdock.h"
#include "gt_processdock.h"
#include "gt_propertiesdock.h"
#include "gt_labelsdock.h"
#include "gt_postdock.h"

#include <QApplication>
#include <QDir>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QUndoStack>
#include <QUndoView>
#include <QMdiSubWindow>
#include <QDesktopServices>
#include <QProcess>
#include <QThread>
#include <QTimer>
#include <QStyleFactory>
#include <QSettings>
#include <QShortcut>
#include <QFileInfo>
#include <QMessageBox>

#include <QQuickWidget>
#include <QQmlContext>

#include <algorithm>

namespace
{
bool
canChangeCommandHistory()
{
    // GtMementoChangeCommand applies diffs directly, bypassing the data
    // model's execution guards.
    return !gt::currentProcessExecutor().taskCurrentlyRunning() &&
           !GtProjectExecutionGuard::isLocked(gtApp->currentProject());
}

    QString canonicalProjectPath(const QString& path)
    {
        const QFileInfo pathInfo(path);
        const QString canonicalPath = pathInfo.canonicalFilePath();
        return QDir::cleanPath(canonicalPath.isEmpty()
                                   ? pathInfo.absoluteFilePath()
                                   : canonicalPath);
    }

} // namespace

GtMainWin::GtMainWin(QWidget* parent) : QMainWindow(parent),
    ui(new Ui::GtMainWin),
    m_cornerWidget(new GtCornerWidget(this)),
    m_forceQuit(false),
    m_firstTimeShowEvent(true),
    m_processQueue(nullptr),
    m_mainWindowToolbar(new GtMainToolbar(this))
{
    // dock widget have to be initialized before setup the ui
    setupDockWidgets();

    ui->setupUi(this);

    // hide some stuff
    ui->menuUpdate_available->menuAction()->setVisible(false);

    // setup icons (to make use of different icon sets etc.)
    ui->actionNewProject->setIcon(gt::gui::icon::projectAdd());
    ui->actionOpen_Project->setIcon(gt::gui::icon::folderOpen());
    ui->actionCloseProject->setIcon(gt::gui::icon::projectClose());
    ui->actionSave_Project->setIcon(gt::gui::icon::save());
    ui->actionSave_As->setIcon(gt::gui::icon::save());
    ui->menuSession->setIcon(gt::gui::icon::session());
    ui->actionExit->setIcon(gt::gui::icon::close());

    ui->actionUndoHistory->setIcon(gt::gui::icon::history());
    ui->actionProcessQueue->setIcon(gt::gui::icon::queue());
    ui->actionPreferences->setIcon(gt::gui::icon::config());

    ui->menuPerspective->setIcon(gt::gui::icon::perspectives());
    ui->actionEditPerspectives->setIcon(gt::gui::icon::perspectivesEdit());
    ui->menuDock_Widgets->setIcon(gt::gui::icon::dock());

    ui->actionHelpContents->setIcon(gt::gui::icon::help());
    ui->actionExamples->setIcon(gt::gui::icon::examples());
    ui->actionCheck_for_update->setIcon(gt::gui::icon::update());
    ui->actionInstall_Update->setIcon(gt::gui::icon::update());
    ui->actionBug_Report->setIcon(gt::gui::icon::bug());
    ui->actionChangelog->setIcon(gt::gui::icon::fileClock());
    ui->actionAbout->setIcon(gt::gui::icon::info2());

    ui->actionPrint->setIcon(gt::gui::icon::print());
    ui->actionLayer_Manager->setIcon(gt::gui::icon::layers());

    ui->actionState_Browser->setIcon(gt::gui::icon::list());
    ui->actionMemento_Viewer->setIcon(gt::gui::icon::listFormatted());
    ui->actionWidgetStructure->setIcon(gt::gui::icon::tree());
    ui->actionIcon_Browser->setIcon(gt::gui::icon::list());

    // dev mode initialization
    if (!gtApp->devMode())
    {
        ui->menuDev->menuAction()->setVisible(false);

        ui->menuTools->menuAction()->setVisible(false);
    }

    // session initialization
    updateSessionList();

    // perspective initialization;
    updatePerspectiveList();

    // collection list initialization
    updateCollectionEntries();

    // mdi launcher initialization
    GtGuiLauncher::instance().setAdapter(
        std::make_unique<GtGuiTabLayoutAdapter>(*ui->mdiArea));

    ui->mdiArea->tabBar()->setExpanding(true);
    ui->mdiArea->tabBar()->setIconSize(QSize(16,16));

    setupCommandHistory();
    ui->menuEdit->addAction(ui->actionUndoHistory);
    ui->menuEdit->addSeparator();
    ui->menuEdit->addAction(ui->actionProcessQueue);
    ui->menuEdit->addAction(ui->actionPreferences);

    // corner widget
    ui->menubar->setCornerWidget(m_cornerWidget);

    // connections


    connect(ui->actionNewProject, SIGNAL(triggered(bool)),
            SLOT(showProjectWizard()));
    connect(ui->actionSave_Project, SIGNAL(triggered(bool)),
            SLOT(saveCurrentProject()));
    connect(ui->actionSaveProject, SIGNAL(triggered(bool)),
            SLOT(saveAllProjects()));
    connect(ui->actionSave_As, SIGNAL(triggered(bool)),
            SLOT(saveCurrentProjectAs()));
    connect(ui->actionPreferences, SIGNAL(triggered(bool)),
            SLOT(showPreferences()));
    connect(ui->actionEditSessions, SIGNAL(triggered(bool)),
            SLOT(showSessionPreferences()));
    connect(ui->actionEditPerspectives, SIGNAL(triggered(bool)),
            SLOT(showPerspectivePreferences()));
    connect(ui->actionMemento_Viewer, SIGNAL(triggered(bool)),
            SLOT(openMementoViewer()));
    connect(ui->actionExamples, SIGNAL(triggered(bool)),
            SLOT(openExamplesWidget()));
    connect(ui->actionUndoHistory, SIGNAL(triggered(bool)),
            SLOT(openCommandHistory()));
    connect(ui->actionProcessQueue, SIGNAL(triggered(bool)),
            SLOT(openProcessQueue()));
    connect(ui->actionPrint, SIGNAL(triggered(bool)),
            SLOT(printCurrentMdiItem()));
    connect(ui->actionSessionBrowser, SIGNAL(triggered(bool)),
            SLOT(openSessionViewer()));
    connect(ui->actionState_Browser, SIGNAL(triggered(bool)),
            SLOT(openStateViewer()));
    connect(ui->actionBug_Report, SIGNAL(triggered(bool)),
            SLOT(runBugReport()));
    connect(ui->actionAbout, SIGNAL(triggered(bool)), SLOT(openAboutDialog()));
    connect(ui->actionChangelog, SIGNAL(triggered(bool)),
            SLOT(openChangelogDialog()));
    connect(ui->actionHelpContents, SIGNAL(triggered(bool)),
            SLOT(openHelpContents()));
    connect(gtApp, SIGNAL(sessionChanged(QString)),
            SLOT(updateSessionList()));
    connect(gtApp, SIGNAL(sessionListChanged()), SLOT(updateSessionList()));
    connect(gtApp, SIGNAL(perspectiveChanged(QString)),
            SLOT(loadPerspectiveSettings(QString)));
    connect(gtApp, SIGNAL(perspectiveChanged(QString)),
            SLOT(updatePerspectiveList()));
    connect(gtApp, SIGNAL(perspectiveListChanged()),
            SLOT(updatePerspectiveList()));
    connect(gtApp, SIGNAL(perspectiveAboutToBeChanged()),
            SLOT(savePerspectiveSettings()), Qt::DirectConnection);
    connect(gtApp, SIGNAL(currentProjectChanged(GtProject*)),
            SLOT(onCurrentProjectChanged(GtProject*)));
    connect(gtApp, SIGNAL(currentProjectChanged(GtProject*)),
            SLOT(updateWindowTitle()));
    connect(gtApp, SIGNAL(loadingProcedureRun(GtAbstractLoadingHelper*)),
            SLOT(runLoadingProcedure(GtAbstractLoadingHelper*)),
            Qt::DirectConnection);
    connect(gtApp, SIGNAL(objectSelected(GtObject*)),
            SLOT(onObjectSelected(GtObject*)));
    connect(gtApp, SIGNAL(preferencesDialogRequested(QString)),
            SLOT(showPreferences(QString)));
    connect(ui->actionCheck_for_update, SIGNAL(triggered()),
            SLOT(openCheckForUpdatesDialog()));
    connect(ui->actionInstall_Update, SIGNAL(triggered(bool)),
            SLOT(runUpdate()));
    connect(ui->actionOpen_Project, SIGNAL(triggered(bool)),
            SLOT(importProject()));
    connect(ui->actionCloseProject, SIGNAL(triggered(bool)),
            SLOT(closeProject()));
    connect(ui->actionWidgetStructure, SIGNAL(triggered(bool)),
            SLOT(onWidgetStructureClicked()));
    connect(ui->actionIcon_Browser, &QAction::triggered, this, [](){
        auto* dialog = new GtIconBrowser;
        dialog->exec();
    });
    connect(gtApp, SIGNAL(themeChanged(bool)),
            SLOT(setTheme(bool)));

    /// Add shortcut for modules overview
    QShortcut* modulesOverview = new QShortcut(
                gtApp->getShortCutSequence("modulesOverview"), this);
    modulesOverview->setContext(Qt::ApplicationShortcut);

    connect(modulesOverview, SIGNAL(activated()),
            SLOT(openAboutModulesDialog()));

    connect(ui->mdiArea, SIGNAL(currentChanged(int)),
            SLOT(onEditorWindowActive(int)));

    ui->qmlToolBar->setStyleSheet("QToolBar { margin: 0px; padding: 0px; border: none;}");
    ui->qmlToolBar->addWidget(m_mainWindowToolbar);

    loadPerspectiveSettings();
    emit gtApp->themeChanged(gtApp->inDarkMode());

}

GtMainWin::~GtMainWin()
{
    delete ui;
}

void
GtMainWin::registerBuiltInWidgets()
{
    const auto initOnce = []() {
        const QString coreId = GtAbstractObjectFactory::coreModuleId();

        auto& factory = GtGuiFactory::instance();
        factory.registerGuiItem(GT_METADATA(GtMementoViewer), coreId);
        factory.registerGuiItem(GT_METADATA(GtTemplateViewer), coreId);
        factory.registerGuiItem(GT_METADATA(GtLabelUsageViewer), coreId);
        factory.registerGuiItem(GT_METADATA(GtSessionViewer), coreId);
        factory.registerGuiItem(GT_METADATA(GtStateViewer), coreId);
        factory.registerGuiItem(GT_METADATA(GtCollectionEditor), coreId);
        factory.registerGuiItem(GT_METADATA(GtExamplesMdiWidget), coreId);
        factory.registerGuiItem(GT_METADATA(GtStartupPage), coreId);

        factory.registerDockWidget(GT_METADATA(GtOutputDock), coreId);
        factory.registerDockWidget(GT_METADATA(GtExplorerDock), coreId);
        factory.registerDockWidget(GT_METADATA(GtProcessDock), coreId);
        factory.registerDockWidget(GT_METADATA(GtPropertiesDock), coreId);
        factory.registerDockWidget(GT_METADATA(GtLabelsDock), coreId);
        factory.registerDockWidget(GT_METADATA(GtPostDock), coreId);
        return 0;
    }();
    Q_UNUSED(initOnce);
}

void
GtMainWin::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);

    QTimer::singleShot(0, this, SLOT(initAfterStartup()));
}

void
GtMainWin::closeEvent(QCloseEvent* event)
{
    if (!m_forceQuit)
    {
        const bool taskRunning =
            gt::currentProcessExecutor().currentRunningTask();

        /// A process is running
        if (taskRunning)
        {
            QMessageBox mb;
            mb.setIcon(QMessageBox::Question);
            mb.setWindowTitle(tr("Confirm Exit"));
            mb.setWindowIcon(gt::gui::icon::close());
            mb.setText(tr("Attention: \n"
                          "You try to exit GTlab while  a process is running \n"
                          "Are you sure quit?"));
            mb.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
            mb.setDefaultButton(QMessageBox::No);
            int ret = mb.exec();

            switch (ret)
            {
                case QMessageBox::Yes:
                {
                    break;
                }

                case QMessageBox::No:
                {
                    event->ignore();
                    return;
                }

                default:
                    break;
            }
        }
        /// There is unsaved data
        if (gtApp->hasProjectChanges())
        {
            GtSaveProjectMessageBox mb;
            int ret = mb.exec();

            switch (ret)
            {
                case QMessageBox::Yes:
                {
                    if (!gtDataModel->saveProject(gtApp->currentProject()))
                    {
                        QMessageBox::warning(
                            this, tr("Save failed"),
                            tr("The project could not be saved. GTlab will "
                               "remain open."));
                        event->ignore();
                        return;
                    }
                    break;
                }

                case QMessageBox::No:
                {
                    break;
                }

                case QMessageBox::Cancel:
                {
                    event->ignore();
                    return;
                }

                default:
                    break;
            }
        }
        else if (!taskRunning)
        {
            QMessageBox mb;
            mb.setPalette(qApp->palette());
            mb.setIcon(QMessageBox::Question);
            mb.setWindowTitle(tr("Confirm Exit"));
            mb.setWindowIcon(gt::gui::icon::close());
            mb.setText(tr("Exit GTlab?"));
            mb.setStandardButtons(QMessageBox::Yes | QMessageBox::Cancel);
            mb.setDefaultButton(QMessageBox::Yes);
            int ret = mb.exec();

            switch (ret)
            {
                case QMessageBox::Yes:
                {
                    break;
                }

                case QMessageBox::Cancel:
                {
                    event->ignore();
                    return;
                }

                default:
                    break;
            }
        }

    }

    savePerspectiveSettings();

    gt::currentProcessExecutor().terminateAllTasks();

    if (m_processQueue)
    {
        m_processQueue->close();
    }

    if (m_undoView)
    {
        m_undoView->close();
    }

    GtGuiLauncher::instance().closeAll();

    QMainWindow::closeEvent(event);
}

void
GtMainWin::keyPressEvent(QKeyEvent* event)
{
    if (gtApp->compareKeyEvent(event, "switchPerspective"))
    {
        GtPerspectiveSwitchWidget switchwidget(this);
        switchwidget.setWindowFlags(Qt::Popup);
        switchwidget.exec();
        return;
    }

    if (gtApp->compareKeyEvent(event, "closeTab"))
    {
        emit ui->mdiArea->tabCloseRequested(ui->mdiArea->currentIndex());
        return;
    }

    QMainWindow::keyPressEvent(event);
}

void
GtMainWin::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);

    m_mainWindowToolbar->resize(QSize(this->width(), 50));
}

void
GtMainWin::setupDockWidgets()
{
    const auto& factory = GtGuiFactory::instance();
    const auto dockWidgetIds = factory.knownDockWidgets();
    for (const QString& id : dockWidgetIds)
    {
        auto dock = factory.makeDockWidget(id);
        if (!dock)
        {
            gtError() << factory.lastError();
            continue;
        }

        dock->setWindowTitle(dock->objectName());
        dock->setFeatures(QDockWidget::DockWidgetClosable |
                          QDockWidget::DockWidgetMovable |
                          QDockWidget::DockWidgetFloatable);
        addDockWidget(dock->getDockWidgetArea(), dock.get());

        // add dockwidgets to map and initialize actions with null pointer
        m_dockWidgets.insert(dock.release(), nullptr);
    }
}

void
GtMainWin::updateCollectionEntries()
{
    const auto& registry = GtCollectionRegistry::instance();

    QStringList collectionIds = registry.collectionIds();
    std::sort(std::begin(collectionIds), std::end(collectionIds));

    if (collectionIds.isEmpty())
    {
        ui->menuTools->menuAction()->setVisible(false);
        return;
    }

    ui->menuTools->menuAction()->setVisible(true);

    foreach (const QString& str, collectionIds)
    {
        QAction* action =
            ui->menuTools->addAction(registry.collectionIcon(str), str);

        connect(action, SIGNAL(triggered(bool)),
                SLOT(onCollectionEntryClicked()));
    }
}

void
GtMainWin::checkForUpdate()
{
    ui->menuUpdate_available->menuAction()->setVisible(false);
    m_cornerWidget->showUpdateWidget(true);

    QThread* thread = new QThread;
    GtUpdateChecker* check = new GtUpdateChecker;
    check->moveToThread(thread);

    connect(thread, SIGNAL(started()), check, SLOT(checkForUpdate()));
    connect(check, SIGNAL(updateAvailable()), thread, SLOT(quit()));
    connect(check, SIGNAL(updateAvailable()), check, SLOT(deleteLater()));
    connect(check, SIGNAL(updateAvailable()), this, SLOT(updateAvailable()));
    connect(check, SIGNAL(error(int,QString)), thread, SLOT(quit()));
    connect(check, SIGNAL(error(int,QString)),
            SLOT(noUpdateAvailable(int,QString)));
    connect(check, SIGNAL(error(int,QString)), check, SLOT(deleteLater()));
    connect(this, SIGNAL(destroyed(QObject*)), thread, SLOT(terminate()));

    connect(thread, SIGNAL(finished()), thread, SLOT(deleteLater()));

    thread->start();
}

void
GtMainWin::widgetStructureHelper(QWidget* wid, int indent)
{
    QList<QWidget*> childs =
            wid->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);

    QString iStr;

    for (int i = 0; i < indent; ++i)
    {
        iStr = iStr + "  ";
    }

    foreach (QWidget* c, childs)
    {
        gtDebug() << iStr << "|-> " << c->objectName() << " | " <<
                     c->metaObject()->className();

        widgetStructureHelper(c, indent + 1);
    }
}

bool
GtMainWin::addProjectAndRequestOpen(std::unique_ptr<GtProject> project,
                                    bool reuseExisting, QString* error)
{
    if (error)
    {
        error->clear();
    }

    if (!project)
    {
        if (error)
        {
            *error = tr("Could not load the project.");
        }
        return false;
    }

    if (reuseExisting)
    {
        const QString requestedPath = canonicalProjectPath(project->path());
        const auto sessionProjects = gtDataModel->projects();

        const auto existingProject = std::find_if(
            sessionProjects.cbegin(), sessionProjects.cend(),
            [&requestedPath](const GtProject* projectInSession) {
                return canonicalProjectPath(projectInSession->path()) ==
                       requestedPath;
            });

        if (existingProject != sessionProjects.cend())
        {
            if (error && !(*existingProject)->isOpen() &&
                gt::currentProcessExecutor().taskCurrentlyRunning())
            {
                // Reuse the existing UI's refusal message without adding a
                // project that cannot be opened yet.
                GtProjectUI::openProject(*existingProject);
                return false;
            }

            GtProjectUI::openProject(*existingProject);
            return true;
        }

        const GtProject* requestedProject = project.get();
        const bool nameAlreadyInSession =
            std::any_of(sessionProjects.cbegin(), sessionProjects.cend(),
                        [requestedProject](const GtProject* projectInSession) {
                            return projectInSession->objectName() ==
                                   requestedProject->objectName();
                        });

        if (nameAlreadyInSession)
        {
            const QString message =
                tr("A project named '%1' is already in the session at a "
                   "different path.")
                    .arg(project->objectName());
            if (error)
            {
                *error = message;
            }
            else
            {
                QMessageBox::warning(this, tr("Import Project"), message);
            }
            return false;
        }
    }

    GtProject* projectToOpen = project.get();
    if (error && gt::currentProcessExecutor().taskCurrentlyRunning())
    {
        // Let the existing project UI show its standard "task is running"
        // message, but do not add a project that cannot be opened yet.
        GtProjectUI::openProject(projectToOpen);
        return false;
    }

    if (!gtDataModel->newProject(projectToOpen, false))
    {
        if (error)
        {
            *error = tr("Could not add the project to the session.");
        }
        return false;
    }

    projectToOpen = project.release();
    GtProjectUI::openProject(projectToOpen);
    return true;
}

void
GtMainWin::showProjectWizard()
{
    GtProjectProvider provider;

    GtProjectWizard wizard(&provider, this);

    if (wizard.exec())
    {
        if (!addProjectAndRequestOpen(
                std::unique_ptr<GtProject>(provider.project()), false))
        {
            gtError() << tr("Created project can not be added to session. Abort");
            return;
        }
    }
}

void
GtMainWin::importProject()
{
    QString selfilter = tr("GTlab Project (*.gtlab)");

    QString filename = GtFileDialog::getOpenFileName(this,
                       tr("Import Project to Session"),
                       QString(), selfilter);

    // project provider from file loader
    if (filename.isEmpty())
    {
        return;
    }

    if (!addProjectAndRequestOpen(GtProjectUI::loadProjectFile(filename), true))
    {
        gtWarning() << tr("Cannot open the project");
    }
}

void
GtMainWin::openProjectFromPath(const QString& projectFilePath)
{
    const QFileInfo fileInfo(projectFilePath);
    const QString suffix = fileInfo.suffix().toLower();
    if (!fileInfo.exists() || !fileInfo.isFile() ||
        suffix != QStringLiteral("gtlab"))
    {
        QMessageBox::critical(
            this, tr("Open Project"),
            tr("The specified file '%1' is not a valid GTlab project file.")
                .arg(QDir::toNativeSeparators(projectFilePath)));
        return;
    }

    auto project = GtProjectUI::loadProjectFile(fileInfo.absoluteFilePath());
    if (!project || !project->isValid())
    {
        QMessageBox::critical(
            this, tr("Open Project"),
            tr("Could not load the GTlab project from '%1'.")
                .arg(QDir::toNativeSeparators(projectFilePath)));
        return;
    }

    QString error;
    if (!addProjectAndRequestOpen(std::move(project), true, &error) &&
        !error.isEmpty())
    {
        QMessageBox::critical(
            this, tr("Open Project"),
            tr("Could not open the GTlab project from '%1': %2")
                .arg(QDir::toNativeSeparators(projectFilePath), error));
    }
}

void
GtMainWin::showPreferences() // cppcheck-suppress functionStatic
{
    GtPreferencesDialog dialog;

    // reopen the last page
    static QString lastPageOpened = "";
    dialog.setStartingPage(lastPageOpened);

    dialog.exec();
    lastPageOpened = dialog.currentPageTitle();

    if (dialog.restartRequested())
    {
        restartApplication();
    }
}

void
GtMainWin::showPreferences(const QString& title)
{
    GtPreferencesDialog dialog;
    dialog.setStartingPage(title);

    dialog.exec();

    if (dialog.restartRequested())
    {
        restartApplication();
    }
}

void
GtMainWin::showSessionPreferences()
{
    GtPreferencesDialog dialog(1);

    dialog.exec();

    if (dialog.restartRequested())
    {
        restartApplication();
    }
}

void
GtMainWin::showPerspectivePreferences()
{
    GtPreferencesDialog dialog(2);

    dialog.exec();

    if (dialog.restartRequested())
    {
        restartApplication();
    }
}

void
GtMainWin::restartApplication()
{
    gtApp->requestRestart();

    if (!close())
    {
        gtApp->cancelRestartRequest();
    }
}

void
GtMainWin::updateSessionList()
{
    ui->menuSession->clear();
    QStringList list = gtApp->sessionIds();

    if (!gtApp->sessionId().isEmpty())
    {
        QAction* current = ui->menuSession->addAction(gtApp->sessionId());
        current->setEnabled(false);
        list.removeOne(gtApp->sessionId());
    }
    else
    {
        QAction* current =
            ui->menuSession->addAction(tr("no session loaded"));
        current->setEnabled(false);
    }

    if (!list.isEmpty())
    {
        ui->menuSession->addSeparator();
    }

    foreach (const QString& str, list)
    {
        //        ui->menuSession->addAction(str);
        QAction* action = ui->menuSession->addAction(str);
        connect(action, &QAction::triggered, this, [action, this](){
            onSessionAction(action);
        });
    }

    updateWindowTitle();
}

void
GtMainWin::updatePerspectiveList()
{
    ui->menuPerspective->clear();
    QStringList list = gtApp->perspectiveIds();

    if (!gtApp->perspectiveId().isEmpty())
    {
        QAction* current =
            ui->menuPerspective->addAction(gtApp->perspectiveId());
        current->setEnabled(false);
        list.removeOne(gtApp->perspectiveId());
    }
    else
    {
        QAction* current =
            ui->menuPerspective->addAction(tr("no perspective loaded"));
        current->setEnabled(false);
    }

    if (!list.isEmpty())
    {
        ui->menuPerspective->addSeparator();
    }

    foreach (const QString& str, list)
    {
        //        ui->menuSession->addAction(str);
        QAction* action = ui->menuPerspective->addAction(str);

        connect(action, &QAction::triggered, this, [action, this](){
            onPerspectiveAction(action);
        });
    }
}

void
GtMainWin::openMementoViewer()
{
    GtGuiLauncher::instance().open(GT_CLASSNAME(GtMementoViewer));
}


void
GtMainWin::openSessionViewer()
{
    if (!GtGuiLauncher::instance().open(GT_CLASSNAME(GtSessionViewer)))
    {
        gtWarning() << tr("Could not open session viewer!");
    }
}

void
GtMainWin::openStateViewer()
{
    if (!GtGuiLauncher::instance().open(GT_CLASSNAME(GtStateViewer)))
    {
        gtWarning() << tr("Could not open state viewer!");
    }
}

void
GtMainWin::openExamplesWidget()
{
    if (!GtGuiLauncher::instance().open(GT_CLASSNAME(GtExamplesMdiWidget)))
    {
        gtWarning() << tr("Could not open examples viewer!");
    }
}

void
GtMainWin::setupCommandHistory()
{
    auto* stack = gtApp->undoStack();
    const auto addGuardedAction = [this, stack](GtQmlAction* button,
                                                auto operation) {
        const bool undo = operation == &QUndoStack::undo;
        const QString label = undo ? tr("Undo") : tr("Redo");
        const QString format = undo ? tr("Undo %1") : tr("Redo %1");
        auto* action = ui->menuEdit->addAction(
            undo ? gt::gui::icon::undo() : gt::gui::icon::redo(), label);
        action->setShortcut(gtApp->getShortCutSequence(undo ? "undo" : "redo"));
        const auto setText = [action, label, format](const QString& command) {
            action->setText(command.isEmpty() ? label : format.arg(command));
        };
        connect(stack,
                undo ? &QUndoStack::undoTextChanged
                     : &QUndoStack::redoTextChanged,
                action, setText);
        setText(undo ? stack->undoText() : stack->redoText());
        connect(action, &QAction::triggered, stack, [stack, operation] {
            if (canChangeCommandHistory()) (stack->*operation)();
        });
        connect(button, &GtQmlAction::triggered, action, &QAction::trigger);
        return action;
    };
    auto* undo =
        addGuardedAction(m_mainWindowToolbar->undoAction, &QUndoStack::undo);
    auto* redo =
        addGuardedAction(m_mainWindowToolbar->redoAction, &QUndoStack::redo);

    const auto refresh = [this, stack, undo, redo] {
        const bool editable = canChangeCommandHistory();
        undo->setEnabled(editable && stack->canUndo());
        redo->setEnabled(editable && stack->canRedo());
        m_mainWindowToolbar->undoAction->setEnabled(undo->isEnabled());
        m_mainWindowToolbar->redoAction->setEnabled(redo->isEnabled());
        ui->actionUndoHistory->setEnabled(editable);
        if (m_undoView) m_undoView->setEnabled(editable);
    };
    connect(stack, &QUndoStack::canUndoChanged, this, refresh);
    connect(stack, &QUndoStack::canRedoChanged, this, refresh);
    connect(ui->menuEdit, &QMenu::aboutToShow, this, refresh);
    connect(gtApp, &GtApplication::currentProjectChanged, this, refresh);

    auto observeExecutor = [this, refresh, queue = QMetaObject::Connection{}](
                               GtCoreProcessExecutor* executor) mutable {
        disconnect(queue);
        if (executor)
            queue = connect(executor, &GtCoreProcessExecutor::queueChanged,
                            this, refresh, Qt::QueuedConnection);
        refresh();
    };
    observeExecutor(&gt::currentProcessExecutor());
    connect(&gt::processExecutorManager(),
            &GtProcessExecutorManager::executorChanged, this,
            std::move(observeExecutor));
}

void
GtMainWin::openCommandHistory()
{
    if (!canChangeCommandHistory()) return;
    if (!m_undoView.data())
    {
        m_undoView = new QUndoView();
        m_undoView->setWindowTitle(QStringLiteral("GTlab - Command History"));
        m_undoView->setWindowIcon(gt::gui::icon::history());
        auto* stack = gtApp->undoStack();
        m_undoView->setStack(stack);

        // QUndoView's default selection model changes the stack directly.
        auto* view = m_undoView.data();
        auto* selection = new QItemSelectionModel(view->model(), view);
        view->setSelectionModel(selection);
        const auto selectStackIndex = [view, stack] {
            view->setCurrentIndex(view->model()->index(stack->index(), 0));
        };
        connect(view->model(), &QAbstractItemModel::modelReset, view,
                selectStackIndex);
        connect(selection, &QItemSelectionModel::currentChanged, view,
                [stack, selectStackIndex](const QModelIndex& index) {
                    if (!index.isValid() || index.row() == stack->index())
                        return;
                    if (canChangeCommandHistory())
                        stack->setIndex(index.row());
                    else
                        selectStackIndex();
                });
        selectStackIndex();

        m_undoView->show();
        m_undoView->setAttribute(Qt::WA_DeleteOnClose, true);
    }
}

void
GtMainWin::openProcessQueue()
{
    if (!m_processQueue)
    {
        m_processQueue = new GtProcessQueueWidget(
                             new GtProcessQueueModel{
                                 &gt::currentProcessExecutor()});

        m_processQueue->show();
        m_processQueue->setAttribute(Qt::WA_DeleteOnClose, true);
    }
    else
    {
        m_processQueue->raise();
    }
}

void
GtMainWin::onSessionAction(QObject* widget)
{
    QAction* action = qobject_cast<QAction*>(widget);

    if (action)
    {
        gtDebug().medium().nospace()
                    << tr("switching session to ") << action->text() << "...";
        gtApp->switchSession(action->text());
    }
}

void
GtMainWin::onPerspectiveAction(QObject* widget)
{
    QAction* action = qobject_cast<QAction*>(widget);

    if (action)
    {
        gtDebug().medium().nospace()
                    << tr("switching perspective to ") << action->text() << "...";
        gtApp->switchPerspective(action->text());
    }
}

void
GtMainWin::loadPerspectiveSettings(const QString& /*id*/)
{
    QPair<QByteArray, QByteArray> persData = gtApp->loadPerspectiveData();
    restoreGeometry(persData.first);
    restoreState(persData.second);
}

void
GtMainWin::savePerspectiveSettings()
{
    gtApp->savePerspectiveData(saveGeometry(), saveState());
}

void
GtMainWin::saveCurrentProject()
{
    gtDataModel->saveProject(gtApp->currentProject());
}

void
GtMainWin::saveCurrentProjectAs()
{
    GtProjectUI::saveProjectAs(gtApp->currentProject());
}

void
GtMainWin::saveAllProjects()
{
    foreach (GtProject* project, gtDataModel->projects())
    {
        gtDataModel->saveProject(project);
    }
}

void
GtMainWin::onCurrentProjectChanged(GtProject* project)
{
    if (!project)
    {
        ui->actionSave_Project->setEnabled(false);
        ui->actionSave_As->setEnabled(false);
        ui->actionCloseProject->setEnabled(false);
        emit projectOpened(false);
    }
    else
    {
        ui->actionSave_Project->setEnabled(true);
        ui->actionSave_As->setEnabled(true);
        ui->actionCloseProject->setEnabled(true);
        emit projectOpened(true);
    }
}

void
GtMainWin::printCurrentMdiItem()
{
    GtGuiLauncher::instance().printCurrentWindow();
}

void
GtMainWin::runBugReport()
{
    QString link =
        QStringLiteral("https://github.com/dlr-gtlab/gtlab-core/issues");
    QDesktopServices::openUrl(QUrl(link));
}

void
GtMainWin::openHelpContents()
{
    QDir root(QApplication::applicationDirPath());
    root.cdUp();

    QString path(root.absolutePath() +
                 QDir::separator() +
                 QStringLiteral("documentation"));

    QProcess* process = new QProcess;
    QStringList args;
    args << QLatin1String("-collectionFile")
         << path + QDir::separator() +
         QStringLiteral("GTlab_Basics.qhc")
         << QLatin1String("-enableRemoteControl");

#ifdef Q_OS_WIN32
    QString binary = qApp->applicationDirPath() + QDir::separator() + "help";
#else
    QString binary = qApp->applicationDirPath() + QDir::separator() +
            "run_help.sh";
#endif

    gtDebug().verbose().nospace() << __FUNCTION__ << "->args: " << args;

    process->start(binary, args);

    if (!process->waitForStarted())
    {
        QMessageBox::critical(nullptr, QObject::tr("GTlab"),
                              QObject::tr("Unable to launch HelpContents.\n"
                                          "Please install documentation."));

        gtError() << process->errorString();

        delete process;

        return;
    }
}

void
GtMainWin::openAboutDialog()
{
    GtAboutDialog dialog(GtAboutDialog::About);

    dialog.exec();
}

void
GtMainWin::openAboutModulesDialog()
{
    GtAboutDialog dialog(GtAboutDialog::Modules);

    dialog.exec();
}

void
GtMainWin::openChangelogDialog()
{
    GtAboutDialog dialog(GtAboutDialog::ChangeLog);

    dialog.exec();
}

void
GtMainWin::updateWindowTitle()
{
    if (gtApp->session())
    {
        QString newTitle = QStringLiteral("GTlab - ") + gtApp->sessionId();

        if (gtApp->currentProject())
        {
            newTitle = newTitle + QStringLiteral(" - ") +
                       gtApp->currentProject()->objectName() +
                       QStringLiteral(" - ") + gtApp->currentProject()->path();
        }

        setWindowTitle(newTitle);
    }
    else
    {
        setWindowTitle(QStringLiteral("GTlab"));
    }
}

void
GtMainWin::onCollectionEntryClicked()
{
    const auto* action = qobject_cast<const QAction*>(sender());
    if (!action) return;

    const QString colId = action->text();

    GtMdiItem* item =
        GtGuiLauncher::instance().open(GT_CLASSNAME(GtCollectionEditor), colId);

    GtCollectionEditor* coll = qobject_cast<GtCollectionEditor*>(item);

    if (!coll)
    {
        return;
    }

    coll->setCollection(GtCollectionRegistry::instance().collection(colId));

    QWidget* subWin = item->widget();

    if (!subWin)
    {
        return;
    }

    subWin->setWindowIcon(
        GtCollectionRegistry::instance().collectionIcon(colId));
}

void
GtMainWin::openCheckForUpdatesDialog()
{
    GtCheckForUpdatesDialog dialog;

    if (dialog.exec())
    {
        runUpdate();
    }
}

void
GtMainWin::updateAvailable()
{
    m_cornerWidget->showUpdateWidget(false);
    gtDebug() << "new update found!";
    ui->menuUpdate_available->menuAction()->setVisible(true);
}

void
GtMainWin::noUpdateAvailable(int errorCode, const QString& str)
{
    m_cornerWidget->showUpdateWidget(false);

    gtDebug().medium().nospace()
            << "Update check: " << str << " (Error code: " << errorCode << ')';
}

void
GtMainWin::runLoadingProcedure(GtAbstractLoadingHelper* helper)
{
    if (!helper)
    {
        return;
    }

    GtSimpleLoadingWidget* loadingWidget = new GtSimpleLoadingWidget(helper,
            this);
    loadingWidget->exec();

}

void
GtMainWin::runUpdate()
{
    if (gtApp->hasProjectChanges())
    {
        QString text =
            tr("GTlab has to be closed for updates.\n"
               "Found unsaved project.\nDo you want to ") +
            tr("save all your changes before closing GTlab?");

        GtSaveProjectMessageBox mb(text);

        int ret = mb.exec();

        switch (ret)
        {
            case QMessageBox::Yes:
            {
                gtDataModel->saveProject(gtApp->currentProject());
                break;
            }

            case QMessageBox::No:
            {
                break;
            }

            case QMessageBox::Cancel:
            {
                return;
            }

            default:
                break;
        }
    }
    else
    {
        QMessageBox mb;
        mb.setIcon(QMessageBox::Question);
        mb.setWindowTitle(tr("Confirm Exit"));
        mb.setWindowIcon(gt::gui::icon::delete_());
        mb.setText(tr("Exit GTlab?"));
        mb.setStandardButtons(QMessageBox::Yes | QMessageBox::Cancel);
        mb.setDefaultButton(QMessageBox::Yes);
        int ret = mb.exec();

        switch (ret)
        {
            case QMessageBox::Yes:
            {
                break;
            }

            case QMessageBox::Cancel:
            {
                return;
            }

            default:
                break;
        }
    }

    m_forceQuit = true;

    QDir path(QApplication::applicationDirPath());
    path.cdUp();

    QStringList arguments;
    arguments << QStringLiteral("--su");

    QProcess::startDetached(path.absoluteFilePath(GT_MAINTENANCETOOL),
                            arguments);

    close();
}

void
GtMainWin::initAfterStartup()
{
    if (!m_firstTimeShowEvent)
    {
        return;
    }

    // open startup page
    if (gtApp->settings()->showStartupPage())
    {
        GtGuiLauncher::instance().open(GT_CLASSNAME(GtStartupPage));
    }

    // search for updates
    if (gtApp->settings()->searchForUpdate())
    {
        checkForUpdate();
    }

    emit guiInitialized();

    // initialize dock widgets
    gt::for_each_key(m_dockWidgets, [this](GtDockWidget* e) {
        // add entries to menu
        QAction* dockAct =
            ui->menuDock_Widgets->addAction(e->windowTitle());
        dockAct->setCheckable(true);
        dockAct->setChecked(e->isVisible());

        m_dockWidgets[e] = dockAct;

        connect(e, SIGNAL(visibilityChanged(bool)),
                SLOT(onDockVisibilityChange(bool)));
        connect(dockAct, SIGNAL(triggered(bool)), SLOT(onDockActionClicked()));

        e->initAfterStartup();
    });

    m_firstTimeShowEvent = false;
}

void
GtMainWin::openProject()
{
    GtProject* project = qobject_cast<GtProject*>(gtApp->selectedObject());

    if (project && project != gtApp->currentProject())
    {
        if (!project->isOpen())
        {
            GtProjectUI::openProject(project);
        }
    }
}

void
GtMainWin::closeProject()
{
    GtProjectUI::closeProject(gtApp->currentProject());
}

void
GtMainWin::onObjectSelected(GtObject* /* obj */ )
{
}

void
GtMainWin::onDockVisibilityChange(bool /*val*/)
{
    GtDockWidget* dock = qobject_cast<GtDockWidget*>(sender());

    if (!dock)
    {
        return;
    }

    if (!m_dockWidgets.contains(dock))
    {
        return;
    }

    QAction* act = m_dockWidgets.value(dock);

    if (!act)
    {
        return;
    }

    bool isVisible = false;

    if ((dock->isVisible() || !tabifiedDockWidgets(dock).isEmpty()))
    {
        isVisible = true;
    }

    if (act->isChecked() == isVisible)
    {
        return;
    }

    act->setChecked(isVisible);
}

void
GtMainWin::onDockActionClicked()
{
    QAction* action = qobject_cast<QAction*>(sender());

    if (!action)
    {
        return;
    }

    gt::for_each_key(m_dockWidgets, [this, action](GtDockWidget* e)
    {
        if (m_dockWidgets.value(e) == action)
        {
            e->setVisible(action->isChecked());
        }
    });
}

void
GtMainWin::onWidgetStructureClicked()
{
    gtDebug() << "widget structure...";

    QWidgetList wids = QApplication::topLevelWidgets();

    foreach (QWidget* wid, wids)
    {
        widgetStructureHelper(wid, 1);
    }
}

void
GtMainWin::onEditorWindowActive(int editorIndex)
{
    assert(ui->mdiArea);

    auto currentWidget = ui->mdiArea->widget(editorIndex);

    if (!currentWidget)
    {
        // all windows closed
        m_mainWindowToolbar->setEditorActions({});
        currentMdiItemPrintable(false);
        return;
    }

    m_mainWindowToolbar->setEditorActions(
        GtGuiLauncher::instance().toolbarActions(currentWidget));

    emit currentMdiItemPrintable(
        GtGuiLauncher::instance().isPrintable(currentWidget));
}

void
GtMainWin::setTheme(bool /*dark*/)
{
    gt::gui::applyThemeToApplication();
    gt::gui::applyThemeToWidget(ui->mdiArea);

    // update all standalone widgets (i.e. windows)
    QWidgetList const& windows = QApplication::topLevelWidgets();
    std::for_each(windows.begin(), windows.end(), [](QWidget* w){
        gt::gui::applyThemeToWidget(w);
    });
}
