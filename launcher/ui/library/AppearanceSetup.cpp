// SPDX-License-Identifier: GPL-3.0-only
#include "AppearanceSetup.h"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QFrame>
#include <QGraphicsBlurEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QPainter>
#include <QPair>
#include <QPixmap>
#include <QPushButton>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include "Application.h"
#include "settings/Setting.h"
#include "settings/SettingsObject.h"
#include "ui/themes/PickleColors.h"
#include "ui/themes/PickleThemeOptions.h"

namespace {

// ids of PickleColors::accents() and PickleColors::tones()
struct Preset {
    const char* name;
    const char* accent;
    const char* tone;
};

const Preset Presets[] = {
    { QT_TRANSLATE_NOOP("AppearanceSetup", "Pickle"), "#5bd67a", "graphite" },
    { QT_TRANSLATE_NOOP("AppearanceSetup", "Ocean"), "#5aa9f5", "slate" },
    { QT_TRANSLATE_NOOP("AppearanceSetup", "Dusk"), "#8f86f7", "midnight" },
    { QT_TRANSLATE_NOOP("AppearanceSetup", "Sunset"), "#f5a04e", "stone" },
    { QT_TRANSLATE_NOOP("AppearanceSetup", "Blossom"), "#f27cb5", "neutral" },
};

QColor colorOf(const QList<PickleColors::Choice>& choices, const QString& id)
{
    for (const auto& choice : choices)
        if (choice.id == id)
            return choice.color;
    return {};
}

const QSize PreviewSize(112, 68);

// a small picture of the window in this look: its background, a nav bar, a card and a launch button in the accent color
QIcon presetPreview(const QColor& accent, const QColor& tone, const QSize& size)
{
    QPixmap pixmap(size * 2);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF all(0.5, 0.5, size.width() - 1, size.height() - 1);
    painter.setPen(QColor(255, 255, 255, 40));
    painter.setBrush(tone);
    painter.drawRoundedRect(all, 7, 7);
    painter.setPen(Qt::NoPen);
    painter.setBrush(accent);
    painter.drawRoundedRect(QRectF(9, 9, 14, 8), 3, 3);  // the active nav tab
    painter.setBrush(QColor(255, 255, 255, 38));
    painter.drawRoundedRect(QRectF(28, 11, 22, 4), 2, 2);  // the other tabs
    painter.drawRoundedRect(QRectF(54, 11, 22, 4), 2, 2);
    painter.setBrush(tone.lighter(135));
    painter.drawRoundedRect(QRectF(9, 26, size.width() - 18, 36), 5, 5);  // an instance card
    painter.setBrush(QColor(255, 255, 255, 70));
    painter.drawRoundedRect(QRectF(16, 34, 34, 5), 2.5, 2.5);
    painter.setBrush(QColor(255, 255, 255, 38));
    painter.drawRoundedRect(QRectF(16, 44, 24, 4), 2, 2);
    painter.setBrush(accent);
    painter.drawRoundedRect(QRectF(size.width() - 42, 40, 26, 14), 4, 4);  // Launch
    return QIcon(pixmap);
}

// the Top and Side pictures share the row and fill it: the card is 760 wide with 36 px margins
const QSize MenuBarPreviewSize(324, 186);

// a picture of the window with its menu bar across the top or down the left side, in the current look
// (drawn in a 112 wide space like the presets and scaled up to the size)
QIcon menuBarPreview(bool side, const QColor& accent, const QColor& tone, const QSize& size)
{
    QPixmap pixmap(size * 2);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal scale = size.width() / 112.0;
    painter.scale(scale, scale);
    const QSizeF space(112, size.height() / scale);
    QPen outline(QColor(255, 255, 255, 40), 2);
    outline.setCosmetic(true);
    painter.setPen(outline);
    painter.setBrush(tone);
    painter.drawRoundedRect(QRectF(0.5, 0.5, space.width() - 1, space.height() - 1), 7, 7);
    painter.setPen(Qt::NoPen);
    const QColor gray(255, 255, 255, 38);
    if (side) {
        painter.setBrush(tone.lighter(135));
        painter.drawRoundedRect(QRectF(5, 5, 16, space.height() - 10), 4, 4);  // the bar
        painter.setBrush(accent);
        painter.drawRoundedRect(QRectF(9, 11, 8, 8), 2.5, 2.5);
        painter.setBrush(gray);
        painter.drawRoundedRect(QRectF(9, 24, 8, 8), 2.5, 2.5);
        painter.drawRoundedRect(QRectF(9, 37, 8, 8), 2.5, 2.5);
        painter.setBrush(tone.lighter(135));
        painter.drawRoundedRect(QRectF(27, 9, space.width() - 36, space.height() - 18), 5, 5);  // the content
    } else {
        painter.setBrush(tone.lighter(135));
        painter.drawRoundedRect(QRectF(5, 5, space.width() - 10, 16), 4, 4);  // the bar
        painter.setBrush(accent);
        painter.drawRoundedRect(QRectF(10, 9, 16, 8), 3, 3);
        painter.setBrush(gray);
        painter.drawRoundedRect(QRectF(31, 11, 20, 4), 2, 2);
        painter.drawRoundedRect(QRectF(56, 11, 20, 4), 2, 2);
        painter.setBrush(tone.lighter(135));
        painter.drawRoundedRect(QRectF(9, 27, space.width() - 18, space.height() - 36), 5, 5);  // the content
    }
    return QIcon(pixmap);
}

}  // namespace

