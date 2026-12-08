#include "createpublickey.h"
#include "rsakeygenerator.h"
#include "ui_createpublickey.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QStandardPaths>
#include <QTemporaryDir>

CreatePublicKey::CreatePublicKey(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::CreatePublicKey)
{
    ui->setupUi(this);

    ui->comboBoxKeyType->addItem(QStringLiteral("RSA"), QStringLiteral("rsa"));
    ui->spinBoxKeyLength->setRange(2048, 16384);
    ui->spinBoxKeyLength->setSingleStep(256);
    ui->spinBoxKeyLength->setValue(3072);

    const QString sshDirectory = QDir(QStandardPaths::writableLocation(QStandardPaths::HomeLocation))
                                     .filePath(QStringLiteral(".ssh"));
    ui->lineEditPrivateKeyPath->setText(QDir(sshDirectory).filePath(QStringLiteral("id_rsa")));
    ui->lineEditPublicKeyPath->setText(ui->lineEditPrivateKeyPath->text() + QStringLiteral(".pub"));
    ui->lineEditPassphrase->setEchoMode(QLineEdit::Password);
    ui->lineEditConfirmPassphrase->setEchoMode(QLineEdit::Password);
    connect(ui->toolButtonBrowsePrivateKey, &QToolButton::clicked,
            this, &CreatePublicKey::choosePrivateKeyPath);
    connect(ui->toolButtonBrowsePublicKey, &QToolButton::clicked,
            this, &CreatePublicKey::choosePublicKeyPath);
    connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &CreatePublicKey::generateKey);
    connect(ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

CreatePublicKey::~CreatePublicKey()
{
    delete ui;
}

void CreatePublicKey::choosePrivateKeyPath()
{
    const QString path = QFileDialog::getSaveFileName(this, tr("Private Key path"),
                                                       ui->lineEditPrivateKeyPath->text());
    if(path.isEmpty()) {
        return;
    }
    const QString previousPublicPath = ui->lineEditPublicKeyPath->text();
    const QString previousPrivatePath = ui->lineEditPrivateKeyPath->text();
    ui->lineEditPrivateKeyPath->setText(path);
    if(previousPublicPath.isEmpty()
       || previousPublicPath == previousPrivatePath + QStringLiteral(".pub")) {
        ui->lineEditPublicKeyPath->setText(path + QStringLiteral(".pub"));
    }
}

void CreatePublicKey::choosePublicKeyPath()
{
    const QString path = QFileDialog::getSaveFileName(this, tr("Public key path"),
                                                       ui->lineEditPublicKeyPath->text());
    if(!path.isEmpty()) {
        ui->lineEditPublicKeyPath->setText(path);
    }
}

void CreatePublicKey::generateKey()
{
    const QString passphrase = ui->lineEditPassphrase->text();
    if(passphrase != ui->lineEditConfirmPassphrase->text()) {
        QMessageBox::warning(this, tr("Key Generation"), tr("Passphrases do not match."));
        return;
    }
    if(passphrase.contains(QChar::Null)) {
        QMessageBox::warning(this, tr("Key Generation"), tr("Passphrase cannot contain a null character."));
        return;
    }

    const QString privatePathValue = ui->lineEditPrivateKeyPath->text().trimmed();
    const QString publicPathValue = ui->lineEditPublicKeyPath->text().trimmed();
    if(privatePathValue.isEmpty() || publicPathValue.isEmpty()) {
        QMessageBox::warning(this, tr("Key Generation"), tr("Choose paths for both key files."));
        return;
    }
    const QString privatePath = QDir::cleanPath(QFileInfo(privatePathValue).absoluteFilePath());
    const QString publicPath = QDir::cleanPath(QFileInfo(publicPathValue).absoluteFilePath());
    if(privatePath.isEmpty() || publicPath.isEmpty() || privatePath == publicPath) {
        QMessageBox::warning(this, tr("Key Generation"), tr("Choose different private and public key paths."));
        return;
    }
    if(QFileInfo::exists(privatePath) || QFileInfo::exists(publicPath)) {
        QMessageBox::warning(this, tr("Key Generation"),
                             tr("A key file already exists at the selected path. Choose another path."));
        return;
    }

    const QString privateDirectory = QFileInfo(privatePath).absolutePath();
    const QString publicDirectory = QFileInfo(publicPath).absolutePath();
    if(!QDir().mkpath(privateDirectory) || !QDir().mkpath(publicDirectory)) {
        QMessageBox::critical(this, tr("Key Generation"), tr("Unable to create the key directory."));
        return;
    }

    QTemporaryDir temporaryDirectory(QDir(privateDirectory).filePath(QStringLiteral(".quardcrt-keygen-XXXXXX")));
    if(!temporaryDirectory.isValid()) {
        QMessageBox::critical(this, tr("Key Generation"), tr("Unable to create a temporary key directory."));
        return;
    }
    QString generationError;
    if(!RsaKeyGenerator::protectDirectory(temporaryDirectory.path(), &generationError)) {
        QMessageBox::critical(this, tr("Key Generation"),
                              tr("Unable to protect the temporary key directory: %1").arg(generationError));
        return;
    }
    const QString temporaryPrivatePath = temporaryDirectory.filePath(QStringLiteral("key"));
    const QString temporaryPublicPath = temporaryPrivatePath + QStringLiteral(".pub");

    if(!RsaKeyGenerator::generate(ui->spinBoxKeyLength->value(), ui->lineEditComment->text(),
                                  passphrase, temporaryPrivatePath, temporaryPublicPath,
                                  &generationError)) {
        QMessageBox::critical(this, tr("Key Generation"),
                              tr("Key generation failed: %1").arg(generationError));
        return;
    }

    if(!RsaKeyGenerator::movePrivateKey(temporaryPrivatePath, privatePath, &generationError)) {
        QMessageBox::critical(this, tr("Key Generation"),
                              tr("Unable to save the private key file: %1").arg(generationError));
        return;
    }
    if(!QFile::copy(temporaryPublicPath, publicPath)) {
        QString error = tr("Unable to save the public key file. The path may already exist.");
        if(!QFile::remove(privatePath) && QFileInfo::exists(privatePath)) {
            error += tr(" The private key file could not be removed: %1").arg(privatePath);
        }
        QMessageBox::critical(this, tr("Key Generation"), error);
        return;
    }

    QMessageBox::information(this, tr("Key Generation"),
                             tr("Key pair created successfully."));
    accept();
}
