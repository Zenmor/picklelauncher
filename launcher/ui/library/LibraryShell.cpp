// SPDX-License-Identifier: GPL-3.0-only

#include "LibraryShell.h"

#include "AppearanceSetup.h"

#include <algorithm>

#include <QAction>
#include <QButtonGroup>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "Application.h"
#include "BaseInstance.h"
#include "InstanceList.h"
#include "InstanceSummary.h"
#include "LibraryDelegate.h"
#include "RoundedIcon.h"
#include "MMCTime.h"
#include "PlaySessions.h"
#include "PlaytimeDetails.h"
#include "FileSystem.h"
#include "icons/IconList.h"
#include "ui/instanceview/InstanceProxyModel.h"
#include "ui/instanceview/InstanceView.h"
#include "ui/dialogs/RecapDialog.h"
#include "ui/themes/PickleColors.h"

namespace {

constexpr int PanelDefaultWidth = 300;
constexpr int PanelMinWidth = 200;
constexpr int PanelMaxWidth = 420;

QString iconPath(const char* name)
{
    return QStringLiteral(":/themes/pickle/library/%1.svg").arg(QLatin1String(name));
}

QLabel* mutedLabel(const QString& text, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setForegroundRole(QPalette::PlaceholderText);
    return label;
}

// type sizes of the mockup (px)
QFont sized(const QFont& base, int pixels, QFont::Weight weight = QFont::Normal)
{
    QFont f(base);
    f.setPixelSize(pixels);
    f.setWeight(weight);
    return f;
}

// an exclusive row of checkable buttons; the checked one's data() is the value
QToolButton* segment(QButtonGroup* group, QHBoxLayout* layout, const QString& value, const QString& text, const QString& icon)
{
    auto* button = new QToolButton(layout->parentWidget());
    button->setObjectName(QStringLiteral("librarySegment"));
    button->setCheckable(true);
    button->setAutoRaise(true);
    button->setProperty("value", value);
    if (icon.isEmpty()) {
        button->setText(text);
    } else {
        button->setIcon(PickleColors::icon(icon));
        button->setToolTip(text);
        button->setAccessibleName(text);
    }
    button->setFixedHeight(28);
    group->addButton(button);
    layout->addWidget(button);
    return button;
}

}  // namespace

// ---------------------------------------------------------------- LibraryShell

LibraryShell::LibraryShell(InstanceView* view,
                           InstanceProxyModel* proxy,
                           LibraryDelegate* delegate,
                           const LibraryActions& actions,
                           QWidget* parent)
    : QWidget(parent), m_view(view), m_proxy(proxy), m_delegate(delegate)
{
    setObjectName(QStringLiteral("libraryShell"));
    setFont(sized(font(), 13));

    auto* main = new QWidget(this);
    main->setObjectName(QStringLiteral("libraryMain"));
    auto* mainLayout = new QVBoxLayout(main);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);
    mainLayout->addWidget(createRecap());
    mainLayout->addWidget(createJumpIn(actions));
    mainLayout->addWidget(createHeader(actions));
    mainLayout->addWidget(createFilterRow());
    // the view keeps 9px of its own margin around the items, so the cards line up with the 28px gutter of the header
    auto* viewBox = new QHBoxLayout;
    viewBox->setContentsMargins(19, 0, 19, 0);
    view->setParent(main);
    viewBox->addWidget(view);
    mainLayout->addLayout(viewBox, 1);

    m_panel = new InstancePanel(actions, this);
    m_panel->setMinimumWidth(PanelMinWidth);
    m_panel->setMaximumWidth(PanelMaxWidth);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setObjectName(QStringLiteral("librarySplitter"));
    m_splitter->setChildrenCollapsible(false);
    m_splitter->addWidget(main);
    m_splitter->addWidget(m_panel);
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 0);
    const auto saved = QByteArray::fromBase64(APPLICATION->settings()->get("LibrarySplitterState").toString().toUtf8());
    if (saved.isEmpty() || !m_splitter->restoreState(saved))
        m_splitter->setSizes({ 1000, PanelDefaultWidth });

    m_titleStrip = new QWidget(this);
    m_titleStrip->setObjectName(QStringLiteral("libraryTitleStrip"));
    m_titleStrip->setProperty("windowCaption", true);  // drags the window (WindowFrame)
    auto* stripLayout = new QHBoxLayout(m_titleStrip);
    stripLayout->setContentsMargins(0, 0, 0, 0);
    stripLayout->setSpacing(0);
    stripLayout->addStretch(1);
    m_titleStrip->hide();

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_titleStrip);
    m_pages = new QStackedWidget(this);
    m_pages->addWidget(m_splitter);
    layout->addWidget(m_pages, 1);

    // the counts follow what the view shows
    for (auto signal : { &QAbstractItemModel::rowsInserted, &QAbstractItemModel::rowsRemoved })
        connect(proxy, signal, this, &LibraryShell::refreshSummary);
    connect(proxy, &QAbstractItemModel::modelReset, this, &LibraryShell::refreshSummary);
    connect(proxy, &QAbstractItemModel::layoutChanged, this, &LibraryShell::refreshSummary);
    connect(proxy, &QAbstractItemModel::dataChanged, this, &LibraryShell::refreshSummary);
    connect(APPLICATION->settings(), &SettingsObject::SettingChanged, this, [this](const Setting& setting) {
        if (setting.id() == "InstSortMode") {
            m_sort->setCurrentIndex(qMax(0, m_sort->findData(setting.get().toString())));
        } else if (setting.id() == "LibraryJumpIn" || setting.id() == "LibraryJumpInCount") {
            refreshJumpIn();
        } else if (setting.id() == "ShowGlobalGameTime" || setting.id() == "ShowGameTimeWithoutDays") {
            refreshSummary();
        }
    });

    applyGroupBy(APPLICATION->settings()->get("LibraryGroupBy").toString());
    view->installEventFilter(this);
    view->viewport()->setAttribute(Qt::WA_Hover);
    fitColumns();
    refreshSummary();
    setInstance(nullptr);
    // the first-run look setup, once the window is up (AppearanceSetupDone)
    QTimer::singleShot(400, this, [this] { AppearanceSetup::showIfNeeded(this); });
}

