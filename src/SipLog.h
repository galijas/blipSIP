#pragma once
#include <QByteArray>
#include <QCache>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <functional>

class Phone;

struct LogEntry {
    enum Kind { Sent, Received, Note };
    qint64 serial;
    QDateTime time;
    Kind kind;
    QString phoneId; // empty if it couldn't be matched to a phone
    QString phoneName;
    QString summary; // "INVITE", "200 OK (REGISTER)" or the note itself
    QString text;    // the full message, with password hashes and media keys hidden
};

// The most recent SIP messages, for the log window. GUI thread only.
class SipLog : public QObject {
    Q_OBJECT
public:
    static constexpr int kMaxEntries = 5000;
    using QObject::QObject;

    const QList<LogEntry> &entries() const { return m_entries; }
    void clear();
    void note(const Phone *phone, const QString &text);
    // phoneByTag resolves the ";blip=<tag>" marker blipSIP puts in its Contact URIs.
    void message(bool sent, const QString &peer, const QByteArray &raw, const std::function<const Phone *(int)> &phoneByTag);

    static QString format(const LogEntry &entry);

Q_SIGNALS:
    void added(const LogEntry &entry);
    void cleared();

private:
    struct Owner { QString id, name; };
    void append(LogEntry entry);

    QList<LogEntry> m_entries;
    QCache<QByteArray, Owner> m_owners{5000}; // by Call-ID
    qint64 m_serial = 0;
};
