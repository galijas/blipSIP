#include "CsvImport.h"
#include "Phone.h"
#include "PhoneManager.h"
#include "SipEngine.h"

#include <QFile>
#include <QJsonDocument>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <pjsua2.hpp>

using Call = Phone::CallState;
using Reg = Phone::RegState;

static QString asterisk(const QStringList &command)
{
    QProcess p;
    p.start(ASTERISK_SH, QStringList{"cli"} + command);
    p.waitForFinished();
    return QString::fromUtf8(p.readAllStandardOutput());
}

static PhoneConfig account(int ext, Transport t = Transport::Udp)
{
    PhoneConfig c = PhoneConfig::create();
    c.address = "127.0.0.1";
    c.username = QString::number(ext);
    c.secret = "test" + c.username;
    c.transport = t;
    return c;
}

class TestSip : public QObject {
    Q_OBJECT
    SipEngine *engine = nullptr;
    QObject *owner = nullptr; // phones must go before the engine

    Phone *phone(const PhoneConfig &c)
    {
        auto *p = new Phone(engine, c, owner);
        p->setEnabled(true);
        return p;
    }
    Phone *online(const PhoneConfig &c)
    {
        Phone *p = phone(c);
        return QTest::qWaitFor([p] { return p->isRegistered(); }, 8000) ? p : nullptr;
    }
    static pj::AudioMedia media(Phone *p)
    {
        for (const auto &m : pj::Endpoint::instance().mediaEnumPorts2()) {
            for (const auto &cm : pjCall(p)->getInfo().media)
                if (cm.audioConfSlot == m.getPortId())
                    return m;
        }
        throw std::runtime_error("no media");
    }
    static pj::Call *pjCall(Phone *p) { return reinterpret_cast<pj::Call *>(p->call()); }

    void registers(int ext, Transport t)
    {
        Phone *p = phone(account(ext, t));
        QCOMPARE(p->light(), Phone::Light::Grey);
        QTRY_COMPARE_WITH_TIMEOUT(p->regState(), Reg::Online, 8000);
        QCOMPARE(p->light(), Phone::Light::Green);
        QVERIFY(asterisk({"pjsip", "show", "contacts"}).contains(QString("%1/sip:%1@").arg(ext)));
    }
    void dtmf(int ext, DtmfMode mode)
    {
        PhoneConfig c = account(ext);
        c.dtmf = mode;
        Phone *p = online(c);
        QVERIFY(p);
        const QString key = "dtmf" + c.username;
        asterisk({"database", "del", "blipsip", key});
        QVERIFY(p->dial("602"));
        QTRY_VERIFY_WITH_TIMEOUT(p->hasMedia() && p->callState() == Call::Connected, 5000);
        QTest::qWait(500);
        for (QChar d : QString("19*5"))
            p->sendDtmf(d);
        QTRY_COMPARE_WITH_TIMEOUT(p->callState(), Call::Idle, 12000); // Asterisk hangs up after 4 digits
        QCOMPARE(asterisk({"database", "get", "blipsip", key}).trimmed(), QString("Value: 19*5"));
    }

    // Sends a tone into the echo test and expects to hear it come back.
    void echo(const PhoneConfig &c)
    {
        Phone *p = online(c);
        QVERIFY(p);
        engine->setSelected(p); // levels are only measured while something listens
        QVERIFY(p->dial("600"));
        QTRY_VERIFY_WITH_TIMEOUT(p->hasMedia() && p->callState() == Call::Connected, 5000);
        const auto info = pjCall(p)->getStreamInfo(0);
        QVERIFY(info.codecName == "PCMU" || info.codecName == "PCMA");
        pj::AudioMedia m = media(p);
        QTest::qWait(700);
        QVERIFY2(m.getRxLevel() < 20, qPrintable(QString::number(m.getRxLevel()))); // silence first
        pj::ToneGenerator tone;
        tone.createToneGenerator(8000, 1);
        pj::ToneDesc d;
        d.freq1 = 500;
        d.freq2 = 0;
        d.on_msec = 1000;
        d.off_msec = 0;
        tone.play({d}, true);
        tone.startTransmit(m);
        // What comes back is as loud as what was sent.
        QTRY_VERIFY_WITH_TIMEOUT(m.getRxLevel() >= 30 && qAbs(int(m.getRxLevel()) - int(m.getTxLevel())) <= 2, 4000);
        tone.stopTransmit(m);
        p->hangup();
        QTRY_COMPARE(p->callState(), Call::Idle);
    }

private Q_SLOTS:
    void init()
    {
        engine = new SipEngine;
        owner = new QObject;
        QString error;
        QVERIFY2(engine->start({true, qEnvironmentVariableIsSet("BLIP_VERBOSE")}, &error), qPrintable(error));
    }
    void cleanup()
    {
        engine->shutdown();
        delete owner;
        delete engine;
    }

