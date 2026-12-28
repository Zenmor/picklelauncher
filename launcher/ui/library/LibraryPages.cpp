// SPDX-License-Identifier: GPL-3.0-only

#include "LibraryPages.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QListView>
#include <QPushButton>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include "Application.h"
#include "BuildConfig.h"
#include "minecraft/auth/AccountList.h"
#include "settings/SettingsObject.h"
#include "ui/dialogs/NewInstanceDialog.h"
#include "ui/dialogs/skins/SkinManageDialog.h"
#include "ui/library/DialogHost.h"
#include "ui/pages/BasePageProvider.h"
#include "ui/pages/instance/OtherLogsPage.h"
#include "ui/themes/PickleColors.h"
#include "ui/widgets/PageContainer.h"

namespace {

QFont sized(const QFont& base, int pixels, QFont::Weight weight = QFont::Normal)
{
    QFont f(base);
    f.setPixelSize(pixels);
    f.setWeight(weight);
    return f;
}

// the library's header: 22 px title, a muted line under it, buttons on the right (pickle.qss: #libraryHeader)
QWidget* pageHeader(QWidget* page, const QString& title, QLabel** summary, QHBoxLayout** buttons)
{
    auto* header = new QWidget(page);
    header->setObjectName(QStringLiteral("libraryHeader"));
    auto* layout = new QHBoxLayout(header);
    layout->setContentsMargins(28, 18, 28, 14);
    layout->setSpacing(12);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(2);
    auto* titleLabel = new QLabel(title, header);
    titleLabel->setObjectName(QStringLiteral("libraryTitle"));
    QFont titleFont = sized(page->font(), 22, QFont::Bold);
    titleFont.setLetterSpacing(QFont::AbsoluteSpacing, -0.22);
    titleLabel->setFont(titleFont);
    titles->addWidget(titleLabel);
    *summary = new QLabel(header);
    (*summary)->setForegroundRole(QPalette::PlaceholderText);
    (*summary)->setFont(sized(page->font(), 13));
    titles->addWidget(*summary);
    layout->addLayout(titles, 1);
    *buttons = layout;
    return header;
}

}  // namespace

// ---------------------------------------------------------------- Browse

BrowsePage::BrowsePage(std::function<void(InstanceTask*)> install, QWidget* parent) : QWidget(parent), m_install(std::move(install))
{
    setObjectName(QStringLiteral("libraryShell"));
    setProperty(DialogHost::KeepDialogs, true);  // the store is a dialog shown as the page itself
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);
    QLabel* summary = nullptr;
    QHBoxLayout* buttons = nullptr;
    m_layout->addWidget(pageHeader(this, tr("Browse"), &summary, &buttons));
    summary->hide();  // the title says it all; a line under it only repeated it
}

void BrowsePage::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (!m_store)
        createStore();  // the store pages load their lists when they are first shown, so not at start-up
}

void BrowsePage::createStore()
{
    const QString group = APPLICATION->settings()->get("LastUsedGroupForNewInstance").toString();
    m_store = new NewInstanceDialog(group, {}, { { QStringLiteral("pickle-browse"), QStringLiteral("1") } }, this);
    m_store->setWindowFlags(Qt::Widget);  // a page, not a window
    m_store->setObjectName(QStringLiteral("browseStore"));
    // the dialog polished its widgets in its constructor, before it had this name: polish the store list again so the
    // #browseStore rules (a flat sidebar like Settings) apply
    for (auto* container : m_store->findChildren<PageContainer*>()) {
        for (auto* list : container->findChildren<QListView*>(Qt::FindDirectChildrenOnly)) {
            list->style()->unpolish(list);
            list->style()->polish(list);
        }
    }
    m_store->setContentsMargins(19, 0, 19, 12);
    m_layout->addWidget(m_store, 1);
    // Install accepts the dialog and Esc rejects it; both hide it, a page stays
    connect(m_store, &QDialog::finished, this, [this](int result) {
        if (result == QDialog::Accepted) {
            APPLICATION->settings()->set("LastUsedGroupForNewInstance", m_store->instGroup());
            if (InstanceTask* task = m_store->extractTask())
                m_install(task);
        }
        m_store->show();
    });
    m_store->show();
}

// ---------------------------------------------------------------- Settings

