#ifndef WINDOWSELEVATION_H
#define WINDOWSELEVATION_H

#include <QStringList>

namespace WindowsElevation
{
bool isElevated();
bool relaunchElevated(const QStringList &arguments = QStringList());
}

#endif // WINDOWSELEVATION_H
