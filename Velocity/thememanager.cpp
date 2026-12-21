#include "thememanager.h"

#include <QApplication>
#include <QGuiApplication>
#include <QPalette>
#include <QSettings>
#include <QStyleFactory>
#include <QStyleHints>

namespace
{
QPalette lightPalette()
{
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(245, 245, 245));
    palette.setColor(QPalette::WindowText, QColor(25, 25, 25));
    palette.setColor(QPalette::Base, QColor(255, 255, 255));
    palette.setColor(QPalette::AlternateBase, QColor(247, 247, 247));
    palette.setColor(QPalette::ToolTipBase, QColor(255, 255, 235));
    palette.setColor(QPalette::ToolTipText, QColor(20, 20, 20));
    palette.setColor(QPalette::Text, QColor(25, 25, 25));
    palette.setColor(QPalette::Button, QColor(239, 239, 239));
    palette.setColor(QPalette::ButtonText, QColor(25, 25, 25));
    palette.setColor(QPalette::BrightText, Qt::red);
    palette.setColor(QPalette::Link, QColor(0, 95, 184));
    palette.setColor(QPalette::Highlight, QColor(0, 120, 215));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::PlaceholderText, QColor(115, 115, 115));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor(135, 135, 135));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(135, 135, 135));
    return palette;
}

QPalette darkPalette()
{
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(23, 32, 44));
    palette.setColor(QPalette::WindowText, QColor(232, 232, 232));
    palette.setColor(QPalette::Base, QColor(16, 24, 35));
    palette.setColor(QPalette::AlternateBase, QColor(22, 32, 45));
    palette.setColor(QPalette::ToolTipBase, QColor(54, 54, 54));
    palette.setColor(QPalette::ToolTipText, QColor(245, 245, 245));
    palette.setColor(QPalette::Text, QColor(232, 232, 232));
    palette.setColor(QPalette::Button, QColor(40, 54, 71));
    palette.setColor(QPalette::ButtonText, QColor(232, 232, 232));
    palette.setColor(QPalette::BrightText, QColor(255, 104, 104));
    palette.setColor(QPalette::Link, QColor(95, 177, 255));
    palette.setColor(QPalette::Highlight, QColor(14, 113, 112));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::PlaceholderText, QColor(155, 155, 155));
    palette.setColor(QPalette::Light, QColor(72, 72, 72));
    palette.setColor(QPalette::Midlight, QColor(62, 62, 62));
    palette.setColor(QPalette::Mid, QColor(48, 48, 48));
    palette.setColor(QPalette::Dark, QColor(25, 25, 25));
    palette.setColor(QPalette::Shadow, QColor(18, 18, 18));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor(125, 125, 125));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(125, 125, 125));
    return palette;
}

QString applicationStyleSheet(bool dark)
{
    const QString border = dark ? "#36485e" : "#b8b8b8";
    const QString activeBorder = dark ? "#35dbc1" : "#0078d7";
    const QString header = dark ? "#223348" : "#eeeeee";
    const QString hover = dark ? "#263e52" : "#e8f2fb";
    return QString(
        "QToolTip { border: 1px solid %1; padding: 3px; }"
        "QTreeView#CommanderTable, QTableView#CommanderTable {"
        "  border: 1px solid %1; outline: 0; selection-background-color: %2;"
        "}"
        "QTreeView#CommanderTable[activePane=\"true\"],"
        "QTableView#CommanderTable[activePane=\"true\"] { border: 2px solid %3; }"
        "QTreeView#CommanderTable::item:hover, QTableView#CommanderTable::item:hover {"
        "  background: %4;"
        "}"
        "QHeaderView::section { background: %5; border: 0; border-right: 1px solid %1;"
        "  border-bottom: 1px solid %1; padding: 4px 6px; }"
        "QGroupBox#CommanderPane { font-weight: 600; margin-top: 8px; }"
        "QGroupBox#CommanderPane::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
        "QLineEdit#CommanderPath { padding: 3px 5px; }"
        "QLabel#CommanderMarkStatus { padding: 2px 4px; }"
        "QTabBar::tab { padding: 5px 9px; border-bottom: 2px solid %1; }"
        "QTabBar::tab:selected { border-bottom-color: %3; background: %5; }"
        "QTreeView#CommanderTable::item { padding: 3px 0; }"
        "QProgressBar::chunk { background-color: palette(highlight); }"
        "QMdiArea { background: palette(window); }"
        "QProgressBar { text-align: center; }"
        "QMenu::separator { height: 1px; margin: 4px 8px; background: %1; }")
        .arg(border,
             dark ? "#306f9f" : "#0078d7",
             activeBorder,
             hover,
             header);
}
}

ThemeManager::Theme ThemeManager::storedTheme()
{
    QSettings settings("Exetelek", "Velocity");
    return themeFromName(settings.value("Appearance/Theme", "Dark").toString());
}

QString ThemeManager::themeName(Theme theme)
{
    switch (theme)
    {
        case Theme::Light: return "Light";
        case Theme::Dark: return "Dark";
        default: return "System";
    }
}

ThemeManager::Theme ThemeManager::themeFromName(const QString &name)
{
    if (name.compare("Light", Qt::CaseInsensitive) == 0)
        return Theme::Light;
    if (name.compare("Dark", Qt::CaseInsensitive) == 0)
        return Theme::Dark;
    return Theme::System;
}

void ThemeManager::applyStoredTheme(QApplication &application)
{
    applyTheme(application, storedTheme());
}

void ThemeManager::setTheme(QApplication &application, Theme theme)
{
    QSettings settings("Exetelek", "Velocity");
    settings.setValue("Appearance/Theme", themeName(theme));
    applyTheme(application, theme);
}

bool ThemeManager::isDarkPalette()
{
    return qApp && qApp->palette().color(QPalette::Base).lightness() < 128;
}

void ThemeManager::applyTheme(QApplication &application, Theme theme)
{
    bool dark = theme == Theme::Dark;
    if (theme == Theme::System)
        dark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;

    application.setStyle(QStyleFactory::create("Fusion"));
    application.setPalette(dark ? darkPalette() : lightPalette());
    application.setStyleSheet(applicationStyleSheet(dark));
}
