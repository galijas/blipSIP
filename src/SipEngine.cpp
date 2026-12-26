#include "SipEngine.h"
#include "Phone.h"

#include <QElapsedTimer>
#include <QThread>

#include <pjsua2.hpp>
// For pjsua_var: pjsua2 has no public way to install on_acc_find_for_incoming.
#include <pjsua-lib/pjsua_internal.h>

namespace {

// Each phone puts ";blip=<tag>" in its Contact URI. PBXs send that URI back in the
// INVITE, which identifies the phone even if two of them share an extension number.
QHash<int, int> g_accountByTag;

void findAccountForIncoming(const pjsip_rx_data *rdata, pjsua_acc_id *accountId)
{
    pjsip_uri *uri = rdata->msg_info.msg->line.req.uri;
    if (!PJSIP_URI_SCHEME_IS_SIP(uri) && !PJSIP_URI_SCHEME_IS_SIPS(uri))
        return;
    auto *sip = static_cast<pjsip_sip_uri *>(pjsip_uri_get_uri(uri));
    const pj_str_t name = pj_str(const_cast<char *>("blip"));
    if (const pjsip_param *p = pjsip_param_find(&sip->other_param, &name)) {
        const auto it = g_accountByTag.constFind(int(pj_strtoul(&p->value)));
        if (it != g_accountByTag.constEnd())
            *accountId = *it;
    }
}

// Sees every SIP message as it is on the wire, for the log window.
SipEngine *g_logTarget = nullptr;

pj_bool_t onRx(pjsip_rx_data *r)
{
    if (g_logTarget)
        g_logTarget->logMessage(false, QString("%1:%2 (%3)").arg(r->pkt_info.src_name).arg(r->pkt_info.src_port)
                                    .arg(r->tp_info.transport->type_name),
                                QByteArray(r->msg_info.msg_buf, r->msg_info.len));
    return PJ_FALSE; // not handled, pass it on
}

pj_status_t onTx(pjsip_tx_data *t)
{
    if (g_logTarget)
        g_logTarget->logMessage(true, QString("%1:%2 (%3)").arg(t->tp_info.dst_name).arg(t->tp_info.dst_port)
                                    .arg(t->tp_info.transport->type_name),
                                QByteArray(t->buf.start, t->buf.cur - t->buf.start));
    return PJ_SUCCESS;
}

pjsip_module g_logModule = {
    nullptr, nullptr, {const_cast<char *>("mod-blip-log"), 12}, -1,
    PJSIP_MOD_PRIORITY_TRANSPORT_LAYER - 1, // next to the wire: first in, last out
    nullptr, nullptr, nullptr, nullptr, &onRx, &onRx, &onTx, &onTx, nullptr};

QString deviceKey(const pj::AudioDevInfo &d)
{
    return QString::fromStdString(d.driver) + '|' + QString::fromStdString(d.name);
}

constexpr int kDefaultMic = PJMEDIA_AUD_DEFAULT_CAPTURE_DEV;
constexpr int kDefaultSpeaker = PJMEDIA_AUD_DEFAULT_PLAYBACK_DEV;

} // namespace

SipEngine::SipEngine(QObject *parent) : QObject(parent)
{
    m_pollTimer.setInterval(10);
    m_pollTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_pollTimer, &QTimer::timeout, this, &SipEngine::poll);
}

QString SipEngine::pjsipVersion() { return QString::fromLatin1(pj_get_version()); }

SipEngine::~SipEngine()
{
    shutdown();
}

bool SipEngine::start(const Options &options, QString *error)
{
    m_options = options;
    try {
        m_ep = std::make_unique<pj::Endpoint>();
        m_ep->libCreate();

        pj::EpConfig cfg;
        cfg.logConfig.level = options.verbose ? 5 : 1;
        cfg.logConfig.consoleLevel = options.verbose ? 5 : 1;
        cfg.uaConfig.threadCnt = 0;
        cfg.uaConfig.mainThreadOnly = true;
        cfg.uaConfig.maxCalls = BLIPSIP_MAX_PHONES;
        cfg.uaConfig.userAgent = "blipSIP/" BLIPSIP_VERSION;
        cfg.uaConfig.stunIgnoreFailure = true;
        cfg.medConfig.clockRate = 8000; // G.711
        // The same microphone processing as Chrome. PJSIP's default canceller turns the
        // microphone down by about 6 dB whenever the other side can be heard.
        cfg.medConfig.ecOptions = PJMEDIA_ECHO_WEBRTC_AEC3 | PJMEDIA_ECHO_USE_GAIN_CONTROLLER
            | PJMEDIA_ECHO_USE_NOISE_SUPPRESSOR;
        cfg.medConfig.sndClockRate = 16000; // the lowest rate it supports; calls stay at 8000
        cfg.medConfig.noVad = true;     // keep RTP flowing, PBXs drop silent calls
        m_ep->libInit(cfg);
        pjsua_var.ua_cfg.cb.on_acc_find_for_incoming = &findAccountForIncoming;

        // A phone set to UDP stays on UDP, even for large messages: the PBX may not offer TCP.
        pjsip_cfg()->endpt.disable_tcp_switch = PJ_TRUE;

        g_logTarget = this;
        g_logModule.id = -1;
        pjsip_endpt_register_module(pjsua_get_pjsip_endpt(), &g_logModule);

        // Local ports are picked by the OS, so blipSIP can run next to a PBX.
        pj::TransportConfig tc;
        m_ep->transportCreate(PJSIP_TRANSPORT_UDP, tc);
        m_ep->transportCreate(PJSIP_TRANSPORT_TCP, tc);
        // Certificates are not verified: PBXs are usually self-signed.
        tc.tlsConfig.verifyServer = false;
        m_ep->transportCreate(PJSIP_TRANSPORT_TLS, tc);

        m_ep->libStart();
        m_ep->audDevManager().setNullDev();
    } catch (const pj::Error &e) {
        *error = QString::fromStdString(e.reason);
        m_ep.reset();
        return false;
    }
    m_running = true;
    m_pollTimer.start();
    return true;
}