void LibraryShell::addPage(QWidget* page)
{
    m_pages->addWidget(page);
}

void LibraryShell::showPage(QWidget* page)
{
    QWidget* target = page ? page : m_splitter;
    if (m_pages->currentWidget() == target)
        return;
    // a page builds its content when it is shown: the window paints once, with the finished page, never with half of it
    m_pages->setUpdatesEnabled(false);
    m_pages->setCurrentWidget(target);
    m_pages->setUpdatesEnabled(true);
}

QWidget* LibraryShell::currentPage() const
{
    QWidget* shown = m_pages->currentWidget();
    return shown == m_splitter ? nullptr : shown;
}

QWidget* LibraryShell::createHeader(const LibraryActions& actions)
{
    auto* header = new QWidget(this);
    header->setObjectName(QStringLiteral("libraryHeader"));
    auto* layout = new QHBoxLayout(header);
    layout->setContentsMargins(28, 16, 28, 12);
    layout->setSpacing(12);

    auto* titles = new QVBoxLayout;
    titles->setSpacing(2);
    auto* title = new QLabel(tr("Library"), header);
    title->setObjectName(QStringLiteral("libraryTitle"));
    QFont titleFont = sized(font(), 22, QFont::Bold);
    titleFont.setLetterSpacing(QFont::AbsoluteSpacing, -0.22);  // -0.01em, as in the mockup
    title->setFont(titleFont);
    titles->addWidget(title);

    auto* summary = new QHBoxLayout;
    summary->setSpacing(0);  // one sentence: "3 instances in 1 group, 1h 46m played", the playtime part opens the breakdown
    m_counts = mutedLabel(QString(), header);
    summary->addWidget(m_counts);
    m_playtime = new QToolButton(header);
    m_playtime->setObjectName(QStringLiteral("libraryPlaytime"));
    m_playtime->setAutoRaise(true);
    m_playtime->setCursor(Qt::PointingHandCursor);
    m_playtime->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_playtime->setToolTip(tr("Show where the playtime went"));
    connect(m_playtime, &QToolButton::clicked, this, &LibraryShell::playtimeClicked);
    summary->addWidget(m_playtime);
    summary->addStretch(1);
    titles->addLayout(summary);
    layout->addLayout(titles, 1);

    // pickle-library: the buttons sit beside the title, so the list starts one row higher (improvement plan task 7)
    // Quickplay is ours, not Modrinth's: an outlined button, so New Instance stays the one filled button of the page
    if (actions.quickplay) {
        auto* quickplay = new QToolButton(header);
        quickplay->setObjectName(QStringLiteral("libraryAddInstance"));
        quickplay->setText(actions.quickplay->text());
        quickplay->setToolTip(actions.quickplay->toolTip());
        quickplay->setIcon(actions.quickplay->icon());
        quickplay->setIconSize(QSize(16, 16));
        quickplay->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        quickplay->setFont(sized(font(), 14, QFont::Medium));
        connect(quickplay, &QToolButton::clicked, actions.quickplay, &QAction::trigger);
        layout->addWidget(quickplay);
    }

    // a name and the instances to put in it (upstream keeps no empty groups, see createGroup)
    auto* newGroup = new QToolButton(header);
    newGroup->setObjectName(QStringLiteral("libraryAddInstance"));  // the outlined button
    newGroup->setText(tr("New Group"));
    newGroup->setIcon(PickleColors::icon(iconPath("new-group")));
    newGroup->setIconSize(QSize(16, 16));
    newGroup->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    newGroup->setFont(sized(font(), 14, QFont::Medium));
    newGroup->setToolTip(tr("Make a group and choose the instances in it"));
    connect(newGroup, &QToolButton::clicked, this, &LibraryShell::createGroup);
    layout->addWidget(newGroup);

    auto* add = new QToolButton(header);
    add->setObjectName(QStringLiteral("libraryPrimary"));
    add->setText(tr("New Instance"));
    add->setToolTip(actions.addInstance->toolTip());
    add->setIcon(PickleColors::icon(iconPath("plus-dark")));
    add->setIconSize(QSize(16, 16));
    add->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    add->setFont(sized(font(), 14, QFont::DemiBold));
    connect(add, &QToolButton::clicked, actions.addInstance, &QAction::trigger);
    layout->addWidget(add);
    return header;
}

