#include "ImportDialog.h"
#include "CsvImport.h"
#include "Phone.h"
#include "PhoneManager.h"

#include <algorithm>
#include <QCheckBox>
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
    setWindowTitle("Add or export multiple phones");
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

    auto *line = new QFrame;
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    auto *exportButton = new QPushButton("Export phones to .csv…");
    exportButton->setAutoDefault(false);
    m_secrets = new QCheckBox("Include secrets (plain text)");
    auto *exportRow = new QHBoxLayout;
    exportRow->addWidget(exportButton);
    exportRow->addWidget(m_secrets);
    exportRow->addStretch();
    connect(exportButton, &QPushButton::clicked, this, &ImportDialog::exportPhones);
    const auto phones = m_manager->phones();
    exportButton->setEnabled(std::any_of(phones.begin(), phones.end(), [](Phone *p) { return p->config().isConfigured(); }));
    connect(manager, &PhoneManager::phonesChanged, exportButton, [exportButton] { exportButton->setEnabled(true); });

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
    box->addWidget(line);
    box->addLayout(exportRow);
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
        const auto noSecret = std::count_if(csv.phones.begin(), csv.phones.end(),
                                            [](const PhoneConfig &c) { return c.secret.isEmpty(); });
        if (noSecret)
            details << QString("Rows without a secret: %1. Most servers won't accept those phones.").arg(noSecret);
        summary = r.added == 1 ? QString("1 phone added.") : QString("%1 phones added.").arg(r.added);
        if (r.duplicates)
            summary += QString(" %1 already in the list, skipped.").arg(r.duplicates);
        if (r.overLimit)
            summary += QString(" %1 not added: the limit is %2 phones.").arg(r.overLimit).arg(BLIPSIP_MAX_PHONES);
    }
    report(summary, details);
}

void ImportDialog::report(const QString &summary, const QStringList &details)
{
    m_result->setText(summary);
    m_result->show();
    m_details->setPlainText(details.join('\n'));
    m_details->setVisible(!details.isEmpty());
    layout()->activate();
    resize(width(), layout()->totalHeightForWidth(width()));
}

void ImportDialog::exportPhones()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString path = QFileDialog::getSaveFileName(this, "Export phones",
        QDir(dir).filePath("blipsip-phones.csv"), "CSV files (*.csv)");
    if (!path.isEmpty())
        exportFile(path, m_secrets->isChecked());
}

bool ImportDialog::exportFile(const QString &path, bool includeSecrets)
{
    QList<PhoneConfig> phones;
    int noSecret = 0;
    for (Phone *p : m_manager->phones()) {
        if (!p->config().isConfigured())
            continue;
        phones << p->config();
        noSecret += p->config().secret.isEmpty();
    }
    QSaveFile file(path);
    bool ok = file.open(QIODevice::WriteOnly);
    if (ok && includeSecrets)
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    ok = ok && file.write(phonesToCsv(phones, includeSecrets).toUtf8()) >= 0 && file.commit();
    if (!ok) {
        report(QString("Couldn't export the phones: %1").arg(file.errorString()));
        return false;
    }
    QString summary = phones.size() == 1 ? QString("1 phone exported to %1.").arg(path)
                                         : QString("%1 phones exported to %2.").arg(phones.size()).arg(path);
    if (!includeSecrets)
        summary += " Secrets were left out: fill them in before importing the file.";
    else if (noSecret)
        summary += QString(" %1 of them had no secret to export.").arg(noSecret);
    report(summary);
    return true;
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
    report(ok ? QString("Template saved to %1").arg(path)
            : QString("Couldn't save the template: %1").arg(file.errorString()));
}
