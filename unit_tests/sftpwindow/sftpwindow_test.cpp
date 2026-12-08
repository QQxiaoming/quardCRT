#include <QtTest>
#include <QFile>
#include <QLineEdit>
#include <QMessageBox>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>

#include "sftpwindow.h"

class SftpWindowTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void localPathOnReturn();
    void invalidLocalPathOnReturn();
    void remotePathOnReturn();
};

void SftpWindowTest::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setApplicationName("tst_sftpwindow");
}

void SftpWindowTest::localPathOnReturn()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QVERIFY(QDir(directory.path()).mkdir("child"));
    QFile file(directory.filePath("child/test.txt"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();

    SftpWindow window;
    auto *path = window.findChild<QLineEdit *>("lineEditPathLocal");
    auto *tree = window.findChild<QTreeView *>("treeViewLocal");
    QVERIFY(path);
    QVERIFY(tree);
    auto *model = qobject_cast<QNativeFileSystemModel *>(tree->model());
    QVERIFY(model);

    path->setText(directory.path());
    QTest::keyClick(path, Qt::Key_Return);
    QCOMPARE(model->rootPath(), directory.path());
    QCOMPARE(model->rowCount(tree->rootIndex()), 1);
    QCOMPARE(model->data(model->index(0, 0, tree->rootIndex()), Qt::DisplayRole).toString(), QString("child"));

    path->setText("child");
    QTest::keyClick(path, Qt::Key_Enter);
    QCOMPARE(model->rootPath(), directory.filePath("child"));
    QCOMPARE(path->text(), model->rootPath());
    QCOMPARE(model->data(model->index(0, 0, tree->rootIndex()), Qt::DisplayRole).toString(), QString("test.txt"));
}

void SftpWindowTest::invalidLocalPathOnReturn()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QFile file(directory.filePath("file.txt"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();

    SftpWindow window;
    auto *path = window.findChild<QLineEdit *>("lineEditPathLocal");
    auto *tree = window.findChild<QTreeView *>("treeViewLocal");
    QVERIFY(path);
    QVERIFY(tree);
    auto *model = qobject_cast<QNativeFileSystemModel *>(tree->model());
    QVERIFY(model);
    const QString originalPath = model->rootPath();

    for (const QString &invalidPath : {directory.filePath("missing"), file.fileName(), QString()}) {
        path->setText(invalidPath);
        bool warningShown = false;
        QTimer::singleShot(0, &window, [&warningShown]() {
            auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (warning) {
                warningShown = true;
                warning->accept();
            }
        });
        QTest::keyClick(path, Qt::Key_Return);
        QVERIFY(warningShown);
        QCOMPARE(model->rootPath(), originalPath);
        QCOMPARE(path->text(), originalPath);
    }
}

void SftpWindowTest::remotePathOnReturn()
{
    SftpWindow window;
    auto *path = window.findChild<QLineEdit *>("lineEditPathRemote");
    auto *button = window.findChild<QToolButton *>("toolButtonPathRemote");
    QVERIFY(path);
    QVERIFY(button);
    QSignalSpy clicked(button, &QToolButton::clicked);
    path->setText("/somewhere");
    bool warningShown = false;
    QTimer::singleShot(0, &window, [&warningShown]() {
        auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (warning) {
            warningShown = true;
            warning->accept();
        }
    });
    QTest::keyClick(path, Qt::Key_Return);
    QCOMPARE(clicked.count(), 1);
    QVERIFY(warningShown);
    QVERIFY(path->text().isEmpty());
}

QTEST_MAIN(SftpWindowTest)
#include "sftpwindow_test.moc"