QWidget* LibraryShell::createRecap()
{
    m_recapSection = new QWidget(this);
    m_recapSection->setObjectName(QStringLiteral("libraryJumpIn"));
    auto* column = new QVBoxLayout(m_recapSection);
    column->setContentsMargins(28, 18, 28, 0);
    auto* card = new QWidget(m_recapSection);
    card->setObjectName(QStringLiteral("jumpInCard"));
    card->setAttribute(Qt::WA_StyledBackground);
    column->addWidget(card);
    auto* row = new QHBoxLayout(card);
    row->setContentsMargins(16, 12, 12, 12);
    row->setSpacing(10);

    auto* texts = new QVBoxLayout;
    texts->setSpacing(1);
    m_recapTitle = new QLabel(card);
    m_recapTitle->setFont(sized(font(), 15, QFont::DemiBold));
    texts->addWidget(m_recapTitle);
    texts->addWidget(mutedLabel(tr("Your hours and the modpacks you played most"), card));
    row->addLayout(texts, 1);

    auto* open = new QToolButton(card);
    open->setObjectName(QStringLiteral("libraryAddInstance"));
    open->setText(tr("Look Back"));
    open->setFont(sized(font(), 14, QFont::Medium));
    connect(open, &QToolButton::clicked, this, [this] { RecapDialog(window()).exec(); });
    row->addWidget(open);
    auto* close = new QToolButton(card);
    close->setAutoRaise(true);
    close->setIcon(PickleColors::icon(iconPath("win-close")));
    close->setIconSize(QSize(12, 12));
    close->setToolTip(tr("Hide. It stays available in Playtime."));
    connect(close, &QToolButton::clicked, this, [this] {
        APPLICATION->settings()->set("RecapDismissed", PlaySessions::seasonYear(QDate::currentDate()));
        refreshRecap();
    });
    row->addWidget(close);
    m_recapSection->hide();
    return m_recapSection;
}

void LibraryShell::refreshRecap()
{
    const auto total = PlaytimeBreakdown::build(APPLICATION->instances()->playtimeEntries()).totalSeconds;
    PlaySessions::begin(FS::PathCombine(APPLICATION->dataRoot(), PlaySessions::FileName), QDateTime::currentMSecsSinceEpoch(), total);

    constexpr qint64 WorthALook = 3600;
    const int year = PlaySessions::seasonYear(QDate::currentDate());
    const bool offer = year != 0 && total >= WorthALook && APPLICATION->settings()->get("RecapDismissed").toInt() != year;
    if (offer)
        m_recapTitle->setText(RecapDialog::title());
    m_recapSection->setVisible(offer);
}

// Jump In, like Modrinth's: the instances played last (the ones the library hides stay out), each with Launch and a menu.
// The row folds away with the arrow by its title, and it stays hidden until there is an instance to show or when Settings turns it off
// (LibraryJumpIn); refreshJumpIn() fills it.
QWidget* LibraryShell::createJumpIn(const LibraryActions& actions)
{
    m_jumpInSection = new QWidget(this);
    m_jumpInSection->setObjectName(QStringLiteral("libraryJumpIn"));
    // a right click anywhere on the row (title, cards, gaps) offers to hide it; Settings > Appearance brings it back
    m_jumpInSection->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_jumpInSection, &QWidget::customContextMenuRequested, this, [this](const QPoint& at) {
        QMenu menu(m_jumpInSection);
        connect(menu.addAction(tr("Hide Jump In")), &QAction::triggered, this,
                [] { APPLICATION->settings()->set("LibraryJumpIn", false); });
        menu.exec(m_jumpInSection->mapToGlobal(at));
    });
    auto* column = new QVBoxLayout(m_jumpInSection);
    column->setContentsMargins(28, 18, 28, 0);
    column->setSpacing(10);

    m_jumpInTitle = new QToolButton(m_jumpInSection);
    m_jumpInTitle->setObjectName(QStringLiteral("libraryJumpInTitle"));
    m_jumpInTitle->setText(tr("Jump In"));
    m_jumpInTitle->setAutoRaise(true);
    m_jumpInTitle->setCursor(Qt::PointingHandCursor);
    m_jumpInTitle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_jumpInTitle->setLayoutDirection(Qt::RightToLeft);  // the arrow after the text
    m_jumpInTitle->setIconSize(QSize(16, 16));
    m_jumpInTitle->setFont(sized(font(), 15, QFont::DemiBold));
    connect(m_jumpInTitle, &QToolButton::clicked, this,
            [this] { setJumpInCollapsed(!APPLICATION->settings()->get("LibraryJumpInCollapsed").toBool()); });
    auto* titleRow = new QHBoxLayout;
    titleRow->addWidget(m_jumpInTitle);
    titleRow->addStretch(1);
    column->addLayout(titleRow);

    m_jumpInCards = new QWidget(m_jumpInSection);
    auto* grid = new QGridLayout(m_jumpInCards);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(12);
    for (int c = 0; c < JumpInColumns; ++c)
        grid->setColumnStretch(c, 1);
    for (int slot = 0; slot < JumpInSlots; ++slot) {
        JumpInCard& entry = m_jumpIn[slot];
        entry.card = new QWidget(m_jumpInCards);
        entry.card->setObjectName(QStringLiteral("jumpInCard"));
        entry.card->setAttribute(Qt::WA_StyledBackground);
        auto* row = new QHBoxLayout(entry.card);
        row->setContentsMargins(12, 10, 10, 10);
        row->setSpacing(10);

        entry.icon = new QLabel(entry.card);
        entry.icon->setFixedSize(40, 40);
        row->addWidget(entry.icon);

        auto* texts = new QVBoxLayout;
        texts->setSpacing(1);
        entry.name = new QLabel(entry.card);
        entry.name->setFont(sized(font(), 14, QFont::DemiBold));
        entry.detail = mutedLabel(QString(), entry.card);
        entry.played = mutedLabel(QString(), entry.card);
        for (auto* label : { entry.detail, entry.played })
            label->setFont(sized(font(), 12));
        for (auto* label : { entry.name, entry.detail, entry.played })
            label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);  // a long text is cut off, it does not widen the window
        for (auto* label : { entry.name, entry.detail })
            label->installEventFilter(this);  // elides to the width it gets
        texts->addWidget(entry.name);
        texts->addWidget(entry.detail);
        texts->addWidget(entry.played);
        row->addLayout(texts, 1);

        // outlined with an accent play icon: up to six Launch buttons here would compete with New Instance and the panel's Launch
        entry.play = new QToolButton(entry.card);
        entry.play->setObjectName(QStringLiteral("libraryAddInstance"));
        entry.play->setText(tr("Launch"));
        entry.play->setIcon(PickleColors::icon(iconPath("play")));
        entry.play->setIconSize(QSize(16, 16));
        entry.play->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        entry.play->setFont(sized(font(), 14, QFont::Medium));
        connect(entry.play, &QToolButton::clicked, this, [this, slot, launch = actions.launch] { jumpInAction(slot, launch); });
        row->addWidget(entry.play);

        auto* more = new QToolButton(entry.card);
        more->setObjectName(QStringLiteral("libraryIconButton"));
        more->setIcon(PickleColors::icon(iconPath("more")));
        more->setIconSize(QSize(18, 18));
        more->setPopupMode(QToolButton::InstantPopup);
        more->setToolTip(tr("More"));
        auto* menu = new QMenu(more);
        const std::pair<QString, QAction*> items[] = { { tr("Edit"), actions.edit }, { tr("Folder"), actions.folder } };
        for (const auto& [text, action] : items)
            connect(menu->addAction(text), &QAction::triggered, this, [this, slot, action] { jumpInAction(slot, action); });
        more->setMenu(menu);
        row->addWidget(more);

        grid->addWidget(entry.card, slot / JumpInColumns, slot % JumpInColumns);
        entry.card->hide();
    }
    m_jumpInCards->installEventFilter(this);
    column->addWidget(m_jumpInCards);
    setJumpInCollapsed(APPLICATION->settings()->get("LibraryJumpInCollapsed").toBool());
    return m_jumpInSection;
}

