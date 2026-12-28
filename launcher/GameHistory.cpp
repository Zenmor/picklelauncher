// SPDX-License-Identifier: GPL-3.0-only

#include "GameHistory.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include "GZip.h"

namespace GameHistory {

namespace {

constexpr qint64 MaxLogSize = 32 * 1024 * 1024;  // compressed; a log full of errors can be huge
constexpr int DaySeconds = 24 * 60 * 60;
constexpr qint64 ShortestVisit = 60;  // less is a failed or repeated try to join

// "[12:34:56]", Forge: "[04Jul2026 12:34:56.789]"; -1: none
int timeOf(QByteArrayView line)
{
    if (!line.startsWith('['))
        return -1;
    const auto end = line.first(std::min<qsizetype>(line.size(), 32)).indexOf(']');
    if (end < 0)
        return -1;
    auto text = line.sliced(1, end - 1);
    if (const auto space = text.lastIndexOf(' '); space >= 0)
        text = text.sliced(space + 1);
    if (text.size() < 8 || text[2] != ':' || text[5] != ':')
        return -1;
    const auto time = QTime::fromString(QString::fromLatin1(text.first(8)), "HH:mm:ss");
    return time.isValid() ? time.msecsSinceStartOfDay() / 1000 : -1;
}

// "minecraft:cave_spider", old: "CaveSpider" or "minecraft.stone" -> "Cave Spider"
QString readableName(const QString& id)
{
    const auto start = std::max(id.lastIndexOf(':'), id.lastIndexOf('.')) + 1;
    QString name;
    for (auto i = start; i < id.size(); ++i) {
        const bool wordStart = i == start || id[i - 1] == '_' || (id[i].isUpper() && id[i - 1].isLower());
        if (id[i] == '_')
            continue;
        if (wordStart && i != start)
            name += ' ';
        name += wordStart ? id[i].toUpper() : id[i];
    }
    return name;
}

void addAll(QHash<QString, qint64>& counts, const QJsonObject& stats)
{
    for (auto it = stats.begin(); it != stats.end(); ++it)
        counts[readableName(it.key())] += it.value().toInteger();
}

// reads the chat messages about one player
class ChatReader {
   public:
    explicit ChatReader(const QString& player) : m_player(player.toUtf8())
    {
        const auto name = QRegularExpression::escape(player);
        // "<Name> hi", "[Rank] Name: hi", "Name » hi"; the name has to come before the first separator
        m_message.setPattern("^[^:>»]{0,60}\\b" + name + "\\b[^:>»]{0,20}[:>»] ");
        m_death.setPattern("^" + name +
                           " (was |died|drowned|fell |burned|blew up|hit the ground|tried to swim|starved|suffocated|went up in|went off|"
                           "walked into|withered|froze|experienced kinetic|discovered the floor|left the confines|didn't want)");
        m_advancement.setPattern("^" + name + " has (made the advancement|completed the challenge|reached the goal|just earned)");
        m_kill.setPattern("^\\w{3,16} (was |walked |fell |drowned |burned |hit |went ).*\\b(by|fighting|escape) " + name + "\\b");
    }

    ChatCounts read(QByteArrayView line) const
    {
        ChatCounts counts;
        if (m_player.isEmpty() || !line.contains(m_player))
            return counts;
        static const QRegularExpression colors("§.");
        const auto text = QString::fromUtf8(line).remove(colors).trimmed();
        if (m_death.match(text).hasMatch())
            counts.deaths = 1;
        else if (m_advancement.match(text).hasMatch())
            counts.advancements = 1;
        else if (m_kill.match(text).hasMatch())
            counts.kills = 1;
        else if (m_message.match(text).hasMatch())
            counts.messages = 1;
        return counts;
    }

