#include "windowselevation.h"

#include <QCoreApplication>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#endif

namespace
{
QString quoteArgument(QString value)
{
    QString quoted = "\"";
    int backslashes = 0;
    for (const QChar character : value)
    {
        if (character == '\\')
        {
            backslashes++;
            continue;
        }
        if (character == '"')
        {
            quoted += QString(backslashes * 2 + 1, '\\');
            quoted += character;
            backslashes = 0;
            continue;
        }
        quoted += QString(backslashes, '\\');
        backslashes = 0;
        quoted += character;
    }
    quoted += QString(backslashes * 2, '\\');
    quoted += '"';
    return quoted;
}
}

bool WindowsElevation::isElevated()
{
#ifdef _WIN32
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;

    TOKEN_ELEVATION elevation = {};
    DWORD size = 0;
    const BOOL ok = GetTokenInformation(token, TokenElevation, &elevation,
            sizeof(elevation), &size);
    CloseHandle(token);
    return ok && elevation.TokenIsElevated != 0;
#else
    return true;
#endif
}

bool WindowsElevation::relaunchElevated(const QStringList &arguments)
{
#ifdef _WIN32
    return startElevated(QCoreApplication::applicationFilePath(), arguments);
#else
    Q_UNUSED(arguments)
    return false;
#endif
}

bool WindowsElevation::startElevated(const QString &program, const QStringList &arguments)
{
#ifdef _WIN32
    QStringList quoted;
    for (const QString &argument : arguments)
        quoted << quoteArgument(argument);
    const QString parameters = quoted.join(' ');

    const HINSTANCE result = ShellExecuteW(nullptr, L"runas",
            reinterpret_cast<LPCWSTR>(program.utf16()),
            reinterpret_cast<LPCWSTR>(parameters.utf16()), nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(result) > 32;
#else
    Q_UNUSED(program)
    Q_UNUSED(arguments)
    return false;
#endif
}
