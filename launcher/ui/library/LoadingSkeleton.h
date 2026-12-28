// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - placeholder rows over a store list while its first page loads (pickle-library)
 */

#pragma once

#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

#include <functional>

class QAbstractItemView;

/** Grey rows shaped like the store's entries (icon, name, two lines of text), shown over an empty list while @p busy
 *  says a search runs. They fade in and out gently and go away as soon as the first entry arrives or the search ends. */
class LoadingSkeleton : public QWidget {
    Q_OBJECT
   public:
    /** Covers the view's viewport; the skeleton is owned by it. */
    static LoadingSkeleton* attach(QAbstractItemView* view, std::function<bool()> busy);

   protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

   private:
    LoadingSkeleton(QAbstractItemView* view, std::function<bool()> busy);
    void check();

    QAbstractItemView* m_view;
    std::function<bool()> m_busy;
    QTimer m_poll;   // while the list is visible: is a search running on an empty list?
    QTimer m_frame;  // while the skeleton is shown: the next frame of the fade
    QElapsedTimer m_clock;
};
