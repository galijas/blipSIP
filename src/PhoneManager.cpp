#include "PhoneManager.h"
#include "Phone.h"
#include "SipEngine.h"

#include <algorithm>

PhoneManager::PhoneManager(SipEngine *engine, const QString &configDir, QObject *parent)
    : QObject(parent), m_engine(engine), m_store(configDir)
{
    connect(engine, &SipEngine::selectedChanged, this, &PhoneManager::selectedChanged);
    connect(&m_callTimer, &QTimer::timeout, this, &PhoneManager::callNext);
}

void PhoneManager::load()
{
    QString error;
    const AppConfig config = m_store.load(&error);
    m_multiMode = config.multiMode;
    m_plainText = config.plainTextSecrets;
    m_theme = config.theme;
    Q_EMIT themeChanged(m_theme);

    for (const PhoneConfig &c : config.phones) {
        if (m_phones.size() >= BLIPSIP_MAX_PHONES)
            break;
        Phone *phone = create(c);
        if (c.id == config.selectedId)
            m_engine->setSelected(phone);
        if (m_plainText || !c.isConfigured())
            continue;
        m_waitingForSecret << phone;
        phone->setOfflineReason("Waiting for the system keychain…");
        m_secrets.read(c.id, [this, p = QPointer<Phone>(phone)](const QString &secret, const QString &err) {
            // If settings were saved meanwhile, updatePhone() already took it off the list.
            if (!p || !m_waitingForSecret.remove(p))
                return;
            if (err.isEmpty()) {
                PhoneConfig c = p->config();
                c.secret = secret;
                p->setConfig(c);
                applyEnabled();
            } else {
                m_waitingForSecret << p;
                p->setOfflineReason("Couldn't read the secret from the keychain. Enter it in settings.");
            }
        });
    }
    if (m_phones.isEmpty())
        create(PhoneConfig::create());
    if (!m_engine->selected())
        m_engine->setSelected(m_phones.first());
    applyEnabled();
    Q_EMIT phonesChanged();
    if (!error.isEmpty())
        Q_EMIT warning(error);
}

QList<Phone *> PhoneManager::visiblePhones() const
{
    if (m_multiMode)
        return m_phones;
    return selected() ? QList<Phone *>{selected()} : QList<Phone *>{};
}

Phone *PhoneManager::selected() const { return m_engine->selected(); }

void PhoneManager::select(Phone *phone)
{
    if (phone == selected())
        return;
    m_engine->setSelected(phone);
    save();
}

bool PhoneManager::isFull() const { return m_phones.size() >= BLIPSIP_MAX_PHONES; }

void PhoneManager::setMultiMode(bool on)
{
    if (m_multiMode == on)
        return;
    m_multiMode = on;
    m_callQueue.clear();
    applyEnabled();
    save();
    Q_EMIT phonesChanged();
}

void PhoneManager::setTheme(const QString &theme)
{
    m_theme = theme;
    save();
    Q_EMIT themeChanged(theme);
}

Phone *PhoneManager::create(const PhoneConfig &config)
{
    auto *phone = new Phone(m_engine, config, this);
    m_phones << phone;
    return phone;
}

void PhoneManager::applyEnabled()
{
    for (Phone *p : m_phones)
        p->setEnabled((m_multiMode || p == selected()) && !m_waitingForSecret.contains(p));
}

Phone *PhoneManager::addPhone()
{
    if (isFull())
        return nullptr;
    Phone *phone = create(PhoneConfig::create());
    m_engine->setSelected(phone);
    applyEnabled();
    save();
    Q_EMIT phonesChanged();
    return phone;
}

PhoneManager::AddResult PhoneManager::addPhones(const QList<PhoneConfig> &configs)
{
    AddResult result;
    auto key = [](const PhoneConfig &c) {
        return QString("%1@%2:%3").arg(c.username, c.address.toLower()).arg(c.effectivePort());
    };
    QSet<QString> known;
    QList<Phone *> blanks;
    for (Phone *p : m_phones) {
        if (p->config().isConfigured())
            known << key(p->config());
        else
            blanks << p;
    }
    QList<Phone *> added, replaced;
    for (const PhoneConfig &c : configs) {
        if (known.contains(key(c))) {
            ++result.duplicates;
        } else if (m_phones.size() - blanks.size() >= BLIPSIP_MAX_PHONES) {
            ++result.overLimit;
        } else {
            if (!blanks.isEmpty()) { // replace phones that were never set up
                Phone *blank = blanks.takeFirst();
                m_phones.removeAll(blank);
                replaced << blank;
            }
            known << key(c);
            added << create(c);
            ++result.added;
        }
    }
    if (added.isEmpty())
        return result;
    if (!m_phones.contains(selected()))
        m_engine->setSelected(added.first());
    applyEnabled();
    save();
    for (Phone *p : added)
        writeSecret(p);
    Q_EMIT phonesChanged(); // the UI drops the replaced phones' cards here
    for (Phone *p : replaced)
        p->deleteLater();
    return result;
}

