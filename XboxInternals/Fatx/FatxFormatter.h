#ifndef FATXFORMATTER_H
#define FATXFORMATTER_H

#include <cstdint>
#include <string>
#include <vector>

#include "XboxInternals_global.h"

struct FatxFormatCandidate
{
    std::uint32_t diskNumber = 0;
    std::wstring devicePath;
    std::string model;
    std::string serialNumber;
    std::string busType;
    std::uint64_t size = 0;
    std::uint32_t logicalSectorSize = 0;
    std::uint32_t physicalSectorSize = 0;
    std::uint32_t partitionCount = 0;
    std::uint32_t existingXtafVolumeCount = 0;
    bool rawPartitionStyle = false;
    bool readOnly = false;
    bool systemDiskCheckAvailable = false;
    bool containsWindowsSystemVolume = false;
    bool containsBootPartition = false;
    bool eligible = false;
    std::string eligibilityMessage;
};

struct FatxFormatVolume
{
    std::string name;
    std::uint64_t offset = 0;
    std::uint64_t size = 0;
    std::uint32_t sectorsPerCluster = 0;
    std::uint32_t fatEntrySize = 0;
    std::uint64_t fatSize = 0;
};

typedef void (*FatxFormatProgressCallback)(void *context, const char *stage,
        std::uint64_t completedBytes, std::uint64_t totalBytes);

class XBOXINTERNALSSHARED_EXPORT FatxFormatter
{
public:
    static const std::uint64_t MinimumDriveSize;
    static const std::uint64_t MaximumDriveSize;

    // Finds physical disks on Windows and evaluates them without modifying them.
    static std::vector<FatxFormatCandidate> ScanCandidates();

    // Returns the standard Content and System Partition XTAF volumes. The
    // optional System Auxiliary/Extended regions are left unformatted.
    static std::vector<FatxFormatVolume> StandardXbox360Layout(std::uint64_t diskSize);

    // Destructively creates the standard Xbox 360 XTAF layout. The candidate is
    // re-queried and compared immediately before the first write.
    static void FormatXbox360Drive(const FatxFormatCandidate &candidate,
            FatxFormatProgressCallback progress = nullptr, void *context = nullptr);
};

#endif // FATXFORMATTER_H
