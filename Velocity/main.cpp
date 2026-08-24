#if QT_VERSION >= 0x050000
#include <QtWidgets/QApplication>
#else
#include <QApplication>
#endif

#include <QStringList>
#include <QGuiApplication>
#include <QMessageBox>
#include <QNetworkInformation>
#include <QStyleHints>
#include "mainwindow.h"
#include "thememanager.h"
#include "windowselevation.h"

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    a.addLibraryPath(":/plugins/imageformats");

#ifdef _WIN32
    // The embedded manifest should cause Windows to elevate before main() runs.
    // Keep this fallback so development builds with a stripped/missing manifest
    // can never enumerate raw FATX disks with insufficient privileges.
    if (!WindowsElevation::isElevated())
    {
        if (WindowsElevation::relaunchElevated(QCoreApplication::arguments().mid(1)))
            return 0;
        QMessageBox::critical(nullptr, "Administrator access required",
                "Total Velocity requires Administrator access to detect and safely access "
                "physical FATX drives.");
        return 1;
    }
#endif

    ThemeManager::applyStoredTheme(a);
    QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged,
            &a, [&a](Qt::ColorScheme) {
        if (ThemeManager::storedTheme() == ThemeManager::Theme::System)
            ThemeManager::applyStoredTheme(a);
    });

    QList<QUrl> args;
    for (int i = 1; i < argc; i++)
        args.append(QUrl("file:///" + QString::fromLatin1(argv[i]).replace("\\", "/")));

    QNetworkInformation::loadDefaultBackend();

    MainWindow w(args);
    w.show();

    return a.exec();
}
