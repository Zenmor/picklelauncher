// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - the pages next to the library in the nav bar (pickle-library)
 *
 *  Browse: the store pages of the New Instance dialog (Modrinth, CurseForge, FTB, ATLauncher, Technic) inside the
 *  main window, built the first time it is shown, in the library's header style. Settings: the pages of the Settings dialog; what was
 *  changed is applied when the user leaves the page (or closes the window), like OK in the dialog. Launcher Logs: the log viewer
 *  of the View Launcher Logs window.
 */

#pragma once

#include <QPointer>
#include <QWidget>

#include <functional>

class InstanceTask;
class NewInstanceDialog;
class OtherLogsPage;
class PageContainer;
class QLabel;
class QPushButton;
class QVBoxLayout;
class SkinManageDialog;

class BrowsePage : public QWidget {
    Q_OBJECT

   public:
    /** \a install gets each install the user starts (the main window runs it like one from New Instance). */
    BrowsePage(std::function<void(InstanceTask*)> install, QWidget* parent);

   protected:
    void showEvent(QShowEvent* event) override;

   private:
    void createStore();

    std::function<void(InstanceTask*)> m_install;
    QVBoxLayout* m_layout = nullptr;
    QPointer<NewInstanceDialog> m_store;
};

class SettingsPage : public QWidget {
    Q_OBJECT

   public:
    explicit SettingsPage(QWidget* parent);

    /** Builds the pages if needed and selects pageId ("global-settings", "accounts", ...). */
    void open(const QString& pageId);
    /** Applies every page and drops them. False when a page refused (it says why): stay on the page then. */
    bool leave();

   private:
    QVBoxLayout* m_layout = nullptr;
    QPointer<PageContainer> m_container;
    bool m_changed = false;  // a setting changed since the pages were built
};

/** The launcher's own log files as a page of the window (was the View Launcher Logs window); built when first shown. */
class LogsPage : public QWidget {
    Q_OBJECT

   public:
    explicit LogsPage(QWidget* parent);

   signals:
    void closeRequested();

   protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

   private:
    QVBoxLayout* m_layout = nullptr;
    OtherLogsPage* m_logs = nullptr;
};

/** The skin and cape manager of the account dialog as a page of the window; built each time the page is shown, dropped when it is left
 *  (its 3D preview is a window with an OpenGL context of its own: about 80 MB while it exists). */
class SkinEditorPage : public QWidget {
    Q_OBJECT

   public:
    explicit SkinEditorPage(QWidget* parent);

   protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

   private:
    void rebuild();
    void release();

    QVBoxLayout* m_layout = nullptr;
    QLabel* m_account = nullptr;  // under the title: the account the skin belongs to
    QLabel* m_message = nullptr;
    QPointer<SkinManageDialog> m_editor;
};
