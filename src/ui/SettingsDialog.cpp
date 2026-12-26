#include "SettingsDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

static void selectData(QComboBox *box, const QVariant &data)
{
    box->setCurrentIndex(qMax(0, box->findData(data)));
}

SettingsDialog::SettingsDialog(const PhoneConfig &c, SipEngine *engine, QWidget *parent)
    : QDialog(parent), m_config(c), m_engine(engine)
{
    setWindowTitle("Phone settings");
    setMinimumWidth(400);

    m_displayName = new QLineEdit(c.displayName);
    m_displayName->setPlaceholderText("Optional, shown as caller ID");
    m_displayName->setMaxLength(100); // PJSIP rejects very long ones
    m_address = new QLineEdit(c.address);
    m_address->setPlaceholderText("pbx.example.com or 192.168.1.10");
    m_port = new QSpinBox;
    m_port->setRange(0, 65535);
    m_port->setSpecialValueText("Default");
    m_port->setValue(c.port);
    m_username = new QLineEdit(c.username);
    m_username->setPlaceholderText("Extension, e.g. 1001");
    m_secret = new QLineEdit(c.secret);
    m_secret->setEchoMode(QLineEdit::Password);
    m_transport = new QComboBox;
    m_transport->addItem("UDP", int(Transport::Udp));
    m_transport->addItem("TCP", int(Transport::Tcp));
    m_transport->addItem("TLS (encrypted)", int(Transport::Tls));
    selectData(m_transport, int(c.transport));

    auto *account = new QGroupBox("Account");
    auto *form = new QFormLayout(account);
    form->addRow("Address", m_address);
    form->addRow("Port", m_port);
    form->addRow("Username", m_username);
    form->addRow("Secret", m_secret);
    form->addRow("Transport", m_transport);
    form->addRow("Display name", m_displayName);

    auto *sound = new QGroupBox("Sound");
    form = new QFormLayout(sound);
    m_mic = new QComboBox;
    m_speaker = new QComboBox;
    m_ring = new QComboBox;
    for (QComboBox *b : {m_mic, m_speaker, m_ring}) {
        b->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        b->setMinimumContentsLength(24);
    }
    form->addRow("Microphone", m_mic);
    form->addRow("Speaker", m_speaker);
    form->addRow("Ring on", m_ring);
    fillDevices(false);
    auto *rescan = new QPushButton("Refresh devices");
    connect(rescan, &QPushButton::clicked, this, [this] { fillDevices(true); });
    form->addRow(QString(), rescan);

    m_authUsername = new QLineEdit(c.authUsername);
    m_authUsername->setPlaceholderText("Same as username");
    m_proxy = new QLineEdit(c.outboundProxy);
    m_proxy->setPlaceholderText("None (host or host:port)");
    m_expiry = new QSpinBox;
    m_expiry->setRange(30, 86400);
    m_expiry->setSuffix(" s");
    m_expiry->setValue(c.registerExpiry);
    m_stun = new QLineEdit(c.stunServer);
    m_stun->setPlaceholderText("None (host or host:port)");
    m_srtp = new QComboBox;
    m_srtp->addItem("Off", int(SrtpMode::Off));
    m_srtp->addItem("Optional", int(SrtpMode::Optional));
    m_srtp->addItem("Required", int(SrtpMode::Required));
    selectData(m_srtp, int(c.srtp));
    m_dtmf = new QComboBox;
    m_dtmf->addItem("RFC 2833 (usual)", int(DtmfMode::Rfc2833));
    m_dtmf->addItem("SIP INFO", int(DtmfMode::SipInfo));
    selectData(m_dtmf, int(c.dtmf));
    m_autoAnswer = new QCheckBox("Answer incoming calls automatically");
    m_autoAnswer->setChecked(c.autoAnswer);

    auto *advanced = new QWidget;
    form = new QFormLayout(advanced);
    form->addRow("Auth username", m_authUsername);
    form->addRow("Outbound proxy", m_proxy);
    form->addRow("Register every", m_expiry);
    form->addRow("STUN server", m_stun);
    form->addRow("Audio encryption", m_srtp);
    form->addRow("Keypad tones", m_dtmf);
    form->addRow(m_autoAnswer);

    auto *toggle = new QToolButton;
    toggle->setText("Advanced");
    toggle->setCheckable(true);
    toggle->setAutoRaise(true);
    toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    // Open it if something in there is already in use.
    PhoneConfig plain;
    const bool used = !c.authUsername.isEmpty() || !c.outboundProxy.isEmpty() || !c.stunServer.isEmpty()
        || c.registerExpiry != plain.registerExpiry || c.srtp != plain.srtp || c.dtmf != plain.dtmf || c.autoAnswer;
    auto apply = [this, toggle, advanced](bool on) {
        toggle->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
        advanced->setVisible(on);
        adjustSize();
    };
    toggle->setChecked(used);

    m_error = new QLabel;
    m_error->setWordWrap(true);
    m_error->setStyleSheet("color: #dc2626;");
    m_error->hide();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);

    auto *box = new QVBoxLayout(this);
    box->setSizeConstraint(QLayout::SetFixedSize);
    box->addWidget(account);
    box->addWidget(sound);
    box->addWidget(toggle);
    box->addWidget(advanced);
    box->addWidget(m_error);
    box->addWidget(buttons);
    connect(toggle, &QToolButton::toggled, this, apply);
    apply(used);
    m_address->setFocus();
}