void SipEngine::shutdown()
{
    if (!m_running)
        return;
    m_shuttingDown = true;
    stopTone();
    for (Phone *p : m_phones)
        p->beginShutdown();
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 2000) {
        poll();
        bool busy = false;
        for (Phone *p : m_phones)
            busy = busy || p->isRegistered() || p->inCall();
        if (!busy)
            break;
        QThread::msleep(5);
    }
    for (Phone *p : m_phones)
        p->destroyAccount();
    m_pollTimer.stop();
    m_running = false;
    try {
        m_ep->libDestroy();
    } catch (const pj::Error &) {
    }
    m_ep.reset();
    g_logTarget = nullptr;
}

void SipEngine::logMessage(bool sent, const QString &peer, const QByteArray &raw)
{
    m_log.message(sent, peer, raw, [this](int tag) -> const Phone * {
        for (const Phone *p : m_phones)
            if (p->m_tag == tag)
                return p;
        return nullptr;
    });
}

void SipEngine::poll()
{
    // Handle what is waiting, but never starve the GUI.
    for (int i = 0; i < 50; ++i) {
        if (m_ep->libHandleEvents(0) <= 0)
            break;
    }
}

void SipEngine::add(Phone *phone)
{
    m_phones << phone;
}

void SipEngine::remove(Phone *phone)
{
    m_phones.removeAll(phone);
    if (m_selected == phone)
        setSelected(nullptr);
    if (m_running)
        scheduleAudioUpdate();
}

int SipEngine::allocateTag()
{
    int tag = 1;
    while (g_accountByTag.contains(tag))
        ++tag;
    g_accountByTag[tag] = PJSUA_INVALID_ID;
    return tag;
}

void SipEngine::bindTag(int tag, int accountId) { g_accountByTag[tag] = accountId; }
void SipEngine::releaseTag(int tag) { g_accountByTag.remove(tag); }

void SipEngine::setSelected(Phone *phone)
{
    if (m_selected == phone)
        return;
    m_selected = phone;
    scheduleAudioUpdate();
    Q_EMIT selectedChanged();
}

void SipEngine::updateStunServers()
{
    QStringList servers;
    for (Phone *p : m_phones) {
        const QString s = p->config().stunServer;
        if (p->isEnabled() && !s.isEmpty() && !servers.contains(s))
            servers << s;
    }
    if (servers == m_stunServers || !m_running)
        return;
    m_stunServers = servers;
    pj::StringVector v;
    for (const QString &s : servers)
        v.push_back(s.toStdString());
    try {
        m_ep->natUpdateStunServers(v, false);
    } catch (const pj::Error &) {
        // Calls still work without STUN on a local network.
    }
}

QList<AudioDevice> SipEngine::audioDevices(bool rescan)
{
    QList<AudioDevice> list;
    if (!m_running)
        return list;
    try {
        auto &mgr = m_ep->audDevManager();
        if (rescan && !m_deviceOpen && !m_tonePort)
            mgr.refreshDevs();
        for (const pj::AudioDevInfo &d : mgr.enumDev2()) {
            const QString name = QString::fromStdString(d.name);
            list << AudioDevice{deviceKey(d), name, d.inputCount > 0, d.outputCount > 0};
        }
    } catch (const pj::Error &) {
    }
    return list;
}

int SipEngine::deviceId(const QString &key, bool input) const
{
    const int fallback = input ? kDefaultMic : kDefaultSpeaker;
    if (key.isEmpty())
        return fallback;
    try {
        for (const pj::AudioDevInfo &d : m_ep->audDevManager().enumDev2()) {
            if (deviceKey(d) == key && (input ? d.inputCount : d.outputCount) > 0)
                return d.id;
        }
    } catch (const pj::Error &) {
    }
    return fallback; // unplugged
}

