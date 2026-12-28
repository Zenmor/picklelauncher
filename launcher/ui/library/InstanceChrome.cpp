// SPDX-License-Identifier: GPL-3.0-only

#include "InstanceChrome.h"

#include <QAction>
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include "Application.h"
#include "BaseInstance.h"
#include "DesktopServices.h"
#include "InstanceSummary.h"
#include "RoundedIcon.h"
#include "icons/IconList.h"
#include "ui/pages/BasePage.h"
#include "ui/themes/PickleColors.h"
#include "ui/widgets/PageContainer.h"

namespace {

QString iconPath(const char* name)
{
    return QStringLiteral(":/themes/pickle/library/%1.svg").arg(QLatin1String(name));
}

QFont sized(const QFont& base, int pixels, QFont::Weight weight = QFont::Normal)
{
    QFont f(base);
    f.setPixelSize(pixels);
    f.setWeight(weight);
    return f;
}

}  // namespace

InstanceChrome::InstanceChrome(BaseInstance* instance, PageContainer* container, QWidget* parent)
    : QWidget(parent), m_instance(instance), m_container(container)
{
    setObjectName(QStringLiteral("instanceChrome"));
    setFont(sized(font(), 13));

    // the pages in groups, like Modrinth's instance page; a page the window does not have is skipped
    m_groups = {
        { tr("Content"),
          { { QStringLiteral("mods"), tr("Mods") },
            { QStringLiteral("coremods"), tr("Core Mods") },
            { QStringLiteral("nilmods"), tr("Nil Mods") },
            { QStringLiteral("resourcepacks"), tr("Resource Packs") },
            { QStringLiteral("texturepacks"), tr("Texture Packs") },
            { QStringLiteral("shaderpacks"), tr("Shader Packs") },
            { QStringLiteral("datapacks"), tr("Data Packs") } } },
        { tr("Worlds"), { { QStringLiteral("worlds"), tr("Worlds") }, { QStringLiteral("servers"), tr("Servers") } } },
        { tr("Logs"), { { QStringLiteral("console"), tr("Minecraft Log") }, { QStringLiteral("logs"), tr("Other Logs") } } },
        { tr("Screenshots"), { { QStringLiteral("screenshots"), tr("Screenshots") } } },
        { tr("Notes"), { { QStringLiteral("notes"), tr("Notes") } } },
        { tr("Settings"),
          { { QStringLiteral("settings"), tr("Settings") },
            { QStringLiteral("version"), tr("Version") },
            { QStringLiteral("managed_pack"), tr("Modpack") } } },
    };
    // a page the table does not know (a newer upstream one) still gets a place: under Settings, with its own name
    for (BasePage* page : m_container->getPages())
        if (groupOf(page->id()) < 0)
            m_groups.last().pages.append({ page->id(), page->displayName() });

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(createHeader());
    layout->addWidget(createTabs());

    connect(instance, &BaseInstance::propertiesChanged, this, &InstanceChrome::refresh);
    refresh();
}

