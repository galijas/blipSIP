#include "Theme.h"

#include <QApplication>
#include <QPalette>
#include <QStyleHints>

static QPalette makePalette(bool dark)
{
    const auto pick = [dark](const char *d, const char *l) { return QColor(dark ? d : l); };
    const QColor window = pick("#1e2024", "#f0f0f0"), text = pick("#f3f4f6", "#111111");
    QPalette p(pick("#33363d", "#f0f0f0"), window); // also derives the shades for borders
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText})
        p.setColor(role, text);
    p.setColor(QPalette::Base, pick("#17181b", "#ffffff"));
    p.setColor(QPalette::AlternateBase, pick("#25282d", "#f5f5f5"));
    p.setColor(QPalette::ToolTipBase, pick("#33363d", "#ffffff"));
    p.setColor(QPalette::PlaceholderText, pick("#8a8f99", "#7a7f88"));
    p.setColor(QPalette::Highlight, pick("#2563eb", "#2563eb"));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, pick("#7ab0ff", "#1d4ed8"));
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, pick("#7b808a", "#9a9a9a"));
    return p;
}

void applyTheme(const QString &theme)
{
    if (theme.isEmpty())
        return;
    const bool dark = theme == "dark";
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // Title bars too, where the system allows it.
    QGuiApplication::styleHints()->setColorScheme(dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
#endif
    QApplication::setPalette(makePalette(dark));
}

bool looksDark() { return QApplication::palette().color(QPalette::WindowText).lightness() > 128; }
