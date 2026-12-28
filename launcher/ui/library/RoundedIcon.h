// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - instance icons with the same rounded corners everywhere (pickle-library)
 */

#pragma once

#include <QIcon>
#include <QPixmap>
#include <QRect>

class QPainter;

namespace Library {

/** The icon at most side x side, corners rounded. Small icons keep their size, as QIcon does it. Cached. */
QPixmap roundedIcon(const QIcon& icon, int side, qreal devicePixelRatio, QIcon::Mode mode = QIcon::Normal);
/** In the middle of area. */
void paintRoundedIcon(QPainter* painter, const QRect& area, const QIcon& icon, QIcon::Mode mode = QIcon::Normal);

}  // namespace Library
