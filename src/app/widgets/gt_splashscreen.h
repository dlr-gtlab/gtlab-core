/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 */

#ifndef GTSPLASHSCREEN_H
#define GTSPLASHSCREEN_H

#include <QWidget>

class QMovie;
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
     * @brief Constrcutor
     * @param showMessage Indicator to activate/deactivate the status message
     */
    GtSplashScreen(bool showMessage = false);

    /**
     * @brief Shows given message in the header of the splash screen.
     * @param msg
     */
    void showMessage(const QString& msg);

private:
    /// Animated graphics
    QMovie* m_movie{};

    /// Label to display the animated image
    SplashLabel* m_processLabel{};
};

#endif // GTSPLASHSCREEN_H