void LibraryShell::setJumpInCollapsed(bool collapsed)
{
    APPLICATION->settings()->set("LibraryJumpInCollapsed", collapsed);
    m_jumpInCards->setVisible(!collapsed);
    m_jumpInTitle->setIcon(PickleColors::icon(iconPath(collapsed ? "chevron-down" : "chevron-up")));
    m_jumpInTitle->setToolTip(collapsed ? tr("Show") : tr("Hide"));
}

// pickle-library: three cards to a row only while each keeps room for its name next to Launch; narrower, two, then one
void LibraryShell::reflowJumpIn()
{
    auto* grid = static_cast<QGridLayout*>(m_jumpInCards->layout());
    const int spacing = grid->horizontalSpacing();
    const int columns = qBound(1, (m_jumpInCards->width() + spacing) / (JumpInMinCardWidth + spacing), JumpInColumns);
    if (columns == m_jumpInColumns)
        return;
    m_jumpInColumns = columns;
    for (int slot = 0; slot < JumpInSlots; ++slot)
        grid->removeWidget(m_jumpIn[slot].card);
    for (int c = 0; c < JumpInColumns; ++c)
        grid->setColumnStretch(c, c < columns ? 1 : 0);
    for (int slot = 0; slot < JumpInSlots; ++slot)
        grid->addWidget(m_jumpIn[slot].card, slot / columns, slot % columns);
}

void LibraryShell::jumpInAction(int slot, QAction* action)
{
    const QString id = m_jumpIn[slot].id;
    m_search->clear();  // a search could hide the instance, and the main window selects it before it acts
    if (!id.isEmpty() && action)
        emit instanceActionRequested(id, action);
}

