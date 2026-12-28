// SPDX-License-Identifier: GPL-3.0-only

#include "SearchCache.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <QTimer>
#include <QUrl>

#include "Application.h"
#include "net/ApiDownload.h"
#include "net/NetJob.h"

namespace SearchCache {

namespace {

constexpr qint64 MaxAgeSeconds = 7 * 24 * 60 * 60;

QString cacheDir()
{
    return QDir(APPLICATION->dataRoot()).filePath(QStringLiteral("cache/pickle-search"));
}

QString fileFor(const QString& url)
{
    const QByteArray hash = QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha1).toHex();
    return QDir(cacheDir()).filePath(QString::fromLatin1(hash) + QStringLiteral(".json"));
}

bool tooOld(const QFileInfo& file)
{
    return file.lastModified().secsTo(QDateTime::currentDateTime()) > MaxAgeSeconds;
}

class InstantTask : public Task {
   public:
    InstantTask() : Task(false) { setAbortable(true); }

   protected:
    void executeTask() override
    {
        QTimer::singleShot(0, this, [this] {
            if (isRunning())  // not aborted in the meantime
                emitSucceeded();
        });
    }
};

}  // namespace

QByteArray load(const QString& url)
{
    const QFileInfo info(fileFor(url));
    if (!info.exists() || tooOld(info))
        return {};
    QFile file(info.filePath());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QByteArray data = file.readAll();
    QJsonParseError error{};
    QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError)
        return {};
    return data;
}

void store(const QString& url, const QByteArray& response)
{
    QDir dir(cacheDir());
    if (!dir.mkpath(QStringLiteral(".")))
        return;
    for (const QFileInfo& old : dir.entryInfoList({ QStringLiteral("*.json") }, QDir::Files)) {
        if (tooOld(old))
            QFile::remove(old.filePath());
    }
    QSaveFile file(fileFor(url));
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(response);
    file.commit();
}

void refresh(const QString& url)
{
    static QSet<QString> running;
    if (running.contains(url))
        return;
    running.insert(url);

    // like the stores' logo downloads: a plain job that deletes itself when it is done
    auto* job = new NetJob(QStringLiteral("SearchCache::Refresh"), APPLICATION->network());
    job->setAskRetry(false);
    auto [action, response] = Net::ApiDownload::makeByteArray(QUrl(url));
    job->addNetAction(action);
    QObject::connect(job, &NetJob::succeeded, job, [url, response] {
        QJsonParseError error{};
        QJsonDocument::fromJson(*response, &error);
        if (error.error == QJsonParseError::NoError)
            store(url, *response);
    });
    QObject::connect(job, &NetJob::finished, job, [job, url] {
        running.remove(url);
        job->deleteLater();
    });
    job->start();
}

Task::Ptr instantTask()
{
    return makeShared<InstantTask>();
}

}  // namespace SearchCache