namespace {

/** What the pages of Settings only show with Show Advanced Settings: { inside this, these }, by object name. */
struct AdvancedWidgets {
    const char* parent;
    QStringList names;
};

void showAdvancedWidgets(QWidget* pages, bool advanced)
{
    static const QList<AdvancedWidgets> all{
        { "LauncherPage",
          { "userInterfaceBox", "updateIntervalLabel", "updateIntervalSpinBox", "labelModsDir", "modsDirTextBox", "modsDirBrowseBtn",
            "labelIconsDir", "iconsDirTextBox", "iconsDirBrowseBtn", "labelJavaDir", "javaDirTextBox", "javaDirBrowseBtn", "labelSkinsDir",
            "skinsDirTextBox", "skinsDirBrowseBtn", "downloadsDirWatchRecursiveCheckBox", "downloadsDirMoveCheckBox", "metadataEnableBtn",
            "modpackUpdatePromptBtn" } },
        { "AppearanceWidget", { "settingsBox", "previewBox" } },
        { "MinecraftSettingsWidget", { "consoleSettingsBox" } },
        { "JavaSettingsWidget", { "javaInstallationGroupBox", "javaArgumentsGroupBox" } },
        { "memoryGroupBox", { "labelMinMem", "minMemSpinBox", "label", "label_2", "label_11", "permGenSpinBox", "label_3" } },
    };
    constexpr auto HiddenHere = "pickleAdvanced";
    for (const auto& [parentName, names] : all) {
        for (auto* parent : pages->findChildren<QWidget*>()) {
            if (parent->objectName() != QLatin1String(parentName) && !parent->inherits(parentName))
                continue;
            for (const auto& name : names) {
                auto* widget = parent->findChild<QWidget*>(name);
                if (!widget)
                    continue;
                // a widget its page hides for a reason of its own stays hidden
                if (!advanced && !widget->isHidden()) {
                    widget->setProperty(HiddenHere, true);
                    widget->hide();
                } else if (advanced && widget->property(HiddenHere).toBool()) {
                    widget->setProperty(HiddenHere, false);
                    widget->show();
                }
            }
        }
    }
    // these are alone on their page then: at the top, not as high as the page
    for (const auto* name : { "themingBox", "memoryGroupBox" }) {
        if (auto* box = pages->findChild<QWidget*>(name))
            box->parentWidget()->layout()->setAlignment(box, advanced ? Qt::Alignment() : Qt::AlignTop);
    }
    // the list of Java installations
    if (auto* java = pages->findChild<QWidget*>("JavaPage")) {
        if (auto* tabs = java->findChild<QTabWidget*>("tabWidget")) {
            tabs->setTabVisible(1, advanced);
            tabs->tabBar()->setVisible(advanced && BuildConfig.JAVA_DOWNLOADER_ENABLED);
        }
    }
}

}  // namespace

SettingsPage::SettingsPage(QWidget* parent) : QWidget(parent)
{
    setObjectName(
        QStringLiteral("settingsPage"));  // set before the pages exist: Qt caches a widget's style rules when it is first polished
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);
    QLabel* summary = nullptr;
    QHBoxLayout* buttons = nullptr;
    m_layout->addWidget(pageHeader(this, tr("Settings"), &summary, &buttons));
    summary->hide();
    auto* advanced = new QCheckBox(tr("Show Advanced Settings"), this);
    advanced->setChecked(APPLICATION->settings()->get("ShowAdvancedSettings").toBool());
    connect(advanced, &QCheckBox::toggled, this, [this](bool on) {
        APPLICATION->settings()->set("ShowAdvancedSettings", on);
        if (m_container) {
            m_container->refreshContainer();
            showAdvancedWidgets(m_container, on);
        }
    });
    buttons->addWidget(advanced, 0, Qt::AlignVCenter);
}

void SettingsPage::open(const QString& pageId)
{
    if (!m_container) {
        BasePageProvider* provider = APPLICATION->globalSettingsProvider();
        if (!provider)
            return;
        emit APPLICATION->globalSettingsAboutToOpen();  // instance windows save their own settings first
        m_container = new PageContainer(provider, pageId, this);
        m_container->setObjectName(QStringLiteral("settingsContainer"));  // pickle.qss styles the sidebar and the section panels
        m_container->setContentsMargins(19, 0, 19, 12);
        m_layout->addWidget(m_container, 1);
        showAdvancedWidgets(m_container, APPLICATION->settings()->get("ShowAdvancedSettings").toBool());
        m_changed = false;
        // leaving without a change needs no "settings applied" (it reloads the instance list); the container's life ends with the pages
        connect(APPLICATION->settings(), &SettingsObject::SettingChanged, m_container, [this] { m_changed = true; });
        return;
    }
    m_container->selectPage(pageId);
}

bool SettingsPage::leave()
{
    if (!m_container)
        return true;
    {
        SettingsObject::Lock lock(APPLICATION->settings());  // one save to disk for all pages, like the dialog
        if (!m_container->prepareToClose())
            return false;
    }
    // built again next time, so every page reads the settings as they are then
    m_container->deleteLater();
    m_container = nullptr;
    if (m_changed)
        emit APPLICATION->globalSettingsApplied();
    return true;
}

// ---------------------------------------------------------------- Launcher Logs

