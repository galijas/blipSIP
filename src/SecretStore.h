#pragma once
#include <QObject>
#include <functional>

// SIP secrets in the system keychain (libsecret/KWallet, Windows Credential
// Manager, macOS Keychain). All calls are asynchronous.
class SecretStore : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    // error is empty on success. A missing entry reads as an empty secret.
    void read(const QString &id, std::function<void(QString secret, QString error)> done);
    void write(const QString &id, const QString &secret, std::function<void(QString error)> done);
    void remove(const QString &id);
};
