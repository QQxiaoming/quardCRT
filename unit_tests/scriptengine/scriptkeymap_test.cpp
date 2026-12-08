#include "scriptkeymap.h"

#include <QtTest>

class ScriptKeyMapTest : public QObject
{
    Q_OBJECT

private slots:
    void mapsKnownKeysAndAliases()
    {
        const auto keys = ScriptKeyMap::fromNames({"Ctrl", "F12", "A", "9", "Del"});
        const QList<Qt::Key> expected = {
            Qt::Key_Control, Qt::Key_F12, Qt::Key_A, Qt::Key_9, Qt::Key_Delete
        };

        QCOMPARE(keys.size(), expected.size());
        for (qsizetype i = 0; i < expected.size(); ++i) {
            QCOMPARE(keys.at(i), expected.at(i));
        }
    }

    void mapsUnknownKeysToUnknown()
    {
        const auto keys = ScriptKeyMap::fromNames({"NotAKey"});

        QCOMPARE(keys.size(), 1);
        QCOMPARE(keys.first(), Qt::Key_unknown);
    }

    void preservesUnknownKeysAndInputOrder()
    {
        const auto keys = ScriptKeyMap::fromNames({"A", "NotAKey", "B"});

        QCOMPARE(keys.size(), 3);
        QCOMPARE(keys.at(0), Qt::Key_A);
        QCOMPARE(keys.at(1), Qt::Key_unknown);
        QCOMPARE(keys.at(2), Qt::Key_B);
    }
};

QTEST_APPLESS_MAIN(ScriptKeyMapTest)

#include "scriptkeymap_test.moc"
