// SPDX-License-Identifier: GPL-3.0-only

#include "PlaytimeShare.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

namespace PlaytimeShare {

namespace {

constexpr qsizetype TextRows = 5;
constexpr qsizetype MaxRows = 200;  // the server's limits
constexpr qsizetype MaxNameLength = 100;

QString tr(const char* text)
{
    return QCoreApplication::translate("PlaytimeShare", text);
}

template <typename Values>
QJsonArray toArray(const Values& values)
{
    QJsonArray array;
    for (const auto value : values)
        array.append(value);
    return array;
}

}  // namespace

QString toText(const PlaytimeBreakdown::Result& breakdown, const std::function<QString(qint64)>& duration)
{
    QStringList lines{ tr("Minecraft playtime: %1").arg(duration(breakdown.totalSeconds)) };
    const auto shown = std::min(breakdown.rows.size(), TextRows);
    for (qsizetype i = 0; i < shown; ++i) {
        const auto& row = breakdown.rows[i];
        lines.append(QStringLiteral("%1. %2: %3 (%4%)")
                         .arg(QString::number(i + 1), row.name, duration(row.seconds), QString::number(qRound(row.percent))));
    }
    if (breakdown.rows.size() > shown)
        lines.append(tr("and %1 more").arg(breakdown.rows.size() - shown));
    return lines.join('\n');
}

QByteArray toRequest(const QList<PlaytimeBreakdown::Row>& rows,
                     const std::function<QString(const QString&)>& builtInIcon,
                     const PlaySessions::Recap* recap)
{
    QJsonArray array;
    QHash<QString, int> places;
    for (const auto& row : rows.first(std::min(rows.size(), MaxRows))) {
        places.insert(row.key, static_cast<int>(array.size()));
        QJsonObject object{ { "name", row.name.left(MaxNameLength) }, { "seconds", row.seconds } };
        if (row.key.startsWith("modrinth:") || row.key.startsWith("flame:"))
            object.insert("pack", row.key);
        if (const auto icon = builtInIcon(row.key); !icon.isEmpty())
            object.insert("icon", icon);
        array.append(object);
    }
    QJsonObject request{ { "rows", array } };
    if (recap) {
        QJsonObject object{ { "period", recap->year ? QJsonValue(recap->year) : QJsonValue("all") } };
        if (recap->year) {
            object.insert("month", recap->busiestMonth);
            object.insert("days", recap->daysPlayed);
            object.insert("day", recap->busiestDay.toString(Qt::ISODate));
            object.insert("streak", recap->longestStreak);
            object.insert("sessions", recap->sessions);
            object.insert("longest",
                          QJsonObject{ { "name", recap->longestName.left(MaxNameLength) }, { "seconds", recap->longestSeconds } });
            object.insert("months", toArray(recap->months));
            QJsonArray monthRows;  // what was played most in each month
            for (const auto& key : recap->monthKeys)
                monthRows.append(places.value(key, -1));
            object.insert("monthRows", monthRows);
            if (const auto place = places.constFind(recap->first.key); place != places.constEnd()) {
                const auto day = QDateTime::fromMSecsSinceEpoch(recap->first.startMs).date();
                object.insert("first", QJsonObject{ { "row", *place }, { "day", day.toString(Qt::ISODate) } });
            }
            object.insert("weekdays", toArray(recap->weekdays));
            object.insert("hours", toArray(recap->hours));
            QString heat;
            for (QDate day(recap->year, 1, 1); day.year() == recap->year; day = day.addDays(1))
                heat += QChar('0' + PlaySessions::heatOf(recap->days.value(day)));
            object.insert("heat", heat);
        }
        if (!recap->servers.isEmpty()) {
            object.insert("multiplayer", QJsonObject{ { "servers", recap->servers.size() },
                                                      { "seconds", recap->serverSeconds },
                                                      { "messages", recap->messages },
                                                      { "deaths", recap->serverDeaths },
                                                      { "advancements", recap->advancements },
                                                      { "kills", recap->playerKills },
                                                      { "topSeconds", recap->servers.first().seconds },
                                                      { "topDays", recap->servers.first().days } });
        }
        if (recap->worlds > 0) {
            QJsonObject worlds{ { "count", recap->worlds },
                                { "deaths", recap->deaths },
                                { "mobKills", recap->mobKills },
                                { "blocksMined", recap->blocksMined },
                                { "kilometers", recap->centimeters / 100000 } };
            const auto add = [&worlds](const char* key, const PlaySessions::Recap::Count& item) {
                if (item.count > 0)
                    worlds.insert(QLatin1String(key), QJsonObject{ { "name", item.name }, { "count", item.count } });
            };
            add("block", recap->block);
            add("mob", recap->mob);
            add("killer", recap->killer);
            object.insert("worlds", worlds);
        }
        request.insert("recap", object);
    }
    return QJsonDocument(request).toJson(QJsonDocument::Compact);
}

Link fromResponse(const QByteArray& body, const QString& server)
{
    const auto object = QJsonDocument::fromJson(body).object();
    const Link link{ object.value("url").toString(), object.value("token").toString(), 0, {} };
    return link.url.startsWith(server + "/p/") && !link.token.isEmpty() ? link : Link{};
}

QString linksToJson(const QList<Link>& links)
{
    QJsonArray array;
    for (const auto& link : links)
        array.append(
            QJsonObject{ { "url", link.url }, { "token", link.token }, { "created", link.createdMs }, { "content", link.content } });
    return QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact));
}

QList<Link> linksFromJson(const QString& json)
{
    QList<Link> links;
    for (const auto value : QJsonDocument::fromJson(json.toUtf8()).array()) {
        const auto object = value.toObject();
        links.append({ object.value("url").toString(), object.value("token").toString(), object.value("created").toInteger(),
                       object.value("content").toString() });
    }
    return links;
}

}  // namespace PlaytimeShare
