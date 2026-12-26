#pragma once
#include <QJsonObject>
#include <QString>

enum class Transport { Udp, Tcp, Tls };
enum class SrtpMode { Off, Optional, Required };
enum class DtmfMode { Rfc2833, SipInfo };

QString toString(Transport t);
QString toString(SrtpMode m);
QString toString(DtmfMode m);
bool fromString(const QString &text, Transport &out);
bool fromString(const QString &text, SrtpMode &out);
bool fromString(const QString &text, DtmfMode &out);

// Everything the user can set for one phone.
struct PhoneConfig {
    QString id; // stable key, also names the keychain entry

    QString displayName;
    QString address;
    int port = 0; // 0 = default for the transport
    QString username;
    QString secret;
    Transport transport = Transport::Udp;

    // Audio devices as "driver|name"; empty = system default.
    // An empty ringDevice means "same as speaker".
    QString micDevice;
    QString speakerDevice;
    QString ringDevice;

    // Advanced
    QString authUsername; // empty = username
    QString outboundProxy;
    int registerExpiry = 300;
    QString stunServer;
    SrtpMode srtp = SrtpMode::Off;
    DtmfMode dtmf = DtmfMode::Rfc2833;
    bool autoAnswer = false;

    static PhoneConfig create();

    bool isConfigured() const { return !address.isEmpty() && !username.isEmpty(); }
    int effectivePort() const { return port > 0 ? port : (transport == Transport::Tls ? 5061 : 5060); }
    QString title() const;
    bool sameAccount(const PhoneConfig &o) const; // true if no re-registration is needed

    QJsonObject toJson(bool includeSecret) const;
    static PhoneConfig fromJson(const QJsonObject &o);
};

// Host names, IPv4 and [IPv6]; no spaces, ports or SIP URI characters.
bool isValidHost(const QString &host);
// A SIP user part: no spaces or characters that would break out of a SIP URI.
bool isValidUsername(const QString &user);
// host or host:port
bool isValidHostPort(const QString &text);
