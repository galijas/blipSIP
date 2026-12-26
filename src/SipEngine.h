#pragma once
#include "PhoneConfig.h"
#include "SipLog.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QTimer>
#include <memory>

namespace pj { class Endpoint; }
struct pj_pool_t;
struct pjmedia_port;
struct pjmedia_snd_port;
class Phone;

struct AudioDevice {
    QString key;   // "driver|name", what PhoneConfig stores
    QString label;
    bool input;
    bool output;
};

// Owns the PJSIP endpoint and the one microphone/speaker pair.
//
// Threading: PJSIP runs with no worker threads of its own for SIP. poll() drives
// it from the GUI thread, so every SIP callback arrives on the GUI thread too.
//
// Audio: any number of phones can be in calls, but only the selected one is
// connected to real devices. The rest run on PJSIP's null device clock.
class SipEngine : public QObject {
    Q_OBJECT
public:
    struct Options {
        bool nullAudio = false; // never open real devices (tests)
        bool verbose = false;
    };

    explicit SipEngine(QObject *parent = nullptr);
    ~SipEngine() override;

    bool start(const Options &options, QString *error);
    // Unregisters everything, waiting a moment for the servers to reply.
    void shutdown();
    static QString pjsipVersion();
    bool isRunning() const { return m_running; }

    SipLog *log() { return &m_log; }
    void logMessage(bool sent, const QString &peer, const QByteArray &raw);

    QList<AudioDevice> audioDevices(bool rescan);

    Phone *selected() const { return m_selected; }
    void setSelected(Phone *phone);

    // Coalesced: re-evaluates devices, mute, ringing on the next event loop pass.
    void scheduleAudioUpdate();
    void updateStunServers();

    // Used by Phone
    void add(Phone *phone);
    void remove(Phone *phone);
    int allocateTag();
    void bindTag(int tag, int accountId);
    void releaseTag(int tag);

Q_SIGNALS:
    void selectedChanged();
    void audioProblem(const QString &message); // empty = resolved

private:
    void poll();
    void updateAudio();
    void updateTone();
    void stopTone();
    int deviceId(const QString &key, bool input) const;

    std::unique_ptr<pj::Endpoint> m_ep;
    Options m_options;
    SipLog m_log;
    bool m_running = false;
    bool m_shuttingDown = false;
    bool m_audioUpdatePending = false;
    QTimer m_pollTimer;
    QList<Phone *> m_phones;
    Phone *m_selected = nullptr;
    QStringList m_stunServers;

    bool m_deviceOpen = false;
    int m_openMic = 0;
    int m_openSpeaker = 0;
    QString m_failedDevices; // devices that failed to open, so we don't retry on every update
    QString m_audioProblem;

    // Ringing and ringback play through their own output stream.
    QString m_toneKey;
    pj_pool_t *m_tonePool = nullptr;
    pjmedia_port *m_toneGen = nullptr;
    pjmedia_snd_port *m_tonePort = nullptr;
};