// the filter row: search, sort, group by and the view mode
QWidget* LibraryShell::createFilterRow()
{
    auto* row = new QWidget(this);
    row->setObjectName(QStringLiteral("libraryFilterRow"));
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(28, 0, 28, 14);
    layout->setSpacing(10);

    m_search = new QLineEdit(row);
    m_search->setObjectName(QStringLiteral("librarySearch"));
    m_search->setPlaceholderText(tr("Search instances"));
    m_search->setClearButtonEnabled(true);
    m_search->addAction(PickleColors::icon(iconPath("search")), QLineEdit::LeadingPosition);
    m_search->setFont(sized(font(), 14));
    connect(m_search, &QLineEdit::textChanged, m_proxy, &InstanceProxyModel::setTextFilter);
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString& text) {
        m_view->setEmptyText(text.trimmed().isEmpty() ? QString() : tr("No instances match your search."));
        m_view->scrollToTop();  // the first results, not the old scroll position
    });
    layout->addWidget(m_search, 1);

    const QIcon sortIcon = PickleColors::icon(iconPath("sort"));
    m_sort = new QComboBox(row);
    m_sort->setObjectName(QStringLiteral("librarySort"));
    m_sort->setToolTip(tr("Sort by"));
    m_sort->setIconSize(QSize(16, 16));
    m_sort->addItem(sortIcon, tr("Name"), QStringLiteral("Name"));
    m_sort->addItem(sortIcon, tr("Last Played"), QStringLiteral("LastLaunch"));
    m_sort->addItem(sortIcon, tr("Hours Played"), QStringLiteral("TimePlayed"));
    m_sort->addItem(sortIcon, tr("Loader"), QStringLiteral("Loader"));
    m_sort->addItem(sortIcon, tr("Game Version"), QStringLiteral("GameVersion"));
    m_sort->addItem(sortIcon, tr("Date Created"), QStringLiteral("DateCreated"));
    m_sort->addItem(sortIcon, tr("Date Modified"), QStringLiteral("DateModified"));
    m_sort->setCurrentIndex(qMax(0, m_sort->findData(APPLICATION->settings()->get("InstSortMode").toString())));
    connect(m_sort, &QComboBox::activated, this, [this](int index) {
        APPLICATION->settings()->set("InstSortMode", m_sort->itemData(index).toString());
        m_proxy->invalidate();
    });
    m_sort->setFixedHeight(34);
    layout->addWidget(m_sort);

    const QIcon groupIcon = PickleColors::icon(iconPath("view-cards"));
    auto* groupBy = new QComboBox(row);
    groupBy->setObjectName(QStringLiteral("libraryGroupBy"));
    groupBy->setToolTip(tr("Group by"));
    groupBy->setIconSize(QSize(16, 16));
    m_groupBy = groupBy;
    groupBy->addItem(groupIcon, tr("Custom Group"), QStringLiteral("group"));
    groupBy->addItem(groupIcon, tr("Instance Type"), QStringLiteral("type"));
    groupBy->addItem(groupIcon, tr("Loader"), QStringLiteral("loader"));
    groupBy->addItem(groupIcon, tr("Version"), QStringLiteral("version"));
    groupBy->addItem(groupIcon, tr("None"), QStringLiteral("none"));
    groupBy->setCurrentIndex(qMax(0, groupBy->findData(APPLICATION->settings()->get("LibraryGroupBy").toString())));
    connect(groupBy, &QComboBox::activated, this, [this, groupBy](int index) {
        const QString value = groupBy->itemData(index).toString();
        APPLICATION->settings()->set("LibraryGroupBy", value);
        applyGroupBy(value);
    });
    groupBy->setFixedHeight(34);
    layout->addWidget(groupBy);

    auto* viewBox = new QWidget(row);
    viewBox->setObjectName(QStringLiteral("librarySegments"));
    auto* viewLayout = new QHBoxLayout(viewBox);
    viewLayout->setContentsMargins(3, 3, 3, 3);
    viewLayout->setSpacing(2);
    auto* viewMode = new QButtonGroup(row);
    segment(viewMode, viewLayout, QStringLiteral("cards"), tr("Cards"), iconPath("view-cards"));
    segment(viewMode, viewLayout, QStringLiteral("compact"), tr("Compact"), iconPath("view-compact"));
    segment(viewMode, viewLayout, QStringLiteral("list"), tr("List"), iconPath("view-list"));
    layout->addWidget(viewBox);
    const QString currentMode = LibraryDelegate::modeToString(m_delegate->mode());
    for (auto* button : viewMode->buttons())
        button->setChecked(button->property("value").toString() == currentMode);
    connect(viewMode, &QButtonGroup::buttonClicked, this,
            [this](QAbstractButton* button) { applyViewMode(button->property("value").toString()); });
    return row;
}

void LibraryShell::applyViewMode(const QString& mode)
{
    APPLICATION->settings()->set("LibraryViewMode", mode);
    m_delegate->setMode(LibraryDelegate::modeFromString(mode));
    m_view->setFullWidthItems(m_delegate->mode() == LibraryDelegate::Mode::List);
    m_view->setSpacing(LibraryDelegate::spacingFor(m_delegate->mode()));
    fitColumns();
    m_view->updateGeometries();
}

void LibraryShell::fitColumns()
{
    // InstanceView places items at spacing + column * (width + spacing) inside width() minus its 5px margins
    const int spacing = m_view->spacing();
    const int content = m_view->width() - 10 - spacing;
    const int minimum = m_delegate->minItemWidth();
    const int columns = qMax(1, content / (minimum + spacing));
    const int width = m_delegate->mode() == LibraryDelegate::Mode::List ? minimum : qMax(minimum, content / columns - spacing);
    if (width == m_delegate->itemWidth())
        return;
    m_delegate->setItemWidth(width);
    m_view->setItemWidth(width);
}

// pickle-library: a Jump In label keeps its full text in a property and shows it cut to its width with an ellipsis
static void applyElided(QLabel* label)
{
    const QString shown = label->fontMetrics().elidedText(label->property("pickleFull").toString(), Qt::ElideRight, label->width());
    if (label->text() != shown)
        label->setText(shown);
}

static void setElidedText(QLabel* label, const QString& full)
{
    label->setProperty("pickleFull", full);
    applyElided(label);
}

bool LibraryShell::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_view && event->type() == QEvent::Resize)
        fitColumns();
    else if (watched == m_jumpInCards && event->type() == QEvent::Resize)
        reflowJumpIn();
    else if (event->type() == QEvent::Resize) {
        auto* label = qobject_cast<QLabel*>(watched);
        if (label && label->property("pickleFull").isValid())
            applyElided(label);
    }
    return QWidget::eventFilter(watched, event);
}

