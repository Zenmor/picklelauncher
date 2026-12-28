// SPDX-License-Identifier: GPL-3.0-only

#include "RecapView.h"

#include <QDateTime>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

#include "PlaytimeIcons.h"
#include "ui/library/InstanceSummary.h"
#include "ui/library/RoundedIcon.h"

namespace {

constexpr double CanvasWidth = 1120;
constexpr double CanvasHeight = 700;
constexpr double Margin = 56;
constexpr int Blocks = 8;  // the icon behind a slide is this many blocks high and wide
constexpr int IconSide = 512;
constexpr int TopRows = 5;
constexpr int DurationMs = 1300;
constexpr double Step = 0.06;  // from one thing of a slide to the next, as a part of the animation
constexpr double Part = 0.5;   // how much of the animation one thing takes
const QColor Text{ 0xf2, 0xf4, 0xf6 };
const QColor Muted{ 0xc3, 0xc9, 0xd0 };

QString percentText(double percent)
{
    return percent < 1 ? QStringLiteral("<1%") : QStringLiteral("%1%").arg(qRound(percent));
}

}  // namespace

RecapView::RecapView(PlaySessions::Recap recap, QWidget* parent) : QWidget(parent), m_recap(std::move(recap))
{
    const bool year = m_recap.year != 0;
    m_slides = { &RecapView::total };
    if (!m_recap.servers.isEmpty())
        m_slides << &RecapView::multiplayer << &RecapView::servers;
    m_slides << &RecapView::mostPlayed;
    if (m_recap.breakdown.rows.size() > 1)
        m_slides << &RecapView::top;
    if (year)
        m_slides << &RecapView::calendar << &RecapView::months << &RecapView::clock << &RecapView::sessions;
    if (m_recap.worlds > 0)
        m_slides << &RecapView::worlds;
    m_slides << &RecapView::summary;

    for (const auto& row : m_recap.breakdown.rows) {
        const auto source = PlaytimeIcons::icon(row.key);
        m_icons.insert(row.key, Library::roundedIcon(source, IconSide, 1));
        if (m_looks.size() == TopRows)
            continue;
        Look look;
        look.blocks = source.pixmap(64, 64).toImage().scaled(Blocks, Blocks, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        // the most colorful block says more than the average, which is brown for nearly every icon. A color unlike the ones of
        // the slides before is better still.
        QColor color(0x5b, 0xd6, 0x7a);
        double best = 0;
        for (int y = 0; y < Blocks; ++y) {
            for (int x = 0; x < Blocks; ++x) {
                const auto block = look.blocks.pixelColor(x, y);
                const double strength = block.hsvSaturationF() * block.valueF() * block.alphaF();
                if (strength < 0.12)
                    continue;
                const bool isNew = std::none_of(m_looks.begin(), m_looks.end(), [&block](const Look& other) {
                    const int apart = std::abs(other.bright.hslHue() - block.hslHue());
                    return std::min(apart, 360 - apart) < 30;
                });
                if (const double score = strength + (isNew ? 1 : 0); score > best) {
                    best = score;
                    color = block;
                }
            }
        }
        const float hue = std::max(0.0F, color.hslHueF());
        look.background = QColor::fromHslF(hue, 0.42F, 0.13F);
        look.bright = QColor::fromHslF(hue, 0.78F, 0.7F);
        m_looks.append(look);
    }

    setMinimumSize(560, 350);
    m_animation.setStartValue(0.0);
    m_animation.setEndValue(1.0);
    m_animation.setDuration(DurationMs);
    connect(&m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_at = value.toDouble();
        update();
    });
}

void RecapView::show(int slide)
{
    m_current = slide;
    m_animation.stop();
    m_animation.start();
}

double RecapView::in(int item) const
{
    const double start = std::min(item * Step, 1 - Part);
    return QEasingCurve(QEasingCurve::OutCubic).valueForProgress(std::clamp((m_at - start) / Part, 0.0, 1.0));
}

