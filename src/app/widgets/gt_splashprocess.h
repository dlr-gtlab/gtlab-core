/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2026 German Aerospace Center (DLR)
 *
 *  Author: Marius Bröcker <marius.broecker@dlr.de>
 */

#ifndef GTSPLASHPROCESS_H
#define GTSPLASHPROCESS_H

#include <QObject>
#include <QLocalServer>
#include <QProcess>

class QJsonObject;
class QLocalSocket;
class GtMainWin;

/**
 * @brief Displays the animated splash screen in a separate process.
 *
 * The loading work stays in the main process while the splash process runs
 * its own app event loop, so the animation keeps running smoothly. Status
 * messages are sent to the splash process via a local socket. The splash
 * process paces the messages so each one stays visible for a minimum time.
 */
class GtSplashProcess : public QObject
{
public:
    explicit GtSplashProcess(QObject* parent = nullptr);
    ~GtSplashProcess() override;

    /**
     * @brief Starts the splash process and connects to it.
     */
    void start();

    /**
     * @brief Shows given message in the header of the splash screen.
     * @param msg Message to show
     */
    void showMessage(const QString& msg);

    /**
     * @brief The splash screen may use a small delay before showing the next
     * message. This method skips all pending messages and displays the last
     * received message.
     */
    void syncMessages();

    /**
     * @brief Should be called after the main application window is
     * constructed. Waits until the window is exposed and closes the splash
     * process.
     * @param win Main application window
     */
    void waitFor(GtMainWin* win);

    /**
     * @brief Runs the splash process in an event loop. Spawns a `QApplication`.
     * @return Exit code of the splash process
     */
    static int execProcess(int argc, char* argv[]);

    /**
     * @brief Returns whether this process is intended to be the splash screen
     * process.
     * @param argc App argument count
     * @param argv App arguments
     * @return Whether this process is the splash screen
     */
    static bool isSplashProcess(int argc, char* argv[]);

private:
    /// Local server accepting the splash process connection
    QLocalServer m_server;

    /// Splash process
    QProcess m_process;

    /// Connection to the splash process
    QLocalSocket* m_socket{};

    /// Whether the splash process was already told to close
    bool m_closed{false};

    /// Native window handle of the splash screen (reported on ready)
    quintptr m_splashWinId{0};

    static QString getServerName(int argc, char* argv[]);

    void closeDown(bool waitForAnimation = false);
    void sendObject(const QJsonObject& object);
};

#endif // GTSPLASHPROCESS_H
