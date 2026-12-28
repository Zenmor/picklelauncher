// SPDX-License-Identifier: GPL-3.0-only
#include "PickleColors.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpression>
#include <QSaveFile>

#include "Application.h"
#include "settings/SettingsObject.h"

namespace PickleColors {

namespace {

// the mockup's accent and the shades pickle.qss and the icons make from it
const QColor MockupAccentHover{ 0x74, 0xe0, 0x8f };
const QColor MockupAccentLight{ 0x7b, 0xe5, 0x96 };
const QColor MockupOnAccent{ 0x0b, 0x1a, 0x10 };
const QColor MockupAccentSoft{ 0x1f, 0x2a, 0x22 };     // a selected card, the active nav page
const QColor MockupAccentRunning{ 0x1f, 0x33, 0x26 };  // the Running pill
const QColor MockupHighlight{ 0x2a, 0x5b, 0x3c };      // selected rows in lists
const QColor MockupGround{ 0x11, 0x13, 0x15 };

struct Tone {
    int hue = -1;  // -1: keep the mockup's hue
    qreal saturation = 1;
    qreal lightness = 1;  // applied to the dark half only, so text stays readable
};

QColor g_accent = DefaultAccent;
Tone g_tone;
QString g_toneId = QStringLiteral("graphite");
int g_generation = 0;

QColor mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

Tone toneFor(const QString& id)
{
    if (id == QLatin1String("neutral"))
        return { -1, 0, 1 };
    if (id == QLatin1String("slate"))
        return { 215, 2.2, 1 };
    if (id == QLatin1String("stone"))
        return { 30, 1.1, 1 };
    if (id == QLatin1String("midnight"))
        return { 228, 3.2, 0.92 };
    return {};  // graphite: the mockup
}

bool isDefault()
{
    return g_accent == DefaultAccent && g_toneId == QLatin1String("graphite");
}

// the mockup's neutrals are blue-greys (hue about 210, saturation below 0.2), white and black
bool isNeutral(const QColor& c)
{
    const qreal s = c.hslSaturationF();
    const int h = c.hslHue();
    return s < 0.03 || (s < 0.22 && h >= 190 && h <= 235);
}

QColor toned(const QColor& c)
{
    if (g_tone.hue < 0 && g_tone.saturation == 1 && g_tone.lightness == 1)
        return c;
    const int hue = g_tone.hue < 0 ? c.hslHue() : g_tone.hue;
    const qreal s = qMin<qreal>(1, c.hslSaturationF() * g_tone.saturation);
    qreal l = c.lightnessF();
    if (l < 0.5)
        l *= g_tone.lightness;
    return QColor::fromHslF(qMax(0, hue) / 360.0, s, l);
}

QColor onAccent(const QColor& a)
{
    // dark text on a light accent like the mockup's, white on a dark one
    const qreal luminance = 0.2126 * a.redF() + 0.7152 * a.greenF() + 0.0722 * a.blueF();
    return luminance > 0.45 ? mix(a, Qt::black, 0.88) : QColor(Qt::white);
}

QString cacheDir()
{
    const QString key =
        QString::fromLatin1(QCryptographicHash::hash((g_accent.name() + g_toneId).toUtf8(), QCryptographicHash::Sha1).toHex().left(12));
    return QDir(APPLICATION->dataRoot()).filePath(QStringLiteral("cache/pickle-theme/") + key);
}

// a copy of the resource SVG in the user's colors (the icon engines and the style sheet need a file); the resource
// itself when nothing changed
QString recoloredFile(const QString& resourcePath)
{
    static QHash<QString, QString> files;
    static int filesGeneration = -1;
    if (filesGeneration != g_generation) {
        files.clear();
        filesGeneration = g_generation;
    }
    if (isDefault())
        return resourcePath;
    if (auto it = files.constFind(resourcePath); it != files.constEnd())
        return *it;
    QString result = resourcePath;
    QFile source(resourcePath);
    if (source.open(QIODevice::ReadOnly)) {
        const QString dir = cacheDir();
        const QString name = QString(resourcePath).remove(QStringLiteral(":/themes/pickle/")).replace(QLatin1Char('/'), QLatin1Char('_'));
        const QString target = QDir(dir).filePath(name);
        const QByteArray bytes = recolor(QString::fromUtf8(source.readAll())).toUtf8();
        QFile existing(target);
        if (existing.open(QIODevice::ReadOnly) && existing.readAll() == bytes) {
            result = target;
        } else if (QDir().mkpath(dir)) {
            QSaveFile out(target);
            if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit())
                result = target;
        }
    }
    files.insert(resourcePath, result);
    return result;
}

class RecolorIconEngine : public QIconEngine {
   public:
    explicit RecolorIconEngine(const QString& path) : m_path(path) {}
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override
    {
        icon().paint(painter, rect, Qt::AlignCenter, mode, state);
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return icon().pixmap(size, mode, state); }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override
    {
        return icon().pixmap(size, scale, mode, state);
    }
    QSize actualSize(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return icon().actualSize(size, mode, state); }
    QIconEngine* clone() const override { return new RecolorIconEngine(m_path); }