void RecapView::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
    QPainterPath card;
    card.addRoundedRect(rect(), 10, 10);
    p.setClipPath(card);
    const double scale = std::min(width() / CanvasWidth, height() / CanvasHeight);
    p.scale(scale, scale);
    m_width = width() / scale;
    m_height = height() / scale;

    backdrop(p);
    const double step = (m_width - 2 * Margin + 8) / count();
    for (int i = 0; i < count(); ++i)
        bar(p, { Margin + i * step, 28, step - 8, 4 }, QColor(255, 255, 255, i <= m_current ? 230 : 60));
    (this->*m_slides[m_current])(p);
}

// ---------------------------------------------------------------- parts

void RecapView::backdrop(QPainter& p)
{
    const auto& look = m_looks[m_current % m_looks.size()];
    p.fillRect(QRectF(0, 0, m_width, m_height), look.background);
    QImage blocks(Blocks, Blocks, QImage::Format_ARGB32);
    for (int y = 0; y < Blocks; ++y) {
        for (int x = 0; x < Blocks; ++x) {
            auto color = look.blocks.pixelColor(x, y);
            // they come in from the right and fade out toward the text
            const double order = (Blocks - 1 - x + y) / (2.0 * Blocks);
            const double shown = std::clamp(m_at * 2.5 - order, 0.0, 1.0);
            color.setAlphaF(static_cast<float>(color.alphaF() * shown * 0.34 * (x + 1) / Blocks));
            blocks.setPixelColor(x, y, color);
        }
    }
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(QRectF(m_width - m_height, 0, m_height, m_height), blocks);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
}

// one line, smaller if it is too long, cut off if that is not enough
void RecapView::write(QPainter& p,
                      const QRectF& area,
                      const QString& text,
                      int size,
                      QFont::Weight weight,
                      const QColor& color,
                      Qt::Alignment align)
{
    QFont f = font();
    f.setWeight(weight);
    f.setHintingPreference(QFont::PreferNoHinting);
    const int smallest = std::max(13, size / 2);
    do {
        f.setPixelSize(size);
    } while (QFontMetricsF(f).horizontalAdvance(text) > area.width() && --size >= smallest);
    p.setFont(f);
    p.setPen(color);
    p.drawText(area, align | Qt::AlignVCenter, QFontMetricsF(f).elidedText(text, Qt::ElideRight, area.width()));
}

void RecapView::bar(QPainter& p, const QRectF& area, const QColor& color)
{
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    const double radius = std::min({ area.width(), area.height(), 8.0 }) / 2;
    p.drawRoundedRect(area, radius, radius);
}

void RecapView::icon(QPainter& p, const QString& key, const QRectF& area)
{
    const auto pixmap = m_icons.value(key);
    if (pixmap.isNull())
        return;
    // whole pixels stay sharp when a small one is enlarged
    p.setRenderHint(QPainter::SmoothPixmapTransform, pixmap.width() > 48);
    const auto size = QSizeF(pixmap.size()).scaled(area.size(), Qt::KeepAspectRatio);
    p.drawPixmap(QRectF(area.center() - QPointF(size.width() / 2, size.height() / 2), size), pixmap, QRectF(pixmap.rect()));
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
}

void RecapView::headline(QPainter& p, const QString& above, const QString& large, const QString& note)
{
    const double shown = in(0);
    p.setOpacity(shown);
    const double y = 58 + (1 - shown) * 20;
    write(p, { Margin, y, m_width - 2 * Margin, 32 }, above, 22, QFont::Medium, Muted);
    write(p, { Margin, y + 32, m_width - 2 * Margin, 84 }, large, 68, QFont::Bold, m_looks[m_current % m_looks.size()].bright);
    write(p, { Margin, y + 118, m_width - 2 * Margin, 30 }, note, 20, QFont::Normal, Muted);
    p.setOpacity(1);
}

