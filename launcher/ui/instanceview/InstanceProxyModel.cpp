/* Copyright 2013-2021 MultiMC Contributors
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "InstanceProxyModel.h"

#include <BaseInstance.h>
#include <icons/IconList.h>
#include "Application.h"
#include "InstanceList.h"
#include "InstanceView.h"
#include "ui/library/InstanceSummary.h"  // pickle-library

#include <QDebug>
#include <QDir>
#include <QFileInfo>

InstanceProxyModel::InstanceProxyModel(QObject* parent) : QSortFilterProxyModel(parent)
{
    m_naturalSort.setNumericMode(true);
    m_naturalSort.setCaseSensitivity(Qt::CaseSensitivity::CaseInsensitive);
    // FIXME: use loaded translation as source of locale instead, hook this up to translation changes
    m_naturalSort.setLocale(QLocale::system());
    // pickle-library: the file times are read again for every re-sort
    connect(this, &QAbstractItemModel::layoutAboutToBeChanged, this, [this] { m_fileTimes.clear(); });
    connect(this, &QAbstractItemModel::modelAboutToBeReset, this, [this] { m_fileTimes.clear(); });
}

void InstanceProxyModel::setHiddenInstanceIds(const QStringList& ids)
{
    if (m_hiddenInstanceIds == ids)
        return;
    m_hiddenInstanceIds = ids;
    invalidateFilter();
}

// pickle-library
void InstanceProxyModel::setTextFilter(const QString& text)
{
    const QString trimmed = text.trimmed();
    if (m_textFilter == trimmed)
        return;
    m_textFilter = trimmed;
    invalidateFilter();
}

// pickle-library
void InstanceProxyModel::setGroupMode(const QString& mode)
{
    if (m_groupMode == mode)
        return;
    m_groupMode = mode;
    invalidate();
}

// pickle-library: the group an instance is shown under for the current mode
QString InstanceProxyModel::groupNameOf(const QModelIndex& sourceIndex) const
{
    if (m_groupMode == QLatin1String("none"))
        return QString();
    if (m_groupMode == QLatin1String("loader") || m_groupMode == QLatin1String("version") || m_groupMode == QLatin1String("type")) {
        auto* instance = static_cast<BaseInstance*>(sourceIndex.internalPointer());
        if (!instance)
            return QString();
        if (m_groupMode == QLatin1String("type"))
            return Library::sourceText(*instance);
        const auto summary = Library::summaryOf(*instance);
        if (m_groupMode == QLatin1String("loader"))
            return summary.loader.isEmpty() ? tr("Vanilla") : summary.loader;
        return summary.minecraft.isEmpty() ? tr("Unknown Version") : summary.minecraft;
    }
    return sourceIndex.data(InstanceViewRoles::GroupRole).toString();
}

// pickle-library: when the instance folder was made, or when its mmc-pack.json (version and loader) last changed (instance.cfg
// if there is none; it is not used first because every launch writes it). Cached: the comparator runs O(n log n) times.
qint64 InstanceProxyModel::fileTime(const BaseInstance& instance, bool created) const
{
    auto it = m_fileTimes.find(instance.id());
    if (it == m_fileTimes.end()) {
        const QDir root(instance.instanceRoot());
        QFileInfo pack(root.filePath(QStringLiteral("mmc-pack.json")));
        if (!pack.exists())
            pack.setFile(root.filePath(QStringLiteral("instance.cfg")));
        const QFileInfo folder(root.absolutePath());
        QDateTime birth = folder.birthTime();
        if (!birth.isValid())
            birth = folder.lastModified();
        it = m_fileTimes.insert(instance.id(), { birth.toMSecsSinceEpoch(), pack.lastModified().toMSecsSinceEpoch() });
    }
    return created ? it->first : it->second;
}

bool InstanceProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const
{
    const QModelIndex index = sourceModel()->index(sourceRow, 0, sourceParent);
    if (!m_textFilter.isEmpty() && !index.data(Qt::DisplayRole).toString().contains(m_textFilter, Qt::CaseInsensitive))  // pickle-library
        return false;
    if (m_hiddenInstanceIds.isEmpty())
        return true;
    return !m_hiddenInstanceIds.contains(index.data(InstanceList::InstanceIDRole).toString());
}

QVariant InstanceProxyModel::data(const QModelIndex& index, int role) const
{
    if (role == InstanceViewRoles::GroupRole)  // pickle-library
        return groupNameOf(mapToSource(index));
    if (role == Qt::ToolTipRole) {  // pickle-library: name, version and playtime instead of the folder path
        auto* instance = static_cast<BaseInstance*>(QSortFilterProxyModel::data(index, InstanceList::InstancePointerRole).value<void*>());
        if (instance)
            return Library::tooltipText(*instance);
    }
    QVariant data = QSortFilterProxyModel::data(index, role);
    if (role == Qt::DecorationRole) {
        return QVariant(APPLICATION->icons()->getIcon(data.toString()));
    }
    return data;
}

bool InstanceProxyModel::lessThan(const QModelIndex& left, const QModelIndex& right) const
{
    if (!groupingEnabled())  // pickle-library: one flat list, sorted only by the sort mode
        return subSortLessThan(left, right);
    const QString leftCategory = groupNameOf(left);
    const QString rightCategory = groupNameOf(right);
    if (leftCategory == rightCategory) {
        return subSortLessThan(left, right);
    } else {
        // FIXME: real group sorting happens in InstanceView::updateGeometries(), see LocaleString
        auto result = leftCategory.localeAwareCompare(rightCategory);
        if (result == 0) {
            return subSortLessThan(left, right);
        }
        return result < 0;
    }
}

bool InstanceProxyModel::subSortLessThan(const QModelIndex& left, const QModelIndex& right) const
{
    BaseInstance* pdataLeft = static_cast<BaseInstance*>(left.internalPointer());
    BaseInstance* pdataRight = static_cast<BaseInstance*>(right.internalPointer());
    QString sortMode = APPLICATION->settings()->get("InstSortMode").toString();
    // pickle-library: more sort modes; equal values fall back to the name so the order is stable
    int order = 0;  // < 0: left first
    if (sortMode == "LastLaunch") {
        order = pdataLeft->lastLaunch() > pdataRight->lastLaunch() ? -1 : (pdataLeft->lastLaunch() < pdataRight->lastLaunch() ? 1 : 0);
    } else if (sortMode == "TimePlayed") {
        order = pdataLeft->totalTimePlayed() > pdataRight->totalTimePlayed() ? -1 : (pdataLeft->totalTimePlayed() < pdataRight->totalTimePlayed() ? 1 : 0);
    } else if (sortMode == "Loader") {
        order = m_naturalSort.compare(Library::summaryOf(*pdataLeft).loader, Library::summaryOf(*pdataRight).loader);
    } else if (sortMode == "GameVersion") {
        order = -m_naturalSort.compare(Library::summaryOf(*pdataLeft).minecraft, Library::summaryOf(*pdataRight).minecraft);  // newest first
    } else if (sortMode == "DateCreated" || sortMode == "DateModified") {  // newest first
        const bool created = sortMode == "DateCreated";
        const qint64 l = fileTime(*pdataLeft, created);
        const qint64 r = fileTime(*pdataRight, created);
        order = l > r ? -1 : (l < r ? 1 : 0);
    }
    if (order != 0)
        return order < 0;
    return m_naturalSort.compare(pdataLeft->name(), pdataRight->name()) < 0;
}
