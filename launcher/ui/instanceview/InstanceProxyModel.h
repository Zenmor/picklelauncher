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

#pragma once

#include <QCollator>
#include <QHash>
#include <QSortFilterProxyModel>
#include <utility>

class BaseInstance;

class InstanceProxyModel : public QSortFilterProxyModel {
    Q_OBJECT

   public:
    InstanceProxyModel(QObject* parent = 0);

    /// Hides the instance with this id from the view. The source model is not touched. An empty id hides nothing.
    void setHiddenInstanceIds(const QStringList& ids);
    const QStringList& hiddenInstanceIds() const { return m_hiddenInstanceIds; }  // pickle-library: Jump In skips them too
    // pickle-library: name search and "Group by: None" (every instance reports the same, empty group)
    void setTextFilter(const QString& text);
    // modes: "group" (the instance's own group), "type", "loader", "version", "none"
    void setGroupMode(const QString& mode);
    bool groupingEnabled() const { return m_groupMode != QLatin1String("none"); }
    const QString& groupMode() const { return m_groupMode; }

   protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;
    bool subSortLessThan(const QModelIndex& left, const QModelIndex& right) const;
    QString groupNameOf(const QModelIndex& sourceIndex) const;  // pickle-library
    qint64 fileTime(const BaseInstance& instance, bool created) const;  // pickle-library

   private:
    QCollator m_naturalSort;
    QStringList m_hiddenInstanceIds;
    QString m_textFilter;          // pickle-library
    QString m_groupMode = QStringLiteral("group");  // pickle-library
    // pickle-library: (created, modified) in ms per instance id, cleared on every re-sort
    mutable QHash<QString, std::pair<qint64, qint64>> m_fileTimes;
};
