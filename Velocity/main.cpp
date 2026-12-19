#if QT_VERSION >= 0x050000
#include <QtWidgets/QApplication>
#else
#include <QApplication>
#endif

#include <QStringList>
#include <QGuiApplication>
#include <QMessageBox>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QStyleHints>
#include "mainwindow.h"
#include "thememanager.h"
#include "windowselevation.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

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

    // Preserve separate file launches. Keep the workspace handle alive through
    // Qt shutdown. Windows closes it on process exit, including a forced exit.
    if (argc == 1)
    {
        HANDLE instance = CreateMutexW(nullptr, FALSE, L"Local\\TotalVelocity.StorageManager");
        if (instance && GetLastError() == ERROR_ALREADY_EXISTS)
        {
            CloseHandle(instance);
            HWND window = FindWindowW(nullptr, L"Total Velocity Storage Manager");
            if (window && IsWindowVisible(window))
            {
                if (IsIconic(window))
                    ShowWindowAsync(window, SW_RESTORE);
                SetForegroundWindow(window);
            }
            else
                QMessageBox::information(nullptr, "Total Velocity",
                        "Another workspace is still starting or closing. "
                        "Wait for it to finish before reopening.");
            return 0;
        }
    }
#endif

    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QFile trace(folder + "/startup.log");
    if (argc == 1 && !folder.isEmpty() && QDir().mkpath(folder))
        trace.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text);
    auto stage = [&trace](const char *message) {
        if (trace.isOpen())
        {
            trace.write(QDateTime::currentDateTime().toString(Qt::ISODateWithMs).toUtf8()
                        + " " + message + "\n");
            trace.flush();
        }
    };
    stage("Applying theme");
    ThemeManager::applyStoredTheme(a);
    QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged,
            &a, [&a](Qt::ColorScheme) {
        if (ThemeManager::storedTheme() == ThemeManager::Theme::System)
            ThemeManager::applyStoredTheme(a);
    });

    QList<QUrl> args;
    for (int i = 1; i < argc; i++)
        args.append(QUrl("file:///" + QString::fromLatin1(argv[i]).replace("\\", "/")));

    int result;
    {
        stage("Creating main window");
        MainWindow w(args);
        stage("Showing main window");
        w.show();
        stage("Entering event loop");
        result = a.exec();
        stage("Destroying main window");
    }
    stage("Main window destroyed");
    return result;
}
