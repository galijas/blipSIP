#include "PhoneCard.h"
#include "Icons.h"
#include "Phone.h"

#include <QApplication>
#include <QAction>
#include <QEvent>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
QToolButton *flatButton(const QString &tip)
{
    auto *b = new QToolButton;
    b->setAutoRaise(true);
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    b->setIconSize({18, 18});
    return b;
}

// The digit on a numpad key pressed with Num Lock off, which arrives as Home, Up and so on.
// WSL reports Num Lock as off even when it is on, and nobody navigates a phone number this way.
QChar numpadDigit(const QKeyEvent *key)
{
#ifndef Q_OS_MACOS // there the ordinary arrow keys count as keypad keys too
    if (key->modifiers() == Qt::KeypadModifier) {
        switch (key->key()) {
        case Qt::Key_Insert: return '0';
        case Qt::Key_End: return '1';
        case Qt::Key_Down: return '2';
        case Qt::Key_PageDown: return '3';
        case Qt::Key_Left: return '4';
        case Qt::Key_Clear: return '5';
        case Qt::Key_Right: return '6';
        case Qt::Key_Home: return '7';
        case Qt::Key_Up: return '8';
        case Qt::Key_PageUp: return '9';
        }
    }
#else
    Q_UNUSED(key);
#endif
    return {};
}

void setElided(QLabel *label, const QString &text, int width)
{
    label->setText(label->fontMetrics().elidedText(text, Qt::ElideRight, width));
    label->setToolTip(text);
}
} // namespace

PhoneCard::PhoneCard(Phone *phone, QWidget *parent) : QFrame(parent), m_phone(phone)
{
    setObjectName("card");
    setFixedWidth(236);

    m_light = new QLabel;
    m_light->setFixedSize(14, 14);
    m_name = new QLabel;
    QFont bold = m_name->font();
    bold.setBold(true);
    m_name->setFont(bold);
    m_name->setTextFormat(Qt::PlainText);
    m_account = new QLabel;
    m_account->setTextFormat(Qt::PlainText);
    m_account->setObjectName("dim");
    m_settings = flatButton("Phone settings");
    m_remove = flatButton("Remove this phone");

    auto *header = new QHBoxLayout;
    header->setSpacing(4);
    header->addWidget(m_light);
    header->addSpacing(4);
    header->addWidget(m_name, 1);
    header->addWidget(m_settings);
    header->addWidget(m_remove);

    m_status = new QLabel;
    m_status->setTextFormat(Qt::PlainText);
    m_status->setAlignment(Qt::AlignCenter);
    m_peer = new QLabel;
    m_peer->setTextFormat(Qt::PlainText);
    m_peer->setAlignment(Qt::AlignCenter);
    m_peer->setFont(bold);

    m_number = new QLineEdit;
    m_number->setAlignment(Qt::AlignCenter);
    m_number->setMinimumHeight(34);
    m_number->setPlaceholderText("Number");
    m_number->setAccessibleName("Number to call");
    QFont big = m_number->font();
    big.setPointSizeF(big.pointSizeF() * 1.3);
    m_number->setFont(big);

    auto *pad = new QGridLayout;
    pad->setSpacing(5);
    const QString keys = "123456789*0#";
    for (int i = 0; i < keys.size(); ++i) {
        auto *b = new QPushButton(keys[i]);
        b->setObjectName("key");
        b->setMinimumHeight(38);
        b->setFocusPolicy(Qt::NoFocus);
        b->setFont(big);
        connect(b, &QPushButton::clicked, this, [this, c = keys[i]] { press(c); });
        pad->addWidget(b, i / 3, i % 3);
    }

    m_mic = flatButton("Mute microphone");
    m_speaker = flatButton("Mute speaker");
    for (QToolButton *b : {m_mic, m_speaker}) {
        b->setAutoRaise(false);
        b->setCheckable(true);
        b->setFixedSize(38, 38);
        b->setFocusPolicy(Qt::NoFocus);
    }
    m_call = new QPushButton;
    m_call->setObjectName("call");
    m_end = new QPushButton;
    m_end->setObjectName("end");
    for (QPushButton *b : {m_call, m_end}) {
        b->setMinimumHeight(38);
        b->setIconSize({20, 20});
        b->setFocusPolicy(Qt::NoFocus);
    }
    auto *actions = new QHBoxLayout;
    actions->setSpacing(5);
    actions->addWidget(m_mic);
    actions->addWidget(m_call, 1);
    actions->addWidget(m_end, 1);
    actions->addWidget(m_speaker);

    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(12, 10, 12, 12);
    box->setSpacing(5);
    box->addLayout(header);
    box->addWidget(m_account);
    box->addWidget(m_peer);
    box->addWidget(m_status);
    box->addWidget(m_number);
    box->addSpacing(3);
    box->addLayout(pad);
    box->addSpacing(3);
    box->addLayout(actions);

    connect(m_settings, &QToolButton::clicked, this, &PhoneCard::settingsRequested);
    connect(m_remove, &QToolButton::clicked, this, &PhoneCard::removeRequested);
    connect(m_mic, &QToolButton::clicked, phone, &Phone::setMicMuted);
    connect(m_speaker, &QToolButton::clicked, phone, &Phone::setSpeakerMuted);
    connect(m_call, &QPushButton::clicked, this, &PhoneCard::callPressed);
    connect(m_end, &QPushButton::clicked, phone, &Phone::hangup);
    connect(m_number, &QLineEdit::textChanged, this, &PhoneCard::refresh);
    connect(phone, &Phone::changed, this, &PhoneCard::refresh);
    m_clock.setInterval(500);
    connect(&m_clock, &QTimer::timeout, this, &PhoneCard::refresh);

    installEventFilter(this);
    for (QWidget *w : findChildren<QWidget *>())
        w->installEventFilter(this);
    applyTheme();
    refresh();
}

