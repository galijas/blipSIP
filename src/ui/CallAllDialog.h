#pragma once
#include <QDialog>

class PhoneManager;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;

// Asks for a number and dials it from every phone that is free.
class CallAllDialog : public QDialog {
    Q_OBJECT
public:
    CallAllDialog(PhoneManager *manager, const QString &number, QWidget *parent = nullptr);
    QString number() const;

private:
    void accept() override;
    void refresh();

    PhoneManager *m_manager;
    QLineEdit *m_number;
    QDoubleSpinBox *m_delay;
    QLabel *m_info;
    QPushButton *m_call;
};
