#pragma once
#include <QLocalServer>
#include <QLockFile>
#include <QObject>

// One running copy per settings folder. A second one asks the first to come forward.
class SingleInstance : public QObject {
    Q_OBJECT
public:
    explicit SingleInstance(const QString &configDir, QObject *parent = nullptr);
    // False if another copy is running; it has then been asked to show itself.
    bool acquire();

Q_SIGNALS:
    void activationRequested();

private:
    QLockFile m_lock;
    QString m_name;
    QLocalServer m_server;
};
