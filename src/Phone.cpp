#include "Phone.h"
#include "SipEngine.h"

#include <QRegularExpression>
#include <QTimer>
#include <QUrl>

#include <pjsua2.hpp>

namespace {

QString qs(const std::string &s) { return QString::fromStdString(s); }

QString uriTransport(Transport t)
{
    return t == Transport::Udp ? QString() : ";transport=" + toString(t);
}

// Text for a SIP failure, in terms of what the user can do about it.
QString explain(int code, const QString &reason)
{
    switch (code) {
    case 401: case 403: case 407: return "Wrong username or secret";
    case 404: return "Not found";
    case 408: return "No answer from server";
    case 480: return "Unavailable";
    case 486: case 600: return "Busy";
    case 487: return "Cancelled";
    case 488: case 606: return "No common codec or encryption";
    case 502: case 503: return "Server unreachable";
    case 603: return "Declined";
    default: return code > 0 ? QString("%1 (%2)").arg(reason).arg(code) : reason;
    }
}

// "Bob" <sip:1002@host> -> Bob (1002)
QString peerFromUri(const std::string &uri)
{
    static const QRegularExpression re(R"re(^\s*(?:"((?:[^"\\]|\\.)*)"|([^<"]*?))\s*<?sips?:(?:([^@>;]+)@)?([^>;]+))re");
    const auto m = re.match(qs(uri));
    if (!m.hasMatch())
        return qs(uri);
    QString name = m.captured(1).isEmpty() ? m.captured(2).trimmed() : m.captured(1);
    name.replace(QRegularExpression(R"(\\(.))"), R"(\1)");
    const QString user = QUrl::fromPercentEncoding(m.captured(3).toUtf8());
    const QString number = user.isEmpty() ? m.captured(4) : user;
    return name.isEmpty() || name == number ? number : QString("%1 (%2)").arg(name, number);
}

QByteArray encodeUser(const QString &user)
{
    return QUrl::toPercentEncoding(user, "!*'()&=+$,/");
}

} // namespace

class SipCall : public pj::Call {
public:
    SipCall(Phone *phone, pj::Account &account, int callId = PJSUA_INVALID_ID)
        : pj::Call(account, callId), m_phone(phone) {}
    void onCallState(pj::OnCallStateParam &) override { m_phone->onCallState(this); }
    void onCallMediaState(pj::OnCallMediaStateParam &) override { m_phone->onCallMedia(this); }

private:
    Phone *m_phone;
};

class SipAccount : public pj::Account {
public:
    explicit SipAccount(Phone *phone) : m_phone(phone) {}
    ~SipAccount() override { shutdown(); }
    void onRegState(pj::OnRegStateParam &p) override
    {
        bool active = false;
        try {
            active = getInfo().regIsActive;
        } catch (const pj::Error &) {
        }
        m_phone->onRegState(p.code, qs(p.reason), active && p.expiration > 0, p.status);
    }
    void onIncomingCall(pj::OnIncomingCallParam &p) override { m_phone->onIncomingCall(p.callId); }

private:
    Phone *m_phone;
};

Phone::Phone(SipEngine *engine, const PhoneConfig &config, QObject *parent)
    : QObject(parent), m_engine(engine), m_config(config), m_tag(engine->allocateTag())
{
    engine->add(this);
    if (!m_config.isConfigured())
        m_regText = "Not set up";
}

Phone::~Phone()
{
    m_closing = true;
    destroyAccount();
    m_engine->remove(this);
    m_engine->releaseTag(m_tag);
}

void Phone::setConfig(const PhoneConfig &config)
{
    const bool restart = !m_config.sameAccount(config) || !m_account;
    m_config = config;
    if (restart && m_enabled) {
        destroyAccount();
        createAccount();
    } else if (!m_config.isConfigured()) {
        m_regText = "Not set up";
    }
    m_engine->scheduleAudioUpdate();
    Q_EMIT changed();
}

void Phone::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    if (enabled) {
        createAccount();
    } else {
        destroyAccount();
        setReg(RegState::Offline, "Off in single mode");
    }
}

void Phone::setOfflineReason(const QString &reason)
{
    if (!m_account)
        setReg(RegState::Failed, reason);
}

void Phone::createAccount()
{
    if (!m_engine->isRunning())
        return setReg(RegState::Failed, "SIP engine not running");
    if (!m_config.isConfigured())
        return setReg(RegState::Offline, "Not set up");

    m_engine->updateStunServers();

    const QString hostPort = QString("%1:%2").arg(m_config.address).arg(m_config.effectivePort());
    const QString user = QString::fromLatin1(encodeUser(m_config.username));
    QString name = m_config.displayName;
    name.remove(QRegularExpression("[\\x00-\\x1f]")).replace('\\', "\\\\").replace('"', "\\\"");

    pj::AccountConfig ac;
    ac.idUri = QString("%1<sip:%2@%3>").arg(name.isEmpty() ? QString() : '"' + name + "\" ", user, m_config.address)
                   .toStdString();
    ac.regConfig.registrarUri = ("sip:" + hostPort + uriTransport(m_config.transport)).toStdString();
    ac.regConfig.timeoutSec = m_config.registerExpiry;
    ac.regConfig.firstRetryIntervalSec = 5;
    ac.regConfig.retryIntervalSec = 30;
    ac.sipConfig.contactUriParams = QString(";blip=%1").arg(m_tag).toStdString();
    ac.sipConfig.authCreds.push_back(pj::AuthCredInfo(
        "digest", "*",
        (m_config.authUsername.isEmpty() ? m_config.username : m_config.authUsername).toStdString(), 0,
        m_config.secret.toStdString()));
    if (!m_config.outboundProxy.isEmpty()) {
        ac.sipConfig.proxies.push_back(
            ("sip:" + m_config.outboundProxy + ";lr" + uriTransport(m_config.transport)).toStdString());
    }
    ac.mwiConfig.enabled = false;
    ac.natConfig.iceEnabled = false;
    ac.natConfig.sipStunUse = PJSUA_STUN_USE_DISABLED;
    ac.natConfig.mediaStunUse =
        m_config.stunServer.isEmpty() ? PJSUA_STUN_USE_DISABLED : PJSUA_STUN_USE_DEFAULT;
    // Each phone gets its own part of the RTP port range.
    ac.mediaConfig.transportConfig.port = 21000 + (m_tag % 1000) * 20;
    ac.mediaConfig.srtpUse = m_config.srtp == SrtpMode::Off ? PJMEDIA_SRTP_DISABLED
        : m_config.srtp == SrtpMode::Optional               ? PJMEDIA_SRTP_OPTIONAL
                                                            : PJMEDIA_SRTP_MANDATORY;
    ac.mediaConfig.srtpSecureSignaling = 0;

    m_account = std::make_unique<SipAccount>(this);
    setReg(RegState::Registering, "Registering…");
    try {
        m_account->create(ac);
        m_engine->bindTag(m_tag, m_account->getId());
    } catch (const pj::Error &e) {
        m_account.reset();
        setReg(RegState::Failed, qs(e.reason));
    }
}

void Phone::destroyAccount()
{
    if (!m_account)
        return;
    if (m_call) {
        try {
            m_call->hangup(pj::CallOpParam());
        } catch (const pj::Error &) {
        }
        endCall(QString());
    }
    m_finished.clear();
    m_engine->bindTag(m_tag, PJSUA_INVALID_ID);
    auto account = std::move(m_account); // late callbacks see no account
    account.reset();
    m_reg = RegState::Offline;
}

void Phone::beginShutdown()
{
    m_closing = true;
    hangup();
    if (m_account && m_reg == RegState::Online) {
        try {
            m_account->setRegistration(false);
        } catch (const pj::Error &) {
            m_reg = RegState::Offline;
        }
    }
}

void Phone::setReg(RegState state, const QString &text)
{
    if (state == RegState::Failed && (m_reg != state || m_regText != text))
        m_engine->log()->note(this, "Offline: " + text);
    m_reg = state;
    m_regText = text;
    if (!m_closing)
        Q_EMIT changed();
}

void Phone::onRegState(int code, const QString &reason, bool active, int status)
{
    if (!m_account)
        return;
    if (active && code / 100 == 2)
        setReg(RegState::Online, "Registered");
    else if (code / 100 == 2)
        setReg(RegState::Offline, "Unregistered");
    else if (code == 0 && status != PJ_SUCCESS)
        setReg(RegState::Failed, "Server unreachable");
    else
        setReg(RegState::Failed, code == 404 ? "Unknown username" : explain(code, reason));
}

Phone::Light Phone::light() const
{
    if (inCall())
        return Light::Red;
    return isRegistered() ? Light::Green : Light::Grey;
}

QString Phone::callText() const
{
    switch (m_callState) {
    case CallState::Idle: return m_lastCallText;
    case CallState::Dialing: return "Calling…";
    case CallState::Ringing: return "Ringing…";
    case CallState::Incoming: return "Incoming call";
    case CallState::Connected: break;
    }
    const qint64 s = m_callTimer.elapsed() / 1000;
    const QString mmss = QString("%1:%2").arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
    return s >= 3600 ? QString("%1:%2").arg(s / 3600).arg(mmss) : mmss;
}

bool Phone::dial(const QString &input)
{
    if (!m_account || m_call)
        return false;
    QString number = input.trimmed();
    QString uri;
    if (number.startsWith("sip:", Qt::CaseInsensitive) || number.startsWith("sips:", Qt::CaseInsensitive)) {
        uri = number;
    } else if (number.contains('@')) {
        uri = "sip:" + number + uriTransport(m_config.transport);
    } else {
        number.remove(QRegularExpression("[\\s().-]"));
        if (number.isEmpty())
            return false;
        uri = QString("sip:%1@%2:%3%4").arg(QString::fromLatin1(encodeUser(number)), m_config.address)
                  .arg(m_config.effectivePort()).arg(uriTransport(m_config.transport));
    }
    m_peer = number;
    m_lastCallText.clear();
    m_micMuted = m_speakerMuted = false;
    m_callState = CallState::Dialing;
    m_call = std::make_unique<SipCall>(this, *m_account);
    try {
        pj::CallOpParam prm(true);
        prm.opt.audioCount = 1;
        prm.opt.videoCount = 0;
        prm.opt.textCount = 0;
        m_call->makeCall(uri.toStdString(), prm);
    } catch (const pj::Error &e) {
        if (m_call) // PJSIP may already have reported the failure through onCallState
            endCall(e.status == PJSIP_EINVALIDREQURI || e.status == PJSIP_EINVALIDURI
                        ? QString("Invalid number") : qs(e.reason));
        return false;
    }
    Q_EMIT changed();
    m_engine->scheduleAudioUpdate();
    return true;
}

void Phone::onIncomingCall(int callId)
{
    if (m_call || m_closing || !m_account) {
        pjsua_call_hangup(callId, PJSIP_SC_BUSY_HERE, nullptr, nullptr);
        return;
    }
    m_call = std::make_unique<SipCall>(this, *m_account, callId);
    m_callState = CallState::Incoming;
    m_lastCallText.clear();
    m_micMuted = m_speakerMuted = false;
    try {
        m_peer = peerFromUri(m_call->getInfo().remoteUri);
        pj::CallOpParam prm;
        prm.statusCode = PJSIP_SC_RINGING;
        m_call->answer(prm);
    } catch (const pj::Error &e) {
        return endCall(qs(e.reason));
    }
    if (m_config.autoAnswer) {
        QTimer::singleShot(300, m_call ? this : nullptr, [this, callId] {
            if (m_call && m_callState == CallState::Incoming && m_call->getId() == callId)
                answer();
        });
    }
    Q_EMIT changed();
    Q_EMIT incomingCall();
    m_engine->scheduleAudioUpdate();
}

void Phone::answer()
{
    if (!m_call || m_callState != CallState::Incoming)
        return;
    try {
        pj::CallOpParam prm(true);
        prm.opt.audioCount = 1;
        prm.opt.videoCount = 0;
        prm.opt.textCount = 0;
        prm.statusCode = PJSIP_SC_OK;
        m_call->answer(prm);
    } catch (const pj::Error &e) {
        if (m_call)
            endCall(qs(e.reason));
    }
}

void Phone::hangup()
{
    if (!m_call)
        return;
    pj::CallOpParam prm;
    if (m_callState == CallState::Incoming)
        prm.statusCode = PJSIP_SC_DECLINE;
    try {
        m_call->hangup(prm);
    } catch (const pj::Error &) {
        if (m_call)
            endCall(QString());
    }
}

void Phone::sendDtmf(const QString &digits)
{
    if (!m_call || !m_hasMedia)
        return;
    try {
        pj::CallSendDtmfParam prm;
        prm.method = m_config.dtmf == DtmfMode::SipInfo ? PJSUA_DTMF_METHOD_SIP_INFO : PJSUA_DTMF_METHOD_RFC2833;
        prm.digits = digits.toStdString();
        m_call->sendDtmf(prm);
    } catch (const pj::Error &) {
    }
}

void Phone::onCallState(SipCall *call)
{
    if (call != m_call.get())
        return;
    pj::CallInfo info;
    try {
        info = call->getInfo();
    } catch (const pj::Error &) {
        return;
    }
    switch (info.state) {
    case PJSIP_INV_STATE_EARLY:
        if (m_callState == CallState::Dialing)
            m_callState = CallState::Ringing;
        break;
    case PJSIP_INV_STATE_CONFIRMED:
        m_callState = CallState::Connected;
        m_callTimer.start();
        break;
    case PJSIP_INV_STATE_DISCONNECTED: {
        const bool failed = info.lastStatusCode >= 300 && m_callState != CallState::Incoming;
        return endCall(failed ? explain(info.lastStatusCode, qs(info.lastReason)) : QString("Call ended"));
    }
    default:
        break;
    }
    Q_EMIT changed();
    m_engine->scheduleAudioUpdate();
}

void Phone::onCallMedia(SipCall *call)
{
    if (call != m_call.get())
        return;
    bool active = false;
    try {
        for (const auto &m : call->getInfo().media) {
            active = active || (m.type == PJMEDIA_TYPE_AUDIO
                && (m.status == PJSUA_CALL_MEDIA_ACTIVE || m.status == PJSUA_CALL_MEDIA_REMOTE_HOLD));
        }
    } catch (const pj::Error &) {
    }
    m_hasMedia = active;
    m_micRouted = m_speakerRouted = false; // the stream may be new
    m_engine->scheduleAudioUpdate();
    Q_EMIT changed();
}

void Phone::endCall(const QString &message)
{
    m_finished.push_back(std::move(m_call));
    m_callState = CallState::Idle;
    m_hasMedia = m_micRouted = m_speakerRouted = false;
    m_peer.clear();
    m_lastCallText = message;
    if (m_closing)
        return;
    if (!message.isEmpty())
        m_engine->log()->note(this, message == "Call ended" ? message : "Call failed: " + message);
    // Not from inside the call's own callback.
    QTimer::singleShot(0, this, [this] { m_finished.clear(); });
    QTimer::singleShot(4000, this, [this, serial = ++m_lastCallSerial] {
        if (serial == m_lastCallSerial && !inCall()) {
            m_lastCallText.clear();
            Q_EMIT changed();
        }
    });
    m_engine->scheduleAudioUpdate();
    Q_EMIT changed();
}

void Phone::setMicMuted(bool on)
{
    m_micMuted = on;
    m_engine->scheduleAudioUpdate();
    Q_EMIT changed();
}

void Phone::setSpeakerMuted(bool on)
{
    m_speakerMuted = on;
    m_engine->scheduleAudioUpdate();
    Q_EMIT changed();
}

void Phone::routeAudio(bool mic, bool speaker)
{
    if (!m_call || !m_hasMedia || (mic == m_micRouted && speaker == m_speakerRouted))
        return;
    try {
        pj::AudioMedia call = m_call->getAudioMedia(-1);
        auto &mgr = pj::Endpoint::instance().audDevManager();
        if (mic != m_micRouted) {
            auto &in = mgr.getCaptureDevMedia();
            mic ? in.startTransmit(call) : in.stopTransmit(call);
            m_micRouted = mic;
        }
        if (speaker != m_speakerRouted) {
            auto &out = mgr.getPlaybackDevMedia();
            speaker ? call.startTransmit(out) : call.stopTransmit(out);
            m_speakerRouted = speaker;
        }
    } catch (const pj::Error &) {
        // The call is going away; its next state change re-evaluates routing.
    }
}
