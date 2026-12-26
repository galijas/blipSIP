#pragma once
#include "PhoneConfig.h"

#include <QList>

struct AppConfig {
    bool multiMode = false;
    QString selectedId;
    QString theme; // "dark", "light", or empty to follow the system
    // Set only after the user agrees, when no system keychain is available.
    bool plainTextSecrets = false;
    QList<PhoneConfig> phones;
};

class ConfigStore {
public:
    explicit ConfigStore(const QString &dir);
    // Returns defaults if there is no file. A damaged file is renamed, never overwritten.
    AppConfig load(QString *error);
    bool save(const AppConfig &config, QString *error);

private:
    QString m_path;
};
