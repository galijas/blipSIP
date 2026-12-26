#include "ImportDialog.h"
#include "CsvImport.h"
#include "PhoneManager.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QVBoxLayout>

ImportDialog::ImportDialog(PhoneManager *manager, QWidget *parent) : QDialog(parent), m_manager(manager)
{
    setWindowTitle("Add multiple phones");
    setFixedWidth(460);

    auto *intro = new QLabel("Add one phone for each row of a .csv file. Start from the template, which "
                             "shows every column. Only address and username are required.");
    intro->setWordWrap(true);
    auto *upload = new QPushButton("Upload .csv file…");
    upload->setDefault(true);
    auto *download = new QPushButton("Download .csv template…");
    auto *row = new QHBoxLayout;
    row->addWidget(upload);
    row->addWidget(download);
    auto *note = new QLabel("Secrets in a .csv file are plain text, so delete it when you no longer need it.");
    note->setWordWrap(true);

    m_result = new QLabel;
    m_result->setWordWrap(true);
    m_result->setTextFormat(Qt::PlainText);
    m_result->hide();
    m_details = new QPlainTextEdit;
    m_details->setReadOnly(true);
    m_details->setMaximumHeight(140);
    m_details->hide();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(download, &QPushButton::clicked, this, &ImportDialog::saveTemplate);
    connect(upload, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, "Upload .csv file", QString(),
                                                          "CSV files (*.csv);;All files (*)");
        if (!path.isEmpty())
            importFile(path);
    });

    auto *box = new QVBoxLayout(this);
    box->setSpacing(10);
    box->addWidget(intro);
    box->addLayout(row);
    box->addWidget(note);
    box->addWidget(m_result);
    box->addWidget(m_details);
    box->addWidget(buttons);
}

void ImportDialog::importFile(const QString &path)
{
    QFile file(path);
    QString summary;
    QStringList details;
    if (!file.open(QIODevice::ReadOnly)) {
        summary = QString("Couldn't open the file: %1").arg(file.errorString());
    } else if (file.size() > 5 * 1024 * 1024) {
        summary = "That file is too large to be a phone list.";
    } else {
        const CsvResult csv = parsePhonesCsv(QString::fromUtf8(file.readAll()));
        const PhoneManager::AddResult r = m_manager->addPhones(csv.phones);
        details = csv.errors;
        summary = r.added == 1 ? QString("1 phone added.") : QString("%1 phones added.").arg(r.added);
        if (r.duplicates)
            summary += QString(" %1 already in the list, skipped.").arg(r.duplicates);
        if (r.overLimit)
            summary += QString(" %1 not added: the limit is %2 phones.").arg(r.overLimit).arg(BLIPSIP_MAX_PHONES);
    }
    m_result->setText(summary);
    m_result->show();
    m_details->setPlainText(details.join('\n'));
    m_details->setVisible(!details.isEmpty());
    layout()->activate();
    resize(width(), layout()->totalHeightForWidth(width()));
}

void ImportDialog::saveTemplate()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    const QString path = QFileDialog::getSaveFileName(this, "Save .csv template",
        QDir(dir).filePath("blipsip-template.csv"), "CSV files (*.csv)");
    if (path.isEmpty())
        return;
    QSaveFile file(path);
    const bool ok = file.open(QIODevice::WriteOnly) && file.write(csvTemplate().toUtf8()) >= 0 && file.commit();
    m_details->hide();
    m_result->setText(ok ? QString("Template saved to %1").arg(path)
                         : QString("Couldn't save the template: %1").arg(file.errorString()));
    m_result->show();
}
