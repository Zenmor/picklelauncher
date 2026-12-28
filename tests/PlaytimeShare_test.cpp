// SPDX-License-Identifier: GPL-3.0-only

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include "PlaytimeShare.h"

namespace {
QString noIcon(const QString&)
{
    return {};
}
}  // namespace

class PlaytimeShareTest : public QObject {
    Q_OBJECT

   private slots:
    void text()
    {
        QList<PlaytimeBreakdown::Entry> entries;
        for (int i = 0; i < 7; ++i)
            entries.append({ QString::number(i), QString("Pack %1").arg(i), (7 - i) * 100 });
        const auto text = PlaytimeShare::toText(PlaytimeBreakdown::build(entries), [](qint64 s) { return QString::number(s) + "s"; });
        const auto lines = text.split('\n');
        QCOMPARE(lines.size(), 7);
        QCOMPARE(lines[0], "Minecraft playtime: 2800s");
        QCOMPARE(lines[1], "1. Pack 0: 700s (25%)");
        QCOMPARE(lines[6], "and 2 more");
    }

    // a name like "%1" is text, not a place for the next argument
    void textWithPercentInName()
    {
        const auto text =
            PlaytimeShare::toText(PlaytimeBreakdown::build({ { "a", "%3 Pack", 10 } }), [](qint64) { return QString("10s"); });
        QCOMPARE(text.split('\n')[1], "1. %3 Pack: 10s (100%)");
    }

    void request()
    {
        const auto object = QJsonDocument::fromJson(PlaytimeShare::toRequest({ { "secret-key", "Pack", 60, 100 } }, noIcon)).object();
        QCOMPARE(object, (QJsonObject{ { "rows", QJsonArray{ QJsonObject{ { "name", "Pack" }, { "seconds", 60 } } } } }));
    }

    void requestWithPacksAndRecap()
    {
        const auto start = QDateTime(QDate(2027, 7, 4), QTime(10, 0)).toMSecsSinceEpoch();
        auto recap = PlaySessions::recap({ 1, 0, { { start, 7200, "modrinth:AAAAAAAA", "Pack" } } }, 2027);
        recap.servers = { { "play.example.net", 3, 7200 } };
        recap.worlds = 1;
        recap.block = { "Stone", 5 };
        const auto request = PlaytimeShare::toRequest(recap.breakdown.rows, [](const QString&) { return QString("creeper"); }, &recap);
        QVERIFY(!request.contains("play.example.net"));
        const auto object = QJsonDocument::fromJson(request).object();
        QCOMPARE(object["rows"].toArray()[0].toObject()["pack"].toString(), "modrinth:AAAAAAAA");
        QCOMPARE(object["rows"].toArray()[0].toObject()["icon"].toString(), "creeper");
        const auto sent = object["recap"].toObject();
        QCOMPARE(sent["monthRows"].toArray()[6].toInt(), 0);
        QCOMPARE(sent["monthRows"].toArray()[0].toInt(), -1);
        QCOMPARE(sent["first"].toObject(), (QJsonObject{ { "row", 0 }, { "day", "2027-07-04" } }));
        QCOMPARE(sent["multiplayer"].toObject()["topDays"].toInt(), 3);
        QCOMPARE(sent["day"].toString(), "2027-07-04");
        QCOMPARE(sent["multiplayer"].toObject()["servers"].toInt(), 1);
        QCOMPARE(sent["months"].toArray().size(), 12);
        QCOMPARE(sent["heat"].toString().size(), 365);
        QCOMPARE(sent["heat"].toString()[184], '3');
        QCOMPARE(sent["worlds"].toObject()["block"].toObject()["name"].toString(), "Stone");
        QVERIFY(!sent["worlds"].toObject().contains("mob"));
        recap = {};
        QCOMPARE(QJsonDocument::fromJson(PlaytimeShare::toRequest({ { "a", "A", 60, 100 } }, noIcon, &recap)).object()["recap"].toObject(),
                 (QJsonObject{ { "period", "all" } }));
    }

    void response()
    {
        const QString server = "https://pickle.example";
        QCOMPARE(PlaytimeShare::fromResponse("{\"url\":\"https://pickle.example/p/abc\",\"token\":\"t\"}", server).url, server + "/p/abc");
        QVERIFY(PlaytimeShare::fromResponse("{\"url\":\"https://evil.example/p/abc\",\"token\":\"t\"}", server).url.isEmpty());
        QVERIFY(PlaytimeShare::fromResponse("<html>", server).url.isEmpty());
    }

    void links()
    {
        const auto links = PlaytimeShare::linksFromJson(PlaytimeShare::linksToJson({ { "u", "t", 1798000000000, "c" } }));
        QCOMPARE(links.size(), 1);
        QCOMPARE(links[0].content, "c");
        QCOMPARE(links[0].createdMs, 1798000000000);
        QVERIFY(PlaytimeShare::linksFromJson("").isEmpty());
    }
};

QTEST_GUILESS_MAIN(PlaytimeShareTest)

#include "PlaytimeShare_test.moc"