    void registersUdp() { registers(1001, Transport::Udp); }
    void registersTcp() { registers(1002, Transport::Tcp); }
    void registersTls() { registers(1003, Transport::Tls); }

    void wrongSecret()
    {
        PhoneConfig c = account(1004);
        c.secret = "nope";
        Phone *p = phone(c);
        QTRY_COMPARE_WITH_TIMEOUT(p->regState(), Reg::Failed, 8000);
        QCOMPARE(p->regText(), QString("Wrong username or secret"));
        QCOMPARE(p->light(), Phone::Light::Grey);
        c.secret = "test1004"; // fixing the settings recovers
        p->setConfig(c);
        QTRY_COMPARE_WITH_TIMEOUT(p->regState(), Reg::Online, 8000);
    }

    void unreachableServer()
    {
        PhoneConfig c = account(1004, Transport::Tcp);
        c.port = 9; // nothing listens there
        Phone *p = phone(c);
        QTRY_COMPARE_WITH_TIMEOUT(p->regState(), Reg::Failed, 8000);
        QCOMPARE(p->regText(), QString("Server unreachable"));
    }

    void callAndHangup()
    {
        Phone *a = online(account(1005)), *b = online(account(1006));
        QVERIFY(a && b);
        QSignalSpy rang(b, &Phone::incomingCall);
        QVERIFY(a->dial("10-06"));
        QCOMPARE(a->light(), Phone::Light::Red);
        QVERIFY(rang.wait(5000));
        QCOMPARE(b->callState(), Call::Incoming);
        QCOMPARE(b->peer(), QString("Test 1005 (1005)"));
        QTRY_COMPARE(a->callState(), Call::Ringing);
        b->answer();
        QTRY_COMPARE(a->callState(), Call::Connected);
        QTRY_COMPARE(b->callState(), Call::Connected);
        QTRY_VERIFY(a->hasMedia() && b->hasMedia());
        b->hangup();
        QTRY_COMPARE(a->callState(), Call::Idle);
        QCOMPARE(a->callText(), QString("Call ended"));
        QTRY_COMPARE(b->callState(), Call::Idle);
        QCOMPARE(a->light(), Phone::Light::Green);
        QVERIFY(b->dial("1005")); // and the other way, right after
        QTRY_COMPARE(a->callState(), Call::Incoming);
        delete a; // removing a phone mid-call must be safe
        QTRY_COMPARE_WITH_TIMEOUT(b->callState(), Call::Idle, 8000);
    }

    void rejectAndCancel()
    {
        Phone *a = online(account(1007)), *b = online(account(1008));
        QVERIFY(a && b);
        QVERIFY(a->dial("1008"));
        QTRY_COMPARE(b->callState(), Call::Incoming);
        b->hangup();
        QTRY_COMPARE(a->callState(), Call::Idle);
        qInfo() << "caller sees:" << a->callText();
        QTRY_COMPARE(b->callState(), Call::Idle);
        QVERIFY(a->dial("1008"));
        QTRY_COMPARE(b->callState(), Call::Incoming);
        a->hangup();
        QTRY_COMPARE(b->callState(), Call::Idle);
        QTRY_COMPARE(a->callState(), Call::Idle);
    }

    void failureReasons()
    {
        Phone *p = online(account(1009));
        QVERIFY(p);
        QVERIFY(p->dial("603"));
        QTRY_COMPARE(p->callState(), Call::Idle);
        QCOMPARE(p->callText(), QString("Busy"));
        QVERIFY(p->dial("999"));
        QTRY_COMPARE(p->callState(), Call::Idle);
        QCOMPARE(p->callText(), QString("Not found"));
        p->dial("sip:bad uri<>");
        QTRY_COMPARE(p->callState(), Call::Idle);
        QVERIFY(!p->dial(" - "));
        QVERIFY(p->dial("#1")); // must be escaped, not rejected locally
        QTRY_COMPARE(p->callState(), Call::Idle);
        QCOMPARE(p->callText(), QString("Not found"));
    }

    void echoAudio() { echo(account(1010)); }

    void encryptedCall()
    {
        PhoneConfig c = account(1011, Transport::Tls);
        c.srtp = SrtpMode::Required;
        echo(c);
    }

    void muting()
    {
        Phone *p = online(account(1012));
        QVERIFY(p);
        engine->setSelected(p);
        QVERIFY(p->dial("601"));
        QTRY_VERIFY_WITH_TIMEOUT(p->hasMedia() && p->callState() == Call::Connected, 5000);
        QTRY_VERIFY(hears(p) && talks(p));
        p->setMicMuted(true);
        QTRY_VERIFY(hears(p) && !talks(p));
        p->setSpeakerMuted(true);
        QTRY_VERIFY(!hears(p) && !talks(p));
        p->setMicMuted(false);
        p->setSpeakerMuted(false);
        QTRY_VERIFY(hears(p) && talks(p));
        p->hangup();
        QTRY_COMPARE(p->callState(), Call::Idle);
    }

