// SPDX-License-Identifier: GPL-3.0-only
#include "PickleTheme.h"

#include <QApplication>
#include <QFont>
#include <QFontDatabase>
#include <QObject>

#include "Application.h"
#include "PickleColors.h"

void PickleTheme::apply(bool initial)
{
    PickleColors::load();         // the accent and tone settings, used by colorScheme() and appStyleSheet()
    FusionTheme::apply(initial);  // sets the style, which resets the font: Inter comes after it
    // Inter, the mockup's typeface, shipped with the theme (SIL OFL, fonts/OFL.txt). Loaded once.
    static const bool loaded = [] {
        bool ok = true;
        for (const auto* weight : { "Regular", "Medium", "SemiBold", "Bold" })
            ok &= QFontDatabase::addApplicationFont(QStringLiteral(":/themes/pickle/fonts/Inter-%1.ttf").arg(QLatin1String(weight))) != -1;
        return ok;
    }();
    if (!loaded)
        return;
    QFont font = QApplication::font();
    font.setFamilies({ QStringLiteral("Inter") });
    // Windows hints fonts to whole pixels by default (GDI-like, thinner and wider spaced); unhinted text matches
    // the browser rendering of the mockup
    font.setHintingPreference(QFont::PreferNoHinting);
    QApplication::setFont(font);
    // On a switch in Settings the style sheet polished the widgets that exist already while the font in between
    // was set (ThemeManager resets it before each theme), so they lost the unhinting: polish them again.
    if (!initial) {
        APPLICATION->setStyleSheet(QString());
        APPLICATION->setStyleSheet(appStyleSheet());
    }
}

QString PickleTheme::id()
{
    return "pickle";
}

QString PickleTheme::name()
{
    return QObject::tr("Pickle");
}

QString PickleTheme::tooltip()
{
    return "";
}

QPalette PickleTheme::colorScheme()
{
    // The mockup's colors, like pickle.qss; PickleColors::map() turns them into the user's accent and tone.
    using PickleColors::map;
    const QColor window = map(QColor(0x11, 0x13, 0x15));
    const QColor base = map(QColor(0x1a, 0x1d, 0x20));
    const QColor raised = map(QColor(0x26, 0x2a, 0x2f));
    const QColor text = map(QColor(0xe8, 0xea, 0xed));
    const QColor accent = PickleColors::accent();

    QPalette p;
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, raised);
    p.setColor(QPalette::ToolTipBase, raised);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, raised);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, QColor(0xff, 0x6b, 0x6b));
    p.setColor(QPalette::Link, accent);
    p.setColor(QPalette::LinkVisited, accent.darker(120));
    // The instance grid paints its selection with Highlight, so it stays a muted green with light text.
    p.setColor(QPalette::Highlight, map(QColor(0x2a, 0x5b, 0x3c)));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::PlaceholderText, map(QColor(0x8a, 0x91, 0x9a)));
    p.setColor(QPalette::Light, map(QColor(0x3a, 0x3f, 0x47)));
    p.setColor(QPalette::Midlight, map(QColor(0x31, 0x35, 0x3c)));
    p.setColor(QPalette::Mid, map(QColor(0x2b, 0x2f, 0x35)));
    p.setColor(QPalette::Dark, map(QColor(0x10, 0x12, 0x15)));
    p.setColor(QPalette::Shadow, Qt::black);
    p.setColor(QPalette::Disabled, QPalette::Text, map(QColor(0x6b, 0x71, 0x7a)));
    p.setColor(QPalette::Disabled, QPalette::WindowText, map(QColor(0x6b, 0x71, 0x7a)));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, map(QColor(0x6b, 0x71, 0x7a)));
    return fadeInactive(p, fadeAmount(), fadeColor());
}

double PickleTheme::fadeAmount()
{
    return 0.5;
}

QColor PickleTheme::fadeColor()
{
    return PickleColors::map(QColor(0x11, 0x13, 0x15));
}

bool PickleTheme::hasStyleSheet()
{
    return true;
}

QString PickleTheme::appStyleSheet()
{
    return PickleColors::styleSheet();
}