void RecapView::facts(QPainter& p, const QList<Fact>& list, double top, double height, int valueSize)
{
    const double column = (m_width - 2 * Margin) / static_cast<double>(list.size());
    for (int i = 0; i < list.size(); ++i) {
        const double shown = in(i + 1);
        p.setOpacity(shown);
        const double x = Margin + i * column;
        const double y = top + (1 - shown) * 20;
        write(p, { x, y, column - 24, 28 }, list[i].label, 19, QFont::Medium, Muted);
        write(p, { x, y + 28, column - 24, height - 60 }, list[i].value, valueSize, QFont::Bold, Text);
        write(p, { x, y + height - 32, column - 24, 28 }, list[i].note, 18, QFont::Normal, Muted);
    }
    p.setOpacity(1);
}

// ---------------------------------------------------------------- slides

void RecapView::total(QPainter& p)
{
    const auto& result = m_recap.breakdown;
    const auto& bright = m_looks[m_current % m_looks.size()].bright;
    write(p, { Margin, 74, m_width - 2 * Margin, 36 },
          m_recap.year ? tr("In %1 you played Minecraft for").arg(m_recap.year) : tr("You played Minecraft for"), 28, QFont::Medium, Text);
    write(p, { Margin, 130, m_width - 2 * Margin, 250 }, Library::shortDuration(qRound64(static_cast<double>(result.totalSeconds) * in(0))),
          230, QFont::Bold, bright);
    const auto days = static_cast<double>(result.totalSeconds) / (24 * 3600);
    p.setOpacity(in(3));
    if (days >= 2)
        write(p, { Margin, 392, m_width - 2 * Margin, 40 },
              tr("That is %1 days without a break.").arg(QLocale().toString(days, 'f', days < 10 ? 1 : 0)), 28, QFont::Medium, Text);
    const auto count = result.rows.size();
    write(p, { Margin, 436, m_width - 2 * Margin, 34 },
          count == 1 ? tr("All of it in %1.").arg(result.rows.first().name) : tr("Spread over %1 modpacks and instances.").arg(count), 22,
          QFont::Normal, Muted);
    // everything that was played
    constexpr double Side = 72;
    const int fit = static_cast<int>((m_width - 2 * Margin + 16) / (Side + 16));
    for (int i = 0; i < std::min<qsizetype>(fit, count); ++i) {
        const double shown = in(i + 2);
        p.setOpacity(shown);
        icon(p, result.rows[i].key, { Margin + i * (Side + 16), m_height - Side - 76 + (1 - shown) * 40, Side, Side });
    }
    p.setOpacity(1);
    if (m_recap.fromLogs)
        write(p, { Margin, m_height - 50, m_width - 2 * Margin, 24 }, tr("From your game logs, so deleted packs and logs are missing"), 16,
              QFont::Normal, Muted);
}

void RecapView::calendar(QPainter& p)
{
    headline(p, tr("You played on"), m_recap.daysPlayed == 1 ? tr("1 day") : tr("%1 days").arg(m_recap.daysPlayed));
    const QLocale locale;
    const QDate first(m_recap.year, 1, 1);
    const int offset = first.dayOfWeek() - 1;
    const double pitch = (m_width - 2 * Margin) / 54;
    const double top = 244;
    const auto& bright = m_looks[m_current % m_looks.size()].bright;
    for (QDate day = first; day.year() == m_recap.year; day = day.addDays(1)) {
        const int at = day.dayOfYear() - 1 + offset;
        const int week = at / 7;
        if (day.day() == 1)
            write(p, { Margin + (week + (day.dayOfWeek() > 1 ? 1 : 0)) * pitch, top - 30, 80, 24 },
                  locale.standaloneMonthName(day.month(), QLocale::ShortFormat), 15, QFont::Medium, Muted);
        const int heat = PlaySessions::heatOf(m_recap.days.value(day));
        auto color = heat ? bright : QColor(255, 255, 255);
        constexpr float Strength[] = { 0.07F, 0.3F, 0.5F, 0.75F, 1.0F };
        // week by week
        const double shown = std::clamp(m_at * 2 - week / 54.0, 0.0, 1.0);
        color.setAlphaF(heat ? static_cast<float>(Strength[heat] * shown) : Strength[0]);
        bar(p, { Margin + week * pitch, top + (at % 7) * pitch, pitch - 3, pitch - 3 }, color);
    }
    facts(p,
          { { tr("Longest Streak"), m_recap.longestStreak == 1 ? tr("1 day") : tr("%1 days").arg(m_recap.longestStreak), tr("in a row") },
            { tr("Most Active Day"), locale.toString(m_recap.busiestDay, "d MMMM"),
              tr("%1 played").arg(Library::shortDuration(std::min<qint64>(m_recap.days.value(m_recap.busiestDay), 24 * 3600))) },
            { tr("On a Day You Played"), Library::shortDuration(m_recap.breakdown.totalSeconds / std::max(1, m_recap.daysPlayed)),
              tr("on average") } },
          m_height - 210, 140, 50);
}

