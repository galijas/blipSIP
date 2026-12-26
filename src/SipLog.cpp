#include "SipLog.h"
#include "Phone.h"

#include <QRegularExpression>

void SipLog::clear()
{
    m_entries.clear();
    Q_EMIT cleared();
}

void SipLog::append(LogEntry entry)
{
    entry.serial = ++m_serial;
    entry.time = QDateTime::currentDateTime();
    if (m_entries.size() >= kMaxEntries)
        m_entries.removeFirst();
    m_entries << entry;
    Q_EMIT added(entry);
}

void SipLog::note(const Phone *phone, const QString &text)
{
    append({0, {}, LogEntry::Note, phone->config().id, phone->config().title(), text, text});
}

void SipLog::message(bool sent, const QString &peer, const QByteArray &raw,
                     const std::function<const Phone *(int)> &phoneByTag)
{
    static const QRegularExpression callIdRe(R"(^(?:Call-ID|i)\s*:\s*(\S+))",
        QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression cseqRe(R"(^CSeq\s*:\s*\d+\s+(\S+))",
        QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tagRe(R"(;blip=(\d+))");
    static const QRegularExpression digestRe(R"re((response\s*=\s*")[^"]*)re", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression keyRe(R"((a=crypto:.*inline:)[^\s|;]+)");

    QString text = QString::fromUtf8(raw).remove('\r');
    const QString first = text.section('\n', 0, 0);
    const QByteArray callId = callIdRe.match(text).captured(1).toUtf8();

    const Owner *owner = m_owners.object(callId);
    if (!owner) {
        // Outgoing: our Contact. Incoming: the request line, which repeats our Contact.
        const auto tag = tagRe.match(sent ? text : first);
        const Phone *phone = tag.hasMatch() ? phoneByTag(tag.captured(1).toInt()) : nullptr;
        if (phone && !callId.isEmpty()) {
            m_owners.insert(callId, new Owner{phone->config().id, phone->config().title()});
            owner = m_owners.object(callId);
        }
    }

    QString summary = first.startsWith("SIP/2.0 ")
        ? QString("%1 (%2)").arg(first.mid(8), cseqRe.match(text).captured(1))
        : first.section(' ', 0, 0);
    text.replace(digestRe, "\\1[hidden]").replace(keyRe, "\\1[hidden]");
    append({0, {}, sent ? LogEntry::Sent : LogEntry::Received, owner ? owner->id : QString(),
            owner ? owner->name : QString(), summary,
            QString("%1 %2\n\n%3").arg(sent ? "Sent to" : "Received from", peer, text.trimmed())});
}

QString SipLog::format(const LogEntry &e)
{
    return QString("===== %1  %2\n%3\n").arg(e.time.toString("yyyy-MM-dd hh:mm:ss.zzz"),
                                             e.phoneName.isEmpty() ? QString("(no phone)") : e.phoneName, e.text);
}
