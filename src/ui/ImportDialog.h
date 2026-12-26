#pragma once
#include <QDialog>

class PhoneManager;
class QCheckBox;
class QLabel;
class QPlainTextEdit;

class ImportDialog : public QDialog {
    Q_OBJECT
public:
    explicit ImportDialog(PhoneManager *manager, QWidget *parent = nullptr);
    void importFile(const QString &path);
    bool exportFile(const QString &path, bool includeSecrets);

private:
    void saveTemplate();
    void exportPhones();
    void report(const QString &summary, const QStringList &details = {});

    PhoneManager *m_manager;
    QCheckBox *m_secrets;
    QLabel *m_result;
    QPlainTextEdit *m_details;
};
