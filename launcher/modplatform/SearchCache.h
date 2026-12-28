// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - the first page of a store search kept on disk (pickle-perf)
 *
 *  A store (modpacks, mods, resource packs, ...) opens with a search without text. Its answer is kept in
 *  <data>/cache/pickle-search, so the next time the list is there at once, even on a slow connection, and the
 *  network fetches it again in the background for the time after.
 */

#pragma once

#include <QByteArray>
#include <QString>

#include "tasks/Task.h"

namespace SearchCache {

/** The answer last stored for @p url, or empty when there is none, it is older than a week or it is not JSON. */
QByteArray load(const QString& url);

/** Keeps @p response for @p url and drops entries older than a week. */
void store(const QString& url, const QByteArray& response);

/** Fetches @p url again in the background and stores the answer; nothing is shown. One fetch per url at a time. */
void refresh(const QString& url);

/** A task that succeeds on the next turn of the event loop and can be aborted until then: it stands in for the network
 *  search when the answer comes from the cache, so the stores keep their usual flow (start, succeeded, abort). */
Task::Ptr instantTask();

}  // namespace SearchCache
