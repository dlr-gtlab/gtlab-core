/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 *
 *  Created on: 06.08.2015
 *  Author: Stanislaus Reitenbach (AT-TW)
 *  Tel.: +49 2203 601 2907
 */

#include <QApplication>
#include <QCommandLineParser>
#include <QMessageBox>
#include <QSettings>
#include <QProcess>
#include <QDir>
#include <QTimer>
#include <QtGlobal>
#include <QDebug>
#include <QQuickStyle>

#if defined(Q_OS_WIN) && QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
  #include <QQuickWindow>
  #include <QSGRendererInterface>
#endif

#include "gt_mainwin.h"
#include "gt_projectopenservice.h"
#include "gt_application.h"
#include "gt_versionnumber.h"
#include "gt_logging.h"
#include "gt_environmentdialog.h"
#include "gt_environment.h"
#include "gt_moduleloader.h"
#include "gt_datamodel.h"
#include "gt_refusedpluginsdialog.h"
#include "gt_mdilauncher.h"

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
#include "gt_splashscreen.h"

#ifdef GT_MODELTEST
#include <QAbstractItemModelTester>
#endif

void
registerWidgets()
{
    const QString coreId = GtAbstractObjectFactory::coreModuleId();

    gtMdiLauncher->registerClass(GT_METADATA(GtMementoViewer), coreId);
    gtMdiLauncher->registerClass(GT_METADATA(GtTemplateViewer), coreId);
    gtMdiLauncher->registerClass(GT_METADATA(GtLabelUsageViewer), coreId);
    gtMdiLauncher->registerClass(GT_METADATA(GtSessionViewer), coreId);
    gtMdiLauncher->registerClass(GT_METADATA(GtStateViewer), coreId);
    gtMdiLauncher->registerClass(GT_METADATA(GtCollectionEditor), coreId);
    gtMdiLauncher->registerClass(GT_METADATA(GtExamplesMdiWidget), coreId);
    gtMdiLauncher->registerClass(GT_METADATA(GtStartupPage), coreId);

    gtMdiLauncher->registerDockWidget(GT_METADATA(GtOutputDock));
    gtMdiLauncher->registerDockWidget(GT_METADATA(GtExplorerDock));
    gtMdiLauncher->registerDockWidget(GT_METADATA(GtProcessDock));
    gtMdiLauncher->registerDockWidget(GT_METADATA(GtPropertiesDock));
    gtMdiLauncher->registerDockWidget(GT_METADATA(GtLabelsDock));
    gtMdiLauncher->registerDockWidget(GT_METADATA(GtPostDock));
}


