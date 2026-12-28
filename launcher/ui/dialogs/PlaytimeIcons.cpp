// SPDX-License-Identifier: GPL-3.0-only

#include "PlaytimeIcons.h"

#include "Application.h"
#include "BaseInstance.h"
#include "InstanceList.h"
#include "PlaytimeLedger.h"
#include "icons/IconList.h"

namespace PlaytimeIcons {

namespace {

QString iconKeyOf(const QString& rowKey)
{
    auto* instances = APPLICATION->instances();
    for (int i = 0; i < instances->count(); ++i) {
        const auto* instance = instances->at(i);
        if (rowKey == QStringLiteral("instance:") + instance->id() ||
            rowKey == PlaytimeLedger::packKey(instance->getManagedPackType(), instance->getManagedPackID()))
            return instance->iconKey();
    }
    return QStringLiteral("default");
}

}  // namespace

QIcon icon(const QString& rowKey)
{
    return APPLICATION->icons()->getIcon(iconKeyOf(rowKey));
}

QString builtInName(const QString& rowKey)
{
    const auto key = iconKeyOf(rowKey);
    const auto* found = APPLICATION->icons()->icon(key);
    return key != "default" && found && found->isBuiltIn() ? key : QString();
}

}  // namespace PlaytimeIcons