    // Port 0 of the conference bridge is the microphone/speaker.
    static bool contains(const pj::IntVector &v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); }
    static bool hears(Phone *p) { return contains(media(p).getPortInfo().listeners, 0); }
    static bool talks(Phone *p)
    {
        return contains(pj::AudioMedia::getPortInfoFromId(0).listeners, media(p).getPortId());
    }

    void onlySelectedHasAudio()
    {
        Phone *a = online(account(1013)), *b = online(account(1014));
        QVERIFY(a && b);
        engine->setSelected(a);
        QVERIFY(a->dial("601") && b->dial("601"));
        QTRY_VERIFY_WITH_TIMEOUT(a->hasMedia() && b->hasMedia(), 5000);
        QTRY_VERIFY(hears(a) && talks(a));
        QVERIFY(!hears(b) && !talks(b));
        engine->setSelected(b);
        QTRY_VERIFY(hears(b) && talks(b));
        QVERIFY(!hears(a) && !talks(a));
        QCOMPARE(a->callState(), Call::Connected); // still up, just not on the headset
    }

    void dtmfRfc2833() { dtmf(1015, DtmfMode::Rfc2833); }
    void dtmfSipInfo() { dtmf(1016, DtmfMode::SipInfo); }

    void autoAnswer()
    {
        PhoneConfig c = account(1018);
        c.autoAnswer = true;
        Phone *a = online(account(1017)), *b = online(c);
        QVERIFY(a && b);
        QVERIFY(a->dial("1018"));
        QTRY_COMPARE(b->callState(), Call::Connected);
        QTRY_COMPARE(a->callState(), Call::Connected);
    }

    void sameExtensionTwice()
    {
        // The second phone must get its own call, not have both land on the first.
        Phone *a = online(account(1019)), *b = online(account(1019)), *c = online(account(1020));
        QVERIFY(a && b && c);
        QVERIFY(c->dial("1019"));
        QTRY_COMPARE(a->callState(), Call::Incoming);
        QTRY_COMPARE(b->callState(), Call::Incoming);
        b->answer();
        QTRY_COMPARE(b->callState(), Call::Connected);
        QTRY_COMPARE(a->callState(), Call::Idle);
    }

    void modesAndShutdown()
    {
        QTemporaryDir dir;
        // Start in plain-text mode so the test never touches the real keychain.
        QFile f(dir.filePath("blipsip.json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"plainTextSecrets\":true,\"phones\":[]}");
        f.close();
        {
            PhoneManager m(engine, dir.path());
            m.load();
            QCOMPARE(m.visiblePhones().size(), 1);
            m.setMultiMode(true);
            const auto r = m.addPhones({account(1001), account(1002), account(1003), account(1001)});
            QCOMPARE(r.added, 3);
            QCOMPARE(r.duplicates, 1);
            QCOMPARE(m.phones().size(), 3); // the blank phone was replaced
            auto up = [&] { int n = 0; for (Phone *p : m.phones()) n += p->isRegistered(); return n; };
            QTRY_COMPARE_WITH_TIMEOUT(up(), 3, 8000);
            m.select(m.phones()[1]);
            m.setMultiMode(false);
            QCOMPARE(m.visiblePhones(), QList<Phone *>{m.phones()[1]});
            QTRY_COMPARE(up(), 1);
            m.setMultiMode(true);
            QTRY_COMPARE_WITH_TIMEOUT(up(), 3, 8000);
            m.removePhone(m.phones()[1]);
            QCOMPARE(m.phones().size(), 2);
            QVERIFY(m.selected());
            for (int i = 0; i < 200; ++i)
                m.addPhone();
            QCOMPARE(m.phones().size(), BLIPSIP_MAX_PHONES);
        }
        PhoneManager again(engine, dir.path());
        again.load();
        QCOMPARE(again.phones().size(), BLIPSIP_MAX_PHONES);
        QCOMPARE(again.phones()[0]->config().secret, QString("test1001"));
    }

    void manyPhones()
    {
        QList<Phone *> phones;
        for (int i = 0; i < BLIPSIP_MAX_PHONES; ++i)
            phones << phone(account(2001 + i));
        auto count = [&](auto test) { return std::count_if(phones.begin(), phones.end(), test); };
        QTRY_COMPARE_WITH_TIMEOUT(count([](Phone *p) { return p->isRegistered(); }), phones.size(), 20000);
        for (Phone *p : phones)
            QVERIFY(p->dial("600"));
        QTRY_COMPARE_WITH_TIMEOUT(count([](Phone *p) { return p->callState() == Call::Connected && p->hasMedia(); }),
                                  phones.size(), 20000);
        for (Phone *p : phones)
            p->hangup();
        QTRY_COMPARE_WITH_TIMEOUT(count([](Phone *p) { return p->callState() == Call::Idle; }), phones.size(), 20000);
    }
};
QTEST_GUILESS_MAIN(TestSip)
#include "test_sip.moc"