// pickle-library: upstream keeps no empty groups (InstanceList counts the instances in each group and drops a group at zero), so a
// new group is made by moving the chosen instances into it. Under "Group by: Custom Group" it shows up at once.
void LibraryShell::createGroup()
{
    QDialog dialog(window());
    dialog.setWindowTitle(tr("New Group"));
    dialog.setMinimumSize(380, 440);
    auto* layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(tr("Group name"), &dialog));
    auto* name = new QLineEdit(&dialog);
    layout->addWidget(name);
    layout->addWidget(new QLabel(tr("Instances in this group"), &dialog));
    auto* list = new QListWidget(&dialog);
    list->setSpacing(3);  // room around each check box
    const auto* instances = APPLICATION->instances();
    for (int i = 0; i < instances->count(); ++i) {
        const auto instance = instances->at(i);
        if (m_proxy->hiddenInstanceIds().contains(instance->id()))
            continue;
        auto* item = new QListWidgetItem(instance->name(), list);
        item->setData(Qt::UserRole, instance->id());
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(instance->id() == m_selectedId ? Qt::Checked : Qt::Unchecked);
    }
    layout->addWidget(list, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto* create = buttons->button(QDialogButtonBox::Ok);
    create->setText(tr("Create"));
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    // a group needs a name and at least one instance
    auto validate = [name, list, create] {
        bool any = false;
        for (int i = 0; i < list->count() && !any; ++i)
            any = list->item(i)->checkState() == Qt::Checked;
        create->setEnabled(any && !name->text().simplified().isEmpty());
    };
    connect(name, &QLineEdit::textChanged, &dialog, validate);
    connect(list, &QListWidget::itemChanged, &dialog, validate);
    validate();
    name->setFocus();
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString group = name->text().simplified();
    for (int i = 0; i < list->count(); ++i) {
        if (list->item(i)->checkState() == Qt::Checked)
            APPLICATION->instances()->setInstanceGroup(list->item(i)->data(Qt::UserRole).toString(), group);
    }
    // the group is only visible when grouped by Custom Group
    if (m_proxy->groupMode() != QLatin1String("group")) {
        APPLICATION->settings()->set("LibraryGroupBy", QStringLiteral("group"));
        m_groupBy->setCurrentIndex(qMax(0, m_groupBy->findData(QStringLiteral("group"))));
        applyGroupBy(QStringLiteral("group"));
    }
}

void LibraryShell::applyGroupBy(const QString& groupBy)
{
    const bool grouped = groupBy != QLatin1String("none");
    m_proxy->setGroupMode(groupBy);
    m_view->setGroupHeadersVisible(grouped);
}

void LibraryShell::refreshSummary()
{
    const int count = m_proxy->rowCount();
    QSet<QString> groups;
    for (int row = 0; row < count; ++row)
        groups.insert(m_proxy->index(row, 0).data(InstanceViewRoles::GroupRole).toString());
    const int groupCount = int(groups.size());
    const QString instances = count == 1 ? tr("1 instance") : tr("%1 instances").arg(count);
    const QString groupText = groupCount == 1 ? tr("1 group") : tr("%1 groups").arg(groupCount);
    QString counts = m_proxy->groupingEnabled() ? tr("%1 in %2").arg(instances, groupText) : instances;

    const auto settings = APPLICATION->settings();
    const bool show = settings->get("ShowGlobalGameTime").toBool();
    m_playtime->setVisible(show);
    if (show) {
        counts += QLatin1Char(',');
        m_playtime->setText(tr("%1 played").arg(Library::shortDuration(APPLICATION->instances()->getTotalPlayTime())));
    }
    m_counts->setText(counts);
    refreshRecap();
    refreshJumpIn();
}

void LibraryShell::refreshJumpIn()
{
    const auto options = APPLICATION->settings();
    const bool enabled = options->get("LibraryJumpIn").toBool();
    const int wanted = qBound(1, options->get("LibraryJumpInCount").toInt(), JumpInSlots);
    if (!enabled) {  // off in Settings: no row, and nothing to work out on every change of the list
        m_jumpInSection->hide();
        return;
    }
    const QStringList hidden = m_proxy->hiddenInstanceIds();
    const auto* list = APPLICATION->instances();
    QList<BaseInstance*> recent;
    for (int i = 0; i < list->count(); ++i) {
        BaseInstance* instance = list->at(i);
        if (!hidden.contains(instance->id()) && instance->lastLaunch() > 0)
            recent << instance;
    }
    std::sort(recent.begin(), recent.end(), [](BaseInstance* a, BaseInstance* b) { return a->lastLaunch() > b->lastLaunch(); });
    m_jumpInSection->setVisible(!recent.isEmpty());
    for (int slot = 0; slot < JumpInSlots; ++slot) {
        JumpInCard& entry = m_jumpIn[slot];
        BaseInstance* instance = slot < wanted && slot < recent.size() ? recent.at(slot) : nullptr;
        entry.id = instance ? instance->id() : QString();
        entry.card->setVisible(instance != nullptr);
        if (!instance)
            continue;
        entry.icon->setPixmap(Library::roundedIcon(APPLICATION->icons()->getIcon(instance->iconKey()), 40, devicePixelRatioF()));
        const QString versionLine = Library::versionLine(Library::summaryOf(*instance));
        setElidedText(entry.name, instance->name());
        entry.name->setToolTip(instance->name());
        setElidedText(entry.detail, versionLine);
        entry.detail->setToolTip(versionLine);  // the card cuts a long line off
        entry.played->setText(Library::lastPlayedText(*instance));
        entry.play->setToolTip(tr("Launch %1").arg(instance->name()));
    }
}

