#include "MainWindow.h"
#include "CallAllDialog.h"
#include "FlowLayout.h"
#include "Icons.h"
#include "Theme.h"
#include "ImportDialog.h"
#include "LogWindow.h"
#include "Phone.h"
#include "PhoneCard.h"
#include "PhoneManager.h"
#include "SettingsDialog.h"
#include "SipEngine.h"

#include <QApplication>
#include <QEvent>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>

static QToolButton *barButton(const QString &tip)
{
    auto *b = new QToolButton;
    b->setAutoRaise(true);
    b->setIconSize({20, 20});
    b->setFixedSize(32, 32);
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    return b;
}

MainWindow::MainWindow(PhoneManager *manager) : m_manager(manager)
{
    setWindowTitle("blipSIP");

    m_mode = barButton("Switch mode");
    m_add = barButton("Add a phone");
    m_addMany = barButton("Add multiple phones from a .csv file, or export them");
    m_settings = barButton("Phone settings");
    m_more = barButton("More");
    m_count = new QLabel;

    auto *bar = new QHBoxLayout;
    bar->setContentsMargins(8, 6, 8, 0);
    bar->setSpacing(2);
    bar->addWidget(m_mode);
    bar->addWidget(m_add);
    bar->addWidget(m_addMany);
    bar->addStretch();
    bar->addWidget(m_count);
    bar->addWidget(m_settings);
    bar->addWidget(m_more);
    buildMenu();

    m_notice = new QLabel;
    m_notice->setWordWrap(true);
    m_notice->setTextFormat(Qt::PlainText);
    m_notice->setContentsMargins(10, 6, 10, 6);
    m_notice->setStyleSheet("background: #fef3c7; color: #78350f;");
    m_notice->hide();

    auto *grid = new QWidget;
    m_flow = new FlowLayout(grid);
    m_flow->setContentsMargins(8, 8, 8, 8);
    m_flow->setSpacing(8);
    m_scroll = new QScrollArea;
    m_scroll->setWidget(grid);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(0);
    box->addLayout(bar);
    box->addWidget(m_notice);
    box->addWidget(m_scroll, 1);

    connect(m_mode, &QToolButton::clicked, this, &MainWindow::toggleMode);
    connect(m_settings, &QToolButton::clicked, this, [this] { openSettings(m_manager->selected()); });
    connect(m_add, &QToolButton::clicked, this, [this] {
        if (Phone *phone = m_manager->addPhone()) {
            m_scroll->ensureWidgetVisible(m_cards.value(phone));
            openSettings(phone);
        }
    });
    connect(m_addMany, &QToolButton::clicked, this, [this] { ImportDialog(m_manager, this).exec(); });
    connect(manager, &PhoneManager::phonesChanged, this, &MainWindow::rebuild);
    connect(manager, &PhoneManager::selectedChanged, this, &MainWindow::updateCards);
    connect(manager, &PhoneManager::warning, this, &MainWindow::showNotice);
    connect(manager->engine(), &SipEngine::audioProblem, this, &MainWindow::showNotice);
    // Queued: this opens a dialog and must not run inside the keychain's callback.
    connect(manager, &PhoneManager::keychainUnavailable, this, &MainWindow::askPlainText, Qt::QueuedConnection);

    updateIcons();
}

void MainWindow::buildMenu()
{
    auto *menu = new QMenu(this);
    menu->addAction("SIP log", this, &MainWindow::showLog);
    menu->addSeparator();
    m_callAll = menu->addAction("Call from all…", this, [this] {
        CallAllDialog dialog(m_manager, m_callAllNumber, this);
        if (dialog.exec() == QDialog::Accepted)
            m_callAllNumber = dialog.number();
    });
    m_hangUpAll = menu->addAction("Hang up all", m_manager, &PhoneManager::hangUpAll);
    m_removeAll = menu->addAction("Remove all phones…", this, &MainWindow::removeAll);
    menu->addSeparator();
    QAction *dark = menu->addAction("Dark mode");
    dark->setCheckable(true);
    connect(dark, &QAction::triggered, this, [this](bool on) { m_manager->setTheme(on ? "dark" : "light"); });
    connect(m_manager, &PhoneManager::themeChanged, this, &applyTheme);
    menu->addAction("About blipSIP", this, &MainWindow::showAbout);
    connect(menu, &QMenu::aboutToShow, this, [this, dark] {
        dark->setChecked(looksDark());
        m_callAll->setEnabled(!m_manager->readyToCall(QString()).isEmpty());
        m_hangUpAll->setEnabled(m_manager->hasCalls());
    });
    m_more->setMenu(menu);
    m_more->setPopupMode(QToolButton::InstantPopup);
    m_more->setStyleSheet("QToolButton::menu-indicator { image: none; }");
}