void RecapView::months(QPainter& p)
{
    const QLocale locale;
    const int best = m_recap.busiestMonth - 1;
    headline(p, tr("Your biggest month was"), locale.standaloneMonthName(best + 1),
             tr("%1 played").arg(Library::shortDuration(m_recap.months[best])));
    const double pitch = (m_width - 2 * Margin + 16) / 12;
    const double wide = pitch - 16;
    const double bottom = m_height - 76;
    const double side = std::min(wide, 52.0);
    const double room = bottom - 250 - side;
    const auto& bright = m_looks[m_current % m_looks.size()].bright;
    for (int i = 0; i < 12; ++i) {
        const double part = static_cast<double>(m_recap.months[i]) / static_cast<double>(m_recap.months[best]);
        const double tall = std::max(4.0, room * part * in(i));
        const double x = Margin + i * pitch;
        bar(p, { x, bottom - tall, wide, tall }, i == best ? bright : QColor(255, 255, 255, 70));
        p.setOpacity(in(i + 2));
        icon(p, m_recap.monthKeys[i], { x + (wide - side) / 2, bottom - tall - side - 10, side, side });
        p.setOpacity(1);
        write(p, { x - 8, bottom + 10, wide + 16, 26 }, locale.standaloneMonthName(i + 1, QLocale::ShortFormat), 17,
              i == best ? QFont::Bold : QFont::Medium, i == best ? Text : Muted, Qt::AlignHCenter);
    }
}

void RecapView::mostPlayed(QPainter& p)
{
    const auto& row = m_recap.breakdown.rows.first();
    const double shown = in(0);
    const double side = 340;
    const double top = (m_height - side) / 2 + 10;
    p.save();
    p.setOpacity(shown);
    p.translate(Margin + side / 2, top + side / 2);
    p.scale(0.85 + 0.15 * shown, 0.85 + 0.15 * shown);
    icon(p, row.key, { -side / 2, -side / 2, side, side });
    p.restore();

    const double x = Margin + side + 56;
    const double room = m_width - x - Margin;
    p.setOpacity(in(2));
    write(p, { x, top + 20, room, 34 }, tr("You kept coming back to"), 24, QFont::Medium, Muted);
    write(p, { x, top + 58, room, 80 }, row.name, 62, QFont::Bold, Text);
    p.setOpacity(in(4));
    write(p, { x, top + 150, room, 90 }, Library::shortDuration(row.seconds), 84, QFont::Bold, m_looks[m_current % m_looks.size()].bright);
    bar(p, { x, top + 262, room, 12 }, QColor(255, 255, 255, 45));
    bar(p, { x, top + 262, std::max(12.0, room * row.percent / 100 * in(5)), 12 }, m_looks[m_current % m_looks.size()].bright);
    write(p, { x, top + 284, room, 30 }, tr("%1 of all your time").arg(percentText(row.percent)), 20, QFont::Normal, Muted);
    p.setOpacity(1);
}

