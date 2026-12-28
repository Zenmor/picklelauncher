// SPDX-License-Identifier: GPL-3.0-only

#include <QTest>

#include "gameoptions/SharedGameOptions.h"

using namespace SharedGameOptions;

class SharedGameOptionsTest : public QObject {
    Q_OBJECT

   private slots:
    void formats()
    {
        QVERIFY(formatOf("1.8.9", 0).numericKeys && formatOf("1.8.9", 0).upperCaseLang);
        QVERIFY(formatOf("1.12.2", 0).numericKeys && !formatOf("1.12.2", 0).upperCaseLang);
        QVERIFY(formatOf("b1.7.3", 0).numericKeys);
        QCOMPARE(formatOf("1.13.2", 0).dataVersion, 1631);
        QVERIFY(!formatOf("1.13-pre1", 0).known);
        QVERIFY(!formatOf("18w10a", 0).known);
        QCOMPARE(formatOf("26.4.1", 5141).dataVersion, 5141);
        QVERIFY(!formatOf("26.4.1", 5141).numericKeys);
    }

    void oldToNew()
    {
        const auto values = read(
            "fov:0.5\nlang:en_US\nkey_key.forward:200\nkey_key.attack:-100\nkey_key.pickItem:-97\nkey_key.drop:0\nkey_key.swapHands:33\n");
        QCOMPARE(values["lang"], "en_us");
        QCOMPARE(values["key_key.forward"], "key.keyboard.up");
        QCOMPARE(values["key_key.attack"], "key.mouse.left");
        QCOMPARE(values["key_key.pickItem"], "key.mouse.4");
        QCOMPARE(values["key_key.drop"], "key.keyboard.unknown");
        QCOMPARE(values["key_key.swapOffhand"], "key.keyboard.f");
        const auto file = write("version:3465\nfov:0.0\nlang:de_de\nkey_key.forward:key.keyboard.w\n", values, formatOf("1.20.1", 3465));
        QVERIFY(file.startsWith("version:3465\nfov:0.5\nlang:en_us\nkey_key.forward:key.keyboard.up\n"));
        QCOMPARE(read(file), values);
    }

    void newToOldAndBack()
    {
        const Values values{ { "guiScale", "5" },
                             { "key_key.attack", "key.mouse.5" },
                             { "key_key.forward", "key.keyboard.w" },
                             { "key_key.swapOffhand", "key.keyboard.left.alt" },
                             { "lang", "pt_br" } };
        const auto file = write({}, values, formatOf("1.8.9", 0));
        QVERIFY(!file.contains("version:"));
        QVERIFY(file.contains("lang:pt_BR\n"));
        QVERIFY(file.contains("guiScale:3\n"));
        QVERIFY(file.contains("key_key.attack:-96\n"));
        QVERIFY(file.contains("key_key.swapHands:56\n"));
        auto expected = values;
        expected["guiScale"] = "3";
        QCOMPARE(read(file), expected);
    }

    void otherLinesStay()
    {
        const QByteArray file =
            "version:3465\r\nrenderDistance:32\r\nkey_key.jei.toggle:key.keyboard.o\r\nresourcePacks:[\"a:b\"]\r\nfov:0.0\r\n";
        QCOMPARE(write(file, { { "fov", "1.0" } }, formatOf("1.20.1", 3465)), QByteArray(file).replace("fov:0.0", "fov:1.0"));
        QCOMPARE(read(file).size(), 1);
    }

    void newFileNeedsAKnownVersion()
    {
        QVERIFY(write({}, { { "fov", "1.0" } }, formatOf("18w10a", 0)).isEmpty());
        QCOMPARE(write({}, { { "fov", "1.0" } }, formatOf("1.21.1", 3955)), QByteArray("version:3955\nfov:1.0\n"));
    }

    void instanceMovedToAnotherVersion()
    {
        const Values values{ { "key_key.forward", "key.keyboard.up" } };
        // up: the game upgrades the file itself, so it has to stay in the old form
        QCOMPARE(write("version:1343\nkey_key.forward:17\n", values, formatOf("1.20.1", 3465)),
                 QByteArray("version:1343\nkey_key.forward:200\n"));
        // down
        QCOMPARE(write("version:3465\nkey_key.forward:key.keyboard.w\n", values, formatOf("1.12.2", 0)),
                 QByteArray("version:3465\nkey_key.forward:200\n"));
    }

    void forgeModifiersStay()
    {
        const QByteArray file = "key_key.forward:17:CONTROL\n";
        QVERIFY(read(file).isEmpty());
        QCOMPARE(write(file, { { "key_key.forward", "key.keyboard.up" } }, formatOf("1.12.2", 0)), file);
    }

    void roundingIsNoChange()
    {
        const Values before{ { "fov", "0.1234" }, { "lang", "en_us" }, { "soundCategory_master", "1" } };
        QVERIFY(changes(before, { { "fov", "0.1" }, { "lang", "en_us" }, { "soundCategory_master", "1.0" } }).isEmpty());
        QCOMPARE(changes(before, { { "fov", "0.5" }, { "lang", "de_de" } }), (Values{ { "fov", "0.5" }, { "lang", "de_de" } }));
        // a setting the older version does not have says nothing
        QVERIFY(changes({}, { { "soundCategory_ui", "0.2" } }).isEmpty());
    }

    void json()
    {
        const Set set{ "id", { { "fov", "0.5" } } };
        QCOMPARE(fromJson(toJson(set)).values, set.values);
        QVERIFY(fromJson("{\"id\":\"x\",\"values\":{\"renderDistance\":\"32\"}}").values.isEmpty());
        QVERIFY(fromJson("junk").id.isEmpty());
    }
};

QTEST_GUILESS_MAIN(SharedGameOptionsTest)

#include "SharedGameOptions_test.moc"
