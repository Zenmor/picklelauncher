// SPDX-License-Identifier: GPL-3.0-only

#include "SharedGameOptionsStep.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

#include "Application.h"
#include "Exception.h"
#include "FileSystem.h"
#include "SharedGameOptions.h"
#include "archive/ArchiveReader.h"
#include "launch/LaunchTask.h"
#include "minecraft/LaunchProfile.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "settings/SettingsObject.h"

namespace SharedGameOptions {

namespace {

const QString Enabled = QStringLiteral("ShareGameOptions");
const QString Shared = QStringLiteral("SharedGameOptions");
const QString UseShared = QStringLiteral("UseSharedGameOptions");
const QString LastSeen = QStringLiteral("SharedGameOptionsLastSeen");

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

int worldVersion(MinecraftInstance& instance)
{
    const auto profile = instance.getPackProfile()->getProfile();
    if (!profile || !profile->getMainJar())
        return 0;
    QStringList jars, native, native32, native64;
    profile->getMainJar()->getApplicableFiles(instance.runtimeContext(), jars, native, native32, native64, QString());
    if (jars.isEmpty())
        return 0;
    MMCZip::ArchiveReader jar(jars.first());
    const auto file = jar.goToFile(QStringLiteral("version.json"));
    return file ? QJsonDocument::fromJson(file->readAll()).object().value("world_version").toInt() : 0;
}

}  // namespace

QString optionsFile(const MinecraftInstance& instance)
{
    return FS::PathCombine(instance.gameRoot(), "options.txt");
}

bool isActive(MinecraftInstance& instance)
{
    return APPLICATION->settings()->get(Enabled).toBool() && instance.settings()->get(UseShared).toBool();
}

void collect(MinecraftInstance& instance)
{
    auto shared = fromJson(APPLICATION->settings()->get(Shared).toString());
    const auto seen = fromJson(instance.settings()->get(LastSeen).toString());
    if (seen.id.isEmpty() || seen.id != shared.id)
        return;
    const auto now = read(readFile(optionsFile(instance)));
    const auto changed = changes(seen.values, now);
    if (changed.isEmpty())
        return;
    for (auto it = changed.begin(); it != changed.end(); ++it)
        shared.values.insert(it.key(), it.value());
    APPLICATION->settings()->set(Shared, toJson(shared));
    instance.settings()->set(LastSeen, toJson({ shared.id, now }));
}

bool apply(MinecraftInstance& instance)
{
    const auto shared = fromJson(APPLICATION->settings()->get(Shared).toString());
    const auto path = optionsFile(instance);
    const auto before = readFile(path);
    if (before.isEmpty() && QFile::exists(path) && QFile(path).size() > 0)
        return false;  // there but not readable: leave it alone

    auto after = before;
    if (!shared.values.isEmpty()) {
        const auto format = formatOf(instance.getPackProfile()->getComponentVersion("net.minecraft"), worldVersion(instance));
        after = write(before, shared.values, format);
    }
    if (after != before) {
        // the instance's own settings from before sharing, kept once
        const auto backup = path + QStringLiteral(".before-sharing");
        if (!before.isEmpty() && !QFile::exists(backup))
            QFile::copy(path, backup);
        try {
            FS::write(path, after);
        } catch (const Exception& e) {
            qWarning() << "Shared Minecraft settings:" << e.cause();
            return false;
        }
    }
    instance.settings()->set(LastSeen, toJson({ shared.id, read(after) }));
    return true;
}

void start(const MinecraftInstance* source)
{
    const auto values = source ? read(readFile(optionsFile(*source))) : Values();
    APPLICATION->settings()->set(Shared, toJson({ QUuid::createUuid().toString(QUuid::WithoutBraces), values }));
    APPLICATION->settings()->set(Enabled, true);
}

}  // namespace SharedGameOptions

void SharedGameOptionsStep::executeTask()
{
    auto& instance = *m_parent->instance();
    if (SharedGameOptions::isActive(instance)) {
        SharedGameOptions::collect(instance);  // changes the launcher did not see: it was closed while the game ran
        if (!SharedGameOptions::apply(instance))
            emit logLine(tr("Couldn't write the shared Minecraft settings to options.txt."), MessageLevel::Warning);
    }
    emitSucceeded();
}

void SharedGameOptionsStep::finalize()
{
    auto& instance = *m_parent->instance();
    if (SharedGameOptions::isActive(instance))
        SharedGameOptions::collect(instance);
}