void AppearanceSetup::showIfNeeded(QWidget* shell)
{
    if (!shell || !shell->window() || shell->window() == shell || APPLICATION->settings()->get("AppearanceSetupDone").toBool())
        return;
    auto* setup = new AppearanceSetup(shell, shell->window());
    setup->show();
    setup->raise();
}

AppearanceSetup::AppearanceSetup(QWidget* shell, QWidget* window) : QWidget(window)
{
    setObjectName(QStringLiteral("appearanceSetup"));
    setGeometry(window->rect());
    window->installEventFilter(this);

    // everything behind the card is blurred: the library, and the menu bar and the status bar, which sit beside it in the window
    m_blurred << shell;
    if (auto* mainWindow = qobject_cast<QMainWindow*>(window)) {
        if (auto* status = mainWindow->findChild<QStatusBar*>(QString(), Qt::FindDirectChildrenOnly))
            m_blurred << status;
        for (auto* bar : mainWindow->findChildren<QToolBar*>(QString(), Qt::FindDirectChildrenOnly))
            m_blurred << bar;
    }
    for (const auto& widget : std::as_const(m_blurred)) {
        auto* blur = new QGraphicsBlurEffect(widget);
        blur->setBlurRadius(8);
        blur->setBlurHints(QGraphicsBlurEffect::PerformanceHint);
        widget->setGraphicsEffect(blur);
    }

    auto* card = new QFrame(this);
    card->setObjectName(QStringLiteral("appearanceSetupCard"));
    card->setFixedWidth(760);
    auto* column = new QVBoxLayout(card);
    column->setContentsMargins(36, 32, 36, 30);
    column->setSpacing(8);

    auto* title = new QLabel(tr("Set Up Pickle Launcher"), card);  // a plain title, no welcome cheer
    title->setObjectName(QStringLiteral("appearanceSetupTitle"));  // sized by pickle.qss like the rest of the card
    column->addWidget(title);
    column->addSpacing(10);

    // the steps are shown one at a time, with Back and Next; the window cannot be closed before the last one
    m_looks = new QWidget(card);
    auto* looks = new QVBoxLayout(m_looks);
    looks->setContentsMargins(0, 0, 0, 0);
    looks->setSpacing(6);

    auto* intro = new QLabel(tr("Pick how the launcher looks."), m_looks);
    intro->setWordWrap(true);
    looks->addWidget(intro);
    looks->addSpacing(18);

    auto* form = new QWidget(m_looks);
    auto* grid = new QGridLayout(form);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(20);
    grid->setColumnStretch(1, 1);
    PickleThemeOptions::addRows(form, grid, 1, 24);
    if (auto* background = form->findChild<QComboBox*>()) {
        background->setMinimumHeight(42);
        background->setIconSize(QSize(22, 22));
    }
    if (auto* systemTitleBar = form->findChild<QCheckBox*>())  // needs a restart: it stays in Settings > Appearance
        systemTitleBar->hide();
    looks->addWidget(form);
    looks->addSpacing(22);
    addPresets(m_looks, looks);
    looks->addSpacing(24);

    m_next = new QPushButton(tr("Next"), m_looks);
    m_next->setObjectName(QStringLiteral("libraryPrimary"));
    m_next->setDefault(true);
    m_next->setCursor(Qt::PointingHandCursor);
    m_next->setMinimumSize(120, 42);
    connect(m_next, &QPushButton::clicked, this, [this] { showStep(true); });
    auto* lookButtons = new QHBoxLayout;
    lookButtons->addStretch(1);
    lookButtons->addWidget(m_next);
    looks->addLayout(lookButtons);
    column->addWidget(m_looks);

    m_end = new QWidget(card);
    auto* end = new QVBoxLayout(m_end);
    end->setContentsMargins(0, 0, 0, 0);
    end->setSpacing(6);

    auto* where = new QLabel(tr("Pick where the menu bar sits."), m_end);
    where->setWordWrap(true);
    end->addWidget(where);
    end->addSpacing(14);
    addMenuBar(m_end, end, window);
    end->addSpacing(22);

    // no "You're all set!": Done says that; the two notes tell where to change it later
    for (const QString& note : { tr("You can change the colors anytime in Settings > Appearance."),
                                 tr("The Move button in the menu bar changes where it sits later.") }) {
        auto* later = new QLabel(note, m_end);
        later->setWordWrap(true);
        later->setForegroundRole(QPalette::PlaceholderText);
        end->addWidget(later);
    }
    end->addSpacing(24);

    auto* back = new QPushButton(tr("Back"), m_end);
    back->setCursor(Qt::PointingHandCursor);
    back->setMinimumSize(120, 42);
    connect(back, &QPushButton::clicked, this, [this] { showStep(false); });
    m_finish = new QPushButton(tr("Done"), m_end);
    m_finish->setObjectName(QStringLiteral("libraryPrimary"));
    m_finish->setDefault(true);
    m_finish->setCursor(Qt::PointingHandCursor);
    m_finish->setMinimumSize(120, 42);
    connect(m_finish, &QPushButton::clicked, this, &AppearanceSetup::finish);
    auto* endButtons = new QHBoxLayout;
    endButtons->addWidget(back);
    endButtons->addStretch(1);
    endButtons->addWidget(m_finish);
    end->addLayout(endButtons);
    column->addWidget(m_end);
    m_end->hide();

    for (auto* button : card->findChildren<QToolButton*>())  // the Custom... button must not be cut
        if (!button->text().isEmpty())
            button->setMinimumWidth(button->sizeHint().width());

    // the card sits in a row of its own: a vertical layout with an aligned item asks for the height at the full window width, and the
    // wrapped text would then not fit
    auto* centered = new QHBoxLayout;
    centered->addStretch(1);
    centered->addWidget(card);
    centered->addStretch(1);
    auto* outer = new QVBoxLayout(this);
    outer->addStretch(1);
    outer->addLayout(centered);
    outer->addStretch(1);
    m_next->setFocus();
}

