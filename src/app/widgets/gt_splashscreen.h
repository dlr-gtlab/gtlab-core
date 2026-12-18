/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 */

#ifndef GTSPLASHSCREEN_H
#define GTSPLASHSCREEN_H

#include <QWidget>

class QMovie;
class QKeyEvent;
class QMouseEvent;
class SplashLabel;

/**
 * @brief The GtSplashScreen class is a custom implementation of a splash screen
 *  based on the logic of QSplashScreen. It gives the possibility to display
 *  animated graphics.
 */
class GtSplashScreen : public QWidget
{
    Q_OBJECT

public:
    /**
     * @brief Constructor
     * @param showMessage Indicator to activate/deactivate the status message
     * @param moviePath Resource or file path to the animated graphic
     * @param loopMoviePath Optional looping animation played after the main
     * animation finishes its first loop
     */
    explicit GtSplashScreen(
        bool showMessage = false,
        const QString& moviePath = QStringLiteral(":/pixmaps/splash_anim.gif"),
        const QString& loopMoviePath = {});

    /**
     * @brief Shows given message in the header of the splash screen.
     * @param msg
     */
    void showMessage(const QString& msg);

    /**
     * @brief Returns whether the animation has completed at least one full
     * playback loop.
     */
    bool isFirstLoopFinished() const;

    /**
     * @brief Enables or disables the dismiss hint and focuses the splash
     * screen so keyboard shortcuts (e.g. Escape) work immediately.
     */
    void setDismissible(bool dismissible);

signals:
    /**
     * @brief Emitted once the animation has completed its first full loop.
     */
    void firstLoopFinished();

    /**
     * @brief Emitted when the user requests dismissing the splash screen
     * (e.g. by clicking on it or pressing Escape).
     */
    void dismissRequested();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    /// Animated graphics
    QMovie* m_movie{};

    /// Optional looping animation shown after m_movie finishes its first loop
    QMovie* m_loopMovie{};

    /// Label to display the animated image
    SplashLabel* m_processLabel{};

    /// Whether the animation has completed at least one full loop
    bool m_firstLoopFinished{false};

    /// Whether the splash screen is waiting to close after the first loop
    bool m_dismissible{false};

    /// Last observed frame index to detect loop wrap-around
    int m_lastFrame{-1};
};

#endif // GTSPLASHSCREEN_H
