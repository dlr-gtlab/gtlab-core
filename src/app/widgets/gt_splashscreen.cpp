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
    QString m_dismissHint;
    bool m_showMessage = {false};

    explicit SplashLabel(QWidget* obj) :
        QLabel(obj)
    { }

    void paintEvent(QPaintEvent* e) override
    {
        QLabel::paintEvent(e);

        const bool drawMessage = m_showMessage && !m_txt.isEmpty();
        const bool drawHint = !m_dismissHint.isEmpty();
        if (!drawMessage && !drawHint)
        {
            return;
        }

        QPainter painter(this);
        painter.setRenderHint(QPainter::TextAntialiasing, true);

        const QRect textRect(textIndent, 1, width() - (2 * textIndent),
                             textHeight);

        if (drawMessage)
        {
            QLinearGradient gradient(0, 0, width(), 0);
            gradient.setColorAt(0.0, QColor(255, 255, 255, 180));
            gradient.setColorAt(1.0, Qt::transparent);

            painter.fillRect(QRect(0, 0, width(), textBarHeight), gradient);
            painter.setPen(Qt::black);
            QFont f = this->font();
            f.setBold(true);
            f.setPixelSize(12);
            painter.setFont(f);
            painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, m_txt);
        }

        if (drawHint)
        {
            painter.setPen(QColor(255, 255, 255, 210));
            QFont f = this->font();
            f.setBold(false);
            f.setPixelSize(10);
            painter.setFont(f);
            painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignRight,
                             m_dismissHint);
        }
    }
};

GtSplashScreen::GtSplashScreen(bool showMessage,
                               const QString& moviePath,
                               const QString& loopMoviePath) :
    QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint)
{
    setWindowTitle(QStringLiteral("GTlab"));
    setWindowIcon(QIcon(":/icons/gtdIcon.png"));
    setFocusPolicy(Qt::StrongFocus);

    m_processLabel = new SplashLabel(this);
    m_movie = new QMovie(moviePath, QByteArray(), m_processLabel);

    if (!loopMoviePath.isEmpty())
    {
        m_loopMovie = new QMovie(loopMoviePath, QByteArray(), m_processLabel);
        m_loopMovie->jumpToFrame(0);
    }

    auto markFirstLoopFinished = [this]() {
        if (m_firstLoopFinished) return;
        m_firstLoopFinished = true;

        if (!m_dismissible && m_loopMovie && m_loopMovie->isValid())
        {
            m_movie->stop();
            m_processLabel->setMovie(m_loopMovie);
            m_loopMovie->start();
        }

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
GtSplashScreen::setDismissible(bool dismissible)
{
    m_dismissible = dismissible;
    m_processLabel->m_dismissHint =
        dismissible ? tr("Click or press Esc to close") : QString{};
    m_processLabel->update();

    if (dismissible)
    {
        raise();
        activateWindow();
        setFocus();
    }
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