   private:
    const QIcon& icon()
    {
        if (m_generation != g_generation) {
            m_icon = QIcon(recoloredFile(m_path));
            m_generation = g_generation;
        }
        return m_icon;
    }
    QString m_path;
    QIcon m_icon;
    int m_generation = -1;
};

class TintIconEngine : public QIconEngine {
   public:
    explicit TintIconEngine(const QIcon& base) : m_base(base) {}
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override
    {
        painter->drawPixmap(rect, scaledPixmap(rect.size(), mode, state, painter->device()->devicePixelRatioF()));
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return scaledPixmap(size, mode, state, 1.0); }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override
    {
        QColor color = state == QIcon::On ? accent() : map(QColor(0x9a, 0xa1, 0xa9));
        if (state == QIcon::Off && (mode == QIcon::Active || mode == QIcon::Selected))
            color = map(QColor(0xe8, 0xea, 0xed));
        if (mode == QIcon::Disabled)
            color.setAlphaF(0.4f);
        QPixmap pixmap = m_base.pixmap(size, scale, QIcon::Normal, QIcon::Off);
        pixmap.setDevicePixelRatio(scale);
        QPainter painter(&pixmap);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(pixmap.rect(), color);
        return pixmap;
    }
    QSize actualSize(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return m_base.actualSize(size, mode, state); }
    QIconEngine* clone() const override { return new TintIconEngine(m_base); }

   private:
    QIcon m_base;
};

}  // namespace

QList<Choice> accents()
{
    return {
        { QStringLiteral("#5bd67a"), QCoreApplication::translate("PickleColors", "Green"), DefaultAccent },
        { QStringLiteral("#3ec5b4"), QCoreApplication::translate("PickleColors", "Teal"), QColor(0x3e, 0xc5, 0xb4) },
        { QStringLiteral("#5aa9f5"), QCoreApplication::translate("PickleColors", "Blue"), QColor(0x5a, 0xa9, 0xf5) },
        { QStringLiteral("#8f86f7"), QCoreApplication::translate("PickleColors", "Indigo"), QColor(0x8f, 0x86, 0xf7) },
        { QStringLiteral("#c17ef0"), QCoreApplication::translate("PickleColors", "Purple"), QColor(0xc1, 0x7e, 0xf0) },
        { QStringLiteral("#f27cb5"), QCoreApplication::translate("PickleColors", "Pink"), QColor(0xf2, 0x7c, 0xb5) },
        { QStringLiteral("#f2766b"), QCoreApplication::translate("PickleColors", "Red"), QColor(0xf2, 0x76, 0x6b) },
        { QStringLiteral("#f5a04e"), QCoreApplication::translate("PickleColors", "Orange"), QColor(0xf5, 0xa0, 0x4e) },
        { QStringLiteral("#e8c94f"), QCoreApplication::translate("PickleColors", "Yellow"), QColor(0xe8, 0xc9, 0x4f) },
    };
}

