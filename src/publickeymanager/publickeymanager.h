#ifndef PUBLICKEYMANAGER_H
#define PUBLICKEYMANAGER_H

#include <QDialog>

namespace Ui {
class PublicKeyManager;
}

class PublicKeyManager : public QDialog
{
    Q_OBJECT

public:
    explicit PublicKeyManager(QWidget *parent = nullptr, const QString &keyDirectory = QString());
    ~PublicKeyManager();

private slots:
    void refreshKeys();
    void copySelectedKey();
    void openKeyDirectory();
    void deleteSelectedKey();

private:
    QString selectedKeyPath() const;

    Ui::PublicKeyManager *ui;
    QString m_keyDirectory;
};

#endif // PUBLICKEYMANAGER_H