void LibraryShell::setInstance(BaseInstance* instance)
{
    m_selectedId = instance ? instance->id() : QString();
    m_panel->setInstance(instance);
}

void LibraryShell::saveState()
{
    APPLICATION->settings()->set("LibrarySplitterState", QString::fromUtf8(m_splitter->saveState().toBase64()));
}

// ---------------------------------------------------------------- InstancePanel

InstancePanel::InstancePanel(const LibraryActions& actions, QWidget* parent) : QWidget(parent), m_actions(actions)
{
    setObjectName(QStringLiteral("instancePanel"));
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Base);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    m_empty = mutedLabel(tr("No instance selected"), this);
    m_empty->setAlignment(Qt::AlignCenter);
    outer->addWidget(m_empty);

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("instancePanelScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setAutoFillBackground(false);
    outer->addWidget(scroll);

    m_content = new QWidget(scroll);
    m_content->setObjectName(QStringLiteral("instancePanelContent"));
    m_content->setAutoFillBackground(false);
    scroll->setWidget(m_content);
    auto* layout = new QVBoxLayout(m_content);
    layout->setContentsMargins(12, 20, 12, 16);
    layout->setSpacing(16);

    // icon, name, "Fabric 1.21.4"
    auto* head = new QHBoxLayout;
    head->setSpacing(12);
    m_icon = new QToolButton(m_content);
    m_icon->setObjectName(QStringLiteral("instancePanelIcon"));
    m_icon->setAutoRaise(true);
    m_icon->setIconSize(QSize(52, 52));
    m_icon->setCursor(Qt::PointingHandCursor);
    m_icon->setToolTip(actions.changeIcon->toolTip());
    m_icon->setAccessibleName(actions.changeIcon->text());
    connect(m_icon, &QToolButton::clicked, actions.changeIcon, &QAction::trigger);
    head->addWidget(m_icon);
    auto* names = new QVBoxLayout;
    names->setSpacing(2);
    m_name = new QLabel(m_content);
    m_name->setObjectName(QStringLiteral("instancePanelName"));
    m_name->setFont(sized(font(), 16, QFont::Bold));
    m_name->setTextFormat(Qt::PlainText);
    m_name->setWordWrap(true);
    names->addWidget(m_name);
    m_version = mutedLabel(QString(), m_content);
    m_version->setFont(sized(font(), 13));
    names->addWidget(m_version);
    head->addLayout(names, 1);
    layout->addLayout(head);

    // Launch and its menu (offline, demo, accounts) side by side, or Stop while running
    auto* launchRow = new QHBoxLayout;
    launchRow->setSpacing(2);
    m_launch = new QPushButton(m_content);  // a push button centers icon and text
    m_launch->setObjectName(QStringLiteral("launchButton"));
    // not setDefaultAction: the button keeps its own dark play icon; state and menu follow the action
    m_launch->setText(tr("Launch"));
    m_launch->setIcon(PickleColors::icon(iconPath("play-dark")));
    m_launch->setIconSize(QSize(16, 16));
    m_launch->setToolTip(actions.launch->toolTip());
    m_launch->setFont(sized(font(), 14, QFont::Bold));
    m_launch->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_launch->setFixedHeight(42);
    connect(m_launch, &QPushButton::clicked, actions.launch, &QAction::trigger);
    launchRow->addWidget(m_launch);
    m_launchMenu = new QToolButton(m_content);
    m_launchMenu->setObjectName(QStringLiteral("launchMenuButton"));
    m_launchMenu->setIcon(PickleColors::icon(iconPath("chevron-dark")));
    m_launchMenu->setIconSize(QSize(14, 14));
    m_launchMenu->setToolTip(tr("Launch Offline, Launch Demo, choose account"));
    m_launchMenu->setPopupMode(QToolButton::InstantPopup);
    m_launchMenu->setFixedSize(38, 42);
    launchRow->addWidget(m_launchMenu);
    const auto followLaunch = [this, launch = actions.launch] {
        m_launch->setEnabled(launch->isEnabled());
        m_launchMenu->setMenu(launch->menu());
        m_launchMenu->setEnabled(launch->isEnabled() && launch->menu());
    };
    connect(actions.launch, &QAction::changed, m_launch, followLaunch);
    followLaunch();
    layout->addLayout(launchRow);
    m_stop = new QPushButton(m_content);
    m_stop->setObjectName(QStringLiteral("stopButton"));
    m_stop->setText(tr("Stop"));
    m_stop->setIcon(PickleColors::icon(iconPath("stop")));
    m_stop->setIconSize(QSize(14, 14));
    m_stop->setFont(sized(font(), 14, QFont::Bold));
    m_stop->setToolTip(actions.kill->toolTip());
    m_stop->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_stop->setFixedHeight(42);
    connect(m_stop, &QPushButton::clicked, actions.kill, &QAction::trigger);
    layout->addWidget(m_stop);

    // one line when a Shared Pack has a new revision; Update opens the pack page of the instance
    m_update = new QWidget(m_content);
    m_update->setObjectName(QStringLiteral("instancePanelUpdate"));
    auto* updateLayout = new QHBoxLayout(m_update);
    updateLayout->setContentsMargins(10, 6, 6, 6);
    auto* updateLabel = new QLabel(tr("Shared Pack update"), m_update);
    updateLabel->setObjectName(QStringLiteral("instancePanelUpdateLabel"));
    updateLayout->addWidget(updateLabel, 1);
    auto* updateButton = new QToolButton(m_update);
    updateButton->setText(tr("Update"));
    connect(updateButton, &QToolButton::clicked, this, [this] {
        if (m_instance)
            APPLICATION->showInstanceWindow(m_instance, QStringLiteral("managed_pack"));
    });
    updateLayout->addWidget(updateButton);
    layout->addWidget(m_update);

    // every instance action, as a plain list
    auto* list = new QVBoxLayout;
    list->setSpacing(1);
    list->addWidget(actionButton(actions.edit, tr("Edit"), "act-edit", QStringLiteral("panelAction")));
    list->addWidget(actionButton(actions.folder, tr("Folder"), "act-folder", QStringLiteral("panelAction")));
    list->addWidget(actionButton(actions.rename, tr("Rename"), "act-rename", QStringLiteral("panelAction")));
    list->addWidget(actionButton(actions.changeGroup, tr("Change Group"), "act-group", QStringLiteral("panelAction")));
    list->addWidget(actionButton(actions.copy, tr("Copy"), "act-copy", QStringLiteral("panelAction")));
    auto* exportButton = actionButton(actions.exportInstance, tr("Export"), "act-export", QStringLiteral("panelAction"));
    exportButton->setPopupMode(QToolButton::InstantPopup);
    list->addWidget(exportButton);
    list->addWidget(actionButton(actions.shortcut, tr("Create Shortcut"), "act-shortcut", QStringLiteral("panelAction")));
    auto* line = new QFrame(m_content);
    line->setObjectName(QStringLiteral("instancePanelLine"));
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Plain);
    list->addSpacing(4);
    list->addWidget(line);
    list->addSpacing(4);
    list->addWidget(actionButton(actions.remove, tr("Delete"), "act-delete", QStringLiteral("panelDanger")));
    layout->addLayout(list);

    layout->addStretch(1);

    // details at the bottom
    auto* details = new QWidget(m_content);
    details->setObjectName(QStringLiteral("instancePanelDetails"));
    auto* grid = new QGridLayout(details);
    grid->setContentsMargins(10, 14, 10, 0);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(8);
    grid->setColumnStretch(2, 1);
    m_playtime = detailValue(details, 0, iconPath("clock"), tr("Playtime"));
    m_lastPlayed = detailValue(details, 1, iconPath("calendar"), tr("Last Played"));
    m_mods = detailValue(details, 2, iconPath("box"), tr("Mods"));
    m_source = detailValue(details, 3, iconPath("globe"), tr("Source"));
    layout->addWidget(details);
}

