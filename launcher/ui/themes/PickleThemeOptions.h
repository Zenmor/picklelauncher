// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - Accent Color and Background rows for Settings > Appearance (pickle)
 *
 *  Shown while the Pickle theme is selected. A change is saved and applied at once, like the other theme rows.
 */

#pragma once

class QGridLayout;
class QString;
class QWidget;

namespace PickleThemeOptions {

/** Sets the accent color and the background (ids as stored in the settings) together, with one theme apply. */
void applyLook(const QString& accent, const QString& tone);

/** Adds the rows at the end of \a grid (label in column 0, field in \a fieldColumn, spanning to the last column). \a swatchSize is the
 *  size of the color dots in pixels. */
void addRows(QWidget* parent, QGridLayout* grid, int fieldColumn, int swatchSize = 18);

/** Adds Show Jump In and the number of Jump In cards the same way (a change is saved and applied at once). */
void addLibraryRows(QWidget* parent, QGridLayout* grid, int fieldColumn);

}  // namespace PickleThemeOptions