void PhoneCard::setMode(bool multi, bool selected)
{
    m_multi = multi;
    m_selected = selected;
    m_settings->setVisible(multi);
    m_remove->setVisible(multi);
    applyTheme();
    refresh();
}

void PhoneCard::applyTheme()
{
    const QColor text = QApplication::palette().color(QPalette::WindowText);
    const bool dark = text.lightness() > 128;
    m_settings->setIcon(icon(Icon::Gear, text));
    m_remove->setIcon(icon(Icon::Close, text));

    const QString card = dark ? "#2a2d33" : "#ffffff";
    const QString line = dark ? "#43474f" : "#d3d7de";
    const QString key = dark ? "#3a3e46" : "#f1f3f6";
    const QString hover = dark ? "#484d57" : "#e2e6ec";
    const QString border = m_multi && m_selected ? "#3b82f6" : line;
    const QString sheet = QString(R"(
        #card { background: %1; border: 2px solid %2; border-radius: 10px; }
        #dim { color: %3; }
        #key { background: %4; border: 1px solid %5; border-radius: 6px; }
        #key:hover { background: %6; }
        #key:pressed { background: %5; }
        #call, #end { border: none; border-radius: 6px; color: white; font-weight: bold; }
        #call { background: #15803d; } #call:hover { background: #16a34a; }
        #end { background: #c02626; } #end:hover { background: #dc2626; }
        #call:disabled { background: %5; }
    )").arg(card, border, dark ? "#a3a9b5" : "#5b6370", key, line, hover);
    if (sheet != styleSheet())
        setStyleSheet(sheet);
}

void PhoneCard::themeChanged()
{
    // Widgets with a style sheet keep their old colours unless it is taken off first.
    setStyleSheet(QString());
    setPalette(QApplication::palette());
    applyTheme();
    refresh();
}

