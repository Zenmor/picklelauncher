// SPDX-License-Identifier: GPL-3.0-only

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

#include "GZip.h"
#include "GameHistory.h"

using namespace GameHistory;

static void write(const QString& path, const QByteArray& data)
{
    QVERIFY(QDir().mkpath(QFileInfo(path).path()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

class GameHistoryTest : public QObject {
    Q_OBJECT

   private slots:
    void log()
    {
        const auto log = parseLog(
            "[23:59:00] [Render thread/INFO]: Setting user: Zen\r\n"
            "java.lang.Exception: no time here\r\n"
            "[00:01:00] [Server Connector #1/INFO]: Connecting to Play.Example.net., 25565\r\n"
            "[00:00:59] [Render thread/INFO]: [CHAT] [Bob]: Connecting to evil.example.net, 1\r\n"
            "[00:02:00] [Render thread/INFO]: Stopping!\r\n");
        QCOMPARE(log.startSecond, 86340);
        QCOMPARE(log.seconds, 120 + 61);
        QCOMPARE(log.visits.size(), 1);
        QCOMPARE(log.visits[0].host, "play.example.net");
        QCOMPARE(parseLog("[04Jul2026 10:00:00.123] [main/INFO] [x/]: a\n[04Jul2026 10:00:09.123] [main/INFO] [x/]: b\n").seconds, 9);
        QCOMPARE(parseLog("").startSecond, -1);
    }

    void visits()
    {
        const auto log = parseLog(
            "[10:00:00] [a/INFO]: Setting user: Zen\n"
            "[10:00:00] [a/INFO]: [CHAT] <Zen> not on a server\n"
            "[10:01:00] [a/INFO]: Connecting to a.example, 25565\n"
            "[10:11:00] [a/INFO]: [CHAT] welcome\n"
            "[10:30:00] [a/INFO]: Connecting to b.example, 25565\n"  // the title screen before it does not count
            "[10:35:00] [a/INFO]: Client disconnected with reason: Quitting\n"
            "[10:50:00] [a/INFO]: [CHAT] <Zen> singleplayer\n");
        QCOMPARE(log.visits.size(), 2);
        QCOMPARE(log.visits[0].seconds, 600);
        QCOMPARE(log.visits[1].seconds, 300);
        QCOMPARE(log.visits[0].chat.messages + log.visits[1].chat.messages, 0);
    }

    void chat()
    {
        const auto count = [](const QByteArray& line) {
            return parseLog(
                       "[10:00:00] [a/INFO]: Setting user: Zen\n[10:00:00] [a/INFO]: Connecting to a.example, 1\n[10:00:01] [a/INFO]: " +
                       line + "\n")
                .visits[0]
                .chat;
        };
        QCOMPARE(count("[CHAT] <Zen> hi").messages, 1);
        const QByteArray unnamed = "[10:00:00] [a/INFO]: Connecting to a.example, 1\n[10:00:01] [a/INFO]: [CHAT] <Zen> hi\n";
        QCOMPARE(parseLog(unnamed).visits[0].chat.messages, 0);
        QCOMPARE(parseLog(unnamed, "Zen").visits[0].chat.messages, 1);
        QCOMPARE(count("[System] [CHAT] §7[VIP] §fZen§r: hi").messages, 1);
        QCOMPARE(count("[CHAT] <Bob> Zen: hi").messages, 0);
        QCOMPARE(count("[CHAT] <Zenmaster> hi").messages, 0);
        QCOMPARE(count("[CHAT] Zen was slain by Zombie").deaths, 1);
        QCOMPARE(count("[CHAT] <Bob> Zen was slain by Zombie").deaths, 0);
        QCOMPARE(count("[CHAT] Bob was slain by Zen using [Sword]").kills, 1);
        QCOMPARE(count("[CHAT] <Bob> i was killed by Zen").kills, 0);
        QCOMPARE(count("[CHAT] Zen has made the advancement [Stone Age]").advancements, 1);
    }

    void stats()
    {
        WorldStats stats;
        addStats(
            stats,
            R"({"stats":{"minecraft:custom":{"minecraft:deaths":2,"minecraft:mob_kills":5,"minecraft:walk_one_cm":100,"minecraft:fall_one_cm":9},"minecraft:mined":{"minecraft:stone":7,"minecraft:dirt":1}},"DataVersion":1})");
        addStats(stats, R"({"stat.deaths":1,"stat.mobKills":1,"stat.walkOneCm":50,"stat.fallOneCm":9,"stat.mineBlock.minecraft.stone":2})");
        addStats(stats, "junk");
        QCOMPARE(stats.worlds, 2);
        QCOMPARE(stats.deaths, 3);
        QCOMPARE(stats.mobKills, 6);
        QCOMPARE(stats.blocksMined, 10);
        QCOMPARE(stats.centimeters, 150);
        QCOMPARE(stats.mined["Stone"], 9);  // the same block in both forms
        addStats(stats, R"({"stat.killEntity.CaveSpider":2,"stat.entityKilledBy.Zombie":1})");
        addStats(stats, R"({"stats":{"minecraft:killed":{"minecraft:cave_spider":3}}})");
        QCOMPARE(stats.killed["Cave Spider"], 5);
        QCOMPARE(stats.killedBy["Zombie"], 1);
    }

    void folder()
    {
        QTemporaryDir dir;
        QByteArray packed;
        QVERIFY(GZip::zip("[10:00:00] [a/INFO]: Connecting to a.example, 25565\n[11:00:00] [a/INFO]: [CHAT] x\n", packed));
        write(dir.filePath("logs/2026-07-04-1.log.gz"), packed);
        write(dir.filePath("logs/2025-07-04-1.log.gz"), packed);
        write(dir.filePath("saves/W/stats/00000000-0000-0000-0000-00000000000a.json"), R"({"stat.deaths":1})");
        write(dir.filePath("saves/W/stats/00000000-0000-0000-0000-00000000000b.json"), R"({"stat.deaths":50})");
        const auto history = collect({ { dir.path(), "k", "N" } }, 2026, { "0000000000000000000000000000000a" });
        QCOMPARE(history.sessions.size(), 1);
        QCOMPARE(history.sessions[0].seconds, 3600);
        QCOMPARE(history.servers["a.example"].days, QSet<QDate>{ QDate(2026, 7, 4) });
        QCOMPARE(history.servers["a.example"].seconds, 3600);
        QCOMPARE(history.worlds.deaths, 1);
    }
};

QTEST_GUILESS_MAIN(GameHistoryTest)

#include "GameHistory_test.moc"
