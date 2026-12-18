/* GTlab - Gas Turbine laboratory
 *
 * SPDX-License-Identifier: MPL-2.0+
 * SPDX-FileCopyrightText: 2023 German Aerospace Center (DLR)
 */

#include <QMovie>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <QPainter>
#include <QCoreApplication>

#include "gt_splashscreen.h"

#include <cassert>

namespace
{

// Status text bar
constexpr int textBarHeight = 24;
constexpr int textHeight = 20;
constexpr int textIndent = 8;

} // namespace

class SplashLabel : public QLabel
{
public:
    QString m_txt;
    bool m_showMessage = {false};

    explicit SplashLabel(QWidget* obj) :
        QLabel(obj)
    { }

    void paintEvent(QPaintEvent* e) override
    {
        QLabel::paintEvent(e);

        if (m_showMessage && !m_txt.isEmpty())
        {
            QPainter painter(this);
            painter.setRenderHint(QPainter::TextAntialiasing, true);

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
        }
    }
};

GtSplashScreen::GtSplashScreen(bool showMessage, const QString& moviePath) :
    QWidget(nullptr,
            Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
    setWindowTitle(QStringLiteral("GTlab"));
    setWindowIcon(QIcon(":/icons/gtdIcon.png"));

    m_processLabel = new SplashLabel(this);
    m_movie = new QMovie(moviePath, QByteArray(), m_processLabel);

    auto markFirstLoopFinished = [this]() {
        if (m_firstLoopFinished) return;
        m_firstLoopFinished = true;
        emit firstLoopFinished();
    };

    connect(m_movie, &QMovie::finished, this, markFirstLoopFinished);
    connect(m_movie, &QMovie::frameChanged, this,
            [this, markFirstLoopFinished](int frame) {
                if (m_firstLoopFinished) return;

                if (m_movie->frameCount() == 1 || frame < m_lastFrame)
                {
                    markFirstLoopFinished();
                    return;
                }
                m_lastFrame = frame;
            });

    auto mainLay = new QVBoxLayout;
    mainLay->setContentsMargins({0, 0, 0, 0});
    mainLay->addWidget(m_processLabel);
    setLayout(mainLay);

    m_processLabel->setMovie(m_movie);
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

bool
GtSplashScreen::isFirstLoopFinished() const
{
    return m_firstLoopFinished;
}

void
GtSplashScreen::mousePressEvent(QMouseEvent* event)
{
    emit dismissRequested();
    QWidget::mousePressEvent(event);
}

void
GtSplashScreen::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape)
    {
        emit dismissRequested();
        return;
    }

    QWidget::keyPressEvent(event);
}