QToolButton* InstancePanel::actionButton(QAction* action, const QString& text, const char* icon, const QString& objectName)
{
    // the panel's own line icons (they carry the gap before the text), whatever icon theme the actions use
    const QIcon panelIcon = PickleColors::icon(iconPath(icon));
    auto* button = new QToolButton(m_content);
    button->setObjectName(objectName);
    button->setDefaultAction(action);
    button->setText(text);  // short labels; the action keeps its menu text (with mnemonics) elsewhere
    button->setIcon(panelIcon);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setAutoRaise(true);
    button->setIconSize(QSize(22, 16));
    button->setFixedHeight(34);
    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    // setDefaultAction copies the action text and icon again whenever the action changes
    connect(action, &QAction::changed, button, [button, text, panelIcon] {
        button->setText(text);
        button->setIcon(panelIcon);
    });
    return button;
}

QLabel* InstancePanel::detailValue(QWidget* grid, int row, const QString& icon, const QString& label)
{
    auto* layout = static_cast<QGridLayout*>(grid->layout());
    auto* iconLabel = new QLabel(grid);
    iconLabel->setPixmap(PickleColors::icon(icon).pixmap(14, 14));
    layout->addWidget(iconLabel, row, 0);
    layout->addWidget(mutedLabel(label, grid), row, 1);
    auto* value = new QLabel(grid);
    value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    value->setTextFormat(Qt::PlainText);
    layout->addWidget(value, row, 2);
    return value;
}

void InstancePanel::setInstance(BaseInstance* instance)
{
    m_instance = instance;
    const bool has = instance != nullptr;
    m_empty->setVisible(!has);
    m_content->parentWidget()->parentWidget()->setVisible(has);  // the scroll area
    if (!has)
        return;

    m_icon->setIcon(Library::roundedIcon(APPLICATION->icons()->getIcon(instance->iconKey()), m_icon->iconSize().width(), devicePixelRatioF()));
    m_name->setText(instance->name());
    m_version->setText(Library::versionLine(Library::summaryOf(*instance)));

    const bool running = instance->isRunning();
    m_launch->setVisible(!running);
    m_launchMenu->setVisible(!running);
    m_stop->setVisible(running);
    m_update->setVisible(instance->hasUpdateAvailable());

    const auto seconds = instance->totalTimePlayed();
    m_playtime->setText(seconds > 0 ? Library::shortDuration(seconds) : tr("Never Played"));
    m_lastPlayed->setText(Library::lastPlayedText(*instance));

    const QDir mods(instance->modsRoot());
    const auto modCount = mods.exists() ? mods.entryList({ "*.jar", "*.zip", "*.litemod" }, QDir::Files).size() : 0;
    m_mods->setText(modCount > 0 ? QString::number(modCount) : tr("None"));

    m_source->setText(Library::sourceText(*instance));
}