void PhoneCard::refresh()
{
    const Phone::CallState state = m_phone->callState();
    const bool inCall = m_phone->inCall();
    const bool incoming = state == Phone::CallState::Incoming;
    const PhoneConfig &c = m_phone->config();

    if (inCall != m_wasInCall) { // the field shows DTMF digits during a call
        m_wasInCall = inCall;
        m_number->clear();
        m_number->setReadOnly(inCall);
        m_number->setPlaceholderText(inCall ? "Keypad" : "Number");
        inCall ? m_clock.start() : m_clock.stop();
    }

    const Phone::Light light = m_phone->light();
    const char *colour = light == Phone::Light::Green ? "#22c55e" : light == Phone::Light::Red ? "#ef4444" : "#9ca3af";
    m_light->setStyleSheet(QString("background: %1; border-radius: 7px;").arg(colour));
    const char *lightName = light == Phone::Light::Green ? "Online" : light == Phone::Light::Red ? "Busy" : "Offline";
    m_light->setToolTip(QString("%1: %2").arg(lightName, m_phone->regText()));
    m_light->setAccessibleName(m_light->toolTip());

    setElided(m_name, c.title(), m_multi ? 120 : 180);
    setElided(m_account, c.isConfigured() ? c.username + '@' + c.address : QString("No account"), 205);
    setElided(m_peer, m_phone->peer(), 205);

    QString status = m_phone->callText();
    if (status.isEmpty())
        status = m_phone->regText();
    else if (state == Phone::CallState::Connected && m_multi && !m_selected)
        status += " · click for audio";
    setElided(m_status, status, 205);

    m_call->setVisible(!inCall || incoming);
    m_call->setText(incoming ? "Answer" : QString());
    m_call->setToolTip(incoming ? "Answer" : "Call");
    m_call->setAccessibleName(m_call->toolTip());
    m_call->setEnabled(incoming || m_phone->isRegistered());
    m_end->setVisible(inCall);
    m_end->setText(incoming ? "Reject" : QString());
    m_end->setToolTip(incoming ? "Reject" : "End call");
    m_end->setAccessibleName(m_end->toolTip());

    // "Answer" and "Reject" need the room, and there is nothing to mute yet.
    m_call->setIcon(incoming ? QIcon() : icon(Icon::Call, Qt::white));
    m_end->setIcon(incoming ? QIcon() : icon(Icon::HangUp, Qt::white));
    m_mic->setVisible(!incoming);
    m_speaker->setVisible(!incoming);

    m_settings->setEnabled(!inCall);
    m_mic->setEnabled(inCall && !incoming);
    m_speaker->setEnabled(inCall && !incoming);
    m_mic->setChecked(inCall && m_phone->micMuted());
    m_speaker->setChecked(inCall && m_phone->speakerMuted());
    const QColor normal = QApplication::palette().color(QPalette::WindowText);
    m_mic->setIcon(m_mic->isChecked() ? icon(Icon::MicOff, "#ef4444") : icon(Icon::Mic, normal));
    m_speaker->setIcon(m_speaker->isChecked() ? icon(Icon::SpeakerOff, "#ef4444") : icon(Icon::Speaker, normal));
    m_mic->setToolTip(m_mic->isChecked() ? "Unmute microphone" : "Mute microphone");
    m_speaker->setToolTip(m_speaker->isChecked() ? "Unmute speaker" : "Mute speaker");
}

void PhoneCard::press(QChar digit)
{
    if (m_phone->inCall()) {
        if (m_phone->hasMedia()) {
            m_phone->sendDtmf(digit);
            m_number->setText(m_number->text() + digit);
        }
    } else {
        m_number->insert(digit);
        m_number->setFocus();
    }
}

void PhoneCard::callPressed()
{
    Q_EMIT activated();
    if (m_phone->callState() == Phone::CallState::Incoming) {
        m_phone->answer();
    } else if (!m_phone->inCall()) {
        const QString number = m_number->text().trimmed();
        if (number.isEmpty())
            m_number->setText(m_lastDialed); // first press recalls, second dials
        else if (m_phone->isRegistered()) {
            m_lastDialed = number;
            m_phone->dial(number);
        }
    }
}

bool PhoneCard::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress || (event->type() == QEvent::FocusIn && watched == m_number
            && static_cast<QFocusEvent *>(event)->reason() == Qt::TabFocusReason)) {
        if (watched != m_remove)
            Q_EMIT activated();
    } else if (event->type() == QEvent::KeyPress && watched == m_number) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
            callPressed();
            return true;
        }
        if (key->key() == Qt::Key_Escape && m_phone->inCall()) {
            m_phone->hangup();
            return true;
        }
        if (const QChar digit = numpadDigit(key); !digit.isNull()) {
            press(digit);
            return true;
        }
        if (m_phone->inCall() && key->text().size() == 1 && QString("0123456789*#").contains(key->text())) {
            press(key->text()[0]);
            return true;
        }
    }
    return QFrame::eventFilter(watched, event);
}
