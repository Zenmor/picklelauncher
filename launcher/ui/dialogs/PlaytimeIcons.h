// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - the icon of a playtime row, on screen and behind a link (pickle-playtime)
 */

#pragma once

#include <QIcon>
#include <QString>

namespace PlaytimeIcons {

/** The icon of the instance or modpack with this row key; the default one if it was deleted since. */
QIcon icon(const QString& rowKey);

/** The name of that icon if it is one of the launcher's own, which the website has too. Empty for the default and for pictures. */
QString builtInName(const QString& rowKey);

}  // namespace PlaytimeIcons
