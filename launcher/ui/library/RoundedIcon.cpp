// SPDX-License-Identifier: GPL-3.0-only

#include "RoundedIcon.h"

#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>

namespace Library {

namespace {

constexpr qreal Rounding = 0.18;  // of the side, like the cards around it

}  // namespace

QPixmap roundedIcon(const QIcon& icon, int side, qreal devicePixelRatio, QIcon::Mode mode)
{
    const auto key = QStringLiteral("rounded-icon-%1-%2-%3-%4").arg(icon.cacheKey()).arg(side).arg(devicePixelRatio).arg(int(mode));
    QPixmap result;
    if (QPixmapCache::find(key, &result))
        return result;

    const auto source = icon.pixmap(QSize(side, side), devicePixelRatio, mode);
    if (source.isNull())
        return source;
    result = QPixmap(source.size());
    result.setDevicePixelRatio(source.devicePixelRatio());
    result.fill(Qt::transparent);
    const QRectF area(QPointF(0, 0), source.deviceIndependentSize());
    const qreal radius = std::min(area.width(), area.height()) * Rounding;
    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::black);
    painter.drawRoundedRect(area, radius, radius);
    // a clip path would leave jagged corners
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.drawPixmap(QPointF(0, 0), source);
    painter.end();
    QPixmapCache::insert(key, result);
    return result;
}

void paintRoundedIcon(QPainter* painter, const QRect& area, const QIcon& icon, QIcon::Mode mode)
{
    const auto pixmap = roundedIcon(icon, std::min(area.width(), area.height()), painter->device()->devicePixelRatioF(), mode);
    const auto size = pixmap.deviceIndependentSize().toSize();
    painter->drawPixmap(area.left() + (area.width() - size.width()) / 2, area.top() + (area.height() - size.height()) / 2, pixmap);
}

}  // namespace Library
