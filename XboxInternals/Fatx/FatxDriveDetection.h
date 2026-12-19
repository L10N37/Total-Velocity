#ifndef FATXDRIVEDETECTION_H
#define FATXDRIVEDETECTION_H

#include <iostream>
#include <vector>
#include <sstream>
#include "FatxDrive.h"

#include "XboxInternals_global.h"

class XBOXINTERNALSSHARED_EXPORT FatxDriveDetection
{
public:
    static std::vector<FatxDrive*> GetAllFatxDrives(std::vector<std::string> *warnings = nullptr);

private:
#ifndef _WIN32
    static std::vector<DeviceIO*> getPhysicalDisks();
#endif
    static std::vector<std::wstring> getLogicalDrives();
};

#endif // FATXDRIVEDETECTION_H
