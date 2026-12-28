// SPDX-License-Identifier: GPL-3.0-only

#include "LoadingSkeleton.h"

#include <QAbstractItemView>
#include <QEvent>
#include <QPainter>
#include <QtMath>

#include <iterator>

namespace {

constexpr int RowHeight = 58;  // the stores' rows (ProjectItemDelegate)
constexpr int Icon = 44;
constexpr int PollMs = 100;
constexpr int FrameMs = 40;
constexpr int PulseMs = 1400;

QColor blend(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

}  // namespace

LoadingSkeleton* LoadingSkeleton::attach(QAbstractItemView* view, std::function<bool()> busy)
{
    return new LoadingSkeleton(view, std::move(busy));
}

LoadingSkeleton::LoadingSkeleton(QAbstractItemView* view, std::function<bool()> busy)
    : QWidget(view->viewport()), m_view(view), m_busy(std::move(busy))
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    hide();
    m_poll.setInterval(PollMs);
    m_frame.setInterval(FrameMs);
    connect(&m_poll, &QTimer::timeout, this, &LoadingSkeleton::check);
    connect(&m_frame, &QTimer::timeout, this, qOverload<>(&QWidget::update));
    view->installEventFilter(this);
    view->viewport()->installEventFilter(this);
    if (view->isVisible())
        m_poll.start();
}

bool LoadingSkeleton::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_view && event->type() == QEvent::Show) {
        m_poll.start();
    } else if (watched == m_view && event->type() == QEvent::Hide) {
        m_poll.stop();
        m_frame.stop();
        hide();
    } else if (watched == m_view->viewport() && event->type() == QEvent::Resize) {
        setGeometry(m_view->viewport()->rect());
    }
    return QWidget::eventFilter(watched, event);
}

void LoadingSkeleton::check()
{
    const auto* model = m_view->model();
    const bool loading = model && model->rowCount() == 0 && m_busy && m_busy();
    if (loading && !isVisible()) {
        setGeometry(m_view->viewport()->rect());
        raise();
        show();
        m_clock.start();
        m_frame.start();
    } else if (!loading && isVisible()) {
        m_frame.stop();
        hide();
    }
}

void LoadingSkeleton::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);

    const QColor base = m_view->palette().color(QPalette::Base);
    const QColor text = m_view->palette().color(QPalette::Text);
    // a slow, quiet pulse between two greys
    const qreal phase = m_clock.isValid() ? (m_clock.elapsed() % PulseMs) / qreal(PulseMs) : 0;
    const qreal amount = 0.06 + 0.04 * (0.5 - 0.5 * qCos(2 * M_PI * phase));
    painter.setBrush(blend(base, text, amount));

    // rows of different lengths, so the list does not look like a pattern
    static constexpr qreal nameWidths[] = { 0.34, 0.46, 0.28, 0.40, 0.31, 0.44, 0.37 };
    static constexpr qreal lineWidths[] = { 0.82, 0.70, 0.88, 0.64, 0.76, 0.86, 0.68 };
    const int textLeft = 8 + Icon + 12;
    const int textWidth = qMax(0, width() - textLeft - 16);
    for (int row = 0, y = 0; y < height(); ++row, y += RowHeight) {
        const int i = row % int(std::size(nameWidths));
        painter.drawRoundedRect(QRectF(8, y + (RowHeight - Icon) / 2, Icon, Icon), 8, 8);
        painter.drawRoundedRect(QRectF(textLeft, y + 11, textWidth * nameWidths[i], 12), 4, 4);
        painter.drawRoundedRect(QRectF(textLeft, y + 30, textWidth * lineWidths[i], 8), 4, 4);
        painter.drawRoundedRect(QRectF(textLeft, y + 42, textWidth * lineWidths[i] * 0.6, 8), 4, 4);
    }
}