void RecapView::clock(QPainter& p)
{
    const QLocale locale;
    const auto hourText = [&locale](int hour) {
        return locale.timeFormat(QLocale::ShortFormat).contains("AP", Qt::CaseInsensitive)
                   ? QStringLiteral("%1 %2").arg(hour % 12 ? hour % 12 : 12).arg(hour < 12 ? "AM" : "PM")
                   : QStringLiteral("%1:00").arg(hour);
    };
    const auto& bright = m_looks[m_current % m_looks.size()].bright;
    const auto most = std::max_element(m_recap.hours.begin(), m_recap.hours.end());
    const int peak = static_cast<int>(most - m_recap.hours.begin());
    headline(p, tr("You played most around"), hourText(peak));

    const auto chart = [this, &p, &bright](const auto& values, const QRectF& area, double gap, const auto& label) {
        const auto top = *std::max_element(values.begin(), values.end());
        const double pitch = (area.width() + gap) / static_cast<double>(values.size());
        for (int i = 0; i < static_cast<int>(values.size()); ++i) {
            const double tall = std::max(3.0, area.height() * static_cast<double>(values[i]) / static_cast<double>(top) * in(i / 2));
            const bool best = values[i] == top;
            bar(p, { area.left() + i * pitch, area.bottom() - tall, pitch - gap, tall }, best ? bright : QColor(255, 255, 255, 70));
            write(p, { area.left() + i * pitch - 20, area.bottom() + 8, pitch - gap + 40, 24 }, label(i), 16,
                  best ? QFont::Bold : QFont::Medium, best ? Text : Muted, Qt::AlignHCenter);
        }
    };
    const double bottom = m_height - 76;
    const double split = Margin + (m_width - 2 * Margin) * 0.64;
    write(p, { Margin, 236, 400, 28 }, tr("Time of Day"), 19, QFont::Medium, Muted);
    chart(m_recap.hours, { Margin, 280, split - Margin - 32, bottom - 280 }, 6,
          [&](int hour) { return hour % 6 == 0 ? hourText(hour) : QString(); });
    write(p, { split + 32, 236, 400, 28 }, tr("Day of the Week"), 19, QFont::Medium, Muted);
    chart(m_recap.weekdays, { split + 32, 280, m_width - Margin - split - 32, bottom - 280 }, 10,
          [&](int day) { return locale.standaloneDayName(day + 1, QLocale::ShortFormat); });
}

void RecapView::sessions(QPainter& p)
{
    const QLocale locale;
    headline(p, tr("Your longest session was"), Library::shortDuration(m_recap.longestSeconds), tr("in %1").arg(m_recap.longestName));
    const auto first = QDateTime::fromMSecsSinceEpoch(m_recap.first.startMs).date();
    const double top = m_height / 2 - 30;
    facts(p,
          { { tr("Times You Played"), locale.toString(m_recap.sessions), {} },
            { tr("Usual Session"), Library::shortDuration(m_recap.breakdown.totalSeconds / std::max(1, m_recap.sessions)),
              tr("on average") } },
          top, 150, 72);
    // the first thing of the year
    p.setOpacity(in(4));
    icon(p, m_recap.first.key, { Margin, m_height - 160, 88, 88 });
    write(p, { Margin + 112, m_height - 156, m_width - 2 * Margin - 112, 28 },
          tr("The year started on %1 with").arg(locale.toString(first, "d MMMM")), 19, QFont::Medium, Muted);
    write(p, { Margin + 112, m_height - 126, m_width - 2 * Margin - 112, 50 }, m_recap.first.name, 36, QFont::Bold, Text);
    p.setOpacity(1);
}

void RecapView::top(QPainter& p)
{
    const auto& rows = m_recap.breakdown.rows;
    const int shownRows = static_cast<int>(std::min<qsizetype>(TopRows, rows.size()));
    write(p, { Margin, 58, m_width - 2 * Margin, 44 }, tr("Your Top %1").arg(shownRows), 34, QFont::Bold, Text);
    const double line = (m_height - 120 - 44) / TopRows;
    const double side = line - 22;
    const double x = Margin + 56 + side + 24;
    for (int i = 0; i < shownRows; ++i) {
        // the first one comes last
        const double shown = in((shownRows - 1 - i) * 2);
        p.setOpacity(shown);
        const double y = 120 + i * line;
        const auto& bright = m_looks[i % m_looks.size()].bright;
        write(p, { Margin, y, 52, side }, QString::number(i + 1), 44, QFont::Bold, bright);
        icon(p, rows[i].key, { Margin + 56, y, side, side });
        write(p, { x, y + 2, m_width - x - Margin - 180, side * 0.55 }, rows[i].name, 28, QFont::Bold, Text);
        write(p, { m_width - Margin - 170, y + 2, 170, side * 0.55 }, Library::shortDuration(rows[i].seconds), 28, QFont::Bold, Text,
              Qt::AlignRight);
        const double full = m_width - x - Margin;
        const double part = static_cast<double>(rows[i].seconds) / static_cast<double>(rows.first().seconds);
        bar(p, { x, y + side * 0.7, full, 12 }, QColor(255, 255, 255, 40));
        bar(p, { x, y + side * 0.7, std::max(12.0, full * part * shown), 12 }, bright);
    }
    p.setOpacity(1);
}