// a row of looks under the pickers, each a small preview of the window: each sets the accent color and the background together
void AppearanceSetup::addPresets(QWidget* parent, QVBoxLayout* column)
{
    const auto accents = PickleColors::accents();
    const auto tones = PickleColors::tones();
    auto settings = APPLICATION->settings();

    auto* line = new QFrame(parent);
    line->setFrameShape(QFrame::HLine);
    line->setObjectName(QStringLiteral("appearanceSetupLine"));
    column->addWidget(line);
    column->addSpacing(12);
    column->addWidget(new QLabel(tr("Presets"), parent));
    column->addSpacing(6);

    auto* row = new QWidget(parent);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    QList<QToolButton*> buttons;
    for (const auto& preset : Presets) {
        const QString accent = QString::fromLatin1(preset.accent);
        const QString tone = QString::fromLatin1(preset.tone);
        auto* button = new QToolButton(row);
        button->setObjectName(QStringLiteral("appearanceSetupPreset"));
        button->setText(tr(preset.name));
        button->setIcon(presetPreview(colorOf(accents, accent), colorOf(tones, tone), PreviewSize));
        button->setIconSize(PreviewSize);
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setProperty("accent", accent);
        button->setProperty("tone", tone);
        layout->addWidget(button);
        buttons << button;
    }
    layout->addStretch(1);

    // the checked preset is the one that matches the colors now, also after the pickers above changed them
    const auto refresh = [buttons, settings] {
        const QString accent = QColor(settings->get("PickleAccent").toString()).name();
        const QString tone = settings->get("PickleTone").toString();
        for (auto* button : buttons)
            button->setChecked(button->property("accent").toString() == accent && button->property("tone").toString() == tone);
    };
    for (auto* button : buttons)
        connect(button, &QToolButton::clicked, this, [button, refresh] {
            PickleThemeOptions::applyLook(button->property("accent").toString(), button->property("tone").toString());
            refresh();
        });
    connect(settings, &SettingsObject::SettingChanged, row, [refresh](const Setting& setting) {
        if (setting.id() == "PickleAccent" || setting.id() == "PickleTone")
            refresh();
    });
    refresh();
    column->addWidget(row);
}

