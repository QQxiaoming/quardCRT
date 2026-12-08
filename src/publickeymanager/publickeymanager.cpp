#include "publickeymanager.h"
#include "ui_publickeymanager.h"

#include <QClipboard>
#include <QDir>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTableWidgetItem>
#include <QUrl>
#include <QApplication>
#include <QDebug>

PublicKeyManager::PublicKeyManager(QWidget *parent, const QString &keyDirectory)
    : QDialog(parent)
    , ui(new Ui::PublicKeyManager)
    , m_keyDirectory(keyDirectory.isEmpty()
                         ? QDir(QStandardPaths::writableLocation(QStandardPaths::HomeLocation))
                               .filePath(QStringLiteral(".ssh"))
                         : keyDirectory)
{
    ui->setupUi(this);
    ui->tableWidgetKeys->horizontalHeader()->setStretchLastSection(true);
    ui->tableWidgetKeys->setColumnWidth(0, 220);
    ui->tableWidgetKeys->setColumnWidth(1, 150);
    ui->tableWidgetKeys->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->tableWidgetKeys->setSelectionMode(QAbstractItemView::SingleSelection);

    connect(ui->buttonRefresh, &QPushButton::clicked, this, &PublicKeyManager::refreshKeys);
    connect(ui->buttonCopy, &QPushButton::clicked, this, &PublicKeyManager::copySelectedKey);
    connect(ui->buttonOpenFolder, &QPushButton::clicked, this, &PublicKeyManager::openKeyDirectory);
    connect(ui->buttonDelete, &QPushButton::clicked, this, &PublicKeyManager::deleteSelectedKey);
    connect(ui->buttonClose, &QPushButton::clicked, this, &QDialog::accept);
    connect(ui->tableWidgetKeys, &QTableWidget::itemSelectionChanged, this, [this]() {
        const bool selected = !selectedKeyPath().isEmpty();
        ui->buttonCopy->setEnabled(selected);
        ui->buttonOpenFolder->setEnabled(selected);
        ui->buttonDelete->setEnabled(selected);
    });

    refreshKeys();
}

PublicKeyManager::~PublicKeyManager()
{
    delete ui;
}

QString PublicKeyManager::selectedKeyPath() const
{
    const QList<QTableWidgetItem *> selectedItems = ui->tableWidgetKeys->selectedItems();
    return selectedItems.isEmpty() ? QString() : selectedItems.first()->data(Qt::UserRole).toString();
}

void PublicKeyManager::refreshKeys()
{
    ui->tableWidgetKeys->setRowCount(0);
    ui->buttonCopy->setEnabled(false);
    ui->buttonOpenFolder->setEnabled(false);
    ui->buttonDelete->setEnabled(false);
    QDir directory(m_keyDirectory);
    if(!directory.exists()) {
        ui->labelStatus->setText(tr("No SSH key directory found at %1.").arg(m_keyDirectory));
        return;
    }

    const QFileInfoList publicKeys = directory.entryInfoList(
        {QStringLiteral("*.pub")}, QDir::Files | QDir::Readable, QDir::Name);
    for(const QFileInfo &keyInfo : publicKeys) {
        QFile keyFile(keyInfo.absoluteFilePath());
        if(!keyFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            qWarning() << "Unable to read public key file" << keyInfo.absoluteFilePath()
                       << keyFile.errorString();
            continue;
        }
        const QString publicKey = QString::fromUtf8(keyFile.readLine()).trimmed();
        const QStringList fields = publicKey.split(QRegularExpression(QStringLiteral("\\s+")),
                                                    Qt::SkipEmptyParts);
        if(fields.size() < 2) {
            qWarning() << "Ignoring malformed public key file" << keyInfo.absoluteFilePath();
            continue;
        }
        const QString comment = fields.mid(2).join(QLatin1Char(' '));
        const int row = ui->tableWidgetKeys->rowCount();
        ui->tableWidgetKeys->insertRow(row);

        auto *fileItem = new QTableWidgetItem(keyInfo.fileName());
        fileItem->setData(Qt::UserRole, keyInfo.absoluteFilePath());
        ui->tableWidgetKeys->setItem(row, 0, fileItem);
        ui->tableWidgetKeys->setItem(row, 1, new QTableWidgetItem(fields.at(0)));
        ui->tableWidgetKeys->setItem(row, 2, new QTableWidgetItem(comment));
    }

    const int keyCount = ui->tableWidgetKeys->rowCount();
    ui->labelStatus->setText(keyCount == 0
                                 ? tr("No public keys found in %1.").arg(m_keyDirectory)
                                 : tr("%1 public key(s) found in %2.").arg(keyCount).arg(m_keyDirectory));
    ui->buttonCopy->setEnabled(false);
    ui->buttonOpenFolder->setEnabled(false);
    ui->buttonDelete->setEnabled(false);
}

void PublicKeyManager::copySelectedKey()
{
    const QString path = selectedKeyPath();
    if(path.isEmpty()) {
        return;
    }
    QFile keyFile(path);
    if(!keyFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::critical(this, tr("Public Key Manager"),
                              tr("Unable to read public key file: %1").arg(keyFile.errorString()));
        return;
    }
    QApplication::clipboard()->setText(QString::fromUtf8(keyFile.readAll()).trimmed());
}

void PublicKeyManager::openKeyDirectory()
{
    const QString path = selectedKeyPath();
    if(path.isEmpty()) {
        return;
    }
    const QUrl directoryUrl = QUrl::fromLocalFile(QFileInfo(path).absolutePath());
    if(!QDesktopServices::openUrl(directoryUrl)) {
        QMessageBox::critical(this, tr("Public Key Manager"), tr("Unable to open the key directory."));
    }
}

void PublicKeyManager::deleteSelectedKey()
{
    const QString path = selectedKeyPath();
    if(path.isEmpty()) {
        return;
    }
    if(QMessageBox::question(this, tr("Delete Public Key"),
                             tr("Delete the public key file %1?\nThe associated private key will not be deleted.")
                                 .arg(QFileInfo(path).fileName()),
                             QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    if(!QFile::remove(path)) {
        QMessageBox::critical(this, tr("Public Key Manager"), tr("Unable to delete the public key file."));
        return;
    }
    refreshKeys();
}
