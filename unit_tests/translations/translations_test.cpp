#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QLibraryInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <QTranslator>
#include <QtTest>

class TranslationsTest : public QObject
{
    Q_OBJECT

private:
    const QDir sourceDir{QStringLiteral(TRANSLATIONS_SOURCE_DIR)};

    QString tool(const QString &name) const
    {
        return QDir(QLibraryInfo::path(QLibraryInfo::BinariesPath)).filePath(name);
    }

    static QByteArray output(QProcess &process)
    {
        return process.readAllStandardOutput() + process.readAllStandardError();
    }

    static QStringList protocolSources()
    {
        return {
            "Start Local Shell", "Cannot start local shell:\n%1.",
            "Name Pipe Error", "Name Pipe error:\n%1.",
            "Raw Socket Error", "Raw Socket error:\n%1.",
            "Serial Error", "Serial error:\n%0\n%1.", "Serial port %1 has been removed.",
            "SSH2 Error", "SSH2 error:\n%1.", "Private key is required for public key authentication.",
            "Telnet Error", "Telnet error:\n%1."
        };
    }

private slots:
    void projectAndProtocolExtraction()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());

        QProcess project;
        project.start(tool("lupdate-pro"),
                      {sourceDir.filePath("quardCRT.pro"), "-dump-json", temp.filePath("project.json")});
        QVERIFY(project.waitForFinished(60000));
        QByteArray projectOutput = output(project);
        QVERIFY2(project.exitStatus() == QProcess::NormalExit && project.exitCode() == 0, projectOutput.constData());
        QVERIFY2(!projectOutput.contains("Unknown module(s)"), projectOutput.constData());
        QFile json(temp.filePath("project.json"));
        QVERIFY(json.open(QIODevice::ReadOnly));
        QVERIFY(json.readAll().contains("keychain_apple.mm"));

        QStringList args;
        for (const char *protocol : {"localshell", "namepipe", "rawsocket", "serial", "ssh2", "telnet"}) {
            args << sourceDir.filePath(QString("src/sessionswindow/sessionprotocol_%1.cpp").arg(protocol));
        }
        args << sourceDir.filePath("lib/QVNCClient/qvncclientwidget.cpp")
             << "-no-obsolete" << "-ts" << temp.filePath("protocols.ts");
        QProcess update;
        update.start(tool("lupdate"), args);
        QVERIFY(update.waitForFinished(60000));
        QByteArray updateOutput = output(update);
        QVERIFY2(update.exitStatus() == QProcess::NormalExit && update.exitCode() == 0, updateOutput.constData());
        QVERIFY2(!updateOutput.contains("Cannot invoke tr() like this"), updateOutput.constData());
        QVERIFY2(!updateOutput.contains("deprecated"), updateOutput.constData());

        QFile ts(temp.filePath("protocols.ts"));
        QVERIFY(ts.open(QIODevice::ReadOnly));
        QDomDocument document;
        QVERIFY(document.setContent(&ts));
        QSet<QString> sources;
        for (auto context = document.documentElement().firstChildElement("context"); !context.isNull();
             context = context.nextSiblingElement("context")) {
            if (context.firstChildElement("name").text() != "SessionsWindow")
                continue;
            for (auto message = context.firstChildElement("message"); !message.isNull();
                 message = message.nextSiblingElement("message")) {
                sources.insert(message.firstChildElement("source").text());
            }
        }
        const QStringList expectedSources = protocolSources();
        const QSet<QString> expected(expectedSources.cbegin(), expectedSources.cend());
        QCOMPARE(sources, expected);
    }

    void compiledProtocolTranslations()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        QDir languages(sourceDir.filePath("lang"));
        const QStringList catalogs = languages.entryList({"quardCRT_*.ts"}, QDir::Files);
        QVERIFY(!catalogs.isEmpty());
        for (const QString &catalog : catalogs) {
            if (catalog == "quardCRT_en_US.ts")
                continue;
            const QString qm = temp.filePath(catalog + ".qm");
            QProcess release;
            release.start(tool("lrelease"), {"-nounfinished", languages.filePath(catalog), "-qm", qm});
            QVERIFY(release.waitForFinished(60000));
            const QByteArray releaseOutput = output(release);
            QVERIFY2(release.exitStatus() == QProcess::NormalExit && release.exitCode() == 0, releaseOutput.constData());
            QTranslator translator;
            QVERIFY(translator.load(qm));
            for (const QString &source : protocolSources()) {
                QVERIFY2(!translator.translate("SessionsWindow", source.toUtf8().constData()).isEmpty(),
                         qPrintable(catalog + ": " + source));
            }
            if (catalog == "quardCRT_zh_CN.ts")
                QCOMPARE(translator.translate("SessionsWindow", "SSH2 Error"), QString::fromUtf8("SSH2 错误"));
            if (catalog == "quardCRT_zh_HK.ts")
                QCOMPARE(translator.translate("SessionsWindow", "Private key is required for public key authentication."),
                         QString::fromUtf8("公鑰認證需要私鑰。"));
        }
    }
};

QTEST_GUILESS_MAIN(TranslationsTest)
#include "translations_test.moc"
