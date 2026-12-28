// SPDX-License-Identifier: GPL-3.0-only

#include "PlaySessions.h"

#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <algorithm>

namespace PlaySessions {

namespace {

bool writeLine(const QString& path, const QJsonObject& object)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append))
        return false;
    const auto line = QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
    return file.write(line) == line.size();
}

}  // namespace

void begin(const QString& path, qint64 nowMs, qint64 secondsBefore)
{
    if (!QFile::exists(path))
        writeLine(path, { { "since", nowMs }, { "before", secondsBefore } });
}

bool append(const QString& path, const Session& session)
{
    if (session.startMs <= 0 || session.seconds <= 0)
        return true;
    return writeLine(path,
                     { { "start", session.startMs }, { "seconds", session.seconds }, { "key", session.key }, { "name", session.name } });
}

Log read(const QString& path)
{
    Log log;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return log;
    while (!file.atEnd()) {
        const auto object = QJsonDocument::fromJson(file.readLine()).object();
        if (object.contains("since")) {
            log.sinceMs = object.value("since").toInteger();
            log.secondsBefore = object.value("before").toInteger();
            continue;
        }
        const Session session{ object.value("start").toInteger(), object.value("seconds").toInteger(), object.value("key").toString(),
                               object.value("name").toString() };
        if (session.startMs > 0 && session.seconds > 0 && !session.key.isEmpty())
            log.sessions.append(session);
    }
    return log;
}

bool isComplete(const Log& log, int year)
{
    if (log.sinceMs <= 0)
        return false;
    return log.secondsBefore == 0 || QDateTime::fromMSecsSinceEpoch(log.sinceMs).date() <= QDate(year, 1, 1);
}

Recap recap(const Log& log, int year)
{
    Recap result;
    result.year = year;
    QList<PlaytimeBreakdown::Entry> entries;
    std::array<QMap<QString, qint64>, 12> monthly;
    for (const auto& session : log.sessions) {
        auto from = QDateTime::fromMSecsSinceEpoch(session.startMs);
        const auto end = from.addSecs(session.seconds);
        qint64 inYear = 0;
        while (from < end) {
            // hour by hour
            const auto time = from.time();
            const auto to = std::min(end, from.addSecs(3600 - time.minute() * 60 - time.second()));
            const auto day = from.date();
            if (day.year() == year) {
                const auto seconds = std::max<qint64>(1, from.secsTo(to));
                inYear += seconds;
                result.days[day] += seconds;
                result.months[day.month() - 1] += seconds;
                result.weekdays[day.dayOfWeek() - 1] += seconds;
                result.hours[time.hour()] += seconds;
                monthly[day.month() - 1][session.key] += seconds;
            }
            from = to;
        }
        if (inYear == 0)
            continue;
        ++result.sessions;
        entries.append({ session.key, session.name, inYear });
        if (result.first.startMs == 0 || session.startMs < result.first.startMs)
            result.first = session;
        if (inYear > result.longestSeconds) {
            result.longestSeconds = inYear;
            result.longestName = session.name;
        }
    }
    result.breakdown = PlaytimeBreakdown::build(entries);
    result.daysPlayed = static_cast<int>(result.days.size());
    if (result.days.isEmpty())
        return result;

    const auto less = [](qint64 a, qint64 b) { return a < b; };
    result.busiestDay = std::max_element(result.days.begin(), result.days.end(), less).key();
    result.busiestMonth = static_cast<int>(std::max_element(result.months.begin(), result.months.end()) - result.months.begin()) + 1;
    for (int i = 0; i < 12; ++i) {
        if (!monthly[i].isEmpty())
            result.monthKeys[i] = std::max_element(monthly[i].begin(), monthly[i].end(), less).key();
    }
    int streak = 0;
    QDate before;
    for (auto it = result.days.begin(); it != result.days.end(); ++it) {
        streak = before.isValid() && before.addDays(1) == it.key() ? streak + 1 : 1;
        result.longestStreak = std::max(result.longestStreak, streak);
        before = it.key();
    }
    return result;
}

int heatOf(qint64 seconds)
{
    if (seconds <= 0)
        return 0;
    constexpr qint64 Hour = 3600;
    return seconds < Hour ? 1 : seconds < 2 * Hour ? 2 : seconds < 4 * Hour ? 3 : 4;
}

int seasonYear(const QDate& today)
{
    if (today.month() == 12 && today.day() >= 15)
        return today.year();
    if (today.month() == 1 && today.day() <= 15)
        return today.year() - 1;
    return 0;
}

}  // namespace PlaySessions
