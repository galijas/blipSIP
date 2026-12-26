// Drives the real window: import, typing, calling, mode switching.
// Set BLIP_SHOTS=<dir> to save screenshots along the way.
#include "Phone.h"
#include "PhoneManager.h"
#include "SipEngine.h"
#include "ui/ImportDialog.h"
#include "ui/MainWindow.h"
#include "ui/PhoneCard.h"
#include "ui/SettingsDialog.h"

#include <QFile>
#include <QLineEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

using Call = Phone::CallState;

class TestUi : public QObject {
    Q_OBJECT

    static void shot(QWidget *w, const char *name)
    {
        const QString dir = qEnvironmentVariable("BLIP_SHOTS");
        if (!dir.isEmpty())
            w->grab().save(QString("%1/%2.png").arg(dir, name));
    }
    static PhoneCard *card(QWidget &w, Phone *p)
    {
        for (PhoneCard *c : w.findChildren<PhoneCard *>())
            if (c->phone() == p && c->isVisible())
                return c;
        return nullptr;
    }
    static void type(PhoneCard *c, const char *text, Qt::Key then)
    {
        auto *line = c->findChild<QLineEdit *>();
        QTest::mouseClick(line, Qt::LeftButton);
        QTest::keyClicks(line, text);
        QTest::keyClick(line, then);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QApplication::setStyle("Fusion");
        if (!qEnvironmentVariableIsSet("BLIP_DARK"))
            return;
        QPalette p;
        p.setColor(QPalette::Window, "#1e2024");
        p.setColor(QPalette::Base, "#17181b");
        p.setColor(QPalette::Button, "#33363d");
        for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
            p.setColor(role, Qt::white);
        p.setColor(QPalette::PlaceholderText, "#8a8f99");
        QApplication::setPalette(p);
    }

    void wholeSession()
    {
        QTemporaryDir dir;
        QFile f(dir.filePath("blipsip.json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"plainTextSecrets\":true}"); // keep the real keychain out of it
        f.close();

        SipEngine engine;
        QString error;
        QVERIFY(engine.start({true, false}, &error));
        PhoneManager m(&engine, dir.path());
        MainWindow w(&m);
        m.load();
        w.show();
        QTest::qWait(50);
        shot(&w, "1-first-start");

        m.setMultiMode(true);
        QFile csv(dir.filePath("phones.csv"));
        QVERIFY(csv.open(QIODevice::WriteOnly));
        csv.write("display_name,address,port,username,secret,transport\n");
        for (int i = 1021; i <= 1027; ++i)
            csv.write(QString("Desk %1,127.0.0.1,5060,%1,test%1,udp\n").arg(i).toUtf8());
        csv.write("A very long display name with a wrong secret,127.0.0.1,,1028,bad,tcp\n");
        csv.write("Broken,127.0.0.1,abc,1029,x,sctp\n");
        csv.close();
        ImportDialog import(&m, &w);
        import.show();
        import.importFile(csv.fileName()); // replaces the blank phone while its card is visible
        QTest::qWait(50);
        shot(&import, "2-import");
        import.close();
        const QList<Phone *> p = m.phones();
        QCOMPARE(p.size(), 8);
        for (int i = 0; i < 7; ++i)
            QTRY_VERIFY_WITH_TIMEOUT(p[i]->isRegistered(), 8000);
        QTRY_COMPARE(p[7]->regState(), Phone::RegState::Failed);

        // Typing a number and pressing Enter calls from that phone and selects it.
        type(card(w, p[2]), "601", Qt::Key_Return);
        type(card(w, p[1]), "600", Qt::Key_Return);
        QCOMPARE(m.selected(), p[1]);
        QTRY_VERIFY(p[1]->hasMedia() && p[2]->hasMedia());
        // During a call the keyboard sends keypad tones; letters do nothing. (Not #, that ends the echo test.)
        auto *line = card(w, p[1])->findChild<QLineEdit *>();
        QTest::keyClicks(line, "12*x");
        QCOMPARE(line->text(), QString("12*"));
        p[1]->setMicMuted(true);

        QVERIFY(p[4]->dial("1024"));
        QTRY_COMPARE(p[3]->callState(), Call::Incoming);
        QTest::qWait(1100);
        shot(&w, "3-multiple");
        QPushButton *answer = nullptr;
        for (QPushButton *b : card(w, p[3])->findChildren<QPushButton *>())
            if (b->text() == "Answer" && b->isVisible())
                answer = b;
        QVERIFY(answer);
        QTest::mouseClick(answer, Qt::LeftButton);
        QTRY_COMPARE(p[4]->callState(), Call::Connected);
        QCOMPARE(m.selected(), p[3]);
        m.removePhone(p[4]);
        QTRY_COMPARE_WITH_TIMEOUT(p[3]->callState(), Call::Idle, 8000);

        m.select(p[1]);
        m.setMultiMode(false);
        QTest::qWait(300);
        QCOMPARE(p[1]->callState(), Call::Connected); // the selected phone's call survives
        QTRY_COMPARE(p[2]->callState(), Call::Idle);
        shot(&w, "4-single-in-call");
        QVERIFY(w.rect().contains(QRect(card(w, p[1])->mapTo(&w, QPoint()), card(w, p[1])->size()))); // nothing cut off
        QTest::keyClick(card(w, p[1])->findChild<QLineEdit *>(), Qt::Key_Escape);
        QTRY_COMPARE(p[1]->callState(), Call::Idle);

        SettingsDialog settings(p[1]->config(), &engine, &w);
        settings.show();
        for (QToolButton *b : settings.findChildren<QToolButton *>())
            if (b->text() == "Advanced")
                b->setChecked(true);
        QTest::qWait(50);
        shot(&settings, "5-settings");
        QVERIFY(settings.config().sameAccount(p[1]->config())); // untouched = unchanged
        settings.close();
        engine.shutdown();
    }
};
QTEST_MAIN(TestUi)
#include "test_ui.moc"
