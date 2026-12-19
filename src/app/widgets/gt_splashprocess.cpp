/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 *
 *  Author: Marius Bröcker <marius.broecker@dlr.de>
 */

#include "gt_splashprocess.h"
#include "gt_splashscreen.h"
#include "gt_mainwin.h"

#include "gt_logging.h"

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QQueue>
#include <QRandomGenerator>
#include <QStringView>
#include <QThread>
#include <QTimer>
#include <QWidget>
#include <QWindow>

#ifdef Q_OS_WIN
  #include <qt_windows.h>
#endif

namespace
{

QStringView serverBaseName{u"gtlab-splash-server"};

constexpr const char* splashOption = "--splash";

constexpr int connectTimeoutMs = 3000;
constexpr int startupTimeoutMs = 1500;
constexpr int readyTimeoutMs = 2000;
constexpr int mainWinTimeoutMs = 5000;
constexpr int writeTimeoutMs = 1000;
constexpr int finishTimeoutMs = 15000;
constexpr int abortTimeoutMs = 500;
// Minimum time a status message stays visible
constexpr int minMessageMs = 300;

bool
waitForWindowExposed(QWindow* window, int timeout)
{
    QElapsedTimer timer;
    timer.start();
    while (!window->isExposed())
    {
        const int remaining = timeout - int(timer.elapsed());
        if (remaining <= 0) break;

        QCoreApplication::processEvents(QEventLoop::AllEvents, remaining);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QThread::msleep(10);
    }
    return window->isExposed();
}

} // namespace

GtSplashProcess::GtSplashProcess(QObject* parent) :
    QObject(parent)
{
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
}

GtSplashProcess::~GtSplashProcess()
{
    closeDown();
}

int
GtSplashProcess::execProcess(int argc, char* argv[])
{
    if (qApp) return 2;

    QString serverName = getServerName(argc, argv);
    if (serverName.isEmpty()) return -1;

    // purge arguments
    QByteArray program = QByteArray(argv[0]);
    char* childArgv[] = {program.data(), nullptr};
    int childArgc = 1;

    QApplication app(childArgc, childArgv);

    GtSplashScreen splash(true, QStringLiteral(":/pixmaps/splash_anim.gif"),
                          QStringLiteral(":/pixmaps/splash_anim_loop.gif"));
    splash.show();

    bool closeRequested = false;
    QObject::connect(&splash, &GtSplashScreen::firstLoopFinished, &app, [&]() {
        if (closeRequested)
        {
            app.quit();
        }
    });
    QObject::connect(&splash, &GtSplashScreen::dismissRequested, &app, [&]() {
        if (closeRequested)
        {
            app.quit();
        }
    });

    QLocalSocket socket;
    QObject::connect(&socket, &QLocalSocket::disconnected, &app,
                     [&app]() { app.quit(); });

    // Show messages one after another and keep each one visible for some
    // time regardless of when messages come in
    QQueue<QString> pending;
    auto* messageTimer = new QTimer(&app);
    messageTimer->setSingleShot(true);

    auto showNext = [&]() {
        if (pending.empty()) return;

        splash.showMessage(pending.dequeue());
        messageTimer->start(minMessageMs);
    };

    QObject::connect(messageTimer, &QTimer::timeout, &app, showNext);

    QByteArray buffer;
    QObject::connect(&socket, &QLocalSocket::readyRead, &app, [&]() {
        buffer.append(socket.readAll());
        while (true)
        {
            const int end = buffer.indexOf('\n');
            if (end < 0) return;

            const QByteArray line = buffer.left(end);
            buffer.remove(0, end + 1);

            const QJsonObject object = QJsonDocument::fromJson(line).object();
            const QString type =
                object.value(QStringLiteral("type")).toString();

            // stop server
            if (type == QStringLiteral("close"))
            {
                if (splash.isFirstLoopFinished())
                {
                    app.quit();
                }
                else
                {
                    closeRequested = true;
                    splash.setDismissible(true);
                }
                return;
            }
            // parse message
            if (type == QStringLiteral("message"))
            {
                pending.enqueue(
                    object.value(QStringLiteral("text")).toString());
                if (!messageTimer->isActive()) showNext();
                continue;
            }
            // show last message
            if (type == QStringLiteral("sync"))
            {
                if (pending.empty()) continue;
                QString current = pending.last();
                pending.clear();
                pending.enqueue(current);
                showNext();
                continue;
            }
        }
    });

    pending.enqueue(tr("Initializing..."));
    showNext();

    socket.connectToServer(serverName);
    if (!socket.waitForConnected(connectTimeoutMs))
    {
        return 1;
    }

    // Only report ready once the splash screen is actually visible
    if (auto* window = splash.windowHandle())
    {
        waitForWindowExposed(window, readyTimeoutMs);
    }

    socket.write(
        QJsonDocument(
            QJsonObject{
                {QStringLiteral("type"), QStringLiteral("ready")},
                {QStringLiteral("winId"),
                 QString::number(static_cast<quintptr>(splash.winId()))}})
            .toJson(QJsonDocument::Compact) +
        '\n');
    socket.flush();

    return app.exec();
}

QString
GtSplashProcess::getServerName(int argc, char* argv[])
{
    for (int i = 1; i + 1 < argc; ++i)
    {
        if (qstrcmp(argv[i], splashOption) != 0) continue;

        QString name = QString::fromLocal8Bit(argv[i + 1]);
        return name.startsWith(serverBaseName) ? name : QString{};
    }
    return {};
}