void PhoneManager::removePhone(Phone *phone)
{
    const int index = m_phones.indexOf(phone);
    if (index < 0)
        return;
    m_phones.removeAt(index);
    m_waitingForSecret.remove(phone);
    if (!m_plainText && phone->config().isConfigured())
        m_secrets.remove(phone->config().id);
    if (m_phones.isEmpty())
        create(PhoneConfig::create());
    if (selected() == phone)
        m_engine->setSelected(m_phones[qMin(index, int(m_phones.size()) - 1)]);
    applyEnabled();
    save();
    Q_EMIT phonesChanged(); // lets the UI drop its card before the phone goes away
    phone->deleteLater();
}

QList<Phone *> PhoneManager::readyToCall(const QString &number) const
{
    QList<Phone *> ready;
    for (Phone *p : m_phones)
        if (p->isRegistered() && !p->inCall() && p->config().username != number)
            ready << p;
    return ready;
}

void PhoneManager::callFromAll(const QString &number, int delayMs)
{
    m_callNumber = number;
    m_callQueue.clear();
    for (Phone *p : readyToCall(number))
        m_callQueue << p;
    m_callTimer.start(delayMs);
    callNext();
}

void PhoneManager::callNext()
{
    // Phones may have been removed, or got a call, since the list was made.
    while (!m_callQueue.isEmpty()) {
        const QPointer<Phone> p = m_callQueue.takeFirst();
        if (p && m_phones.contains(p) && p->isRegistered() && !p->inCall()) {
            p->dial(m_callNumber);
            break;
        }
    }
    if (m_callQueue.isEmpty())
        m_callTimer.stop();
}

void PhoneManager::hangUpAll()
{
    m_callQueue.clear();
    m_callTimer.stop();
    for (Phone *p : m_phones)
        p->hangup();
}

bool PhoneManager::hasCalls() const
{
    return !m_callQueue.isEmpty()
        || std::any_of(m_phones.begin(), m_phones.end(), [](const Phone *p) { return p->inCall(); });
}

void PhoneManager::removeAll()
{
    m_callQueue.clear();
    const QList<Phone *> removed = m_phones;
    m_phones.clear();
    m_waitingForSecret.clear();
    if (!m_plainText) {
        for (Phone *p : removed)
            if (p->config().isConfigured())
                m_secrets.remove(p->config().id);
    }
    m_engine->setSelected(create(PhoneConfig::create()));
    applyEnabled();
    save();
    Q_EMIT phonesChanged(); // the UI drops the removed phones' cards here
    for (Phone *p : removed)
        p->deleteLater();
}

void PhoneManager::updatePhone(Phone *phone, const PhoneConfig &config)
{
    const bool secretChanged = config.secret != phone->config().secret;
    if (secretChanged)
        m_waitingForSecret.remove(phone);
    phone->setConfig(config);
    applyEnabled();
    save();
    if (secretChanged)
        writeSecret(phone);
}

void PhoneManager::writeSecret(Phone *phone)
{
    if (m_plainText)
        return; // save() wrote it
    const PhoneConfig &c = phone->config();
    if (c.secret.isEmpty())
        return m_secrets.remove(c.id);
    m_secrets.write(c.id, c.secret, [this](const QString &error) {
        if (!error.isEmpty() && !m_plainText && !m_keychainReported) {
            m_keychainReported = true;
            Q_EMIT keychainUnavailable(error);
        }
    });
}

void PhoneManager::usePlainTextSecrets()
{
    m_plainText = true;
    save();
}

void PhoneManager::save()
{
    AppConfig config;
    config.multiMode = m_multiMode;
    config.theme = m_theme;
    config.plainTextSecrets = m_plainText;
    if (selected())
        config.selectedId = selected()->config().id;
    for (Phone *p : m_phones)
        config.phones << p->config();
    QString error;
    if (!m_store.save(config, &error))
        Q_EMIT warning(error);
}