QList<Choice> tones()
{
    QList<Choice> list = {
        { QStringLiteral("graphite"), QCoreApplication::translate("PickleColors", "Graphite"), {} },
        { QStringLiteral("neutral"), QCoreApplication::translate("PickleColors", "Neutral"), {} },
        { QStringLiteral("slate"), QCoreApplication::translate("PickleColors", "Slate"), {} },
        { QStringLiteral("stone"), QCoreApplication::translate("PickleColors", "Stone"), {} },
        { QStringLiteral("midnight"), QCoreApplication::translate("PickleColors", "Midnight"), {} },
    };
    // the swatch is the tone's surface color
    const Tone saved = g_tone;
    for (auto& choice : list) {
        g_tone = toneFor(choice.id);
        choice.color = toned(QColor(0x1a, 0x1d, 0x20));
    }
    g_tone = saved;
    return list;
}

void load()
{
    const auto settings = APPLICATION->settings();
    const QColor color(settings->get("PickleAccent").toString());
    g_accent = color.isValid() ? color.toRgb() : DefaultAccent;
    g_toneId = settings->get("PickleTone").toString();
    g_tone = toneFor(g_toneId);
    ++g_generation;
}

QColor accent()
{
    return g_accent;
}

QColor map(const QColor& mockup)
{
    const QColor c = mockup.toRgb();
    if (c == DefaultAccent)
        return g_accent;
    if (c == MockupAccentHover)
        return mix(g_accent, Qt::white, 0.15);
    if (c == MockupAccentLight)
        return mix(g_accent, Qt::white, 0.2);
    if (c == MockupOnAccent)
        return onAccent(g_accent);
    if (c == MockupAccentSoft)
        return mix(toned(MockupGround), g_accent, 0.13);
    if (c == MockupAccentRunning)
        return mix(toned(MockupGround), g_accent, 0.2);
    if (c == MockupHighlight)
        return mix(toned(MockupGround), g_accent, 0.35);
    if (isNeutral(c))
        return toned(c);
    return c;
}

QString recolor(const QString& text)
{
    if (isDefault())
        return text;
    static const QRegularExpression hex(QStringLiteral("#[0-9a-fA-F]{6}(?![0-9A-Za-z_-])"));
    QString result;
    result.reserve(text.size());
    qsizetype last = 0;
    for (auto it = hex.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        result += QStringView(text).mid(last, match.capturedStart() - last);
        result += map(QColor(match.captured())).name();
        last = match.capturedEnd();
    }
    result += QStringView(text).mid(last);
    return result;
}

QString styleSheet()
{
    QFile file(QStringLiteral(":/themes/pickle/pickle.qss"));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QString sheet = recolor(QString::fromUtf8(file.readAll()));
    if (isDefault())
        return sheet;
    static const QRegularExpression url(QStringLiteral("url\\((:/themes/pickle/[^)]+\\.svg)\\)"));
    QString result;
    qsizetype last = 0;
    for (auto it = url.globalMatch(sheet); it.hasNext();) {
        const auto match = it.next();
        result += QStringView(sheet).mid(last, match.capturedStart() - last);
        result += QStringLiteral("url(\"%1\")").arg(recoloredFile(match.captured(1)));
        last = match.capturedEnd();
    }
    result += QStringView(sheet).mid(last);
    return result;
}

QIcon icon(const QString& resourcePath)
{
    return QIcon(new RecolorIconEngine(resourcePath));
}

QIcon tinted(const QIcon& base)
{
    return QIcon(new TintIconEngine(base));
}

}  // namespace PickleColors
