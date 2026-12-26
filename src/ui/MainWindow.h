#pragma once
#include <QHash>
#include <QWidget>

class FlowLayout;
class LogWindow;
class Phone;
class PhoneCard;
class PhoneManager;
class QAction;
class QLabel;
class QScrollArea;
class QToolButton;

class MainWindow : public QWidget {
    Q_OBJECT
public:
    explicit MainWindow(PhoneManager *manager);
    void comeForward();

private:
    void rebuild();
    void updateCards();
    void updateIcons();
    void updateFull();
    void toggleMode();
    void openSettings(Phone *phone);
    void removePhone(Phone *phone);
    void removeAll();
    void buildMenu();
    void showLog();
    void showAbout();
    void showNotice(const QString &text);
    void askPlainText(const QString &reason);
    void changeEvent(QEvent *event) override;

    PhoneManager *m_manager;
    QHash<Phone *, PhoneCard *> m_cards;
    QSize m_multiSize;
    bool m_shownMulti = false;

    QToolButton *m_mode, *m_add, *m_addMany, *m_settings, *m_more;
    QAction *m_callAll, *m_hangUpAll, *m_removeAll;
    LogWindow *m_log = nullptr;
    QString m_callAllNumber;
    QLabel *m_count;
    QLabel *m_notice;
    QScrollArea *m_scroll;
    FlowLayout *m_flow;
};