void SipEngine::scheduleAudioUpdate()
{
    if (m_audioUpdatePending)
        return;
    m_audioUpdatePending = true;
    // Queued: PJSIP callbacks must not reconfigure audio while PJSIP is mid-change.
    QTimer::singleShot(0, this, [this] {
        m_audioUpdatePending = false;
        if (m_running && !m_shuttingDown)
            updateAudio();
    });
}

void SipEngine::updateAudio()
{
    Phone *live = m_selected && m_selected->hasMedia() ? m_selected : nullptr;
    QString problem;

    if (live && !m_options.nullAudio) {
        const int mic = deviceId(live->config().micDevice, true);
        const int speaker = deviceId(live->config().speakerDevice, false);
        const QString key = QString("%1/%2").arg(mic).arg(speaker);
        if (key == m_failedDevices) {
            problem = m_audioProblem;
        } else if (!m_deviceOpen || mic != m_openMic || speaker != m_openSpeaker) {
            pjsua_snd_dev_param prm;
            pjsua_snd_dev_param_default(&prm);
            prm.capture_dev = mic;
            prm.playback_dev = speaker;
            const pj_status_t status = pjsua_set_snd_dev2(&prm);
            if (status == PJ_SUCCESS) {
                m_deviceOpen = true;
                m_openMic = mic;
                m_openSpeaker = speaker;
            } else {
                char text[PJ_ERR_MSG_SIZE];
                pj_strerror(status, text, sizeof text);
                problem = QString("Couldn't open the microphone or speaker: %1").arg(text);
                m_failedDevices = key;
                m_deviceOpen = false;
                pjsua_set_null_snd_dev();
            }
        }
    } else {
        m_failedDevices.clear();
        if (m_deviceOpen) { // release the microphone as soon as it isn't needed
            m_deviceOpen = false;
            pjsua_set_null_snd_dev();
        }
    }

    for (Phone *p : m_phones)
        p->routeAudio(p == live && !p->micMuted(), p == live && !p->speakerMuted());

    if (problem != m_audioProblem) {
        m_audioProblem = problem;
        Q_EMIT audioProblem(problem);
    }
    updateTone();
}

void SipEngine::updateTone()
{
    // An incoming call rings whichever phone it is for; ringback only for the selected one.
    const Phone *ringing = nullptr;
    for (const Phone *p : m_phones) {
        if (p->callState() == Phone::CallState::Incoming && (!ringing || p == m_selected))
            ringing = p;
    }
    const bool ringback = !ringing && m_selected && !m_selected->hasMedia()
        && m_selected->callState() == Phone::CallState::Ringing;

    QString key;
    int device = kDefaultSpeaker;
    if (ringing || ringback) {
        const PhoneConfig &c = (ringing ? ringing : m_selected)->config();
        device = deviceId(ringing && !c.ringDevice.isEmpty() ? c.ringDevice : c.speakerDevice, false);
        key = QString("%1/%2").arg(ringing ? "ring" : "ringback").arg(device);
    }
    if (key == m_toneKey)
        return;
    stopTone();
    m_toneKey = key;
    if (key.isEmpty() || m_options.nullAudio)
        return;

    pjmedia_tone_desc tones[2] = {};
    unsigned count;
    if (ringing) {
        for (auto &t : tones)
            t = {880, 1100, 400, 200, 6000, 0};
        tones[1].off_msec = 2000;
        count = 2;
    } else {
        tones[0] = {440, 480, 2000, 4000, 4000, 0};
        count = 1;
    }

    // If the device can't be opened the call still shows on screen.
    constexpr unsigned rate = 16000, frame = rate / 50;
    m_tonePool = pjsua_pool_create("tone", 1000, 1000);
    if (pjmedia_tonegen_create(m_tonePool, rate, 1, frame, 16, 0, &m_toneGen) != PJ_SUCCESS)
        return stopTone();
    pjmedia_tonegen_play(m_toneGen, count, tones, PJMEDIA_TONEGEN_LOOP);
    if (pjmedia_snd_port_create_player(m_tonePool, device, rate, 1, frame, 16, 0, &m_tonePort) != PJ_SUCCESS) {
        m_tonePort = nullptr;
        stopTone();
        m_toneKey = key; // don't retry until something changes
        return;
    }
    pjmedia_snd_port_connect(m_tonePort, m_toneGen);
}

void SipEngine::stopTone()
{
    if (m_tonePort) {
        pjmedia_snd_port_disconnect(m_tonePort);
        pjmedia_snd_port_destroy(m_tonePort);
    }
    if (m_toneGen)
        pjmedia_port_destroy(m_toneGen);
    if (m_tonePool)
        pj_pool_release(m_tonePool);
    m_tonePort = nullptr;
    m_toneGen = nullptr;
    m_tonePool = nullptr;
    m_toneKey.clear();
}
