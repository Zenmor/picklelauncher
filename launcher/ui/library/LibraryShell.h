// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - the library page of the main window (pickle-library)
 *
 *  Like Modrinth's Library: the Jump In row (the instances played last, with Launch and a menu), the header (title, counts,
 *  total playtime, Quickplay), the search row (search, New Group, New Instance), the filter row (sort, group by, view mode),
 *  the instance view, and the resizable instance panel on the right. Every button reuses an existing QAction of the main
 *  window, so enabled states and shortcuts stay where upstream keeps them.
 */

#pragma once

#include <QPointer>
#include <QWidget>

class BaseInstance;
class InstancePanel;
class InstanceProxyModel;
class InstanceView;
class LibraryDelegate;
class QAction;
class QButtonGroup;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QToolButton;

struct LibraryActions {
    QAction* addInstance = nullptr;
    QAction* quickplay = nullptr;
    QAction* launch = nullptr;
    QAction* kill = nullptr;
    QAction* edit = nullptr;
    QAction* folder = nullptr;
    QAction* rename = nullptr;
    QAction* changeGroup = nullptr;
    QAction* copy = nullptr;
    QAction* exportInstance = nullptr;
    QAction* shortcut = nullptr;
    QAction* remove = nullptr;
    QAction* changeIcon = nullptr;
};

class LibraryShell : public QWidget {
    Q_OBJECT

   public:
    LibraryShell(InstanceView* view, InstanceProxyModel* proxy, LibraryDelegate* delegate, const LibraryActions& actions, QWidget* parent);

    /** The selected instance, or nullptr. Call again when it changes (name, icon, running state). */
    void setInstance(BaseInstance* instance);
    /** Instance and group counts and the total playtime in the header. */
    void refreshSummary();
    /** Saves the splitter position (the main window calls this when it closes). */
    void saveState();
    /** Another page next to the library (Browse, Shared Packs), under the same title strip. */
    void addPage(QWidget* page);
    /** Shows  page, or the library for nullptr. */
    void showPage(QWidget* page);
    /** The page shown, or nullptr for the library. */
    QWidget* currentPage() const;
    /** An empty strip over the library, hidden; WindowFrame puts the window buttons in it for the nav bar on the left. */
    QWidget* titleStrip() const { return m_titleStrip; }

    /** The most Jump In cards the setting LibraryJumpInCount can ask for (Settings > Appearance). */
    static constexpr int MaxJumpInCards = 6;

   signals:
    void playtimeClicked();
    /** A button on a Jump In card was clicked: select this instance, then trigger the action (Launch, Edit, Folder). */
    void instanceActionRequested(const QString& instanceId, QAction* action);

   private:
    QWidget* createHeader(const LibraryActions& actions);
    QWidget* createJumpIn(const LibraryActions& actions);
    QWidget* createRecap();  // pickle-playtime: the look back, offered around New Year
    void refreshRecap();
    QWidget* createFilterRow();
    void createGroup();
    void applyViewMode(const QString& mode);
    void applyGroupBy(const QString& groupBy);
    void refreshJumpIn();
    void setJumpInCollapsed(bool collapsed);
    void jumpInAction(int slot, QAction* action);
    void reflowJumpIn();  // 3, 2 or 1 cards to a row, so the name keeps room next to Launch
    void fitColumns();    // stretches cards/tiles so the columns fill the row, like the mockup's grid
    bool eventFilter(QObject* watched, QEvent* event) override;

    InstanceView* m_view;
    InstanceProxyModel* m_proxy;
    LibraryDelegate* m_delegate;
    InstancePanel* m_panel = nullptr;
    QSplitter* m_splitter = nullptr;
    QStackedWidget* m_pages = nullptr;
    QWidget* m_titleStrip = nullptr;
    QLabel* m_counts = nullptr;
    QToolButton* m_playtime = nullptr;
    // the Jump In row: up to LibraryJumpInCount cards (the most is JumpInSlots), the instances played last, newest first,
    // at most JumpInColumns to a row, fewer while a card would be narrower than JumpInMinCardWidth (reflowJumpIn)
    static constexpr int JumpInColumns = 3;
    static constexpr int JumpInMinCardWidth = 330;
    static constexpr int JumpInSlots = MaxJumpInCards;
    struct JumpInCard {
        QWidget* card = nullptr;
        QLabel* icon = nullptr;
        QLabel* name = nullptr;
        QLabel* detail = nullptr;  // the version line
        QLabel* played = nullptr;  // when it was played last
        QToolButton* play = nullptr;
        QString id;
    };
    QWidget* m_recapSection = nullptr;
    QLabel* m_recapTitle = nullptr;
    QWidget* m_jumpInSection = nullptr;
    QWidget* m_jumpInCards = nullptr;
    QToolButton* m_jumpInTitle = nullptr;
    JumpInCard m_jumpIn[JumpInSlots];
    int m_jumpInColumns = JumpInColumns;
    QLineEdit* m_search = nullptr;
    QComboBox* m_sort = nullptr;
    QComboBox* m_groupBy = nullptr;
    QString m_selectedId;  // the selected instance's id, ticked by default in New Group
};

/** The panel on the right: selected instance, Launch, every instance action, details. */
class InstancePanel : public QWidget {
    Q_OBJECT

   public:
    InstancePanel(const LibraryActions& actions, QWidget* parent);
    void setInstance(BaseInstance* instance);

   private:
    QToolButton* actionButton(QAction* action, const QString& text, const char* icon, const QString& objectName);
    QLabel* detailValue(QWidget* grid, int row, const QString& iconPath, const QString& label);

    LibraryActions m_actions;
    QPointer<BaseInstance> m_instance;
    QWidget* m_content = nullptr;
    QLabel* m_empty = nullptr;
    QToolButton* m_icon = nullptr;
    QLabel* m_name = nullptr;
    QLabel* m_version = nullptr;
    QPushButton* m_launch = nullptr;
    QToolButton* m_launchMenu = nullptr;
    QPushButton* m_stop = nullptr;
    QWidget* m_update = nullptr;
    QLabel* m_playtime = nullptr;
    QLabel* m_lastPlayed = nullptr;
    QLabel* m_mods = nullptr;
    QLabel* m_source = nullptr;
};
