// SPDX-License-Identifier: GPL-3.0-only

// pickle-perf: gives the launcher's memory back to Windows while nobody is using it. 30 seconds after the launcher stops being the
// active application (minimized, or another window or the game has the focus) its working set is emptied; the pages that are used
// again come back from the standby list when the launcher is next used. Windows only, it does nothing elsewhere.

#pragma once

#include <QObject>
#include <QTimer>

class WorkingSetTrim : public QObject {
   public:
    /** Starts watching the application state; the object lives as long as parent. */
    static void install(QObject* parent);

   private:
    explicit WorkingSetTrim(QObject* parent);

    QTimer m_idle;
};
