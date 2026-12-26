#include "LogWindow.h"
#include "Phone.h"
#include "PhoneManager.h"
#include "SipEngine.h"

#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollBar>
#include <QSplitter>
#include <QStandardPaths>
#include <QTreeWidget>

namespace {
constexpr int kText = Qt::UserRole;
}

LogWindow::LogWindow(PhoneManager *manager, QWidget *parent)
    : QDialog(parent), m_manager(manager), m_log(manager->engine()->log())
{
    setWindowTitle("SIP log");
    resize(760, 560);

    m_phone = new QComboBox;
    m_phone->setMinimumContentsLength(22);
    m_phone->setAccessibleName("Phone");
    auto *copyButton = new QPushButton("Copy");
    copyButton->setToolTip("Copy the selected messages, or all of them if none are selected");
    auto *saveButton = new QPushButton("Save…");
    saveButton->setToolTip("Save every message shown");
    auto *clearButton = new QPushButton("Clear");
    for (QPushButton *b : {copyButton, saveButton, clearButton})
        b->setAutoDefault(false);

    m_list = new QTreeWidget;
    m_list->setHeaderLabels({"Time", "Phone", "", "Message"});
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->header()->resizeSection(0, 110);
    m_list->header()->resizeSection(1, 170);
    m_list->header()->resizeSection(2, 80);
    m_text = new QPlainTextEdit;
    m_text->setReadOnly(true);
    m_text->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_text->setPlaceholderText("Select a message to read it.");

    auto *split = new QSplitter(Qt::Vertical);
    split->addWidget(m_list);
    split->addWidget(m_text);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 1);

    auto *bar = new QHBoxLayout;
    bar->addWidget(m_phone);
    bar->addStretch();
    bar->addWidget(copyButton);
    bar->addWidget(saveButton);
    bar->addWidget(clearButton);
    auto *hint = new QLabel("Password hashes and encryption keys are hidden. Phone numbers and addresses are not.");
    hint->setWordWrap(true);
    auto *box = new QVBoxLayout(this);
    box->addLayout(bar);
    box->addWidget(split, 1);
    box->addWidget(hint);

    connect(m_phone, &QComboBox::currentIndexChanged, this, &LogWindow::refill);
    connect(copyButton, &QPushButton::clicked, this, &LogWindow::copy);
    connect(saveButton, &QPushButton::clicked, this, &LogWindow::save);
    connect(clearButton, &QPushButton::clicked, m_log, &SipLog::clear);
    connect(m_list, &QTreeWidget::itemSelectionChanged, this,
            [this] { m_text->setPlainText(textOf(m_list->selectedItems())); });
    connect(m_log, &SipLog::added, this, &LogWindow::add);
    connect(m_log, &SipLog::cleared, this, &LogWindow::refill);
    connect(manager, &PhoneManager::phonesChanged, this, &LogWindow::fillPhones);
    fillPhones();
    refill();
}

void LogWindow::fillPhones()
{
    const QString current = m_phone->currentData().toString();
    {
        const QSignalBlocker block(m_phone);
        m_phone->clear();
        m_phone->addItem("All phones", QString());
        for (Phone *p : m_manager->visiblePhones())
            m_phone->addItem(p->config().title(), p->config().id);
        m_phone->setCurrentIndex(qMax(0, m_phone->findData(current)));
    }
    if (m_phone->currentData().toString() != current)
        refill();
}

bool LogWindow::matches(const LogEntry &e) const
{
    const QString id = m_phone->currentData().toString();
    return id.isEmpty() || e.phoneId == id;
}

void LogWindow::refill()
{
    m_list->clear();
    m_text->clear();
    m_list->setUpdatesEnabled(false);
    for (const LogEntry &e : m_log->entries())
        add(e);
    m_list->setUpdatesEnabled(true);
    m_list->scrollToBottom();
}

void LogWindow::add(const LogEntry &e)
{
    if (!matches(e))
        return;
    const QScrollBar *bar = m_list->verticalScrollBar();
    const bool follow = bar->value() == bar->maximum();
    if (m_list->topLevelItemCount() >= SipLog::kMaxEntries)
        delete m_list->takeTopLevelItem(0);
    auto *item = new QTreeWidgetItem(m_list, {e.time.toString("hh:mm:ss.zzz"), e.phoneName,
        e.kind == LogEntry::Sent ? "Sent" : e.kind == LogEntry::Received ? "Received" : "Note", e.summary});
    item->setData(0, kText, SipLog::format(e));
    if (follow)
        m_list->scrollToBottom();
}

QString LogWindow::textOf(const QList<QTreeWidgetItem *> &items) const
{
    QStringList parts;
    for (const QTreeWidgetItem *i : items)
        parts << i->data(0, kText).toString();
    return parts.join('\n');
}

void LogWindow::copy()
{
    const auto selected = m_list->selectedItems();
    QGuiApplication::clipboard()->setText(
        textOf(selected.isEmpty() ? m_list->findItems("*", Qt::MatchWildcard) : selected));
}

void LogWindow::save()
{
    const QString name = QString("blipsip-log-%1.txt").arg(QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss"));
    const QString path = QFileDialog::getSaveFileName(this, "Save SIP log",
        QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(name), "Text files (*.txt)");
    if (path.isEmpty())
        return;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(textOf(m_list->findItems("*", Qt::MatchWildcard)).toUtf8()) < 0 || !file.commit())
        QMessageBox::warning(this, "SIP log", QString("Couldn't save the log: %1").arg(file.errorString()));
}