QWidget* InstanceChrome::createHeader()
{
    auto* header = new QWidget(this);
    header->setObjectName(QStringLiteral("libraryHeader"));
    auto* outer = new QVBoxLayout(header);
    outer->setContentsMargins(28, 12, 28, 14);
    outer->setSpacing(8);

    m_back = new QToolButton(header);
    m_back->setObjectName(QStringLiteral("instanceBack"));
    m_back->setText(tr("Library"));
    m_back->setIcon(PickleColors::icon(iconPath("arrow-left")));  // an icon, not an arrow character
    m_back->setIconSize(QSize(14, 14));
    m_back->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_back->setToolTip(tr("Back to the library"));
    m_back->setAutoRaise(true);
    m_back->setCursor(Qt::PointingHandCursor);
    m_back->setFont(sized(font(), 13, QFont::Medium));
    connect(m_back, &QToolButton::clicked, this, &InstanceChrome::backRequested);
    outer->addWidget(m_back, 0, Qt::AlignLeft);

    auto* row = new QHBoxLayout;
    row->setSpacing(12);
    m_icon = new QLabel(header);
    m_icon->setFixedSize(52, 52);
    row->addWidget(m_icon);

    auto* titles = new QVBoxLayout;
    titles->setSpacing(2);
    m_name = new QLabel(header);
    m_name->setObjectName(QStringLiteral("libraryTitle"));
    m_name->setTextFormat(Qt::PlainText);
    QFont nameFont = sized(font(), 22, QFont::Bold);
    nameFont.setLetterSpacing(QFont::AbsoluteSpacing, -0.22);
    m_name->setFont(nameFont);
    titles->addWidget(m_name);
    m_details = new QLabel(header);
    m_details->setTextFormat(Qt::PlainText);
    m_details->setForegroundRole(QPalette::PlaceholderText);
    m_details->setFont(sized(font(), 13));
    titles->addWidget(m_details);
    row->addLayout(titles, 1);

    // Launch and its menu (offline, demo, accounts) side by side like the library panel, or Stop while the game runs
    auto* launchRow = new QHBoxLayout;
    launchRow->setSpacing(2);
    m_launch = new QPushButton(header);
    m_launch->setObjectName(QStringLiteral("launchButton"));
    m_launch->setText(tr("Launch"));
    m_launch->setToolTip(tr("Launch the instance"));
    m_launch->setIcon(PickleColors::icon(iconPath("play-dark")));
    m_launch->setIconSize(QSize(16, 16));
    m_launch->setFont(sized(font(), 14, QFont::Bold));
    m_launch->setFixedHeight(38);
    connect(m_launch, &QPushButton::clicked, this, [this] {
        if (m_instance)
            APPLICATION->launch(m_instance);
    });
    launchRow->addWidget(m_launch);
    m_launchMenu = new QToolButton(header);
    m_launchMenu->setObjectName(QStringLiteral("launchMenuButton"));
    m_launchMenu->setIcon(PickleColors::icon(iconPath("chevron-dark")));
    m_launchMenu->setIconSize(QSize(14, 14));
    m_launchMenu->setToolTip(tr("Launch Offline, Launch Demo, choose account"));
    m_launchMenu->setPopupMode(QToolButton::InstantPopup);
    m_launchMenu->setMenu(new QMenu(m_launchMenu));
    m_launchMenu->setFixedSize(34, 38);
    launchRow->addWidget(m_launchMenu);
    m_stop = new QPushButton(header);
    m_stop->setObjectName(QStringLiteral("stopButton"));
    m_stop->setText(tr("Stop"));  // the library panel's word for it; the confirmation still says what it does
    m_stop->setToolTip(tr("Kill the running instance"));
    m_stop->setIcon(PickleColors::icon(iconPath("stop")));
    m_stop->setIconSize(QSize(14, 14));
    m_stop->setFont(sized(font(), 14, QFont::Bold));
    m_stop->setFixedHeight(38);
    m_stop->setShortcut(QKeySequence(tr("Ctrl+K")));
    connect(m_stop, &QPushButton::clicked, this, [this] {
        if (m_instance)
            APPLICATION->kill(m_instance);
    });
    launchRow->addWidget(m_stop);
    row->addLayout(launchRow);

    auto* folder = new QToolButton(header);
    folder->setObjectName(QStringLiteral("libraryAddInstance"));  // the outlined button of the library header
    folder->setText(tr("Folder"));
    folder->setToolTip(tr("Open the instance folder"));
    folder->setIcon(PickleColors::icon(iconPath("act-folder")));
    folder->setIconSize(QSize(16, 16));
    folder->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    folder->setFont(sized(font(), 14, QFont::Medium));
    connect(folder, &QToolButton::clicked, this, [this] {
        if (m_instance)
            DesktopServices::openPath(m_instance->instanceRoot(), true);
    });
    row->addWidget(folder);

    auto* more = new QToolButton(header);
    more->setObjectName(QStringLiteral("instanceMore"));
    more->setIcon(PickleColors::icon(iconPath("more")));
    more->setIconSize(QSize(18, 18));
    more->setToolTip(tr("More"));
    more->setPopupMode(QToolButton::InstantPopup);
    more->setFixedSize(38, 38);
    auto* moreMenu = new QMenu(more);
    m_popOut = moreMenu->addAction(tr("Pop Out"));
    m_popOut->setToolTip(tr("Show this instance in a window of its own"));
    connect(m_popOut, &QAction::triggered, this, &InstanceChrome::popOutRequested);
    connect(moreMenu->addAction(tr("Help")), &QAction::triggered, m_container, &PageContainer::help);
    more->setMenu(moreMenu);
    row->addWidget(more);

    outer->addLayout(row);
    return header;
}

