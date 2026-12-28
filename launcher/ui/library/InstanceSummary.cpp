// SPDX-License-Identifier: GPL-3.0-only

#include "InstanceSummary.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QStringList>

#include "Application.h"
#include "BaseInstance.h"
#include "MMCTime.h"
#include "PlaytimeDetails.h"
#include "PlaytimeDetailsCollector.h"

namespace Library {

namespace {

QString tr(const char* text)
{
    return QCoreApplication::translate("Library", text);
}

struct CacheEntry {
    QDateTime modified;
    Summary summary;
};

}  // namespace

Summary summaryOf(BaseInstance& instance)
{
    // Painting asks for this on every repaint, so the file is only read again when it changed.
    static QHash<QString, CacheEntry> cache;
    const QDateTime modified = QFileInfo(QDir(instance.instanceRoot()).filePath(QStringLiteral("mmc-pack.json"))).lastModified();
    auto it = cache.find(instance.id());
    if (it != cache.end() && it->modified == modified)
        return it->summary;

    const auto versions = PlaytimeDetails::versionsOf(instance);
    Summary summary;
    summary.minecraft = versions.minecraft;
    if (!versions.loaderUid.isEmpty())
        summary.loader = PlaytimeDetails::loaderName(versions.loaderUid);
    cache.insert(instance.id(), { modified, summary });
    return summary;
}

QString versionLine(const Summary& summary)
{
    if (summary.minecraft.isEmpty())
        return {};
    return QStringLiteral("%1 %2").arg(summary.loader.isEmpty() ? tr("Vanilla") : summary.loader, summary.minecraft);
}

QString shortDuration(qint64 seconds)
{
    const qint64 minutes = seconds / 60;
    if (minutes < 60)
        return tr("%1m").arg(qMax<qint64>(1, minutes));
    const qint64 hours = minutes / 60;
    const qint64 rest = minutes % 60;
    if (hours < 10 && rest > 0)
        return tr("%1h %2m").arg(hours).arg(rest);
    return tr("%1h").arg(hours);
}

QString playtimeText(const BaseInstance& instance)
{
    const auto seconds = instance.totalTimePlayed();
    if (seconds <= 0)
        return tr("Never Played");
    return tr("%1 played").arg(shortDuration(seconds));
}

QString tooltipText(BaseInstance& instance)
{
    QStringList lines{ instance.name() };
    const QString version = versionLine(summaryOf(instance));
    if (!version.isEmpty())
        lines << version;
    if (instance.lastLaunch() <= 0 && instance.totalTimePlayed() <= 0) {
        lines << tr("Never Played");
    } else {
        lines << tr("Last played: %1").arg(lastPlayedText(instance));
        lines << playtimeText(instance);
    }
    return lines.join(QLatin1Char('\n'));
}

QString sourceText(const BaseInstance& instance)
{
    const QString packType = instance.getManagedPackType();
    if (packType.isEmpty())
        return tr("Custom");
    if (packType == QLatin1String("pickleshared"))
        return tr("Shared Pack");
    return PlaytimeDetails::sourceName(packType);
}

QString lastPlayedText(const BaseInstance& instance)
{
    const qint64 ms = instance.lastLaunch();
    if (ms <= 0)
        return tr("Never");
    const QDate day = QDateTime::fromMSecsSinceEpoch(ms).date();
    const qint64 days = day.daysTo(QDate::currentDate());
    if (days <= 0)
        return tr("Today");
    if (days == 1)
        return tr("Yesterday");
    if (days < 7)
        return tr("%1 days ago").arg(days);
    if (days < 14)
        return tr("Last week");
    if (days < 30)
        return tr("%1 weeks ago").arg(days / 7);
    if (days < 60)
        return tr("Last month");
    if (days < 365)
        return tr("%1 months ago").arg(days / 30);
    if (days < 730)
        return tr("Last year");
    return tr("%1 years ago").arg(days / 365);
}

}  // namespace Library
