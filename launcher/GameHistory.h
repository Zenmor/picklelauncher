// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - what the game itself left behind: its logs (when it ran, which servers) and the statistics of worlds
 *  (pickle-playtime). For the look back at a year. Reads files only, no GUI, no instances: safe to run on another thread.
 */

#pragma once

#include <QByteArray>
#include <QDate>
#include <QHash>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>

#include "PlaySessions.h"

namespace GameHistory {

/** What the chat says about one player: only messages in the game's own words are recognized, many servers have their own. */
struct ChatCounts {
    qint64 messages = 0;  // sent
    qint64 deaths = 0;
    qint64 advancements = 0;
    qint64 kills = 0;  // of other players

    ChatCounts& operator+=(const ChatCounts& other);
};

/** One stay on a server. Leaving is not in the log of every version; it then ends with the last chat message. */
struct Visit {
    QString host;  // lower case, without the port
    qint64 seconds = 0;
    ChatCounts chat;
};

struct LogFile {
    qint64 seconds = 0;    // between the first and the last line
    int startSecond = -1;  // of the day, -1: no line with a time
    QList<Visit> visits;   // of servers, in order
};
/** @param player whose chat it is when the log does not say it, some modded ones do not */
LogFile parseLog(const QByteArray& text, const QString& player = {});

struct WorldStats {
    int worlds = 0;
    qint64 deaths = 0;
    qint64 mobKills = 0;
    qint64 blocksMined = 0;
    qint64 centimeters = 0;  // on foot, swimming, riding, flying
    // readable name -> count
    QHash<QString, qint64> mined;
    QHash<QString, qint64> killed;
    QHash<QString, qint64> killedBy;
};
/** Adds one stats file of a world, in the form from before or after 1.13. */
void addStats(WorldStats& stats, const QByteArray& json);

/** Where to look for one instance. */
struct Source {
    QString gameRoot;
    QString key;  // as in PlaytimeBreakdown::Entry
    QString name;
};

struct History {
    QList<PlaySessions::Session> sessions;  // from the logs of the year
    struct Server {
        QSet<QDate> days;
        qint64 seconds = 0;
    };
    QMap<QString, Server> servers;  // played on in the year
    ChatCounts chat;                // on servers in the year
    WorldStats worlds;              // since each world was made
};
/** @param playerIds of the accounts, without dashes; the statistics of other players of a world are not counted */
History collect(const QList<Source>& sources, int year, const QStringList& playerIds, const QString& player = {});

}  // namespace GameHistory
