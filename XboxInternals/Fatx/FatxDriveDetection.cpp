#include "FatxDriveDetection.h"
#include <memory>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

#ifdef __APPLE__
#include <sys/disk.h>
#include <sys/ioctl.h>
#endif

#ifdef __linux
#include <mntent.h>
#endif
#endif

std::vector<FatxDrive*> FatxDriveDetection::GetAllFatxDrives(std::vector<std::string> *warnings)
{
    std::vector<std::wstring> logicalDrivePaths = getLogicalDrives();
    std::vector<FatxDrive*> drives;

#ifdef _WIN32
    // Probe one disk at a time. DeviceIO's destructor does not close its handle.
    for (int index = 0; index < 64; ++index)
    {
        const std::wstring path = L"\\\\.\\PHYSICALDRIVE" + std::to_wstring(index);
        const std::string label = "PhysicalDrive" + std::to_string(index);
        HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                FILE_FLAG_NO_BUFFERING | FILE_FLAG_WRITE_THROUGH | FILE_ATTRIBUTE_DEVICE, nullptr);
        if (handle == INVALID_HANDLE_VALUE)
        {
            const DWORD error = GetLastError();
            if (warnings && error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
                warnings->push_back(label + ": open failed (Windows error " + std::to_string(error) + ")");
            continue;
        }

        std::unique_ptr<void, decltype(&CloseHandle)> guard(handle, &CloseHandle);
        try
        {
            auto io = std::make_unique<DeviceIO>(handle);
            if (io->LengthForDetection() < HddOffsets::Data + FAT_SECTOR_SIZE)
                continue;
            io->SetPosition(HddOffsets::Data);
            if (io->ReadDword() != FATX_MAGIC)
                continue;

            auto drive = std::make_unique<FatxDrive>(io.get(), FatxHarddrive);
            // FatxDrive now owns the DeviceIO and closes its handle on destruction.
            io.release();
            guard.release();
            drives.push_back(drive.get());
            drive.release();
        }
        catch (const std::string &error)
        {
            if (warnings)
                warnings->push_back(label + ": " + error);
        }
    }
#else
    (void)warnings;
    std::vector<DeviceIO*> devices = getPhysicalDisks();

    for (size_t i = 0; i < devices.size(); i++)
    {
        if (devices.at(i)->Length() > HddOffsets::Data)
        {
            devices.at(i)->SetPosition(HddOffsets::Data);
            if (devices.at(i)->ReadDword() == FATX_MAGIC)
            {
                FatxDrive *drive = new FatxDrive(static_cast<BaseIO*>(devices.at(i)), FatxHarddrive);
                drives.push_back(drive);
            }
            else
                devices.at(i)->Close();
        }
    }

#endif

    std::vector<std::string> dataFiles;
    for (size_t i = 0; i < logicalDrivePaths.size(); i++)
    {
        // clear data files from the previous drive
        dataFiles.clear();

        std::string directory;
        directory.assign(logicalDrivePaths.at(i).begin(), logicalDrivePaths.at(i).end());


#ifdef _WIN32
        WIN32_FIND_DATA fi;

        HANDLE h = FindFirstFile((logicalDrivePaths.at(i) + L"\\Data*").c_str(), &fi);
        if (h != INVALID_HANDLE_VALUE)
        {
            do
            {
                char path[9];
                wcstombs(path, fi.cFileName, wcslen(fi.cFileName) + 1);
                dataFiles.push_back(directory + "\\" + std::string(path));
            }
            while (FindNextFile(h, &fi));

            FindClose(h);

            if (dataFiles.size() >= 3)
            {
                // make sure the data files are loaded in the right order
                std::sort(dataFiles.begin(), dataFiles.end());
                MultiFileIO *io = new MultiFileIO(dataFiles);
                FatxDrive *usbDrive = new FatxDrive(io, FatxFlashDrive);
                drives.push_back(usbDrive);
            }
        }
#else
        DIR *dir = NULL;
        dirent *ent = NULL;
        dir = opendir(directory.c_str());
        if (dir != NULL)
        {
            // search for valid data files
            while ((ent = readdir(dir)) != NULL)
            {
                // the disks start with 'data'
                if (std::string(ent->d_name).substr(0, 4) == "Data")
                    dataFiles.push_back(directory + std::string(ent->d_name));
            }

            if (dataFiles.size() >= 3)
            {
                // make sure the data files are loaded in the right order
                std::sort(dataFiles.begin(), dataFiles.end());
                MultiFileIO *io = new MultiFileIO(dataFiles);
                FatxDrive *usbDrive = new FatxDrive(io, FatxFlashDrive);
                drives.push_back(usbDrive);
            }
        }
#endif
    }

    return drives;
}

