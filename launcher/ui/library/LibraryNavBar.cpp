// SPDX-License-Identifier: GPL-3.0-only

#include "LibraryNavBar.h"

#include <QAction>
#include <QActionGroup>
#include <QCoreApplication>
#include <QEvent>
#include <QIconEngine>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

#include "Application.h"
#include "settings/Setting.h"
#include "settings/SettingsObject.h"
#include "ui/themes/PickleColors.h"

namespace {

constexpr int NavIcon = 20;     // the mockup draws its 24 unit icons at 20 px
constexpr int LabelGap = 7;     // added to the style's own gap: 8 px between icon and label, like the mockup
constexpr int ButtonsGap = 12;  // between the last tool and the window buttons

QIcon libraryIcon(const char* name)
{
    return PickleColors::icon(QStringLiteral(":/themes/pickle/library/%1.svg").arg(QLatin1String(name)));
}

// the mockup's nav icons take the label color: muted, light on hover, the accent on the active page. Only our own
// monochrome icons; another icon theme keeps its colors.
QIcon navIcon(const QIcon& icon)
{
    return APPLICATION->settings()->get("IconTheme").toString() == QLatin1String("pickle") ? PickleColors::tinted(icon) : icon;
}

// an icon with transparent room on its right: the tool button puts its label after the whole pixmap
class GapIconEngine : public QIconEngine {
   public:
    explicit GapIconEngine(const QIcon& icon) : m_icon(icon) {}
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override
    {
        const int side = qMin(rect.height(), rect.width());
        m_icon.paint(painter, QRect(rect.left(), rect.top() + (rect.height() - side) / 2, side, side), Qt::AlignCenter, mode, state);
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return scaledPixmap(size, mode, state, 1.0); }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override
    {
        QPixmap pixmap(size * scale);
        pixmap.setDevicePixelRatio(scale);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        paint(&painter, QRect(QPoint(), size), mode, state);
        return pixmap;
    }
    QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override { return size; }
    QIconEngine* clone() const override { return new GapIconEngine(m_icon); }

   private:
    QIcon m_icon;
};

QIcon withLabelGap(const QIcon& icon)
{
    return QIcon(new GapIconEngine(icon));
}

QAction* actionNamed(QToolBar* bar, const char* name)
{
    for (auto* action : bar->actions())
        if (action->objectName() == QLatin1String(name))
            return action;
    return nullptr;
}

}  // namespace