LogsPage::LogsPage(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("settingsPage"));  // the log page's panels look like the settings pages
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);
    QLabel* summary = nullptr;
    QHBoxLayout* buttons = nullptr;
    m_layout->addWidget(pageHeader(this, tr("Launcher Logs"), &summary, &buttons));
    summary->hide();
    auto* close = new QPushButton(tr("Close"), this);
    close->setObjectName(QStringLiteral("libraryAddInstance"));  // the header's secondary button
    close->setCursor(Qt::PointingHandCursor);
    connect(close, &QPushButton::clicked, this, &LogsPage::closeRequested);
    buttons->addWidget(close, 0, Qt::AlignVCenter);
}

void LogsPage::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (event->spontaneous())
        return;
    if (!m_logs) {
        m_logs = new OtherLogsPage(QStringLiteral("launcher-logs"), tr("Launcher Logs"), QStringLiteral("Launcher-Logs"), nullptr, this);
        m_logs->setContentsMargins(28, 0, 28, 16);  // in line with the header
        m_layout->addWidget(m_logs, 1);
    }
    m_logs->opened();  // reads the folder again
}

void LogsPage::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    if (m_logs && !event->spontaneous())
        m_logs->closed();
}

// ---------------------------------------------------------------- Skin Editor

SkinEditorPage::SkinEditorPage(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("libraryShell"));
    setProperty(DialogHost::KeepDialogs, true);  // the skin dialog is shown as the page itself
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);
    QLabel* summary = nullptr;
    QHBoxLayout* buttons = nullptr;
    m_layout->addWidget(pageHeader(this, tr("Skin Editor"), &summary, &buttons));
    m_account = summary;  // which account the skin belongs to (rebuild)
    m_message = new QLabel(this);
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setForegroundRole(QPalette::PlaceholderText);
    m_message->setFont(sized(font(), 14));
    m_message->hide();
    m_layout->addWidget(m_message, 1);
}

void SkinEditorPage::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    rebuild();  // the default account may have changed since the last visit, and the dialog reads the skin list once
}

void SkinEditorPage::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    if (!event->spontaneous())  // not when the whole window is minimized
        release();
}

void SkinEditorPage::release()
{
    if (!m_editor)
        return;
    m_layout->removeWidget(m_editor);
    m_editor->hide();
    m_editor->deleteLater();  // the preview's frame buffers go with it
    m_editor = nullptr;
}

void SkinEditorPage::rebuild()
{
    release();
    const auto account = APPLICATION->accounts()->defaultAccount();
    if (!account || account->isActive() || account->accountType() == AccountType::Offline) {
        m_account->hide();
        m_message->setText(tr("Skins need a Microsoft account that is signed in and not busy."));
        m_message->show();
        return;
    }
    m_account->setText(tr("Account: %1").arg(account->profileName()));
    m_account->show();
    m_message->hide();
    m_editor = new SkinManageDialog(this, account);
    m_editor->setWindowFlags(Qt::Widget);  // a page, not a window
    m_editor->setObjectName(QStringLiteral("skinEditor"));
    m_editor->setContentsMargins(19, 0, 19, 12);
    if (auto* box = m_editor->findChild<QDialogButtonBox*>(QStringLiteral("buttonBox"))) {
        // a page is left through the nav bar: Apply uploads the skin, there is nothing to cancel
        if (auto* cancel = box->button(QDialogButtonBox::Cancel))
            cancel->hide();
        if (auto* ok = box->button(QDialogButtonBox::Ok))
            ok->setText(tr("Apply"));
    }
    // the skin list paints like the cape list (a card, the accent border when selected): the style sheet does that, the dialog's own
    // delegate (the instance view's) draws a name box instead; renaming a skin still uses the default editor
    if (auto* skins = m_editor->findChild<QListView*>(QStringLiteral("listView")))
        skins->setItemDelegate(new QStyledItemDelegate(skins));
    // the three import buttons side by side instead of stacked
    if (auto* url = m_editor->findChild<QPushButton*>(QStringLiteral("urlBtn"))) {
        auto* user = m_editor->findChild<QPushButton*>(QStringLiteral("userBtn"));
        auto* file = m_editor->findChild<QPushButton*>(QStringLiteral("fileBtn"));
        auto* box = url->parentWidget() ? qobject_cast<QBoxLayout*>(url->parentWidget()->layout()) : nullptr;
        if (user)
            user->setText(tr("Import User"));  // the .ui says "Import user", beside "Import URL" and "Import File"
        if (user && file && box && box->indexOf(user) >= 0 && box->indexOf(file) >= 0) {
            const int at = box->indexOf(url);
            auto* row = new QHBoxLayout;
            row->setSpacing(8);
            for (auto* button : { url, user, file }) {
                box->removeWidget(button);
                row->addWidget(button, 1);
            }
            box->insertLayout(at, row);
        }
    }
    // Apply accepts the dialog (and so hides it), Esc or a failed upload rejects it: either way the page shows a fresh editor again
    connect(m_editor, &QDialog::finished, this, [this] {
        QTimer::singleShot(0, this, [this] {
            if (isVisible())
                rebuild();
        });
    });
    m_layout->addWidget(m_editor, 1);
    m_editor->show();
}
