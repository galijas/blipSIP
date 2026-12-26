#include "SingleInstance.h"

#include <QCryptographicHash>
#include <QDir>
#include <QLocalSocket>

static QString prepared(const QString &dir)
{
    QDir().mkpath(dir);
    return QDir(dir).canonicalPath();
}

SingleInstance::SingleInstance(const QString &configDir, QObject *parent)
    : QObject(parent), m_lock(prepared(configDir) + "/blipsip.lock"),
      m_name("blipsip-" + QCryptographicHash::hash(prepared(configDir).toUtf8(), QCryptographicHash::Sha1).toHex())
{
    m_lock.setStaleLockTime(0); // only stale if the process that made it is gone
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *s = m_server.nextPendingConnection())
            s->deleteLater();
        Q_EMIT activationRequested();
    });
}

bool SingleInstance::acquire()
{
    if (!m_lock.tryLock(0) && m_lock.error() == QLockFile::LockFailedError) {
        QLocalSocket socket;
        socket.connectToServer(m_name);
        socket.waitForConnected(1000);
        return false;
    }
    // We hold the lock, so a leftover socket belongs to a copy that crashed.
    QLocalServer::removeServer(m_name);
    m_server.listen(m_name);
    return true;
}
