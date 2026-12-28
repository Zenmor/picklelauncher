// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - turns the main toolbar into the nav bar (pickle-library)
 *
 *  The toolbar keeps its upstream object name, menus, lock state and saved position. It may sit on the top (icons
 *  with labels, the default) or on the left (icons only), placed by the Move button. On Windows it is also the title
 *  bar (WindowFrame): its empty parts drag the window and the window buttons sit at its end; on the left, the
 *  buttons move to a strip over the library.
 */

#pragma once

class QAction;
class QMainWindow;
class QMenu;
class QToolBar;
class QWidget;

/** The page buttons: checkable and exclusive, the checked one is drawn in the accent color. */
struct LibraryNavPages {
    QAction* library = nullptr;
    QAction* browse = nullptr;
    QAction* skinEditor = nullptr;   // the action named "actionSkinEditor" when the bar has one: a page like Library and Browse
    QMenu* moreMenu = nullptr;       // the More menu, for the caller to add entries to
    QAction* settings = nullptr;     // "actionSettings": a page too, among the tools on the right
};

/** Adds the logo, Library and Browse in front of the existing actions, Move before Settings and a More menu for the
 *  other tools. windowButtons (may be null) goes at the end of the bar while it is on top; titleStrip (may be null) is
 *  shown instead while the bar is on the left or hidden. Returns the page actions for the caller to connect. */
LibraryNavPages setupLibraryNavBar(QMainWindow* window, QToolBar* bar, QWidget* windowButtons = nullptr, QWidget* titleStrip = nullptr);
