// SPDX-License-Identifier: GPL-3.0-only
#include "PickleThemeOptions.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QSpinBox>
#include <QToolButton>

#include "Application.h"
#include "PickleColors.h"
#include "settings/Setting.h"
#include "settings/SettingsObject.h"
#include "ui/library/LibraryShell.h"
#include "ui/themes/ThemeManager.h"

namespace PickleThemeOptions {

namespace {

QIcon swatch(const QColor& color, int size)
{
    QPixmap pixmap(size * 2, size * 2);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QColor(255, 255, 255, 40));
    painter.setBrush(color);
    painter.drawEllipse(QRectF(0.5, 0.5, size - 1, size - 1));
    return QIcon(pixmap);
}

void apply(const char* setting, const QString& value)
{
    auto settings = APPLICATION->settings();
    if (settings->get(setting).toString() == value)
        return;
    settings->set(setting, value);
    APPLICATION->themeManager()->applyCurrentlySelectedTheme();
}

}  // namespace

void applyLook(const QString& accent, const QString& tone)
{
    auto settings = APPLICATION->settings();
    if (settings->get("PickleAccent").toString() == accent && settings->get("PickleTone").toString() == tone)
        return;
    settings->set("PickleAccent", accent);
    settings->set("PickleTone", tone);
    APPLICATION->themeManager()->applyCurrentlySelectedTheme();
}

void addRows(QWidget* parent, QGridLayout* grid, int fieldColumn, int swatchSize)
{
    const int row = grid->rowCount();
    const int span = qMax(1, grid->columnCount() - fieldColumn);
    auto settings = APPLICATION->settings();

    // Accent Color: the swatches, then Custom... for any other color
    auto* accentLabel = new QLabel(QObject::tr("Accent Color:"), parent);
    auto* accentRow = new QWidget(parent);
    auto* accentLayout = new QHBoxLayout(accentRow);
    accentLayout->setContentsMargins(0, 0, 0, 0);
    accentLayout->setSpacing(4);
    auto* group = new QButtonGroup(accentRow);
    const QString current = QColor(settings->get("PickleAccent").toString()).name();
    bool known = false;
    for (const auto& choice : PickleColors::accents()) {
        auto* button = new QToolButton(accentRow);
        button->setObjectName(QStringLiteral("accentSwatch"));
        button->setCheckable(true);
        button->setAutoRaise(true);
        button->setIcon(swatch(choice.color, swatchSize));
        button->setIconSize(QSize(swatchSize, swatchSize));
        button->setToolTip(choice.name);
        button->setAccessibleName(choice.name);
        button->setProperty("accentId", choice.id);
        button->setChecked(choice.id == current);
        known |= choice.id == current;
        group->addButton(button);
        accentLayout->addWidget(button);
        QObject::connect(button, &QToolButton::clicked, accentRow, [id = choice.id] { apply("PickleAccent", id); });
    }
    auto* custom = new QToolButton(accentRow);
    custom->setText(QObject::tr("Custom..."));
    custom->setCheckable(true);
    custom->setChecked(!known);
    custom->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    if (!known)  // the swatch shows a color of your own only
        custom->setIcon(swatch(PickleColors::accent(), swatchSize - 4));
    group->addButton(custom);
    accentLayout->addWidget(custom);
    accentLayout->addStretch(1);
    QObject::connect(custom, &QToolButton::clicked, accentRow, [accentRow, custom, swatchSize] {
        const QColor color = QColorDialog::getColor(PickleColors::accent(), accentRow->window(), QObject::tr("Accent Color"));
        if (color.isValid()) {
            custom->setIcon(swatch(color, swatchSize - 4));
            apply("PickleAccent", color.name());
        }
    });

    // Background: the tone of the greys
    auto* toneLabel = new QLabel(QObject::tr("Background:"), parent);
    auto* tone = new QComboBox(parent);
    for (const auto& choice : PickleColors::tones())
        tone->addItem(swatch(choice.color, swatchSize - 4), choice.name, choice.id);
    tone->setCurrentIndex(qMax(0, tone->findData(settings->get("PickleTone").toString())));
    QObject::connect(tone, &QComboBox::currentIndexChanged, tone,
                     [tone](int index) { apply("PickleTone", tone->itemData(index).toString()); });

    // a change made elsewhere (the presets of the first-run setup) moves the pickers too
    QObject::connect(settings, &SettingsObject::SettingChanged, accentRow, [group, custom, tone, swatchSize](const Setting& setting) {
        if (setting.id() == "PickleAccent") {
            const QColor color(setting.get().toString());
            bool known = false;
            for (auto* button : group->buttons()) {
                if (button != custom && button->property("accentId").toString() == color.name()) {
                    button->setChecked(true);
                    known = true;
                }
            }
            custom->setChecked(!known);
            custom->setIcon(known ? QIcon() : swatch(color, swatchSize - 4));
        } else if (setting.id() == "PickleTone") {
            const QSignalBlocker blocker(tone);
            tone->setCurrentIndex(qMax(0, tone->findData(setting.get().toString())));
        }
    });

    grid->addWidget(accentLabel, row, 0);
    grid->addWidget(accentRow, row, fieldColumn, 1, span);
    grid->addWidget(toneLabel, row + 1, 0);
    grid->addWidget(tone, row + 1, fieldColumn, 1, span);

#ifdef Q_OS_WIN
    // our own title bar is a Windows thing; this keeps the system one (read once, when the window is built)
    auto* systemTitleBar = new QCheckBox(QObject::tr("Use System Title Bar (Needs Restart)"), parent);
    systemTitleBar->setChecked(settings->get("SystemTitleBar").toBool());
    QObject::connect(systemTitleBar, &QCheckBox::toggled, systemTitleBar,
                     [](bool checked) { APPLICATION->settings()->set("SystemTitleBar", checked); });
    grid->addWidget(systemTitleBar, row + 2, 0, 1, fieldColumn + span);
#endif

    // only the Pickle theme has these colors
    const QList<QWidget*> widgets = { accentLabel, accentRow, toneLabel, tone };
    const auto update = [widgets] {
        const bool pickle = APPLICATION->settings()->get("ApplicationTheme").toString() == QLatin1String("pickle");
        for (auto* widget : widgets)
            widget->setVisible(pickle);
    };
    update();
    QObject::connect(settings, &SettingsObject::SettingChanged, accentRow, [update](const Setting& setting) {
        if (setting.id() == "ApplicationTheme")
            update();
    });
}

