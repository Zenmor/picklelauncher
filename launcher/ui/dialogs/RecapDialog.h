// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - the look back at a year of Minecraft, a few slides with a link to share at the end (pickle-playtime)
 */

#pragma once

#include <QDialog>

#include "PlaySessions.h"

class QLabel;
class QPushButton;
class QVBoxLayout;
class RecapView;

class RecapDialog : public QDialog {
    Q_OBJECT

   public:
    explicit RecapDialog(QWidget* parent);

    /** The year this looks back at. */
    static int year();
    static QString title();

   private:
    void show(int slide);
    void loaded(PlaySessions::Recap recap);

    PlaySessions::Recap m_recap;
    QLabel* m_loading;
    RecapView* m_view = nullptr;
    QVBoxLayout* m_layout;
    QPushButton* m_back;
    QPushButton* m_next;
    QPushButton* m_share;
};
