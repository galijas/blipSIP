#include "PhoneConfig.h"

#include <QRegularExpression>
#include <QUuid>

QString toString(Transport t)
{
    return t == Transport::Tcp ? "tcp" : t == Transport::Tls ? "tls" : "udp";
}
QString toString(SrtpMode m)
{
    return m == SrtpMode::Optional ? "optional" : m == SrtpMode::Required ? "required" : "off";
}
QString toString(DtmfMode m)
{
    return m == DtmfMode::SipInfo ? "info" : "rfc2833";
}

bool fromString(const QString &text, Transport &out)
{
    const QString t = text.trimmed().toLower();
    if (t == "udp") out = Transport::Udp;
    else if (t == "tcp") out = Transport::Tcp;
    else if (t == "tls") out = Transport::Tls;
    else return false;
    return true;
}
bool fromString(const QString &text, SrtpMode &out)
{
    const QString t = text.trimmed().toLower();
    if (t == "off" || t == "no" || t == "false" || t == "0") out = SrtpMode::Off;
    else if (t == "optional") out = SrtpMode::Optional;
    else if (t == "required" || t == "on" || t == "yes" || t == "true" || t == "1") out = SrtpMode::Required;
    else return false;
    return true;
}
bool fromString(const QString &text, DtmfMode &out)
{
    const QString t = text.trimmed().toLower();
    if (t == "rfc2833" || t == "rfc4733") out = DtmfMode::Rfc2833;
    else if (t == "info" || t == "sip-info") out = DtmfMode::SipInfo;
    else return false;
    return true;
}

PhoneConfig PhoneConfig::create()
{
    PhoneConfig c;
    c.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    return c;
}

QString PhoneConfig::title() const
{
    if (!displayName.isEmpty())
        return displayName;
    return username.isEmpty() ? QStringLiteral("New phone") : username;
}

bool PhoneConfig::sameAccount(const PhoneConfig &o) const
{
    return displayName == o.displayName && address == o.address && port == o.port
        && username == o.username && secret == o.secret && transport == o.transport
        && authUsername == o.authUsername && outboundProxy == o.outboundProxy
        && registerExpiry == o.registerExpiry && stunServer == o.stunServer && srtp == o.srtp;
}

QJsonObject PhoneConfig::toJson(bool includeSecret) const
{
    QJsonObject o{
        {"id", id}, {"displayName", displayName}, {"address", address}, {"port", port},
        {"username", username}, {"transport", toString(transport)},
        {"micDevice", micDevice}, {"speakerDevice", speakerDevice}, {"ringDevice", ringDevice},
        {"authUsername", authUsername}, {"outboundProxy", outboundProxy},
        {"registerExpiry", registerExpiry}, {"stunServer", stunServer},
        {"srtp", toString(srtp)}, {"dtmf", toString(dtmf)}, {"autoAnswer", autoAnswer}};
    if (includeSecret)
        o["secret"] = secret;
    return o;
}

PhoneConfig PhoneConfig::fromJson(const QJsonObject &o)
{
    PhoneConfig c = create();
    if (const QString id = o["id"].toString(); !id.isEmpty())
        c.id = id;
    c.displayName = o["displayName"].toString();
    c.address = o["address"].toString();
    c.port = o["port"].toInt();
    c.username = o["username"].toString();
    c.secret = o["secret"].toString();
    fromString(o["transport"].toString(), c.transport);
    c.micDevice = o["micDevice"].toString();
    c.speakerDevice = o["speakerDevice"].toString();
    c.ringDevice = o["ringDevice"].toString();
    c.authUsername = o["authUsername"].toString();
    c.outboundProxy = o["outboundProxy"].toString();
    c.registerExpiry = o["registerExpiry"].toInt(300);
    c.stunServer = o["stunServer"].toString();
    fromString(o["srtp"].toString(), c.srtp);
    fromString(o["dtmf"].toString(), c.dtmf);
    c.autoAnswer = o["autoAnswer"].toBool();
    return c;
}

bool isValidHost(const QString &host)
{
    static const QRegularExpression re(R"(^([A-Za-z0-9]([A-Za-z0-9._-]*[A-Za-z0-9])?|\[[0-9A-Fa-f:.]+\])$)");
    return re.match(host).hasMatch();
}

bool isValidUsername(const QString &user)
{
    static const QRegularExpression re(R"(^[A-Za-z0-9._~!*'()&=+$,/#%-]+$)");
    return re.match(user).hasMatch();
}

bool isValidHostPort(const QString &text)
{
    static const QRegularExpression re(R"(^(.+?)(?::(\d{1,5}))?$)");
    const auto m = re.match(text);
    if (!m.hasMatch() || !isValidHost(m.captured(1)))
        return false;
    const int port = m.captured(2).toInt();
    return m.captured(2).isEmpty() || (port > 0 && port <= 65535);
}