void MainWindow::showLog()
{
    if (!m_log)
        m_log = new LogWindow(m_manager, this);
    m_log->show();
    m_log->raise();
    m_log->activateWindow();
}

void MainWindow::showAbout()
{
    QMessageBox box(this);
    box.setWindowTitle("About blipSIP");
    box.setIconPixmap(appIcon().pixmap(64, 64));
    box.setTextFormat(Qt::RichText);
    box.setText(QString("<h3>blipSIP %1</h3><p>Lightweight SIP softphone for testing.</p>").arg(BLIPSIP_VERSION));
    box.setInformativeText(QString(
        "<p>Free software under the GNU General Public License, version 3. It comes with no warranty.<br>"
        "<a href='https://github.com/galijas/blipSIP'>Source code</a> · "
        "<a href='https://www.gnu.org/licenses/gpl-3.0.html'>License</a></p>"
        "<p>Built with <a href='https://www.qt.io/'>Qt %1</a> (LGPL v3), "
        "<a href='https://www.pjsip.org/'>PJSIP %2</a> (GPL v2 or later), "
        "<a href='https://github.com/frankosterfeld/qtkeychain'>QtKeychain</a> (BSD) and "
        "<a href='https://www.openssl.org/'>OpenSSL</a> (Apache 2.0).</p>").arg(qVersion(), SipEngine::pjsipVersion()));
    box.exec();
}

void MainWindow::comeForward()
{
    setWindowState(windowState() & ~Qt::WindowMinimized);
    show();
    raise();
    activateWindow();
    QApplication::alert(this); // some desktops only allow this much
}

void MainWindow::showNotice(const QString &text)
{
    m_notice->setText(text);
    m_notice->setVisible(!text.isEmpty());
}

void MainWindow::updateIcons()
{
    const QColor text = palette().color(QPalette::WindowText);
    const bool multi = m_manager->multiMode();
    m_mode->setIcon(icon(multi ? Icon::SinglePhone : Icon::ManyPhones, text));
    m_mode->setToolTip(multi ? "Switch to a single phone" : "Switch to multiple phones");
    m_mode->setAccessibleName(m_mode->toolTip());
    m_add->setIcon(icon(Icon::Plus, text));
    m_more->setIcon(icon(Icon::More, text));
    m_addMany->setIcon(icon(Icon::ThreePlus, text));
    m_settings->setIcon(icon(Icon::Gear, text));
}

void MainWindow::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        updateIcons();
        for (PhoneCard *card : std::as_const(m_cards))
            card->themeChanged();
    }
}

void MainWindow::rebuild()
{
    const bool multi = m_manager->multiMode();
    const QList<Phone *> visible = m_manager->visiblePhones();

    for (auto it = m_cards.begin(); it != m_cards.end();) {
        if (visible.contains(it.key())) {
            ++it;
        } else {
            m_flow->removeWidget(it.value());
            it.value()->hide();
            disconnect(it.value(), nullptr, this, nullptr);
            it.key()->disconnect(it.value());
            it.value()->deleteLater();
            it = m_cards.erase(it);
        }
    }
    for (Phone *phone : visible) {
        PhoneCard *card = m_cards.value(phone);
        if (card) { // re-add to keep the list order
            m_flow->removeWidget(card);
        } else {
            card = new PhoneCard(phone);
            m_cards[phone] = card;
            connect(card, &PhoneCard::activated, this, [this, phone] { m_manager->select(phone); });
            connect(card, &PhoneCard::settingsRequested, this, [this, phone] { openSettings(phone); });
            connect(card, &PhoneCard::removeRequested, this, [this, phone] { removePhone(phone); });
            connect(phone, &Phone::incomingCall, card, [this] { QApplication::alert(this); });
            connect(phone, &Phone::changed, card, [this] { updateFull(); });
        }
        m_flow->addWidget(card);
        card->show();
    }
    m_add->setVisible(multi);
    m_addMany->setVisible(multi);
    m_count->setVisible(multi);
    for (QAction *a : {m_callAll, m_hangUpAll, m_removeAll})
        a->setVisible(multi);
    m_settings->setVisible(!multi);
    updateIcons();
    updateCards();
    updateFull();

    // One card fills the window in single mode; multiple mode remembers its size.
    const QSize card = m_flow->count() ? m_flow->itemAt(0)->sizeHint() : QSize(236, 400);
    const int barHeight = m_mode->height() + 8;
    if (!multi) {
        if (m_shownMulti)
            m_multiSize = size();
        setMinimumSize(card.width() + 16, card.height() + 16 + barHeight);
        resize(minimumSize());
    } else if (!m_shownMulti) {
        setMinimumSize(card.width() + 16 + m_scroll->verticalScrollBar()->sizeHint().width(), 300);
        const QSize available = screen()->availableSize();
        resize(m_multiSize.isValid() ? m_multiSize
                                     : QSize(qMin(available.width(), 4 * (card.width() + 8) + 28),
                                             qMin(available.height(), 2 * (card.height() + 8) + 8 + barHeight)));
    }
    m_shownMulti = multi;
}

