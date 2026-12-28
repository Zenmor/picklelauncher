// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - when the game was played, for the look back at a year (pickle-playtime)
 *
 *  An instance only knows its total. This log has one line per finished session (start, length, what was played), only on this
 *  PC. Its first line says since when it is kept and how much had been played before, so a year is only called complete if it is.
 */

#pragma once

#include <QDate>
#include <QList>
#include <QMap>
#include <QString>
#include <array>

#include "PlaytimeBreakdown.h"

namespace PlaySessions {

inline constexpr QLatin1String FileName{ "play-sessions.jsonl" };

struct Session {
    qint64 startMs = 0;
    qint64 seconds = 0;
    QString key;  // as in PlaytimeBreakdown::Entry
    QString name;
};

struct Log {
    qint64 sinceMs = 0;        // 0: not known
    qint64 secondsBefore = 0;  // played before the log was started
    QList<Session> sessions;
};

/** Starts the log if there is none yet. */
void begin(const QString& path, qint64 nowMs, qint64 secondsBefore);
bool append(const QString& path, const Session& session);
/** Lines that cannot be read are skipped. */
Log read(const QString& path);

/** The log has everything that was played in the year. */
bool isComplete(const Log& log, int year);

struct Recap {
    int year = 0;  // 0: everything ever played, only the breakdown is known
    PlaytimeBreakdown::Result breakdown;
    qint64 longestSeconds = 0;
    QString longestName;
    int busiestMonth = 0;
    QDate busiestDay;
    int daysPlayed = 0;
    int longestStreak = 0;  // days in a row
    int sessions = 0;
    Session first;                      // of the year
    QMap<QDate, qint64> days;           // seconds, only days with some
    std::array<qint64, 12> months{};    // seconds, January first
    std::array<QString, 12> monthKeys;  // what was played most in it, empty: nothing
    std::array<qint64, 7> weekdays{};   // seconds, Monday first
    std::array<qint64, 24> hours{};     // seconds, midnight first
    bool fromLogs = false;              // worked out from the logs of the game, some of it may be missing
    struct Server {
        QString host;
        int days = 0;
        qint64 seconds = 0;
    };
    // on servers, from the logs of the game
    QList<Server> servers;  // most time first
    qint64 serverSeconds = 0;
    qint64 messages = 0;
    qint64 serverDeaths = 0;
    qint64 advancements = 0;
    qint64 playerKills = 0;
    int worlds = 0;  // singleplayer worlds, the numbers below are since each was made
    qint64 deaths = 0;
    qint64 mobKills = 0;
    qint64 blocksMined = 0;
    qint64 centimeters = 0;
    struct Count {
        QString name;
        qint64 count = 0;
    };
    Count block;   // mined most
    Count mob;     // killed most
    Count killer;  // killed the player most
};

/** One year in local time; a session over midnight counts for both days. */
Recap recap(const Log& log, int year);

/** How much was played on a day, 0 (nothing) to 4 (over four hours), for calendars. */
int heatOf(qint64 seconds);

/** The year the library offers a look back at: from 15 December to 15 January, otherwise 0. */
int seasonYear(const QDate& today);

}  // namespace PlaySessions
