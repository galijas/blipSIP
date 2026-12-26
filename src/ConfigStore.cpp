#include "ConfigStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

ConfigStore::ConfigStore(const QString &dir) : m_path(QDir(dir).filePath("blipsip.json"))
{
    QDir().mkpath(dir);
}

AppConfig ConfigStore::load(QString *error)
{
    AppConfig config;
    QFile file(m_path);
    if (!file.exists())
        return config;
    QJsonDocument doc;
    if (file.open(QIODevice::ReadOnly))
        doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!doc.isObject()) {
        const QString backup = m_path + ".damaged-" + QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss");
        QFile::rename(m_path, backup);
        *error = QString("The settings file could not be read, so blipSIP started with empty settings. "
                         "The old file was kept as %1").arg(backup);
        return config;
    }
    const QJsonObject o = doc.object();
    config.multiMode = o["multiMode"].toBool();
    config.selectedId = o["selectedId"].toString();
    config.theme = o["theme"].toString();
    config.plainTextSecrets = o["plainTextSecrets"].toBool();
    for (const auto &p : o["phones"].toArray())
        config.phones << PhoneConfig::fromJson(p.toObject());
    return config;
}

bool ConfigStore::save(const AppConfig &config, QString *error)
{
    QJsonArray phones;
    for (const PhoneConfig &p : config.phones)
        phones << p.toJson(config.plainTextSecrets);
    const QJsonObject o{{"version", 1}, {"multiMode", config.multiMode},
                        {"selectedId", config.selectedId}, {"theme", config.theme},
                        {"plainTextSecrets", config.plainTextSecrets}, {"phones", phones}};
    QSaveFile file(m_path);
    const bool ok = file.open(QIODevice::WriteOnly)
        && file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
        && file.write(QJsonDocument(o).toJson()) >= 0 && file.commit();
    if (!ok)
        *error = QString("Settings could not be saved: %1").arg(file.errorString());
    return ok;
}
