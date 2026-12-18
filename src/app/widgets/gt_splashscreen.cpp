/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 */

#include <QMovie>
#include <QIcon>
#include <QLabel>
#include <QVBoxLayout>
#include <QPainter>
#include <QPixmap>
#include <QCoreApplication>

#include "gt_splashscreen.h"

#include <cassert>

namespace
{

// Status text bar
constexpr int textBarHeight = 24;
constexpr int textHeight = 20;
constexpr int textIndent = 8;

// Overlaid logo position
constexpr int logoX = 10;
constexpr int logoY = 216;

// Animation speed in percent
constexpr int movieSpeed = 400;

} // namespace

class SplashLabel : public QLabel
{
public:
    QString m_txt;
    bool m_showMessage = {false};
    QPixmap m_logo;

    explicit SplashLabel(QWidget* obj) :
        QLabel(obj),
        m_logo(":/pixmaps/gt-logo.png")
    { }

    void paintEvent(QPaintEvent* e) override
    {
        QLabel::paintEvent(e);

        QPainter painter(this);
        painter.setRenderHint(QPainter::TextAntialiasing, true);

        if (m_showMessage && !m_txt.isEmpty())
        {
            painter.save();

            QLinearGradient gradient(0, 0, width(), 0);
            gradient.setColorAt(0.0, QColor(255, 255, 255, 180));
            gradient.setColorAt(1.0, Qt::transparent);

            painter.fillRect(QRect(0, 0, width(), textBarHeight), gradient);
            painter.setPen(Qt::black);
            QFont f = this->font();
            f.setBold(true);
            f.setPixelSize(12);
            painter.setFont(f);
            painter.drawText(
                QRect(textIndent, 1, width() - (2 * textIndent), textHeight),
                Qt::AlignVCenter | Qt::AlignLeft, m_txt);

            painter.restore();
        }

        painter.drawPixmap(QPoint(logoX, logoY), m_logo);
    }
};

GtSplashScreen::GtSplashScreen(bool showMessage) :
    QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint)
{
    setWindowTitle(QStringLiteral("GTlab"));
    setWindowIcon(QIcon(":/icons/gtdIcon.png"));

    m_processLabel = new SplashLabel(this);
    m_movie = new QMovie(":pixmaps/splash_anim.gif", QByteArray(), m_processLabel);

    auto mainLay = new QVBoxLayout;
    mainLay->setContentsMargins({0, 0, 0, 0});
    mainLay->addWidget(m_processLabel);
    setLayout(mainLay);

    m_processLabel->setMovie(m_movie);
    m_movie->setSpeed(movieSpeed);
    m_movie->start();

    assert(!m_movie->currentPixmap().isNull());
    m_processLabel->resize(m_movie->currentPixmap().size());
    m_processLabel->m_showMessage = showMessage;
}

void
GtSplashScreen::showMessage(const QString& msg)
{
    m_processLabel->m_txt = msg;
    m_processLabel->update();
    QCoreApplication::processEvents();
}