void MainWindow::updateCards()
{
    for (auto it = m_cards.begin(); it != m_cards.end(); ++it)
        it.value()->setMode(m_manager->multiMode(), it.key() == m_manager->selected());
}

void MainWindow::updateFull()
{
    int online = 0;
    for (Phone *p : m_manager->phones())
        online += p->isRegistered();
    m_count->setText(QString("%1 of %2 online").arg(online).arg(m_manager->phones().size()));
    m_add->setEnabled(!m_manager->isFull());
    const QList<Phone *> all = m_manager->phones();
    m_removeAll->setEnabled(all.size() > 1 || (all.size() == 1 && all[0]->config().isConfigured()));
    m_settings->setEnabled(m_manager->selected() && !m_manager->selected()->inCall());
}

void MainWindow::toggleMode()
{
    if (m_manager->multiMode()) {
        int calls = 0;
        for (Phone *p : m_manager->phones())
            calls += p != m_manager->selected() && p->inCall();
        if (calls && QMessageBox::question(this, "Switch to a single phone?",
                QString("Only the selected phone stays on. %1 on other phones will end.")
                    .arg(calls == 1 ? QString("A call") : QString("%1 calls").arg(calls))) != QMessageBox::Yes)
            return;
    }
    m_manager->setMultiMode(!m_manager->multiMode());
}

void MainWindow::openSettings(Phone *phone)
{
    if (!phone)
        return;
    SettingsDialog dialog(phone->config(), m_manager->engine(), this);
    // A call may arrive while the dialog is open. Applying account changes would drop it.
    if (dialog.exec() != QDialog::Accepted || !m_manager->phones().contains(phone))
        return;
    if (phone->inCall() && !phone->config().sameAccount(dialog.config())
        && QMessageBox::question(this, "End the call?", "This phone is in a call. Saving will end it.")
            != QMessageBox::Yes)
        return;
    m_manager->updatePhone(phone, dialog.config());
}

void MainWindow::removePhone(Phone *phone)
{
    if (phone->config().isConfigured()
        && QMessageBox::question(this, "Remove phone?",
               QString("Remove %1 and its settings?").arg(phone->config().title().toHtmlEscaped())) != QMessageBox::Yes)
        return;
    if (m_manager->phones().contains(phone))
        m_manager->removePhone(phone);
}

void MainWindow::removeAll()
{
    int calls = 0;
    for (Phone *p : m_manager->phones())
        calls += p->inCall();
    const auto count = m_manager->phones().size();
    QMessageBox box(QMessageBox::Warning, "Remove all phones?",
                    count == 1 ? QString("Remove the phone and its settings?")
                               : QString("Remove all %1 phones and their settings?").arg(count),
                    QMessageBox::NoButton, this);
    box.setInformativeText(calls ? QString("This ends any calls and can't be undone.") : QString("This can't be undone."));
    auto *yes = box.addButton("Remove all", QMessageBox::DestructiveRole);
    box.setDefaultButton(box.addButton(QMessageBox::Cancel));
    box.exec();
    if (box.clickedButton() == yes)
        m_manager->removeAll();
}

void MainWindow::askPlainText(const QString &reason)
{
    QMessageBox box(QMessageBox::Warning, "No system keychain",
                    "blipSIP couldn't save the secret in the system keychain. Save secrets in the "
                    "settings file instead?", QMessageBox::NoButton, this);
    box.setInformativeText("They would be stored as plain text, readable by anyone with access to your user "
                           "account. Otherwise you'll need to enter them again each time blipSIP starts.");
    box.setDetailedText(reason);
    auto *yes = box.addButton("Save as plain text", QMessageBox::AcceptRole);
    box.setDefaultButton(box.addButton("Don't save", QMessageBox::RejectRole));
    box.exec();
    if (box.clickedButton() == yes)
        m_manager->usePlainTextSecrets();
}
