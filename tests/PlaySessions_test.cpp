// SPDX-License-Identifier: GPL-3.0-only

#include <QDateTime>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include "PlaySessions.h"

using namespace PlaySessions;

static qint64 at(int year, int month, int day, int hour)
{
    return QDateTime(QDate(year, month, day), QTime(hour, 0)).toMSecsSinceEpoch();
}

class PlaySessionsTest : public QObject {
    Q_OBJECT

   private slots:
    void file()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath(FileName);
        begin(path, 1000, 50);
        begin(path, 2000, 99);  // only the first one counts
        QVERIFY(append(path, { 5000, 60, "modrinth:a", "Pack \"A\"\n" }));
        QVERIFY(append(path, { 5000, 0, "modrinth:a", "nothing" }));
        QFile damaged(path);
        QVERIFY(damaged.open(QIODevice::Append));
        damaged.write("{\"start\":12\n");
        damaged.close();
        const auto log = read(path);
        QCOMPARE(log.sinceMs, 1000);
        QCOMPARE(log.secondsBefore, 50);
        QCOMPARE(log.sessions.size(), 1);
        QCOMPARE(log.sessions[0].name, "Pack \"A\"\n");
        QVERIFY(read(dir.filePath("none")).sessions.isEmpty());
    }

    void complete()
    {
        QVERIFY(isComplete({ at(2026, 12, 28, 0), 500, {} }, 2027));
        QVERIFY(!isComplete({ at(2026, 12, 28, 0), 500, {} }, 2026));
        QVERIFY(isComplete({ at(2027, 6, 1, 0), 0, {} }, 2027));  // a new player
        QVERIFY(!isComplete({}, 2027));
    }

    void year()
    {
        const Log log{ 1,
                       0,
                       {
                           { at(2026, 12, 31, 23), 3 * 3600, "a", "A" },  // one hour before the year
                           { at(2027, 7, 4, 10), 3600, "b", "B" },
                           { at(2027, 7, 4, 20), 4 * 3600, "b", "B" },
                           { at(2028, 1, 1, 1), 9 * 3600, "a", "A" },
                       } };
        const auto result = recap(log, 2027);
        QCOMPARE(result.breakdown.totalSeconds, 7 * 3600);
        QCOMPARE(result.breakdown.rows[0].name, "B");
        QCOMPARE(result.breakdown.rows[0].seconds, 5 * 3600);
        QCOMPARE(result.longestSeconds, 4 * 3600);
        QCOMPARE(result.busiestMonth, 7);
        QCOMPARE(result.busiestDay, QDate(2027, 7, 4));
        QCOMPARE(result.daysPlayed, 2);
        QCOMPARE(result.sessions, 3);
        QCOMPARE(result.longestStreak, 1);
        QCOMPARE(result.first.name, "A");
        QCOMPARE(result.hours[10], 3600);
        QCOMPARE(result.hours[0], 3600);
        QCOMPARE(result.weekdays[6], 5 * 3600);  // 4 July 2027 is a Sunday
        QCOMPARE(result.monthKeys[0], "a");
        QCOMPARE(result.monthKeys[6], "b");
        QVERIFY(result.monthKeys[1].isEmpty());
        QVERIFY(recap(log, 2025).breakdown.rows.isEmpty());
    }

    void partOfAnHour()
    {
        const auto start = at(2027, 3, 1, 9) + 50 * 60 * 1000;
        const auto result = recap({ 1, 0, { { start, 20 * 60, "a", "A" }, { at(2027, 3, 2, 9), 60, "a", "A" } } }, 2027);
        QCOMPARE(result.hours[9], 11 * 60);
        QCOMPARE(result.hours[10], 10 * 60);
        QCOMPARE(result.breakdown.totalSeconds, 21 * 60);
        QCOMPARE(result.longestStreak, 2);
    }

    void season()
    {
        QCOMPARE(seasonYear(QDate(2026, 12, 14)), 0);
        QCOMPARE(seasonYear(QDate(2026, 12, 15)), 2026);
        QCOMPARE(seasonYear(QDate(2027, 1, 15)), 2026);
        QCOMPARE(seasonYear(QDate(2027, 1, 16)), 0);
    }
};

QTEST_GUILESS_MAIN(PlaySessionsTest)

#include "PlaySessions_test.moc"