#ifndef _WIN32
std::vector<DeviceIO*> FatxDriveDetection::getPhysicalDisks()
{
    std::vector<DeviceIO*> physicalDiskPaths;
    std::wstringstream ss;

    DIR *dir = NULL;
    dirent *ent = NULL;
    dir = opendir("/dev/");
    if (dir != NULL)
    {
        // search for valid drives
        while ((ent = readdir(dir)) != NULL)
        {
#ifdef __APPLE__
            // the disks start with 'disk'
            if (std::string(ent->d_name).substr(0, 4) == "disk")
#elif __linux
            // the disks start with 'sd'
            if (std::string(ent->d_name).substr(0, 2) == "sd")
#endif
            {
                std::ostringstream ss;
#ifdef __APPLE__
                ss << "/dev/r";
#elif __linux
                ss << "/dev/";
#endif
                ss << ent->d_name;
                std::string diskPath = ss.str();

                int device;
                if ((device = open(diskPath.c_str(), O_RDWR)) > 0)
                {
                    close(device);

                    DeviceIO *io = new DeviceIO(diskPath);
                    physicalDiskPaths.push_back(io);
                }
            }
        }
    }
    if (dir)
        closedir(dir);
    if (ent)
        delete ent;
    return physicalDiskPaths;
}
#endif

std::vector<std::wstring> FatxDriveDetection::getLogicalDrives()
{
    std::vector<std::wstring> driveStrings;

#ifdef _WIN32
    DWORD drives = GetLogicalDrives();
    std::wstringstream ss;
    char currentChar = 'A';

    for (int i = 0; i < 32; i++)
    {
        if (drives & 1)
        {
            ss << currentChar << ":\\Xbox360";
            driveStrings.push_back(ss.str());
            ss.str(std::wstring());
        }

        drives >>= 1;
        currentChar++;
    }
#elif __APPLE__
    DIR *dir = NULL;
    dirent *ent = NULL;
    dir = opendir("/Volumes/");
    if (dir != NULL)
    {
        std::stringstream path;

        // search for valid flash drives
        while ((ent = readdir(dir)) != NULL)
        {
            try
            {
                // initialize the path
                path << "/Volumes/";
                path << ent->d_name;
                path << "/Xbox360/";

                // get the xbox360 folder path
                std::string xboxDirPath = path.str();

                // add it to our list of drives
                std::wstring widePathStr;
                widePathStr.assign(xboxDirPath.begin(), xboxDirPath.end());
                driveStrings.push_back(widePathStr);
            }
            catch(...)
            {
                // something bad happened
                // skip this device, and try the next one
            }

            // clear the stringstream
            path.str(std::string());
        }
        if (dir)
            closedir(dir);
        if (ent)
            delete ent;
    }
#elif __linux
    DIR *dir;
    struct mntent *ent;
    std::stringstream path;

    FILE *mounts = setmntent("/proc/mounts", "r");

    if (mounts != NULL)
    {
        while ((ent = getmntent(mounts)) != NULL)
        {
            path.str(std::string());
            path << ent->mnt_dir << "/Xbox360/";

            try
            {
                std::string xboxDirPath = path.str();

                if((dir = opendir(xboxDirPath.c_str())) != NULL)
                {
                    std::wstring widePathStr;
                    widePathStr.assign(xboxDirPath.begin(), xboxDirPath.end());
                    driveStrings.push_back(widePathStr);

                    closedir(dir);
                }
            }
            catch(...)
            {
            }
        }

        endmntent(mounts);

        if(ent)
            delete ent;
    }
#endif
    return driveStrings;
}
