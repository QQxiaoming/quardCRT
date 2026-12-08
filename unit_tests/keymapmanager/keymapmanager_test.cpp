#include "keymapmanager.h"
#include "KeyboardTranslator.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QtTest>

class KeyMapManagerTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(settingsDirectory.isValid());
        QCoreApplication::setApplicationName("keymapmanager-test");
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDirectory.path());
    }

    void displaysAllMappingsAndChangesLayout()
    {
        keyMapManager window;
        const QStringList layouts = KeyboardTranslatorManager::instance()->allTranslators();
        window.setAvailableKeyBindings(layouts);
        auto *combo = window.findChild<QComboBox *>("comboBoxKeyBinding");
        auto *table = window.findChild<QTableWidget *>("tableKeyBindings");
        auto *description = window.findChild<QLabel *>("labelDescription");
        QVERIFY(combo);
        QVERIFY(table);
        QVERIFY(description);

        for(const QString &layout : layouts) {
            combo->setCurrentText(layout);
            const auto *translator = KeyboardTranslatorManager::instance()->findTranslator(layout);
            QVERIFY(translator);
            QCOMPARE(table->rowCount(), translator->entries().size());
            QCOMPARE(description->text(), translator->description());
        }

        combo->setCurrentText("linux_default");
        bool foundEscape = false;
        bool foundScroll = false;
        bool foundCursorState = false;
        bool foundControlBackspace = false;
        for(int row = 0; row < table->rowCount(); ++row) {
            const QString key = table->item(row, 0)->text();
            const QString modifiers = table->item(row, 1)->text();
            const QString state = table->item(row, 2)->text();
            const QString output = table->item(row, 3)->text();
            foundEscape |= key == QKeySequence(Qt::Key_Escape).toString(QKeySequence::NativeText) && output == "\\E";
            foundScroll |= key == QKeySequence(Qt::Key_Up).toString(QKeySequence::NativeText)
                           && modifiers.contains("Shift pressed")
                           && state.contains("Alternate screen disabled") && output == "Scroll up one line";
            foundCursorState |= key == QKeySequence(Qt::Key_Up).toString(QKeySequence::NativeText)
                                && state.contains("Application cursor keys enabled")
                                && output == "\\EOA";
            foundControlBackspace |= key == QKeySequence(Qt::Key_Backspace).toString(QKeySequence::NativeText)
                                     && output == "\\x7f";
        }
        QVERIFY(foundEscape);
        QVERIFY(foundScroll);
        QVERIFY(foundCursorState);
        QVERIFY(foundControlBackspace);
    }

    void filtersAndClearsOldResultsOnLoadFailure()
    {
        keyMapManager window;
        window.setAvailableKeyBindings({"linux_default", "missing-layout"});
        auto *combo = window.findChild<QComboBox *>("comboBoxKeyBinding");
        auto *table = window.findChild<QTableWidget *>("tableKeyBindings");
        auto *filter = window.findChild<QLineEdit *>("lineEditFilter");
        auto *description = window.findChild<QLabel *>("labelDescription");
        auto *buttons = window.findChild<QDialogButtonBox *>("buttonBox");
        QVERIFY(combo);
        QVERIFY(table);
        QVERIFY(filter);
        QVERIFY(description);
        QVERIFY(buttons);
        combo->setCurrentText("linux_default");
        filter->setText("scroll up one line");
        int visibleRows = 0;
        for(int row = 0; row < table->rowCount(); ++row) {
            if(!table->isRowHidden(row)) {
                ++visibleRows;
                QVERIFY(table->item(row, 3)->text().contains("scroll up one line", Qt::CaseInsensitive));
            }
        }
        QVERIFY(visibleRows > 0);
        QVERIFY(visibleRows < table->rowCount());

        combo->setCurrentText("missing-layout");
        QCOMPARE(table->rowCount(), 0);
        QVERIFY(description->text().contains("missing-layout"));
        QVERIFY(!buttons->button(QDialogButtonBox::Ok)->isEnabled());
        combo->setCurrentText("linux_default");
        QVERIFY(table->rowCount() > 0);
        QVERIFY(buttons->button(QDialogButtonBox::Ok)->isEnabled());
        int visibleAfterRestore = 0;
        for(int row = 0; row < table->rowCount(); ++row) {
            visibleAfterRestore += !table->isRowHidden(row);
        }
        QCOMPARE(visibleAfterRestore, visibleRows);
    }

    void acceptSavesAndCancelRestoresSelection()
    {
        keyMapManager window;
        window.setAvailableKeyBindings({"linux_default", "vt100"});
        auto *combo = window.findChild<QComboBox *>("comboBoxKeyBinding");
        auto *buttons = window.findChild<QDialogButtonBox *>("buttonBox");
        QVERIFY(combo);
        QVERIFY(buttons);
        QSignalSpy spy(&window, &keyMapManager::keyBindingChanged);
        QVERIFY(spy.isValid());

        window.show();
        QVERIFY(window.isVisible());
        combo->setCurrentText("vt100");
        buttons->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toString(), QString("vt100"));
        QVERIFY(!window.isVisible());

        window.show();
        QVERIFY(window.isVisible());
        combo->setCurrentText("linux_default");
        buttons->button(QDialogButtonBox::Cancel)->click();
        QCOMPARE(window.getCurrentKeyBinding(), QString("vt100"));
        QCOMPARE(spy.count(), 0);
        QVERIFY(!window.isVisible());
    }

private:
    QTemporaryDir settingsDirectory;
};

QTEST_MAIN(KeyMapManagerTest)

#include "keymapmanager_test.moc"
