#pragma once
#include "PhoneConfig.h"
#include "SipEngine.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    SettingsDialog(const PhoneConfig &config, SipEngine *engine, QWidget *parent = nullptr);
    PhoneConfig config() const;

private:
    void accept() override;
    void fillDevices(bool rescan);

    PhoneConfig m_config;
    SipEngine *m_engine;
    QLineEdit *m_displayName, *m_address, *m_username, *m_secret;
    QSpinBox *m_port;
    QComboBox *m_transport;
    QComboBox *m_mic, *m_speaker, *m_ring;
    QLineEdit *m_authUsername, *m_proxy, *m_stun;
    QSpinBox *m_expiry;
    QComboBox *m_srtp, *m_dtmf;
    QCheckBox *m_autoAnswer;
    QLabel *m_error;
};