namespace
{

struct RestartRequest
{
    bool requested{false};
    QString executable;
    QStringList arguments;
};

int
runApplication(int argc, char* argv[], RestartRequest& restartRequest)
{
    constexpr int delay = 100;

    // Fix issues of too large UI elements for windows scaling factor 150%
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

    // In Qt6, these values are already set by default, here, for qt5, we need
    // to set them manually
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#else
  #if defined(Q_OS_WIN)
    // The QML toolbar and the CAD viewer must use the same graphics API
    // when a QQuickWidget and a QOpenGLWidget share the main window.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
  #endif
    QQuickStyle::setStyle("Basic");
#endif

    QApplication a(argc, argv);

    a.setApplicationVersion(GtCoreApplication::version().toString());

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QObject::tr("GTlab project and application startup options"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption(QCommandLineOption(
        QStringLiteral("dev"), QObject::tr("Activate developer mode")));
    parser.addOption(QCommandLineOption(QStringLiteral("trace"),
                                        QObject::tr("Enable trace logging")));
    parser.addOption(QCommandLineOption(QStringLiteral("debug"),
                                        QObject::tr("Enable debug logging")));
    parser.addOption(QCommandLineOption(
        QStringLiteral("medium"), QObject::tr("Enable medium verbosity")));
    parser.addOption(QCommandLineOption(QStringLiteral("verbose"),
                                        QObject::tr("Enable verbose output")));
    parser.addOption(QCommandLineOption(QStringLiteral("silent"),
                                        QObject::tr("Disable logging output")));
    parser.addPositionalArgument(QStringLiteral("project"),
                                 QObject::tr("Project file to open."),
                                 QStringLiteral("[project.gtlab]"));

    parser.process(a);

    const QStringList projectArguments = parser.positionalArguments();
    if (projectArguments.size() > 1)
    {
        qCritical().noquote()
            << QObject::tr("Only one project file can be specified.");
        return 1;
    }

    gt::LoggingOptions loggingOptions;
    if (parser.isSet(QStringLiteral("medium")))
    {
        loggingOptions.verbosity = gt::LoggingVerbosityOverride::Medium;
    }
    else if (parser.isSet(QStringLiteral("verbose")))
    {
        loggingOptions.verbosity = gt::LoggingVerbosityOverride::Verbose;
    }
    else if (parser.isSet(QStringLiteral("silent")))
    {
        loggingOptions.verbosity = gt::LoggingVerbosityOverride::Silent;
    }

    if (parser.isSet(QStringLiteral("trace")))
    {
        loggingOptions.level = gt::LoggingLevelOverride::Trace;
    }
    else if (parser.isSet(QStringLiteral("debug")))
    {
        loggingOptions.level = gt::LoggingLevelOverride::Debug;
    }
    loggingOptions.developmentMode = parser.isSet(QStringLiteral("dev"));

    QString projectFilePath;
    if (!projectArguments.isEmpty())
    {
        projectFilePath =
            QDir::cleanPath(QDir(QDir::currentPath())
                                .absoluteFilePath(projectArguments.first()));
    }

    GtProjectOpenService projectOpenService;
    if (!projectFilePath.isEmpty() &&
        projectOpenService.forwardProjectOpen(projectFilePath))
    {
        return 0;
    }

    projectOpenService.startServer();
    if (!projectFilePath.isEmpty())
    {
        projectOpenService.enqueueProjectOpen(projectFilePath);
    }

    GtSplashScreen splash(true, true);
    splash.show();

    GtApplication app(qApp);

    const auto prepareRestart = [&]() {
        restartRequest.requested = app.restartRequested();
        if (!restartRequest.requested)
        {
            return;
        }

        restartRequest.executable = QApplication::applicationFilePath();
        restartRequest.arguments = QApplication::arguments();
        if (!restartRequest.arguments.isEmpty())
        {
            restartRequest.arguments.removeFirst();
        }
    };

    splash.process(QObject::tr("initializing..."),
                   [&app, &loggingOptions]() { app.init(loggingOptions); });

    if (app.restartRequested())
    {
        prepareRestart();
        return 0;
    }
    // TODO: we need shared and environment variables
    // load module environments vars and fill in GTlab environment
    QMap<QString, QString> modEnv = GtModuleLoader::moduleEnvironmentVars();
    QStringList modInitEnvSetup;

    splash.process([&modEnv, &modInitEnvSetup]() {
        for (auto iter = modEnv.constBegin(); iter != modEnv.constEnd(); ++iter)
        {
            const auto& e = iter.key();
            if (!gtEnvironment->environmentVariableExists(e))
            {
                gtEnvironment->addEnvironmentVariable(e);
                QDir envDir(modEnv.value(e));
                gtEnvironment->setValue(e, envDir.absolutePath());
                modInitEnvSetup << e;
            }
        }
    });

    // user dialog to specify unset environment settings
    if (!modInitEnvSetup.isEmpty())
    {
        GtEnvironmentDialog envDialog(modInitEnvSetup,
                                      "Module Environment Settings",
                                      "Some modules require an initial "
                                      "configuration. Please configure the "
                                      "GTlab environment variables.");
        envDialog.exec();
    }

    // save to system environment (temporary)
    splash.process([&app]() { app.saveSystemEnvironment(); });

#ifdef GT_LICENCE
    if (!app.checkLicence())
    {
        QMessageBox::critical(nullptr, "Licence verification",
                              "Could not verify license!", QMessageBox::Ok,
                              QMessageBox::Ok);

        return -1;
    }
    gtDebug() << tr("License verified!");
#endif

    // application initialization
    //    gtGuiApp;

    //    if (parser.isSet("lang"))
    //    {
    //        gtGuiApp->setLanguage(parser.value("lang"));
    //    }
    //    else
    //    {
    //        gtGuiApp->initLanguage();
    //    }
    // language initialization
    splash.process([&app]() { app.initLanguage(); });

    splash.process([&app]() {
        // short cuts initialization
        app.initShortCuts();
    });


    // datamodel initialization
    splash.process(
        QObject::tr("loading datamodel..."),
        [&app]() {
            app.initDatamodel();
            // mdi launcher initialization
            app.initMdiLauncher();
        },
        delay);

    splash.process(
        QObject::tr("registering widgets..."), []() { registerWidgets(); },
        delay);


    // show refused plugins (application last run crash)
    if (!gtApp->crashedModules().isEmpty())
    {
        GtRefusedPluginsDialog refDia;
        refDia.exec();
        refDia.sync();
    }

    // load GTlab modules

    splash.process(
        QObject::tr("loading modules..."), [&app]() { app.loadModules(); },
        delay);


    // calculator initialization
    splash.process(
        QObject::tr("loading calculators..."),
        [&app]() { app.initCalculators(); }, delay);


    // session initialization
    splash.process(
        QObject::tr("loading session..."), [&app]() { app.initSession(); },
        delay);


    // perspective initialization
    splash.process(
        QObject::tr("loading perspectives..."),
        [&app]() { app.initPerspective(); }, delay);

    //    gtApp->setLanguage("de");

    //    qDebug() << "system language: " << QLocale::system();

    //    gtApp->setToSystemLanguage();

#ifdef GT_MODELTEST
    qDebug() << "Model test enabled!";
    new QAbstractItemModelTester(
        gtDataModel, QAbstractItemModelTester::FailureReportingMode::Fatal,
        qApp);
#endif

    GtMainWin w;

    projectOpenService.setProjectOpenHandler(
        [&w](const QString& path) { w.openProjectFromPath(path); });
    QObject::connect(&w, &GtMainWin::guiInitialized, &projectOpenService,
                     [&projectOpenService]() {
                         QTimer::singleShot(0, &projectOpenService,
                                            [&projectOpenService]() {
                                                projectOpenService.setReady();
                                            });
                     });

    splash.processEvents();

    QObject::connect(&w, SIGNAL(guiInitialized()), &app,
                     SLOT(onGuiInitializationFinished()));

    w.show();

    splash.finish(&w);

    const int exitCode = a.exec();
    prepareRestart();
    return exitCode;
}

} // namespace

int
main(int argc, char* argv[])
{
    RestartRequest restartRequest;

    const int exitCode = runApplication(argc, argv, restartRequest);

    if (restartRequest.requested &&
        !QProcess::startDetached(restartRequest.executable,
                                 restartRequest.arguments))
    {
        qCritical() << "Could not restart GTlab.";
        return 1;
    }

    return exitCode;
}