bool
GtSplashProcess::isSplashProcess(int argc, char* argv[])
{
    return !getServerName(argc, argv).isEmpty();
}

void
GtSplashProcess::start()
{
    const QString serverName = QStringLiteral("%1-%2-%3")
                                   .arg(serverBaseName.toString())
                                   .arg(QCoreApplication::applicationPid())
                                   .arg(QRandomGenerator::global()->generate());

    if (!m_server.listen(serverName))
    {
        gtWarning() << QObject::tr("Could not start the splash screen process: "
                                   "local server not running");
        return;
    }

    m_process.setProcessChannelMode(QProcess::ForwardedErrorChannel);

    const QStringList args{QString::fromLatin1(splashOption), serverName};
    m_process.start(QCoreApplication::applicationFilePath(), args);

    if (!m_process.waitForStarted(startupTimeoutMs) ||
        !m_server.waitForNewConnection(connectTimeoutMs))
    {
        gtWarning() << QObject::tr("Could not start the splash screen process");
        closeDown();
        return;
    }

    m_socket = m_server.nextPendingConnection();
    if (!m_socket)
    {
        gtWarning() << QObject::tr("Splash screen process did not connect");
        return;
    }

    // Wait until the splash process reports that it is visible
    QByteArray buffer;
    QElapsedTimer timer;
    timer.start();
    while (!buffer.contains('\n'))
    {
        const int remaining = readyTimeoutMs - int(timer.elapsed());
        if (remaining <= 0) break;

        if (m_socket->state() != QLocalSocket::ConnectedState) break;

        if (m_socket->bytesAvailable() == 0 &&
            !m_socket->waitForReadyRead(remaining))
        {
            continue;
        }

        buffer.append(m_socket->readAll());
    }

    const int readyEnd = buffer.indexOf('\n');
    if (readyEnd < 0)
    {
        gtWarning() << QObject::tr(
            "Splash screen process did not report ready");
        closeDown();
    }
    else
    {
        const QJsonObject readyObject =
            QJsonDocument::fromJson(buffer.left(readyEnd)).object();
        bool ok = false;
        const quintptr winId =
            static_cast<quintptr>(readyObject.value(QStringLiteral("winId"))
                                      .toString()
                                      .toULongLong(&ok));
        m_splashWinId = ok ? winId : 0;
    }
}

void
GtSplashProcess::showMessage(const QString& msg)
{
    sendObject(QJsonObject{{QStringLiteral("type"), QStringLiteral("message")},
                           {QStringLiteral("text"), msg}});
}

void
GtSplashProcess::syncMessages()
{
    sendObject(QJsonObject{{QStringLiteral("type"), QStringLiteral("sync")}});
}

void
GtSplashProcess::waitFor(GtMainWin* win)
{
    if (!win)
    {
        closeDown(false);
        return;
    }

    const bool showBehindSplash =
        !win->isVisible() && m_process.state() != QProcess::NotRunning;

    if (showBehindSplash)
    {
        win->setAttribute(Qt::WA_ShowWithoutActivating);
#ifdef Q_OS_WIN
        if (m_splashWinId != 0)
        {
            win->setWindowOpacity(0.0);
            win->show();
            SetWindowPos(reinterpret_cast<HWND>(win->winId()),
                         reinterpret_cast<HWND>(m_splashWinId), 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            win->setWindowOpacity(1.0);
        }
        else
        {
            win->show();
        }
#else
        win->show();
#endif
    }
    else if (!win->isVisible())
    {
        win->show();
    }

    if (win->windowHandle())
    {
        waitForWindowExposed(win->windowHandle(), mainWinTimeoutMs);
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    }

    closeDown(true);

    if (showBehindSplash)
    {
        win->setAttribute(Qt::WA_ShowWithoutActivating, false);
        win->raise();
        win->activateWindow();
    }
}

void
GtSplashProcess::closeDown(bool waitForAnimation)
{
    if (m_closed) return;
    m_closed = true;

    const bool hasConnection =
        m_socket && m_socket->state() == QLocalSocket::ConnectedState;

    if (!waitForAnimation || !hasConnection)
    {
        if (m_process.state() != QProcess::NotRunning)
        {
            m_process.kill();
            m_process.waitForFinished(abortTimeoutMs);
        }
        return;
    }

#ifdef Q_OS_WIN
    if (m_process.processId() > 0)
    {
        AllowSetForegroundWindow(static_cast<DWORD>(m_process.processId()));
    }
#endif

    sendObject(QJsonObject{{QStringLiteral("type"), QStringLiteral("close")}});

    QElapsedTimer timer;
    timer.start();
    while (m_process.state() != QProcess::NotRunning &&
           timer.elapsed() < finishTimeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 20);
        if (m_process.waitForFinished(20))
        {
            break;
        }
    }

    if (m_process.state() != QProcess::NotRunning)
    {
        m_process.kill();
        m_process.waitForFinished(abortTimeoutMs);
    }
}

void
GtSplashProcess::sendObject(const QJsonObject& object)
{
    if (!m_socket || m_socket->state() != QLocalSocket::ConnectedState)
    {
        return;
    }

    m_socket->write(QJsonDocument(object).toJson(QJsonDocument::Compact) +
                    '\n');
    m_socket->waitForBytesWritten(writeTimeoutMs);
}
