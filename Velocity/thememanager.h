#ifndef THEMEMANAGER_H
#define THEMEMANAGER_H

#include <QString>

class QApplication;

class ThemeManager
{
public:
    enum class Theme
    {
        System,
        Light,
        Dark
    };

    static Theme storedTheme();
    static QString themeName(Theme theme);
    static Theme themeFromName(const QString &name);
    static void applyStoredTheme(QApplication &application);
    static void setTheme(QApplication &application, Theme theme);
    static bool isDarkPalette();

private:
    static void applyTheme(QApplication &application, Theme theme);
};

#endif // THEMEMANAGER_H