   private:
    QByteArray m_player;
    QRegularExpression m_message, m_death, m_advancement, m_kill;
};

bool skip(QByteArrayView& text, QByteArrayView prefix)
{
    if (!text.startsWith(prefix))
        return false;
    text = text.sliced(prefix.size());
    return true;
}

}  // namespace

ChatCounts& ChatCounts::operator+=(const ChatCounts& other)
{
    messages += other.messages;
    deaths += other.deaths;
    advancements += other.advancements;
    kills += other.kills;
    return *this;
}

LogFile parseLog(const QByteArray& text, const QString& player)
{
    LogFile result;
    ChatReader chat{ player };
    int before = -1;
    bool onServer = false;
    qint64 joined = 0;
    const QByteArrayView all(text);
    for (qsizetype from = 0; from < all.size();) {
        auto end = all.indexOf('\n', from);
        if (end < 0)
            end = all.size();
        const auto line = all.sliced(from, end - from);
        from = end + 1;
        const int time = timeOf(line);
        if (time < 0)
            continue;
        if (before < 0)
            result.startSecond = time;
        else if (const int passed = (time - before + DaySeconds) % DaySeconds; passed < DaySeconds / 2)
            result.seconds += passed;  // more: lines of two threads out of order, not a day
        before = time;

        const auto start = line.indexOf(QByteArrayView("]: "));
        if (start < 0)
            continue;
        auto message = line.sliced(start + 3);
        skip(message, "[System] ");
        if (skip(message, "[CHAT] ")) {
            if (onServer) {
                result.visits.last().seconds = result.seconds - joined;
                result.visits.last().chat += chat.read(message);
            }
        } else if (skip(message, "Setting user: ")) {
            chat = ChatReader(QString::fromUtf8(message).trimmed());
        } else if (skip(message, "Connecting to ")) {
            auto host = QString::fromUtf8(message).section(',', 0, 0).trimmed().toLower();
            if (host.endsWith('.'))
                host.chop(1);
            onServer = !host.isEmpty();
            joined = result.seconds;
            if (onServer)
                result.visits.append({ host, 0, {} });
        } else if (onServer && message.startsWith("Client disconnected with reason")) {
            result.visits.last().seconds = result.seconds - joined;
            onServer = false;
        } else if (message.startsWith("Starting integrated minecraft server")) {
            onServer = false;
        }
    }
    return result;
}

void addStats(WorldStats& stats, const QByteArray& json)
{
    const auto root = QJsonDocument::fromJson(json).object();
    if (root.isEmpty())
        return;
    ++stats.worlds;
    if (const auto groups = root.value("stats").toObject(); !groups.isEmpty()) {
        const auto custom = groups.value("minecraft:custom").toObject();
        stats.deaths += custom.value("minecraft:deaths").toInteger();
        stats.mobKills += custom.value("minecraft:mob_kills").toInteger();
        for (auto it = custom.begin(); it != custom.end(); ++it) {
            if (it.key().endsWith(QLatin1String("_one_cm")) && it.key() != QLatin1String("minecraft:fall_one_cm"))
                stats.centimeters += it.value().toInteger();
        }
        const auto mined = groups.value("minecraft:mined").toObject();
        for (const auto count : mined)
            stats.blocksMined += count.toInteger();
        addAll(stats.mined, mined);
        addAll(stats.killed, groups.value("minecraft:killed").toObject());
        addAll(stats.killedBy, groups.value("minecraft:killed_by").toObject());
        return;
    }
    // before 1.13: one flat list
    stats.deaths += root.value("stat.deaths").toInteger();
    stats.mobKills += root.value("stat.mobKills").toInteger();
    for (auto it = root.begin(); it != root.end(); ++it) {
        if (it.key().endsWith(QLatin1String("OneCm")) && it.key() != QLatin1String("stat.fallOneCm"))
            stats.centimeters += it.value().toInteger();
        else if (it.key().startsWith(QLatin1String("stat.mineBlock."))) {
            stats.blocksMined += it.value().toInteger();
            stats.mined[readableName(it.key())] += it.value().toInteger();
        } else if (it.key().startsWith(QLatin1String("stat.killEntity.")))
            stats.killed[readableName(it.key())] += it.value().toInteger();
        else if (it.key().startsWith(QLatin1String("stat.entityKilledBy.")))
            stats.killedBy[readableName(it.key())] += it.value().toInteger();
    }
}

History collect(const QList<Source>& sources, int year, const QStringList& playerIds, const QString& player)
{
    History history;
    for (const auto& source : sources) {
        const QDir logs(source.gameRoot + "/logs");
        const auto add = [&history, &source, year](const LogFile& log, const QDateTime& start) {
            if (log.seconds <= 0 || start.date().year() != year)
                return;
            history.sessions.append({ start.toMSecsSinceEpoch(), log.seconds, source.key, source.name });
            for (const auto& visit : log.visits) {
                if (visit.seconds < ShortestVisit || !visit.host.contains('.') || visit.host.startsWith(QLatin1String("127.")))
                    continue;
                auto& server = history.servers[visit.host];
                server.days.insert(start.date());
                server.seconds += visit.seconds;
                history.chat += visit.chat;
            }
        };
        for (const auto& file : logs.entryInfoList({ QString::number(year) + "-??-??-*.log.gz" }, QDir::Files)) {
            QFile packed(file.filePath());
            QByteArray text;
            if (file.size() > MaxLogSize || !packed.open(QIODevice::ReadOnly) || !GZip::unzip(packed.readAll(), text))
                continue;
            const auto log = parseLog(text, player);
            if (log.startSecond >= 0)
                add(log, QDateTime(QDate::fromString(file.fileName().left(10), Qt::ISODate), QTime(0, 0).addSecs(log.startSecond)));
        }
        // the last session is not packed yet
        if (const QFileInfo file(logs.filePath("latest.log")); file.isFile() && file.size() <= MaxLogSize) {
            QFile plain(file.filePath());
            if (plain.open(QIODevice::ReadOnly)) {
                const auto log = parseLog(plain.readAll(), player);
                add(log, file.lastModified().addSecs(-log.seconds));
            }
        }

        const QDir saves(source.gameRoot + "/saves");
        for (const auto& world : saves.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            for (const auto* folder : { "/stats", "/players/stats" }) {  // the second one: 26.1 and newer
                for (const auto& file : QDir(saves.filePath(world) + folder).entryInfoList({ "*.json" }, QDir::Files)) {
                    QFile stats(file.filePath());
                    if (playerIds.contains(file.completeBaseName().remove('-')) && stats.open(QIODevice::ReadOnly))
                        addStats(history.worlds, stats.readAll());
                }
            }
        }
    }
    return history;
}

}  // namespace GameHistory
