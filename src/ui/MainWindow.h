#pragma once
#include <QHash>
#include <QWidget>

class FlowLayout;
class Phone;
class PhoneCard;
class PhoneManager;
class QLabel;
class QScrollArea;
class QToolButton;

class MainWindow : public QWidget {
    Q_OBJECT
public:
    explicit MainWindow(PhoneManager *manager);

private:
    void rebuild();
    void updateCards();
    void updateIcons();
    void updateFull();
    void toggleMode();
    void openSettings(Phone *phone);
    void removePhone(Phone *phone);
    void removeAll();
    void showNotice(const QString &text);
    void askPlainText(const QString &reason);
    void changeEvent(QEvent *event) override;

    PhoneManager *m_manager;
    QHash<Phone *, PhoneCard *> m_cards;
    QSize m_multiSize;
    bool m_shownMulti = false;

    QToolButton *m_mode, *m_add, *m_addMany, *m_removeAll, *m_settings;
    QLabel *m_count;
    QLabel *m_notice;
    QScrollArea *m_scroll;
    FlowLayout *m_flow;
};
