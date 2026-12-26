#include "ConfigStore.h"
#include "CsvImport.h"
#include "SingleInstance.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QTest>

class TestConfig : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void templateParses()
    {
        const CsvResult r = parsePhonesCsv(csvTemplate());
        QCOMPARE(r.errors, QStringList());
        QCOMPARE(r.phones.size(), 3);
        QVERIFY(r.phones[1].transport == Transport::Tls);
        QVERIFY(r.phones[1].srtp == SrtpMode::Required);
        QVERIFY(r.phones[1].autoAnswer);
        QCOMPARE(r.phones[2].effectivePort(), 5060);
        QVERIFY(r.phones[0].id != r.phones[1].id);
    }
    void excelStyle() // BOM, semicolons, reordered columns, aliases
    {
        const CsvResult r = parsePhonesCsv(QString(QChar(0xFEFF)) + "Password;Extension;Server\r\n\"a;\"\"b\";1001;10.0.0.1\r\n;;\r\n");
        QCOMPARE(r.errors, QStringList());
        QCOMPARE(r.phones.size(), 1);
        QCOMPARE(r.phones[0].secret, QString("a;\"b"));
        QCOMPARE(r.phones[0].username, QString("1001"));
    }
    void badRowsAreReportedGoodOnesKept()
    {
        const CsvResult r = parsePhonesCsv("address,username,port,transport\npbx,1001,,udp\n,1002,,\npbx,1003,99999,\n"
                                           "pbx,1004,,sctp\npbx;x,1005,,\n\npbx,1 0,,\npbx,1007,,tcp");
        QCOMPARE(r.phones.size(), 2);
        QCOMPARE(r.errors.size(), 5);
        QVERIFY(r.errors[0].startsWith("Line 3 "));
        QVERIFY(r.errors[4].startsWith("Line 8 "));
    }
    void unusableFiles()
    {
        QVERIFY(!parsePhonesCsv("").errors.isEmpty());
        QVERIFY(!parsePhonesCsv("1001,secret\n1002,secret").errors.isEmpty());
        QVERIFY(!parsePhonesCsv("address,username\n").errors.isEmpty());
        QVERIFY(parsePhonesCsv("address,username\n\"open quote,1").phones.isEmpty());
    }
    void basicColumnsAreEnough()
    {
        const CsvResult r = parsePhonesCsv("address,username,secret\npbx.local,1001,s1\npbx.local,1002,s2\n");
        QCOMPARE(r.errors, QStringList());
        QCOMPARE(r.phones.size(), 2);
        QVERIFY(r.phones[1].transport == Transport::Udp);
        QCOMPARE(r.phones[1].registerExpiry, 300);
    }
    void exportImportsBackUnchanged()
    {
        QList<PhoneConfig> phones = parsePhonesCsv(csvTemplate()).phones;
        phones[0].displayName = QString::fromUtf8("Žana \"Z\", desk; 1");
        phones[0].secret = " spaces, \"quotes\"; ";
        phones[1].dtmf = DtmfMode::SipInfo;
        phones[2].stunServer = "stun.example.com:3478";
        const CsvResult r = parsePhonesCsv(phonesToCsv(phones, true));
        QCOMPARE(r.errors, QStringList());
        QCOMPARE(r.phones.size(), 3);
        for (int i = 0; i < 3; ++i) {
            QVERIFY(r.phones[i].sameAccount(phones[i]));
            QVERIFY(r.phones[i].dtmf == phones[i].dtmf);
            QCOMPARE(r.phones[i].autoAnswer, phones[i].autoAnswer);
        }
        QVERIFY(!phonesToCsv(phones, false).contains("change-me"));
        QVERIFY(!phonesToCsv(phones, false).contains("quotes"));
    }
    void onlyOneCopy()
    {
        QTemporaryDir dir, other;
        SingleInstance first(dir.path()), second(dir.path()), elsewhere(other.path());
        QSignalSpy asked(&first, &SingleInstance::activationRequested);
        QVERIFY(first.acquire());
        QVERIFY(!second.acquire());
        QTRY_COMPARE(asked.size(), 1);
        QVERIFY(elsewhere.acquire()); // different settings folder, so no conflict
    }
    void saveAndLoad()
    {
        QTemporaryDir dir;
        QString error;
        AppConfig a;
        a.multiMode = true;
        a.phones = parsePhonesCsv(csvTemplate()).phones;
        a.phones[0].micDevice = "ALSA|default";
        QVERIFY(ConfigStore(dir.path()).save(a, &error));
        AppConfig b = ConfigStore(dir.path()).load(&error);
        QCOMPARE(b.phones.size(), 3);
        QCOMPARE(b.phones[0].micDevice, QString("ALSA|default"));
        QVERIFY(b.phones[1].srtp == SrtpMode::Required);
        QVERIFY(b.phones[0].secret.isEmpty()); // secrets stay out unless asked for

        a.plainTextSecrets = true;
        QVERIFY(ConfigStore(dir.path()).save(a, &error));
        QCOMPARE(ConfigStore(dir.path()).load(&error).phones[0].secret, QString("change-me"));
#ifndef Q_OS_WIN // Qt doesn't report Windows' access lists; the settings folder is private to the user there
        QCOMPARE(QFile::permissions(dir.filePath("blipsip.json")) & (QFile::ReadGroup | QFile::ReadOther),
                 QFile::Permissions());
#endif
        QVERIFY(error.isEmpty());
    }
    void damagedFileIsKept()
    {
        QTemporaryDir dir;
        QFile f(dir.filePath("blipsip.json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{ nope");
        f.close();
        QString error;
        QVERIFY(ConfigStore(dir.path()).load(&error).phones.isEmpty());
        QVERIFY(!error.isEmpty());
        QCOMPARE(QDir(dir.path()).entryList({"*.damaged-*"}).size(), 1);
    }
};
QTEST_GUILESS_MAIN(TestConfig)
#include "test_config.moc"
