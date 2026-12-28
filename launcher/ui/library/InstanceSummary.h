// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - short facts about an instance for the library view (pickle-library)
 */

#pragma once

#include <QString>

class BaseInstance;

namespace Library {

struct Summary {
    QString minecraft;  // empty: unknown
    QString loader;     // proper name ("Fabric"), empty: no loader
};

/** Minecraft version and loader name. Cached per instance and re-read when its mmc-pack.json changes. */
Summary summaryOf(BaseInstance& instance);

/** "Fabric 1.21.4", "Vanilla 1.21.4" or "" when nothing is known. */
QString versionLine(const Summary& summary);

/** Short playtime like the mockup: "45m", "3h 20m", "48h". */
QString shortDuration(qint64 seconds);

/** "48h played", "Never Played" for none. */
QString playtimeText(const BaseInstance& instance);

/** "Today", "Yesterday", "3 days ago", "Last week", "2 months ago", or "Never". */
QString lastPlayedText(const BaseInstance& instance);

/** Tooltip of an instance: name, version line (when known) and when and how long it was played. */
QString tooltipText(BaseInstance& instance);

/** Where the instance comes from: "Custom", "Shared Pack", or the modpack platform ("Modrinth", ...). */
QString sourceText(const BaseInstance& instance);

}  // namespace Library
