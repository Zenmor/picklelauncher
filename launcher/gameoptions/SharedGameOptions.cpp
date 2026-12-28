// SPDX-License-Identifier: GPL-3.0-only

#include "SharedGameOptions.h"

#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace SharedGameOptions {

namespace {

const QString KeyPrefix = QStringLiteral("key_key.");
const QString KeyboardPrefix = QStringLiteral("key.keyboard.");
const QString MousePrefix = QStringLiteral("key.mouse.");
const QString Unbound = QStringLiteral("key.keyboard.unknown");
constexpr int MaxOldGuiScale = 3;  // Large, the last one before 1.13

const QStringList Plain = {
    "fov",
    "mouseSensitivity",
    "invertYMouse",
    "guiScale",
    "lang",
    "autoJump",
    "toggleCrouch",
    "toggleSprint",
    "showSubtitles",
    "soundCategory_master",
    "soundCategory_music",
    "soundCategory_record",
    "soundCategory_weather",
    "soundCategory_block",
    "soundCategory_hostile",
    "soundCategory_neutral",
    "soundCategory_player",
    "soundCategory_ambient",
    "soundCategory_voice",
    "soundCategory_ui",
};

// the game's own key binds; those of mods stay with their instance
const QStringList Keys = {
    "forward",
    "left",
    "back",
    "right",
    "jump",
    "sneak",
    "sprint",
    "inventory",
    "swapOffhand",
    "drop",
    "use",
    "attack",
    "pickItem",
    "chat",
    "playerlist",
    "command",
    "otherPlayers",
    "screenshot",
    "togglePerspective",
    "smoothCamera",
    "fullscreen",
    "spectatorOutlines",
    "advancements",
    "saveToolbarActivator",
    "loadToolbarActivator",
    "hotbar.1",
    "hotbar.2",
    "hotbar.3",
    "hotbar.4",
    "hotbar.5",
    "hotbar.6",
    "hotbar.7",
    "hotbar.8",
    "hotbar.9",
};

// old name -> current name (the renames of the game's own options upgrade)
const QHash<QString, QString> Renamed = {
    { "key_key.swapHands", "key_key.swapOffhand" },
    { "key_key.socialInteractions", "key_key.otherPlayers" },
};

// LWJGL 2 key code -> name after "key.keyboard.", the table of the game's own upgrade (OptionsKeyLwjgl3Fix)
const QHash<int, QString> KeyNames = {
    { 1, "escape" },
    { 2, "1" },
    { 3, "2" },
    { 4, "3" },
    { 5, "4" },
    { 6, "5" },
    { 7, "6" },
    { 8, "7" },
    { 9, "8" },
    { 10, "9" },
    { 11, "0" },
    { 12, "minus" },
    { 13, "equal" },
    { 14, "backspace" },
    { 15, "tab" },
    { 16, "q" },
    { 17, "w" },
    { 18, "e" },
    { 19, "r" },
    { 20, "t" },
    { 21, "y" },
    { 22, "u" },
    { 23, "i" },
    { 24, "o" },
    { 25, "p" },
    { 26, "left.bracket" },
    { 27, "right.bracket" },
    { 28, "enter" },
    { 29, "left.control" },
    { 30, "a" },
    { 31, "s" },
    { 32, "d" },
    { 33, "f" },
    { 34, "g" },
    { 35, "h" },
    { 36, "j" },
    { 37, "k" },
    { 38, "l" },
    { 39, "semicolon" },
    { 40, "apostrophe" },
    { 41, "grave.accent" },
    { 42, "left.shift" },
    { 43, "backslash" },
    { 44, "z" },
    { 45, "x" },
    { 46, "c" },
    { 47, "v" },
    { 48, "b" },
    { 49, "n" },
    { 50, "m" },
    { 51, "comma" },
    { 52, "period" },
    { 53, "slash" },
    { 54, "right.shift" },
    { 55, "keypad.multiply" },
    { 56, "left.alt" },
    { 57, "space" },
    { 58, "caps.lock" },
    { 59, "f1" },
    { 60, "f2" },
    { 61, "f3" },
    { 62, "f4" },
    { 63, "f5" },
    { 64, "f6" },
    { 65, "f7" },
    { 66, "f8" },
    { 67, "f9" },
    { 68, "f10" },
    { 69, "num.lock" },
    { 70, "scroll.lock" },
    { 71, "keypad.7" },
    { 72, "keypad.8" },
    { 73, "keypad.9" },
    { 74, "keypad.subtract" },
    { 75, "keypad.4" },
    { 76, "keypad.5" },
    { 77, "keypad.6" },
    { 78, "keypad.add" },
    { 79, "keypad.1" },
    { 80, "keypad.2" },
    { 81, "keypad.3" },
    { 82, "keypad.0" },
    { 83, "keypad.decimal" },
    { 87, "f11" },
    { 88, "f12" },
    { 100, "f13" },
    { 101, "f14" },
    { 102, "f15" },
    { 103, "f16" },
    { 104, "f17" },
    { 105, "f18" },
    { 113, "f19" },
    { 141, "keypad.equal" },
    { 156, "keypad.enter" },
    { 157, "right.control" },
    { 181, "keypad.divide" },
    { 183, "print.screen" },
    { 184, "right.alt" },
    { 197, "pause" },
    { 199, "home" },
    { 200, "up" },
    { 201, "page.up" },
    { 203, "left" },
    { 205, "right" },
    { 207, "end" },
    { 208, "down" },
    { 209, "page.down" },
    { 210, "insert" },
    { 211, "delete" },
    { 219, "left.win" },
    { 220, "right.win" },
};

QString currentName(const QString& name)
{
    return Renamed.value(name, name);
}

bool isKey(const QString& name)
{
    return name.startsWith(KeyPrefix);
}

bool isShared(const QString& name)
{
    return isKey(name) ? Keys.contains(name.mid(KeyPrefix.size())) : Plain.contains(name);
}

bool isNumber(const QString& text)
{
    bool ok = false;
    text.toInt(&ok);
    return ok;
}

QString keyFromCode(int code)
{
    if (code == 0)
        return Unbound;
    if (code < 0) {
        const int button = code + 100;
        if (button < 0)
            return {};
        const QStringList named = { "left", "right", "middle" };
        return MousePrefix + (button < named.size() ? named[button] : QString::number(button + 1));
    }
    const auto name = KeyNames.value(code);
    return name.isEmpty() ? QString() : KeyboardPrefix + name;
}

// empty: the key has no LWJGL 2 code
QString codeFromKey(const QString& key)
{
    if (key == Unbound)
        return QStringLiteral("0");
    if (key.startsWith(MousePrefix)) {
        const auto button = key.mid(MousePrefix.size());
        const auto named = QStringList{ "left", "right", "middle" }.indexOf(button);
        if (named >= 0)
            return QString::number(named - 100);
        return isNumber(button) ? QString::number(button.toInt() - 101) : QString();
    }
    static const QHash<QString, int> codes = [] {
        QHash<QString, int> result;
        for (auto it = KeyNames.begin(); it != KeyNames.end(); ++it)
            result.insert(it.value(), it.key());
        return result;
    }();
    const int code = key.startsWith(KeyboardPrefix) ? codes.value(key.mid(KeyboardPrefix.size())) : 0;
    return code ? QString::number(code) : QString();
}

struct Line {
    QString name;
    QString value;
};

Line split(const QString& line)
{
    const auto colon = line.indexOf(':');
    return colon < 0 ? Line{ line, {} } : Line{ line.left(colon), line.mid(colon + 1) };
}

QStringList linesOf(const QByteArray& options)
{
    auto lines = QString::fromUtf8(options).split('\n');
    for (auto& line : lines) {
        if (line.endsWith('\r'))
            line.chop(1);
    }
    while (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    return lines;
}

// Forge writes "key:MODIFIER"
bool hasModifier(const QString& value)
{
    const auto colon = value.indexOf(':');
    return colon >= 0 && value.mid(colon + 1) != QLatin1String("NONE");
}

// the current form of a value from a file; empty: cannot be shared
QString toCurrent(const QString& name, const QString& value)
{
    if (isKey(name)) {
        if (hasModifier(value))
            return {};
        const auto key = value.section(':', 0, 0);
        if (isNumber(key))
            return keyFromCode(key.toInt());
        return key.startsWith(KeyboardPrefix) || key.startsWith(MousePrefix) ? key : QString();
    }
    return name == QLatin1String("lang") ? value.toLower() : value;
}

// the form the file needs; empty: the version cannot have this value
QString toFile(const QString& name, const QString& value, bool numericKeys, bool upperCaseLang)
{
    if (isKey(name))
        return numericKeys ? codeFromKey(value) : value;
    if (name == QLatin1String("lang") && upperCaseLang) {
        const auto underscore = value.indexOf('_');
        return underscore < 0 ? value : value.left(underscore) + value.mid(underscore).toUpper();
    }
    // old versions index a list of four names with it
    if (name == QLatin1String("guiScale") && numericKeys)
        return QString::number(std::min(value.toInt(), MaxOldGuiScale));
    return value;
}

}  // namespace

Format formatOf(const QString& minecraftVersion, int worldVersion)
{
    if (worldVersion > 0)
        return { true, false, false, worldVersion };

    // the 1.13 releases have no version.json
    static const QHash<QString, int> noJson = { { "1.13", 1519 }, { "1.13.1", 1628 }, { "1.13.2", 1631 } };
    if (const int version = noJson.value(minecraftVersion))
        return { true, false, false, version };

    static const QRegularExpression release("^1\\.(\\d+)");
    if (const auto match = release.match(minecraftVersion); match.hasMatch()) {
        const int minor = match.captured(1).toInt();
        if (minor < 13)
            return { true, true, minor < 11, 0 };
        return {};
    }
    static const QRegularExpression snapshot("^(\\d\\d)w(\\d\\d)");
    if (const auto match = snapshot.match(minecraftVersion); match.hasMatch()) {
        const int week = match.captured(1).toInt() * 100 + match.captured(2).toInt();
        if (week < 1743)  // 17w43a moved to LWJGL 3
            return { true, true, week < 1632, 0 };
        return {};
    }
    static const QRegularExpression beforeRelease("^(a|b|c|rd-|inf-)\\d");
    if (beforeRelease.match(minecraftVersion).hasMatch())
        return { true, true, true, 0 };
    return {};
}

Values read(const QByteArray& options)
{
    Values result;
    for (const auto& text : linesOf(options)) {
        const auto line = split(text);
        const auto name = currentName(line.name);
        if (!isShared(name))
            continue;
        if (const auto value = toCurrent(name, line.value); !value.isEmpty())
            result.insert(name, value);
    }
    return result;
}

QByteArray write(const QByteArray& options, const Values& values, const Format& format)
{
    auto lines = linesOf(options);
    const bool isNew = lines.isEmpty();
    if (isNew && !format.known)
        return {};

    // A file from an older version keeps its key codes: the game upgrades the whole file by the version in it. An old version needs
    // key codes even if a newer one wrote the file last (an instance can go back).
    const bool fileHasCodes = std::any_of(lines.begin(), lines.end(), [](const QString& text) {
        const auto line = split(text);
        return isKey(line.name) && isNumber(line.value.section(':', 0, 0));
    });
    const bool numericKeys = format.numericKeys || fileHasCodes;

    if (isNew && format.dataVersion > 0)
        lines.append(QStringLiteral("version:%1").arg(format.dataVersion));

    Values missing = values;
    for (auto& text : lines) {
        const auto line = split(text);
        const auto name = currentName(line.name);
        const auto value = values.constFind(name);
        if (value == values.constEnd() || !isShared(name))
            continue;
        missing.remove(name);
        if (isKey(name) && hasModifier(line.value))
            continue;
        if (const auto written = toFile(name, *value, numericKeys, format.upperCaseLang); !written.isEmpty())
            text = line.name + ':' + written;
    }
    // the game skips names it does not know, so a renamed one can go in under both names
    for (auto it = missing.begin(); it != missing.end(); ++it) {
        const auto written = isShared(it.key()) ? toFile(it.key(), it.value(), numericKeys, format.upperCaseLang) : QString();
        if (written.isEmpty())
            continue;
        lines.append(it.key() + ':' + written);
        for (auto old = Renamed.begin(); old != Renamed.end(); ++old) {
            if (old.value() == it.key())
                lines.append(old.key() + ':' + written);
        }
    }
    const QString end = options.contains("\r\n") ? QStringLiteral("\r\n") : QStringLiteral("\n");
    return (lines.join(end) + end).toUtf8();
}

Values changes(const Values& before, const Values& now)
{
    Values result;
    for (auto it = now.begin(); it != now.end(); ++it) {
        const auto old = before.constFind(it.key());
        if (old == before.constEnd() || *old == it.value())
            continue;
        bool oldIsNumber = false;
        bool newIsNumber = false;
        const double oldNumber = old->toDouble(&oldIsNumber);
        const double newNumber = it.value().toDouble(&newIsNumber);
        // current versions keep whole degrees (1/40 of the fov value), old ones any number
        const double tolerance = it.key() == QLatin1String("fov") ? 0.024 : 0.001;
        if (oldIsNumber && newIsNumber && std::abs(oldNumber - newNumber) < tolerance)
            continue;
        result.insert(it.key(), it.value());
    }
    return result;
}

QString toJson(const Set& set)
{
    QJsonObject values;
    for (auto it = set.values.begin(); it != set.values.end(); ++it)
        values.insert(it.key(), it.value());
    return QString::fromUtf8(QJsonDocument(QJsonObject{ { "id", set.id }, { "values", values } }).toJson(QJsonDocument::Compact));
}

Set fromJson(const QString& json)
{
    const auto object = QJsonDocument::fromJson(json.toUtf8()).object();
    Set set{ object.value("id").toString(), {} };
    const auto values = object.value("values").toObject();
    for (auto it = values.begin(); it != values.end(); ++it) {
        if (isShared(it.key()) && it.value().isString())
            set.values.insert(it.key(), it.value().toString());
    }
    return set;
}

}  // namespace SharedGameOptions
