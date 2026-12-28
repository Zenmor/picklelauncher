// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - the Pickle theme's colors, made customizable (pickle)
 *
 *  pickle.qss, the palette and the SVG icons are written in the mockup's colors. map() turns each of those colors
 *  into the user's choice: the accent family (#5bd67a and the shades made from it) follows the accent color, the
 *  blue-grey neutrals follow the background tone, everything else (reds, the update yellow) stays.
 */

#pragma once

#include <QColor>
#include <QIcon>
#include <QList>
#include <QString>

namespace PickleColors {

inline const QColor DefaultAccent{ 0x5b, 0xd6, 0x7a };

struct Choice {
    QString id;    // stored in the settings
    QString name;  // shown to the user
    QColor color;  // the accent, or a swatch for the tone
};

QList<Choice> accents();
QList<Choice> tones();

/** Reads PickleAccent and PickleTone from the settings; call before the theme is applied. */
void load();

QColor accent();
/** A mockup color in the user's colors. */
QColor map(const QColor& mockup);
/** Every #rrggbb in \a text through map(). */
QString recolor(const QString& text);
/** pickle.qss in the user's colors, its url() images too. */
QString styleSheet();

/** An icon from our resources (an SVG in the mockup's colors), drawn in the user's colors. Follows later changes. */
QIcon icon(const QString& resourcePath);
/** \a base drawn in one color per state: \a normal, the text color on hover, the accent when checked (the nav bar). */
QIcon tinted(const QIcon& base);

}  // namespace PickleColors