void RecapView::worlds(QPainter& p)
{
    const QLocale locale;
    const auto grown = [this, &locale](qint64 value) { return locale.toString(qRound64(static_cast<double>(value) * in(0))); };
    headline(p,
             m_recap.worlds == 1 ? tr("In 1 singleplayer world you mined") : tr("In %1 singleplayer worlds you mined").arg(m_recap.worlds),
             tr("%1 blocks").arg(grown(m_recap.blocksMined)), tr("All time, not only this year"));
    facts(p,
          { { tr("Mobs Killed"), locale.toString(m_recap.mobKills), {} },
            { tr("Distance Traveled"), tr("%1 km").arg(locale.toString(m_recap.centimeters / 100000)), {} },
            { tr("Deaths"), locale.toString(m_recap.deaths), {} } },
          264, 140, 56);
    QList<Fact> most;
    if (m_recap.block.count > 0)
        most.append({ tr("Mined Most"), m_recap.block.name, tr("%1 blocks").arg(locale.toString(m_recap.block.count)) });
    if (m_recap.mob.count > 0)
        most.append({ tr("Killed Most"), m_recap.mob.name, tr("%1 kills").arg(locale.toString(m_recap.mob.count)) });
    if (m_recap.killer.count > 0)
        most.append({ tr("Killed You Most"), m_recap.killer.name,
                      m_recap.killer.count == 1 ? tr("1 time") : tr("%1 times").arg(locale.toString(m_recap.killer.count)) });
    if (!most.isEmpty())
        facts(p, most, m_height - 220, 140, 42);
}

void RecapView::multiplayer(QPainter& p)
{
    const QLocale locale;
    const auto played = std::max<qint64>(m_recap.breakdown.totalSeconds, 1);
    const double percent = std::min(100.0, static_cast<double>(m_recap.serverSeconds) * 100 / static_cast<double>(played));
    headline(p, m_recap.servers.size() == 1 ? tr("On 1 server you spent") : tr("On %1 servers you spent").arg(m_recap.servers.size()),
             Library::shortDuration(qRound64(static_cast<double>(m_recap.serverSeconds) * in(0))),
             tr("%1 of all your time").arg(percentText(percent)));
    facts(p,
          { { tr("Chat Messages"), locale.toString(m_recap.messages), tr("sent") },
            { tr("Players Killed"), locale.toString(m_recap.playerKills), {} } },
          274, 150, 76);
    facts(
        p,
        { { tr("Deaths"), locale.toString(m_recap.serverDeaths), {} }, { tr("Advancements"), locale.toString(m_recap.advancements), {} } },
        m_height - 236, 130, 60);
    write(p, { Margin, m_height - 58, m_width - 2 * Margin, 24 },
          tr("Read from chat. Servers with their own death and chat messages can be missing."), 16, QFont::Normal, Muted);
}

