#pragma once
#include <QDialog>

class PhoneManager;
class QLabel;
class QPlainTextEdit;

class ImportDialog : public QDialog {
    Q_OBJECT
public:
    explicit ImportDialog(PhoneManager *manager, QWidget *parent = nullptr);
    void importFile(const QString &path);

private:
    void saveTemplate();

    PhoneManager *m_manager;
    QLabel *m_result;
    QPlainTextEdit *m_details;
};
