// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - the same Minecraft settings in every instance (pickle-gameoptions)
 *
 *  Pure text work on options.txt, no GUI and no instance. A fixed list of settings is shared (view, mouse, volumes, language and
 *  the game's own key binds); every other line of the file stays as it is. Values are kept in the form of current Minecraft
 *  versions and written in the form the instance's version reads.
 */

#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>

namespace SharedGameOptions {

using Values = QMap<QString, QString>;  // name in options.txt -> value, both as current versions write them

/** A set of values. The id changes when sharing is turned on again, so what an instance remembers from before is not used. */
struct Set {
    QString id;
    Values values;
};

/** How a Minecraft version writes the settings that changed over time. */
struct Format {
    bool known = false;          // false: only a file the game wrote itself tells the form
    bool numericKeys = false;    // up to 1.12.2: key binds are LWJGL 2 key codes
    bool upperCaseLang = false;  // up to 1.10.2: en_US instead of en_us
    int dataVersion = 0;         // goes into a new file, or the game would treat it as one from before 1.9
};

/** @param worldVersion "world_version" of version.json in the game's jar (1.14 and newer), 0: the jar has none */
Format formatOf(const QString& minecraftVersion, int worldVersion);

/** The shared settings found in an options.txt. Key binds with a Forge modifier (Ctrl + F) are left out. */
Values read(const QByteArray& options);

/** The file with the values put in. An empty file gives a new one, or nothing if the version's form is not known. */
QByteArray write(const QByteArray& options, const Values& values, const Format& format);

/** What the player changed: values of `now` that are not what `before` had (rounding by the game is no change). */
Values changes(const Values& before, const Values& now);

QString toJson(const Set& set);
Set fromJson(const QString& json);

}  // namespace SharedGameOptions