QWidget* InstanceChrome::createTabs()
{
    auto* box = new QWidget(this);
    box->setObjectName(QStringLiteral("instanceTabs"));
    auto* column = new QVBoxLayout(box);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);

    auto* tabs = new QWidget(box);
    tabs->setObjectName(QStringLiteral("instanceTabRow"));
    auto* tabLayout = new QHBoxLayout(tabs);
    tabLayout->setContentsMargins(24, 0, 28, 0);
    tabLayout->setSpacing(4);
    m_tabGroup = new QButtonGroup(this);
    for (int i = 0; i < m_groups.size(); ++i) {
        auto* tab = new QToolButton(tabs);
        tab->setObjectName(QStringLiteral("instanceTab"));
        tab->setText(m_groups[i].title);
        tab->setCheckable(true);
        tab->setAutoRaise(true);
        tab->setCursor(Qt::PointingHandCursor);
        tab->setFont(sized(font(), 14, QFont::Medium));
        tab->setFixedHeight(38);
        m_tabGroup->addButton(tab, i);
        tabLayout->addWidget(tab);
        m_groups[i].tab = tab;
    }
    tabLayout->addStretch(1);
    connect(m_tabGroup, &QButtonGroup::idClicked, this, &InstanceChrome::showGroup);
    column->addWidget(tabs);

    // the pages of one group, as the library's segmented switch
    auto* switchRow = new QWidget(box);
    switchRow->setObjectName(QStringLiteral("instanceSwitchRow"));
    auto* switchRowLayout = new QHBoxLayout(switchRow);
    switchRowLayout->setContentsMargins(28, 12, 28, 0);
    m_switch = new QWidget(switchRow);
    m_switch->setObjectName(QStringLiteral("librarySegments"));
    m_switchLayout = new QHBoxLayout(m_switch);
    m_switchLayout->setContentsMargins(3, 3, 3, 3);
    m_switchLayout->setSpacing(2);
    switchRowLayout->addWidget(m_switch);
    switchRowLayout->addStretch(1);
    m_switchGroup = new QButtonGroup(this);
    connect(m_switchGroup, &QButtonGroup::buttonClicked, this, [this](QAbstractButton* button) {
        const QString id = button->property("page").toString();
        m_container->selectPage(id);
        syncSelection();
    });
    column->addWidget(switchRow);
    return box;
}

void InstanceChrome::setEmbedded(bool embedded)
{
    m_back->setVisible(embedded);
    m_popOut->setVisible(embedded);
}

bool InstanceChrome::pageVisible(const QString& id) const
{
    BasePage* page = m_container->getPage(id);
    return page && page->shouldDisplay();
}

int InstanceChrome::groupOf(const QString& id) const
{
    for (int i = 0; i < m_groups.size(); ++i)
        for (const Page& page : m_groups[i].pages)
            if (page.id == id)
                return i;
    return -1;
}

void InstanceChrome::refresh()
{
    if (!m_instance)
        return;
    m_icon->setPixmap(Library::roundedIcon(APPLICATION->icons()->getIcon(m_instance->iconKey()), 52, devicePixelRatioF()));
    m_name->setText(m_instance->name());
    // one plain sentence like the library's summary ("Fabric 1.21.4, 42h played"), no separator glyph
    const QString version = Library::versionLine(Library::summaryOf(*m_instance));
    const QString played = Library::playtimeText(*m_instance);
    m_details->setText(version.isEmpty() ? played : tr("%1, %2").arg(version, played));

    const bool running = m_instance->isRunning();
    m_launch->setVisible(!running);
    m_launchMenu->setVisible(!running);
    m_stop->setVisible(running);
    m_launch->setEnabled(m_instance->canLaunch());
    QMenu* menu = m_launchMenu->menu();
    menu->clear();
    m_instance->populateLaunchMenu(menu);
    m_launchMenu->setEnabled(m_instance->canLaunch() && !menu->isEmpty());

    for (const Group& group : m_groups) {
        bool any = false;
        for (const Page& page : group.pages)
            any = any || pageVisible(page.id);
        group.tab->setVisible(any);
    }
    m_switchFor = -1;  // the pages to show in the switch may have changed
    syncSelection();
}

void InstanceChrome::syncSelection()
{
    BasePage* current = m_container->selectedPage();
    const int group = current ? groupOf(current->id()) : -1;
    if (group < 0) {
        m_switch->parentWidget()->hide();
        return;
    }
    m_groups[group].lastPage = current->id();
    m_groups[group].tab->setChecked(true);
    rebuildSwitch(group, current->id());
}

void InstanceChrome::showGroup(int group)
{
    const Group& g = m_groups[group];
    QString target = pageVisible(g.lastPage) ? g.lastPage : QString();
    for (int i = 0; target.isEmpty() && i < g.pages.size(); ++i)
        if (pageVisible(g.pages[i].id))
            target = g.pages[i].id;
    if (!target.isEmpty())
        m_container->selectPage(target);
    syncSelection();
}

void InstanceChrome::rebuildSwitch(int group, const QString& current)
{
    if (m_switchFor != group) {
        m_switchFor = group;
        for (QAbstractButton* button : m_switchGroup->buttons()) {
            m_switchGroup->removeButton(button);
            button->deleteLater();
        }
        for (const Page& page : m_groups[group].pages) {
            if (!pageVisible(page.id))
                continue;
            auto* button = new QToolButton(m_switch);
            button->setObjectName(QStringLiteral("librarySegment"));
            button->setText(page.title);
            button->setCheckable(true);
            button->setAutoRaise(true);
            button->setFixedHeight(28);
            button->setProperty("page", page.id);
            m_switchGroup->addButton(button);
            m_switchLayout->addWidget(button);
        }
    }
    for (QAbstractButton* button : m_switchGroup->buttons())
        button->setChecked(button->property("page").toString() == current);
    m_switch->parentWidget()->setVisible(m_switchGroup->buttons().size() > 1);
}
