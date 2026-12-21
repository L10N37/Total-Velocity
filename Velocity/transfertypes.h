#ifndef TRANSFERTYPES_H
#define TRANSFERTYPES_H

#include <QString>

#include "Fatx/FatxConstants.h"

enum class VelocityTransferDirection
{
    LocalToFatx,
    FatxToLocal
};

struct VelocityTransferItem
{
    bool directory = false;
    QString localPath;
    QString relativePath;
    FatxFileEntry *fatxEntry = nullptr;
    quint64 size = 0;
    QByteArray rewritten;
    bool verify = false;
    bool resume = false;
};

enum class VelocityOverwriteDecision
{
    Replace,
    ReplaceAll,
    Skip,
    SkipAll,
    Cancel
};

#endif // TRANSFERTYPES_H
