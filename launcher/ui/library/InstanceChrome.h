// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - the top of an instance page (pickle-library)
 *
 *  The header of the instance window, which is a page of the main window or a window of its own: Back to the library,
 *  icon, name, "Fabric 1.21.4, 42h played", Launch (with its menu) or Stop, Folder and a More menu (Pop Out, Help).
 *  Under it the pages as tabs in groups (Content, Worlds, Logs, ...) and, when a group has more than one page, a
 *  small switch between them. It drives the window's PageContainer, whose own page list and title are hidden.
 */

#pragma once

#include <QList>
#include <QPointer>
#include <QWidget>

class BaseInstance;
class PageContainer;
class QButtonGroup;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QToolButton;

class InstanceChrome : public QWidget {
    Q_OBJECT

   public:
    InstanceChrome(BaseInstance* instance, PageContainer* container, QWidget* parent);

    /** A page of the main window shows Back and Pop Out; a window of its own does not. */
    void setEmbedded(bool embedded);
    /** Name, version line, Launch or Stop, the launch menu and which tabs have pages to show. */
    void refresh();
    /** Checks the tab and the switch of the page the container shows (call after selecting a page from outside). */
    void syncSelection();

   signals:
    void backRequested();
    void popOutRequested();

   private:
    struct Page {
        QString id;
        QString title;
    };
    struct Group {
        QString title;
        QList<Page> pages;
        QToolButton* tab = nullptr;
        QString lastPage;  // the page shown last in this group, shown again when the tab is clicked
    };

    QWidget* createHeader();
    QWidget* createTabs();
    bool pageVisible(const QString& id) const;
    int groupOf(const QString& id) const;
    void showGroup(int group);
    void rebuildSwitch(int group, const QString& current);

    QPointer<BaseInstance> m_instance;
    PageContainer* m_container;
    QList<Group> m_groups;
    QToolButton* m_back = nullptr;
    QLabel* m_icon = nullptr;
    QLabel* m_name = nullptr;
    QLabel* m_details = nullptr;
    QPushButton* m_launch = nullptr;
    QToolButton* m_launchMenu = nullptr;
    QPushButton* m_stop = nullptr;
    QAction* m_popOut = nullptr;
    QButtonGroup* m_tabGroup = nullptr;
    QWidget* m_switch = nullptr;
    QHBoxLayout* m_switchLayout = nullptr;
    QButtonGroup* m_switchGroup = nullptr;
    int m_switchFor = -1;  // the group whose pages the switch shows
};
