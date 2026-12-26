#include "CallAllDialog.h"
#include "PhoneManager.h"

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>

CallAllDialog::CallAllDialog(PhoneManager *manager, const QString &number, QWidget *parent)
    : QDialog(parent), m_manager(manager)
{
    setWindowTitle("Call from all phones");
    m_number = new QLineEdit(number);
    m_number->selectAll();
    m_delay = new QDoubleSpinBox;
    m_delay->setRange(0, 60);
    m_delay->setSingleStep(0.1);
    m_delay->setDecimals(1);
    m_delay->setValue(0.2);
    m_delay->setSuffix(" s");
    m_info = new QLabel;
    m_info->setWordWrap(true);
    m_info->setFixedWidth(340);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    m_call = buttons->addButton(QString(), QDialogButtonBox::AcceptRole);
    m_call->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &CallAllDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &CallAllDialog::reject);

    auto *form = new QFormLayout(this);
    form->setSizeConstraint(QLayout::SetFixedSize);
    form->addRow("Number", m_number);
    form->addRow("Delay between calls", m_delay);
    form->addRow(m_info);
    form->addRow(buttons);

    connect(m_number, &QLineEdit::textChanged, this, &CallAllDialog::refresh);
    auto *timer = new QTimer(this); // phones come and go while this is open
    connect(timer, &QTimer::timeout, this, &CallAllDialog::refresh);
    timer->start(500);
    refresh();
}

QString CallAllDialog::number() const { return m_number->text().trimmed(); }

void CallAllDialog::refresh()
{
    const auto ready = m_manager->readyToCall(number()).size();
    const auto skipped = m_manager->phones().size() - ready;
    const QString phones = ready == 1 ? QString("1 phone") : QString("%1 phones").arg(ready);
    m_call->setText(number().isEmpty() ? QString("Call from %1").arg(phones)
                                       : QString("Call %1 from %2").arg(number().left(30).replace('&', "&&"), phones));
    m_call->setEnabled(ready > 0 && !number().isEmpty());
    QString info = "Each phone places a real call, which may cost money for outside numbers.";
    if (skipped)
        info += QString(" %1 skipped: offline, busy, or the number being called.")
                    .arg(skipped == 1 ? QString("1 phone is") : QString("%1 phones are").arg(skipped));
    m_info->setText(info);
}

void CallAllDialog::accept()
{
    m_manager->callFromAll(number(), qRound(m_delay->value() * 1000));
    QDialog::accept();
}
