#pragma once
#include "PhoneConfig.h"

#include <QElapsedTimer>
#include <QObject>
#include <memory>
#include <vector>

class SipEngine;
class SipAccount;
class SipCall;

// One softphone: an account plus at most one call.
class Phone : public QObject {
    Q_OBJECT
public:
    enum class RegState { Offline, Registering, Online, Failed };
    enum class CallState { Idle, Dialing, Ringing, Incoming, Connected };
    enum class Light { Grey, Green, Red };

    Phone(SipEngine *engine, const PhoneConfig &config, QObject *parent = nullptr);
    ~Phone() override;

    const PhoneConfig &config() const { return m_config; }
    void setConfig(const PhoneConfig &config);

    // Disabled phones are kept but unregistered (hidden phones in single mode).
    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }
    // Shown while there is no account, e.g. when the secret couldn't be read.
    void setOfflineReason(const QString &reason);

    RegState regState() const { return m_reg; }
    CallState callState() const { return m_callState; }
    bool isRegistered() const { return m_reg == RegState::Online; }
    bool inCall() const { return m_callState != CallState::Idle; }
    bool hasMedia() const { return m_hasMedia; }
    Light light() const;
    QString regText() const { return m_regText; }
    QString callText() const; // empty when there is nothing to show
    QString peer() const { return m_peer; }

    bool dial(const QString &number);
    void answer();
    void hangup(); // also rejects and cancels
    void sendDtmf(const QString &digits);

    bool micMuted() const { return m_micMuted; }
    bool speakerMuted() const { return m_speakerMuted; }
    void setMicMuted(bool on);
    void setSpeakerMuted(bool on);

    SipCall *call() const { return m_call.get(); }

Q_SIGNALS:
    void changed();
    void incomingCall();

private:
    friend class SipAccount;
    friend class SipCall;
    friend class SipEngine;

    void createAccount();
    void destroyAccount();
    void beginShutdown();
    void routeAudio(bool mic, bool speaker);
    void setReg(RegState state, const QString &text);
    void onRegState(int code, const QString &reason, bool active, int status);
    void onIncomingCall(int callId);
    void onCallState(SipCall *call);
    void onCallMedia(SipCall *call);
    void endCall(const QString &message);

    SipEngine *m_engine;
    PhoneConfig m_config;
    std::unique_ptr<SipAccount> m_account;
    std::unique_ptr<SipCall> m_call;
    std::vector<std::unique_ptr<SipCall>> m_finished; // deleted once out of their callbacks
    int m_tag;
    bool m_enabled = false;
    bool m_closing = false;

    RegState m_reg = RegState::Offline;
    QString m_regText;
    CallState m_callState = CallState::Idle;
    QString m_peer;
    QString m_lastCallText;
    int m_lastCallSerial = 0;
    QElapsedTimer m_callTimer;
    bool m_hasMedia = false;
    bool m_micMuted = false;
    bool m_speakerMuted = false;
    bool m_micRouted = false;
    bool m_speakerRouted = false;
};