// Top (the default) or Side: the main toolbar's area, the same move as the bar's own Move button
void AppearanceSetup::addMenuBar(QWidget* parent, QVBoxLayout* column, QWidget* window)
{
    auto* mainWindow = qobject_cast<QMainWindow*>(window);
    auto* bar = mainWindow ? mainWindow->findChild<QToolBar*>(QStringLiteral("mainToolBar")) : nullptr;
    if (!bar)
        return;
    const bool onSide = mainWindow->toolBarArea(bar) == Qt::LeftToolBarArea;

    auto* row = new QWidget(parent);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    auto* group = new QButtonGroup(row);
    auto settings = APPLICATION->settings();
    QList<QPair<QToolButton*, bool>> buttons;
    for (const bool side : { false, true }) {
        auto* button = new QToolButton(row);
        button->setObjectName(QStringLiteral("appearanceSetupPreset"));
        button->setText(side ? tr("Side") : tr("Top"));
        button->setToolTip(side ? tr("Icons only, down the left side") : tr("Icons with labels, across the top"));
        button->setIconSize(MenuBarPreviewSize);
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        button->setCheckable(true);
        button->setChecked(side == onSide);
        button->setCursor(Qt::PointingHandCursor);
        group->addButton(button);
        layout->addWidget(button);
        buttons.append({ button, side });
        connect(button, &QToolButton::clicked, this,
                [mainWindow, bar, side] { mainWindow->addToolBar(side ? Qt::LeftToolBarArea : Qt::TopToolBarArea, bar); });
    }
    column->addWidget(row);

    // the pictures show the colors chosen on the first step
    const auto refresh = [buttons, settings] {
        const QColor accent(settings->get("PickleAccent").toString());
        const QColor tone = colorOf(PickleColors::tones(), settings->get("PickleTone").toString());
        for (const auto& [button, side] : buttons)
            button->setIcon(menuBarPreview(side, accent, tone, MenuBarPreviewSize));
    };
    connect(settings, &SettingsObject::SettingChanged, row, [refresh](const Setting& setting) {
        if (setting.id() == "PickleAccent" || setting.id() == "PickleTone")
            refresh();
    });
    refresh();
}

void AppearanceSetup::showStep(bool last)
{
    m_looks->setVisible(!last);
    m_end->setVisible(last);
    (last ? m_finish : m_next)->setFocus();
}

void AppearanceSetup::finish()
{
    APPLICATION->settings()->set("AppearanceSetupDone", true);
    for (const auto& widget : std::as_const(m_blurred))
        if (widget)
            widget->setGraphicsEffect(nullptr);
    if (parentWidget())
        parentWidget()->removeEventFilter(this);
    hide();
    deleteLater();
}

bool AppearanceSetup::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == parentWidget() && event->type() == QEvent::Resize)
        setGeometry(parentWidget()->rect());
    return QWidget::eventFilter(watched, event);
}

void AppearanceSetup::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.fillRect(rect(), QColor(0, 0, 0, 150));
}

void AppearanceSetup::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape && m_end->isVisible())
        finish();
    else
        QWidget::keyPressEvent(event);
}