void SettingsDialog::fillDevices(bool rescan)
{
    const QList<AudioDevice> devices = m_engine->audioDevices(rescan);
    auto fill = [&](QComboBox *box, const QString &saved, const QString &first, bool input) {
        const QString current = box->count() ? box->currentData().toString() : saved;
        box->clear();
        box->addItem(first, QString());
        for (const AudioDevice &d : devices) {
            if (input ? d.input : d.output)
                box->addItem(d.label, d.key);
        }
        if (!current.isEmpty() && box->findData(current) < 0)
            box->addItem(current.section('|', 1) + " (not connected)", current);
        selectData(box, current);
    };
    fill(m_mic, m_config.micDevice, "System default", true);
    fill(m_speaker, m_config.speakerDevice, "System default", false);
    fill(m_ring, m_config.ringDevice, "Same as speaker", false);
}

PhoneConfig SettingsDialog::config() const
{
    PhoneConfig c = m_config;
    c.displayName = m_displayName->text().trimmed();
    c.address = m_address->text().trimmed();
    c.port = m_port->value();
    c.username = m_username->text().trimmed();
    c.secret = m_secret->text();
    c.transport = Transport(m_transport->currentData().toInt());
    c.micDevice = m_mic->currentData().toString();
    c.speakerDevice = m_speaker->currentData().toString();
    c.ringDevice = m_ring->currentData().toString();
    c.authUsername = m_authUsername->text().trimmed();
    c.outboundProxy = m_proxy->text().trimmed();
    c.registerExpiry = m_expiry->value();
    c.stunServer = m_stun->text().trimmed();
    c.srtp = SrtpMode(m_srtp->currentData().toInt());
    c.dtmf = DtmfMode(m_dtmf->currentData().toInt());
    c.autoAnswer = m_autoAnswer->isChecked();
    return c;
}

void SettingsDialog::accept()
{
    const PhoneConfig c = config();
    QString error;
    if (!isValidHost(c.address))
        error = "Enter the server's host name or IP address, without a port.";
    else if (!isValidUsername(c.username))
        error = "Enter a username without spaces.";
    else if (!c.outboundProxy.isEmpty() && !isValidHostPort(c.outboundProxy))
        error = "Outbound proxy must be a host or host:port.";
    else if (!c.stunServer.isEmpty() && !isValidHostPort(c.stunServer))
        error = "STUN server must be a host or host:port.";
    m_error->setText(error);
    m_error->setVisible(!error.isEmpty());
    if (error.isEmpty())
        QDialog::accept();
}
