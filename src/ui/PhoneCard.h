#pragma once
#include <QFrame>
#include <QTimer>

class Phone;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;

// The face of one phone: status light, number, dialpad, call and mute buttons.
class PhoneCard : public QFrame {
    Q_OBJECT
public:
    explicit PhoneCard(Phone *phone, QWidget *parent = nullptr);

    Phone *phone() const { return m_phone; }
    // multi: show this card's own settings/remove buttons and selection border.
    void setMode(bool multi, bool selected);

Q_SIGNALS:
    void activated(); // the user touched this card
    void settingsRequested();
    void removeRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void refresh();
    void applyTheme();
    void press(QChar digit);
    void callPressed();

    Phone *m_phone;
    bool m_multi = false;
    bool m_selected = false;
    bool m_wasInCall = false;
    QString m_lastDialed;
    QTimer m_clock;

    QLabel *m_light;
    QLabel *m_name;
    QLabel *m_account;
    QToolButton *m_settings;
    QToolButton *m_remove;
    QLabel *m_status;
    QLabel *m_peer;
    QLineEdit *m_number;
    QToolButton *m_mic;
    QToolButton *m_speaker;
    QPushButton *m_call;
    QPushButton *m_end;
};
