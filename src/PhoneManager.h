#pragma once
#include "ConfigStore.h"
#include "SecretStore.h"

#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>

class Phone;
class SipEngine;

// The list of phones, single/multiple mode, and saving all of it.
class PhoneManager : public QObject {
    Q_OBJECT
public:
    PhoneManager(SipEngine *engine, const QString &configDir, QObject *parent = nullptr);

    void load(); // connect to the signals first
    SipEngine *engine() const { return m_engine; }

    QList<Phone *> phones() const { return m_phones; }
    QList<Phone *> visiblePhones() const;
    Phone *selected() const;
    void select(Phone *phone);

    bool multiMode() const { return m_multiMode; }
    // Single mode shows the selected phone; the others are kept but unregistered.
    void setMultiMode(bool on);
    void setTheme(const QString &theme); // see AppConfig::theme

    bool isFull() const;
    Phone *addPhone();
    struct AddResult { int added = 0; int duplicates = 0; int overLimit = 0; };
    AddResult addPhones(const QList<PhoneConfig> &configs);
    void removePhone(Phone *phone);
    void removeAll(); // leaves one phone that isn't set up
    // Phones that are online and free, without the one whose own number this is.
    QList<Phone *> readyToCall(const QString &number) const;
    void callFromAll(const QString &number, int delayMs);
    void hangUpAll(); // also stops callFromAll()
    bool hasCalls() const;

    void updatePhone(Phone *phone, const PhoneConfig &config);

    // Call after the user agrees to it, in response to keychainUnavailable().
    void usePlainTextSecrets();

Q_SIGNALS:
    void phonesChanged();
    void themeChanged(const QString &theme);
    void selectedChanged();
    void warning(const QString &message);
    void keychainUnavailable(const QString &reason); // at most once per run

private:
    Phone *create(const PhoneConfig &config);
    void callNext();
    void applyEnabled();
    void save();
    void writeSecret(Phone *phone);

    SipEngine *m_engine;
    ConfigStore m_store;
    SecretStore m_secrets;
    QList<Phone *> m_phones;
    QSet<Phone *> m_waitingForSecret;
    QList<QPointer<Phone>> m_callQueue;
    QString m_callNumber;
    QTimer m_callTimer;
    bool m_multiMode = false;
    QString m_theme;
    bool m_plainText = false;
    bool m_keychainReported = false;
};