void RecapView::servers(QPainter& p)
{
    const auto& first = m_recap.servers.first();
    const auto daysText = [](int days) { return days == 1 ? tr("on 1 day") : tr("on %1 days").arg(days); };
    headline(p, tr("Your server of the year was"), first.host, tr("%1 played").arg(Library::shortDuration(first.seconds)));
    const auto shownRows = static_cast<int>(std::min<qsizetype>(TopRows, m_recap.servers.size()));
    const double line = (m_height - 250 - 50) / TopRows;
    const auto& bright = m_looks[m_current % m_looks.size()].bright;
    for (int i = 0; i < shownRows; ++i) {
        const auto& server = m_recap.servers[i];
        const double y = 250 + i * line;
        const double full = m_width - 2 * Margin;
        const double part = static_cast<double>(server.seconds) / static_cast<double>(std::max<qint64>(first.seconds, 1));
        p.setOpacity(in(i + 1));
        write(p, { Margin, y, full - 320, 34 }, server.host, 23, QFont::DemiBold, Text);
        write(p, { m_width - Margin - 300, y, 170, 34 }, daysText(server.days), 18, QFont::Normal, Muted, Qt::AlignRight);
        write(p, { m_width - Margin - 120, y, 120, 34 }, Library::shortDuration(server.seconds), 23, QFont::Bold, Text, Qt::AlignRight);
        bar(p, { Margin, y + 40, full, 10 }, QColor(255, 255, 255, 40));
        bar(p, { Margin, y + 40, std::max(10.0, full * part * in(i + 1)), 10 }, i == 0 ? bright : QColor(255, 255, 255, 130));
    }
    p.setOpacity(1);
}

void RecapView::summary(QPainter& p)
{
    const QLocale locale;
    const auto& rows = m_recap.breakdown.rows;
    const auto& bright = m_looks[m_current % m_looks.size()].bright;
    const double half = Margin + (m_width - 2 * Margin) * 0.47;
    p.setOpacity(in(0));
    write(p, { Margin, 62, half - Margin, 40 }, m_recap.year ? tr("%1 in Minecraft").arg(m_recap.year) : tr("Your Minecraft So Far"), 28,
          QFont::Bold, Text);
    write(p, { Margin, 108, half - Margin - 24, 130 }, Library::shortDuration(m_recap.breakdown.totalSeconds), 118, QFont::Bold, bright);

    QList<Fact> list;
    if (m_recap.year) {
        list.append({ tr("Days Played"), locale.toString(m_recap.daysPlayed), {} });
        list.append({ tr("Longest Streak"), m_recap.longestStreak == 1 ? tr("1 day") : tr("%1 days").arg(m_recap.longestStreak), {} });
        list.append({ tr("Biggest Month"), locale.standaloneMonthName(m_recap.busiestMonth), {} });
        list.append({ tr("Longest Session"), Library::shortDuration(m_recap.longestSeconds), {} });
    }
    if (!m_recap.servers.isEmpty()) {
        list.append({ tr("Time on Servers"), Library::shortDuration(m_recap.serverSeconds), {} });
        list.append({ tr("Chat Messages"), locale.toString(m_recap.messages), {} });
    } else if (m_recap.worlds > 0) {
        list.append({ tr("Blocks Mined"), locale.toString(m_recap.blocksMined), {} });
        list.append({ tr("Mobs Killed"), locale.toString(m_recap.mobKills), {} });
    }
    const double column = (half - Margin) / 2;
    for (int i = 0; i < list.size(); ++i) {
        p.setOpacity(in(i + 1));
        const double x = Margin + (i % 2) * column;
        const double y = 276 + (i / 2) * 122;
        write(p, { x, y, column - 20, 28 }, list[i].label, 18, QFont::Medium, Muted);
        write(p, { x, y + 28, column - 20, 50 }, list[i].value, 38, QFont::Bold, Text);
    }

    const double line = (m_height - 70 - 50) / TopRows;
    const double side = line - 26;
    const double left = half + 24;
    for (int i = 0; i < std::min<qsizetype>(TopRows, rows.size()); ++i) {
        p.setOpacity(in(i + 2));
        const double y = 74 + i * line;
        icon(p, rows[i].key, { left, y, side, side });
        const double x = left + side + 22;
        write(p, { x, y + side / 2 - 36, m_width - x - Margin, 38 }, rows[i].name, 27, QFont::Bold, Text);
        write(p, { x, y + side / 2 + 2, m_width - x - Margin, 30 }, Library::shortDuration(rows[i].seconds), 21, QFont::Medium, Muted);
    }
    p.setOpacity(1);
}
