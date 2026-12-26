// Drives the real window: import, typing, calling, mode switching.
// Set BLIP_SHOTS=<dir> to save screenshots along the way.
#include "Phone.h"
#include "PhoneManager.h"
#include "SipEngine.h"
#include "ui/CallAllDialog.h"
#include "ui/ImportDialog.h"
#include "ui/LogWindow.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/PhoneCard.h"
#include "ui/SettingsDialog.h"

#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>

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
    }

    void wholeSession()
    {
        const QString pbx = qEnvironmentVariable("BLIP_PBX", "127.0.0.1");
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

        QAction *dark = nullptr;
        for (QAction *action : w.findChildren<QAction *>())
            if (action->text() == "Dark mode")
                dark = action;
        QVERIFY(dark);
        dark->setChecked(false);
        dark->trigger();
        QVERIFY(looksDark());
        QCOMPARE(ConfigStore(dir.path()).load(&error).theme, QString("dark"));
        dark->trigger();
        QVERIFY(!looksDark());
        QCOMPARE(ConfigStore(dir.path()).load(&error).theme, QString("light"));

        m.setMultiMode(true);
        QFile csv(dir.filePath("phones.csv"));
        QVERIFY(csv.open(QIODevice::WriteOnly));
        csv.write("display_name,address,port,username,secret,transport\n");
        for (int i = 1121; i <= 1127; ++i)
            csv.write(QString("Desk %1,%2,5060,%1,test%1,udp\n").arg(i).arg(pbx).toUtf8());
        csv.write(QString("A very long display name with a wrong secret,%1,,1128,bad,tcp\n").arg(pbx).toUtf8());
        csv.write("Broken,127.0.0.1,abc,1129,x,sctp\n");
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

        // The numpad types digits with Num Lock on or off; ordinary arrows still move the cursor.
        auto *field = card(w, p[0])->findChild<QLineEdit *>();
        for (Qt::Key k : {Qt::Key_Insert, Qt::Key_End, Qt::Key_Down, Qt::Key_PageDown, Qt::Key_Left, Qt::Key_Clear,
                          Qt::Key_Right, Qt::Key_Home, Qt::Key_Up, Qt::Key_PageUp})
            QTest::keyClick(field, k, Qt::KeypadModifier);
        QTest::keyClick(field, '5', Qt::KeypadModifier);
        QCOMPARE(field->text(), QString("01234567895"));
        QTest::keyClick(field, Qt::Key_Home);
        QCOMPARE(field->cursorPosition(), 0);
        field->clear();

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

        QVERIFY(p[4]->dial("1124"));
        QTRY_COMPARE(p[3]->callState(), Call::Incoming);
        QTest::qWait(1100);
        // Phones that are already open switch colours too, there and back.
        const auto cardsAre = [&w](bool dark) {
            for (PhoneCard *card : w.findChildren<PhoneCard *>()) {
                const QImage image = card->grab().toImage();
                const auto *field = card->findChild<QLineEdit *>();
                const QPoint inField = field->mapTo(card, QPoint(8, field->height() / 2));
                const qreal scale = image.devicePixelRatio();
                if ((image.pixelColor(QPoint(12, 6) * scale).lightness() < 128) != dark
                    || (image.pixelColor(inField * scale).lightness() < 128) != dark
                    || (field->palette().color(QPalette::Text).lightness() > 128) != dark)
                    return false;
                for (QLabel *label : card->findChildren<QLabel *>())
                    if (label->objectName().isEmpty()
                        && (label->palette().color(QPalette::WindowText).lightness() > 128) != dark)
                        return false;
            }
            return true;
        };
        QTRY_VERIFY(cardsAre(false));
        dark->trigger();
        QTRY_VERIFY(cardsAre(true));
        if (!qEnvironmentVariableIsSet("BLIP_DARK")) { // set it for dark screenshots
            dark->trigger();
            QTRY_VERIFY(cardsAre(false));
        }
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

        // Remove all: cancelling keeps everything, confirming works even mid-call.
        m.setMultiMode(true);
        QTRY_VERIFY_WITH_TIMEOUT(p[0]->isRegistered(), 8000);
        QVERIFY(p[0]->dial("601"));
        QTRY_VERIFY(p[0]->hasMedia());
        QHash<QString, QAction *> menu;
        for (QMenu *x : w.findChildren<QMenu *>())
            for (QAction *action : x->actions())
                menu[action->text()] = action;
        QAction *trash = menu.value("Remove all phones…");
        QVERIFY(trash && trash->isVisible() && trash->isEnabled());
        auto answerWith = [&](const QString &label) {
            QTimer::singleShot(100, &w, [label] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                if (!box)
                    return;
                for (QAbstractButton *b : box->buttons())
                    if (b->text().remove('&') == label)
                        return b->click();
                box->reject();
            });
            trash->trigger();
        };
        menu["SIP log"]->trigger();
        auto *log = w.findChild<LogWindow *>();
        QVERIFY(log && log->isVisible());
        auto *list = log->findChild<QTreeWidget *>();
        const int all = list->topLevelItemCount();
        QVERIFY(all > 20);
        auto *filter = log->findChild<QComboBox *>();
        filter->setCurrentIndex(filter->findData(p[0]->config().id));
        QVERIFY(list->topLevelItemCount() > 4 && list->topLevelItemCount() < all);
        for (QTreeWidgetItem *item : list->findItems("INVITE", Qt::MatchExactly, 3))
            list->setCurrentItem(item);
        QVERIFY(log->findChild<QPlainTextEdit *>()->toPlainText().contains("INVITE sip:601@" + pbx));
        shot(log, "7-log");
        log->close();

        CallAllDialog callAll(&m, "600", &w);
        callAll.show();
        QTest::qWait(20);
        shot(&callAll, "8-call-all");
        callAll.close();

        const QString out = dir.filePath("export.csv");
        QVERIFY(import.exportFile(out, false));
        QFile exported(out);
        QVERIFY(exported.open(QIODevice::ReadOnly));
        const QByteArray csvText = exported.readAll();
        QVERIFY(csvText.contains("Desk 1121") && !csvText.contains("test112"));
        import.show();
        QTest::qWait(20);
        shot(&import, "9-export");
        import.close();

        QTimer::singleShot(100, &w, [] {
            if (QWidget *about = QApplication::activeModalWidget()) {
                shot(about, "10-about");
                about->close();
            }
        });
        menu["About blipSIP"]->trigger();

        answerWith("Cancel");
        QCOMPARE(m.phones().size(), 7);
        shot(&w, "6-before-remove-all");
        answerWith("Remove all");
        QCOMPARE(m.phones().size(), 1);
        QVERIFY(!m.phones()[0]->config().isConfigured());
        QCOMPARE(m.selected(), m.phones()[0]);
        QTest::qWait(100);
        QVERIFY(!trash->isEnabled());
        QFile saved(dir.filePath("blipsip.json"));
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QVERIFY(!saved.readAll().contains("test112")); // secrets are gone from disk too
        engine.shutdown();
    }
};
QTEST_MAIN(TestUi)
#include "test_ui.moc"
