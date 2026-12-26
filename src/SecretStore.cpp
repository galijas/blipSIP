#include "SecretStore.h"

#include <qt6keychain/keychain.h>

static const QString kService = QStringLiteral("blipSIP");

void SecretStore::read(const QString &id, std::function<void(QString, QString)> done)
{
    auto *job = new QKeychain::ReadPasswordJob(kService, this);
    job->setKey(id);
    connect(job, &QKeychain::Job::finished, this, [job, done] {
        const bool ok = !job->error() || job->error() == QKeychain::EntryNotFound;
        done(job->textData(), ok ? QString() : job->errorString());
    });
    job->start();
}

void SecretStore::write(const QString &id, const QString &secret, std::function<void(QString)> done)
{
    auto *job = new QKeychain::WritePasswordJob(kService, this);
    job->setKey(id);
    job->setTextData(secret);
    connect(job, &QKeychain::Job::finished, this, [job, done] {
        done(job->error() ? job->errorString() : QString());
    });
    job->start();
}

void SecretStore::remove(const QString &id)
{
    auto *job = new QKeychain::DeletePasswordJob(kService, this);
    job->setKey(id);
    job->start();
}