LibraryNavPages setupLibraryNavBar(QMainWindow* window, QToolBar* bar, QWidget* windowButtons, QWidget* titleStrip)
{
    bar->setAllowedAreas(Qt::TopToolBarArea | Qt::LeftToolBarArea);
    bar->setMovable(false);                   // no drag grip; the Move button below places the bar
    bar->setProperty("windowCaption", true);  // its empty parts drag the window (WindowFrame)
    LibraryNavPages pages;
    pages.skinEditor = actionNamed(bar, "actionSkinEditor");
    // pages on the left keep their labels; the tools after the spacer are icons only, like the mockup
    bool tools = false;
    for (auto* action : bar->actions()) {
        if (action->isSeparator()) {
            bar->removeAction(action);
            continue;
        }
        if (tools) {
            action->setPriority(QAction::LowPriority);
        } else if (auto* widget = bar->widgetForAction(action); !qobject_cast<QToolButton*>(widget)) {
            tools = true;  // the spacer widget
            if (widget)
                widget->setProperty("windowCaption", true);
        } else {
            action->setIcon(withLabelGap(navIcon(action->icon())));
        }
    }
    QAction* first = bar->actions().value(0);

    auto* logo = new QLabel(bar);
    logo->setObjectName(QStringLiteral("navLogo"));
    logo->setPixmap(libraryIcon("logo").pixmap(32, 32));
    logo->setAlignment(Qt::AlignCenter);
    logo->setToolTip(APPLICATION->applicationDisplayName());
    logo->setProperty("windowCaption", true);
    bar->insertWidget(first, logo);
    // a pixmap does not follow the theme by itself: draw it again after an accent change has been applied
    QObject::connect(APPLICATION->settings(), &SettingsObject::SettingChanged, logo, [logo](const Setting& setting) {
        if (setting.id() == "PickleAccent")
            QTimer::singleShot(0, logo, [logo] { logo->setPixmap(libraryIcon("logo").pixmap(32, 32)); });
    });

    pages.library = new QAction(withLabelGap(navIcon(libraryIcon("view-cards"))), QObject::tr("Library"), bar);
    bar->insertAction(first, pages.library);

    pages.browse = new QAction(withLabelGap(navIcon(libraryIcon("search"))), QObject::tr("Browse"), bar);
    pages.browse->setToolTip(QObject::tr("Browse modpacks to install"));
    bar->insertAction(first, pages.browse);

    // one page at a time; the caller shows it
    auto* group = new QActionGroup(bar);
    QList<QAction*> navPages{ pages.library, pages.browse };
    if (pages.skinEditor)
        navPages << pages.skinEditor;
    for (auto* page : navPages) {
        page->setCheckable(true);
        group->addAction(page);
        if (auto* button = bar->widgetForAction(page))
            button->setProperty("navPage", true);  // drawn as checked (pickle.qss)
    }
    pages.library->setChecked(true);

    // the mockup's tools: Move, Settings, the account; Folders, Help, updates and the cat go into one More menu
    QAction* settings = actionNamed(bar, "actionSettings");
    if (settings) {
        pages.settings = settings;
        settings->setCheckable(true);
        group->addAction(settings);
        if (auto* button = bar->widgetForAction(settings))
            button->setProperty("navPage", true);
    }
    QAction* accounts = actionNamed(bar, "actionAccountsButton");
    auto* more = new QAction(navIcon(QIcon::fromTheme(QStringLiteral("pickle-more"), libraryIcon("more"))), QObject::tr("More"), bar);
    more->setPriority(QAction::LowPriority);
    auto* moreMenu = new QMenu(bar);
    for (const char* name : { "actionFoldersButton", "actionHelpButton", "actionCheckUpdate", "actionCAT" }) {
        if (QAction* action = actionNamed(bar, name)) {
            bar->removeAction(action);
            moreMenu->addAction(action);
        }
    }
    more->setMenu(moreMenu);
    pages.moreMenu = moreMenu;
    bar->insertAction(accounts, more);
    if (auto* button = qobject_cast<QToolButton*>(bar->widgetForAction(more)))
        button->setPopupMode(QToolButton::InstantPopup);

    auto* move = new QAction(bar);
    move->setPriority(QAction::LowPriority);  // icon only, also on top; the tooltip says what it does
    bar->insertAction(settings ? settings : more, move);
    QObject::connect(move, &QAction::triggered, window, [window, bar] {
        const bool top = window->toolBarArea(bar) != Qt::LeftToolBarArea;
        window->addToolBar(top ? Qt::LeftToolBarArea : Qt::TopToolBarArea, bar);
    });

    // the icon-only tools after the spacer are 40 px squares (pickle.qss)
    bool afterSpacer = false;
    for (auto* action : bar->actions()) {
        auto* widget = bar->widgetForAction(action);
        if (widget && widget->property("windowCaption").toBool() && widget != logo)
            afterSpacer = true;
        else if (afterSpacer && qobject_cast<QToolButton*>(widget))
            widget->setProperty("navTool", true);
    }

    // our title bar (Windows): the buttons sit at the end of the bar on top, in the strip over the library otherwise
    QAction* buttonsAction = nullptr;
    if (windowButtons) {
        auto* gap = new QWidget(bar);
        gap->setFixedSize(ButtonsGap, 1);
        gap->setProperty("windowCaption", true);
        bar->addWidget(gap);
        buttonsAction = bar->addWidget(windowButtons);
    }
    const auto placeButtons = [bar, titleStrip, buttonsAction] {
        const bool onTop = bar->isVisible() && bar->orientation() == Qt::Horizontal;
        if (buttonsAction)
            buttonsAction->setVisible(onTop);
        if (titleStrip)
            titleStrip->setVisible(!onTop);
    };

    // labels next to the icons on top, icons only on the left
    const auto applyOrientation = [bar, move, logo, placeButtons](Qt::Orientation orientation) {
        const bool horizontal = orientation == Qt::Horizontal;
        // the bar has no padding (Qt would apply one margin to all four sides); the logo carries the 16 px start
        logo->setContentsMargins(horizontal ? QMargins(16, 0, 14, 0) : QMargins(0, 0, 0, 14));
        bar->setToolButtonStyle(horizontal ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
        // the label gap only on top; on the left a square box keeps the icons centered
        bar->setIconSize(horizontal ? QSize(NavIcon + LabelGap, NavIcon) : QSize(NavIcon, NavIcon));
        move->setText(horizontal ? QObject::tr("Move Bar to the Left") : QObject::tr("Move Bar to the Top"));
        move->setIcon(navIcon(libraryIcon(horizontal ? "move-left" : "move-top")));
        // the style sheet picks its sizes by [orientation]; Qt does not re-polish on that change by itself
        for (auto* button : bar->findChildren<QToolButton*>(Qt::FindDirectChildrenOnly)) {
            button->style()->unpolish(button);
            button->style()->polish(button);
        }
        bar->style()->unpolish(bar);
        bar->style()->polish(bar);
        QEvent styleChange(QEvent::StyleChange);  // the bar's layout reads its margin (the padding) again
        QCoreApplication::sendEvent(bar, &styleChange);
        placeButtons();
    };
    QObject::connect(bar, &QToolBar::orientationChanged, bar, applyOrientation);
    QObject::connect(bar, &QToolBar::visibilityChanged, bar, placeButtons);
    applyOrientation(bar->orientation());
    if (settings)
        settings->setIcon(navIcon(settings->icon()));
    return pages;
}
