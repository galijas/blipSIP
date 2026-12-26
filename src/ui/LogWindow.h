#pragma once
#include "SipLog.h"

#include <QDialog>

class PhoneManager;
class QComboBox;
class QPlainTextEdit;
class QTreeWidget;
class QTreeWidgetItem;

class LogWindow : public QDialog {
    Q_OBJECT
public:
    LogWindow(PhoneManager *manager, QWidget *parent = nullptr);

private:
    void fillPhones();
    void refill();
    void add(const LogEntry &entry);
    bool matches(const LogEntry &entry) const;
    QString textOf(const QList<QTreeWidgetItem *> &items) const;
    void copy();
    void save();

    PhoneManager *m_manager;
    SipLog *m_log;
    QComboBox *m_phone;
    QTreeWidget *m_list;
    QPlainTextEdit *m_text;
};