void addLibraryRows(QWidget* parent, QGridLayout* grid, int fieldColumn)
{
    const int row = grid->rowCount();
    const int span = qMax(1, grid->columnCount() - fieldColumn);
    auto settings = APPLICATION->settings();

    auto* show = new QCheckBox(QObject::tr("Show Jump In"), parent);
    show->setToolTip(QObject::tr("The instances played last, above the library"));
    show->setChecked(settings->get("LibraryJumpIn").toBool());
    auto* countLabel = new QLabel(QObject::tr("Jump In Cards:"), parent);
    auto* count = new QSpinBox(parent);
    count->setRange(1, LibraryShell::MaxJumpInCards);
    count->setValue(settings->get("LibraryJumpInCount").toInt());
    countLabel->setEnabled(show->isChecked());
    count->setEnabled(show->isChecked());

    QObject::connect(show, &QCheckBox::toggled, show, [countLabel, count](bool checked) {
        APPLICATION->settings()->set("LibraryJumpIn", checked);
        countLabel->setEnabled(checked);
        count->setEnabled(checked);
    });
    QObject::connect(count, &QSpinBox::valueChanged, count, [](int value) { APPLICATION->settings()->set("LibraryJumpInCount", value); });

    grid->addWidget(show, row, 0, 1, fieldColumn + span);
    grid->addWidget(countLabel, row + 1, 0);
    grid->addWidget(count, row + 1, fieldColumn, 1, span, Qt::AlignLeft);
}

}  // namespace PickleThemeOptions
