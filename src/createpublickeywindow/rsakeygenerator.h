#ifndef RSAKEYGENERATOR_H
#define RSAKEYGENERATOR_H

#include <QString>

class RsaKeyGenerator
{
public:
    static bool protectDirectory(const QString &path, QString *error);
    static bool movePrivateKey(const QString &source, const QString &destination, QString *error);
    static bool generate(int bits, const QString &comment, const QString &passphrase,
                         const QString &privatePath, const QString &publicPath,
                         QString *error);
};

#endif // RSAKEYGENERATOR_H
