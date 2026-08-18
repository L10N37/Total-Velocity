#include "FatxFormatter.h"

#include "FatxConstants.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <random>
#include <sstream>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winioctl.h>
#endif

const std::uint64_t FatxFormatter::MinimumDriveSize = 8ULL * 1024ULL * 1024ULL * 1024ULL;
const std::uint64_t FatxFormatter::MaximumDriveSize = 0xFFFFFFFFULL * 0x200ULL;

namespace
{
const std::uint32_t StandardSectorsPerCluster = 0x20;
const std::uint64_t SuperblockSize = 0x1000;
const std::uint64_t ClearRegionSize = 0x100000;
const std::size_t RawSectorSize = 0x200;
const std::size_t RawIoChunkSize = 0x10000;
const std::uint32_t Fat16Threshold = 0xFFF0;
const std::uint32_t Fat16Reserved = 0xFFF8;
const std::uint32_t Fat16Last = 0xFFFF;
const std::uint32_t Fat32Reserved = 0xFFFFFFF8;
const std::uint32_t Fat32Last = 0xFFFFFFFF;

std::uint64_t alignUp(std::uint64_t value, std::uint64_t alignment)
{
    return (value + alignment - 1) & ~(alignment - 1);
}

#ifdef _WIN32

std::string trimAscii(std::string value)
{
    const auto notSpace = [](unsigned char character) { return character > 0x20; };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), notSpace));
    value.erase(std::find_if(value.rbegin(), value.rend(), notSpace).base(), value.end());
    return value;
}

void putBigEndian32(unsigned char *destination, std::uint32_t value)
{
    destination[0] = static_cast<unsigned char>(value >> 24);
    destination[1] = static_cast<unsigned char>(value >> 16);
    destination[2] = static_cast<unsigned char>(value >> 8);
    destination[3] = static_cast<unsigned char>(value);
}

std::uint32_t getBigEndian32(const unsigned char *source)
{
    return (static_cast<std::uint32_t>(source[0]) << 24) |
            (static_cast<std::uint32_t>(source[1]) << 16) |
            (static_cast<std::uint32_t>(source[2]) << 8) |
            static_cast<std::uint32_t>(source[3]);
}

std::uint32_t randomVolumeId()
{
    std::random_device device;
    std::mt19937 generator(device());
    std::uniform_int_distribution<std::uint32_t> distribution(1, 0xFFFFFFFFU);
    return distribution(generator);
}

class HandleGuard
{
public:
    explicit HandleGuard(HANDLE handle = INVALID_HANDLE_VALUE) : handle(handle) {}
    ~HandleGuard()
    {
        if (handle != INVALID_HANDLE_VALUE)
            CloseHandle(handle);
    }

    HandleGuard(const HandleGuard&) = delete;
    HandleGuard &operator=(const HandleGuard&) = delete;

    HandleGuard(HandleGuard &&other) noexcept : handle(other.handle)
    {
        other.handle = INVALID_HANDLE_VALUE;
    }

    HandleGuard &operator=(HandleGuard &&other) noexcept
    {
        if (this != &other)
        {
            if (handle != INVALID_HANDLE_VALUE)
                CloseHandle(handle);
            handle = other.handle;
            other.handle = INVALID_HANDLE_VALUE;
        }
        return *this;
    }

    HANDLE get() const { return handle; }

private:
    HANDLE handle;
};

std::string windowsError(const std::string &operation, DWORD code = GetLastError())
{
    LPSTR message = nullptr;
    const DWORD length = FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER |
            FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code,
            MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), reinterpret_cast<LPSTR>(&message), 0,
            nullptr);
    std::string result = operation + " failed (Windows error " + std::to_string(code) + ")";
    if (length && message)
        result += ": " + trimAscii(std::string(message, length));
    if (message)
        LocalFree(message);
    return result;
}

class AlignedBuffer
{
public:
    explicit AlignedBuffer(std::size_t size) : buffer(static_cast<unsigned char*>(
            VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)))
    {
        if (!buffer)
            throw windowsError("Allocating an aligned raw-disk buffer");
    }

    ~AlignedBuffer()
    {
        if (buffer)
            VirtualFree(buffer, 0, MEM_RELEASE);
    }

    AlignedBuffer(const AlignedBuffer&) = delete;
    AlignedBuffer &operator=(const AlignedBuffer&) = delete;

    unsigned char *get() { return buffer; }

private:
    unsigned char *buffer;
};

struct WindowsSystemDisks
{
    bool available = false;
    std::vector<std::uint32_t> numbers;
};

bool queryVolumeExtents(HANDLE volume, std::vector<DISK_EXTENT> &extents)
{
    std::vector<unsigned char> buffer(64 * 1024, 0);
    DWORD returned = 0;
    if (!DeviceIoControl(volume, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, nullptr, 0,
            buffer.data(), static_cast<DWORD>(buffer.size()), &returned, nullptr))
        return false;

    const auto *volumeExtents = reinterpret_cast<const VOLUME_DISK_EXTENTS*>(buffer.data());
    const std::size_t headerSize = offsetof(VOLUME_DISK_EXTENTS, Extents);
    if (returned < headerSize + sizeof(DISK_EXTENT))
        return false;
    const std::size_t maximumExtents = (returned - headerSize) / sizeof(DISK_EXTENT);
    if (volumeExtents->NumberOfDiskExtents == 0 ||
            volumeExtents->NumberOfDiskExtents > maximumExtents)
        return false;

    extents.assign(volumeExtents->Extents,
            volumeExtents->Extents + volumeExtents->NumberOfDiskExtents);
    return true;
}

WindowsSystemDisks queryWindowsSystemDisks()
{
    WindowsSystemDisks result;
    std::vector<wchar_t> windowsDirectory(32768, L'\0');
    if (GetSystemWindowsDirectoryW(windowsDirectory.data(),
            static_cast<UINT>(windowsDirectory.size())) == 0)
        return result;

    std::vector<wchar_t> mountPath(32768, L'\0');
    if (!GetVolumePathNameW(windowsDirectory.data(), mountPath.data(),
            static_cast<DWORD>(mountPath.size())))
        return result;

    std::vector<wchar_t> volumeName(32768, L'\0');
    if (!GetVolumeNameForVolumeMountPointW(mountPath.data(), volumeName.data(),
            static_cast<DWORD>(volumeName.size())))
        return result;

    std::wstring path(volumeName.data());
    if (!path.empty() && path.back() == L'\\')
        path.pop_back();
    HandleGuard volume(CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (volume.get() == INVALID_HANDLE_VALUE)
        return result;

    std::vector<DISK_EXTENT> extents;
    if (!queryVolumeExtents(volume.get(), extents))
        return result;

    for (const DISK_EXTENT &extent : extents)
        if (std::find(result.numbers.begin(), result.numbers.end(), extent.DiskNumber) ==
                result.numbers.end())
            result.numbers.push_back(extent.DiskNumber);
    result.available = !result.numbers.empty();
    return result;
}

bool layoutContainsBootPartition(const DRIVE_LAYOUT_INFORMATION_EX *layout)
{
    static const GUID EfiSystemPartition = {
        0xc12a7328, 0xf81f, 0x11d2,
        { 0xba, 0x4b, 0x00, 0xa0, 0xc9, 0x3e, 0xc9, 0x3b }
    };
    for (DWORD index = 0; index < layout->PartitionCount; index++)
    {
        const PARTITION_INFORMATION_EX &partition = layout->PartitionEntry[index];
        if (partition.PartitionStyle == PARTITION_STYLE_MBR && partition.Mbr.BootIndicator)
            return true;
        if (partition.PartitionStyle == PARTITION_STYLE_GPT &&
                (IsEqualGUID(partition.Gpt.PartitionType, EfiSystemPartition) ||
                 (partition.Gpt.Attributes & GPT_ATTRIBUTE_PLATFORM_REQUIRED) != 0))
            return true;
    }
    return false;
}

void lockAndDismountVolumes(std::uint32_t diskNumber, std::vector<HandleGuard> &locks)
{
    std::vector<wchar_t> volumeName(32768, L'\0');
    HANDLE search = FindFirstVolumeW(volumeName.data(),
            static_cast<DWORD>(volumeName.size()));
    if (search == INVALID_HANDLE_VALUE)
        throw windowsError("Enumerating mounted volumes before erasing the disk");

    for (;;)
    {
        std::wstring path(volumeName.data());
        if (!path.empty() && path.back() == L'\\')
            path.pop_back();

        HandleGuard inspection(CreateFileW(path.c_str(), 0,
                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL, nullptr));
        std::vector<DISK_EXTENT> extents;
        if (inspection.get() != INVALID_HANDLE_VALUE &&
                queryVolumeExtents(inspection.get(), extents))
        {
            const bool usesTarget = std::any_of(extents.begin(), extents.end(),
                    [diskNumber](const DISK_EXTENT &extent) {
                        return extent.DiskNumber == diskNumber;
                    });
            if (usesTarget)
            {
                if (extents.size() != 1 || extents.front().DiskNumber != diskNumber)
                {
                    FindVolumeClose(search);
                    throw std::string("Spanned or multi-disk volumes cannot be erased by this formatter.");
                }

                inspection = HandleGuard();
                HandleGuard locked(CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                        FILE_ATTRIBUTE_NORMAL, nullptr));
                if (locked.get() == INVALID_HANDLE_VALUE)
                {
                    const DWORD code = GetLastError();
                    FindVolumeClose(search);
                    throw windowsError("Opening a volume on the selected disk for locking", code);
                }

                DWORD returned = 0;
                if (!DeviceIoControl(locked.get(), FSCTL_LOCK_VOLUME, nullptr, 0, nullptr, 0,
                        &returned, nullptr))
                {
                    const DWORD code = GetLastError();
                    FindVolumeClose(search);
                    throw windowsError("Locking a volume on the selected disk; close Explorer and any programs using it", code);
                }
                if (!DeviceIoControl(locked.get(), FSCTL_DISMOUNT_VOLUME, nullptr, 0,
                        nullptr, 0, &returned, nullptr))
                {
                    const DWORD code = GetLastError();
                    FindVolumeClose(search);
                    throw windowsError("Dismounting a volume on the selected disk", code);
                }
                locks.push_back(std::move(locked));
            }
        }

        if (FindNextVolumeW(search, volumeName.data(),
                static_cast<DWORD>(volumeName.size())))
            continue;
        const DWORD code = GetLastError();
        FindVolumeClose(search);
        if (code != ERROR_NO_MORE_FILES)
            throw windowsError("Enumerating mounted volumes before erasing the disk", code);
        break;
    }
}

std::string descriptorString(const std::vector<unsigned char> &buffer, DWORD offset)
{
    if (offset == 0 || offset >= buffer.size())
        return std::string();
    const char *begin = reinterpret_cast<const char*>(buffer.data() + offset);
    const std::size_t remaining = buffer.size() - offset;
    const std::size_t length = strnlen(begin, remaining);
    return trimAscii(std::string(begin, length));
}

std::string busTypeName(STORAGE_BUS_TYPE type)
{
    switch (type)
    {
        case BusTypeScsi: return "SCSI";
        case BusTypeAtapi: return "ATAPI";
        case BusTypeAta: return "ATA/SATA";
        case BusType1394: return "IEEE 1394";
        case BusTypeSsa: return "SSA";
        case BusTypeFibre: return "Fibre Channel";
        case BusTypeUsb: return "USB";
        case BusTypeRAID: return "RAID";
        case BusTypeiScsi: return "iSCSI";
        case BusTypeSas: return "SAS";
        case BusTypeSata: return "SATA";
        case BusTypeSd: return "SD";
        case BusTypeMmc: return "MMC";
        case BusTypeVirtual: return "Virtual";
        case BusTypeFileBackedVirtual: return "File-backed virtual";
        case BusTypeSpaces: return "Storage Spaces";
        case BusTypeNvme: return "NVMe";
        default: return "Unknown";
    }
}

void seekHandle(HANDLE handle, std::uint64_t offset)
{
    LARGE_INTEGER position;
    position.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(handle, position, nullptr, FILE_BEGIN))
        throw windowsError("Seeking on the physical disk");
}

void readAt(HANDLE handle, std::uint64_t offset, unsigned char *buffer, std::size_t size)
{
    if ((offset % RawSectorSize) != 0 || (size % RawSectorSize) != 0)
        throw std::string("Internal error: a raw-disk read was not sector aligned.");

    seekHandle(handle, offset);
    AlignedBuffer aligned(RawIoChunkSize);
    std::size_t completed = 0;
    while (completed < size)
    {
        const DWORD request = static_cast<DWORD>(std::min<std::size_t>(
                size - completed, RawIoChunkSize));
        DWORD received = 0;
        if (!ReadFile(handle, aligned.get(), request, &received, nullptr) || received == 0)
            throw windowsError("Reading the physical disk");
        if ((received % RawSectorSize) != 0)
            throw std::string("The physical disk returned a partial sector read.");
        std::memcpy(buffer + completed, aligned.get(), received);
        completed += received;
    }
}

void writeAt(HANDLE handle, std::uint64_t offset, const unsigned char *buffer, std::size_t size)
{
    if ((offset % RawSectorSize) != 0 || (size % RawSectorSize) != 0)
        throw std::string("Internal error: a raw-disk write was not sector aligned.");

    seekHandle(handle, offset);
    AlignedBuffer aligned(RawIoChunkSize);
    std::size_t completed = 0;
    while (completed < size)
    {
        const DWORD request = static_cast<DWORD>(std::min<std::size_t>(
                size - completed, RawIoChunkSize));
        std::memcpy(aligned.get(), buffer + completed, request);
        DWORD written = 0;
        if (!WriteFile(handle, aligned.get(), request, &written, nullptr) || written == 0)
            throw windowsError("Writing the physical disk");
        if ((written % RawSectorSize) != 0)
            throw std::string("The physical disk returned a partial sector write.");
        completed += written;
    }
}

bool hasXtafMagic(HANDLE handle, std::uint64_t offset, std::uint64_t diskSize)
{
    if (offset + 4 > diskSize)
        return false;
    std::array<unsigned char, RawSectorSize> sector = {};
    try
    {
        readAt(handle, offset, sector.data(), sector.size());
    }
    catch (...)
    {
        return false;
    }
    return sector[0] == 'X' && sector[1] == 'T' && sector[2] == 'A' && sector[3] == 'F';
}

FatxFormatCandidate queryCandidate(HANDLE handle, std::uint32_t requestedDiskNumber,
        const std::wstring &path, const WindowsSystemDisks &systemDisks)
{
    FatxFormatCandidate candidate;
    candidate.diskNumber = requestedDiskNumber;
    candidate.devicePath = path;

    DWORD returned = 0;
    STORAGE_DEVICE_NUMBER deviceNumber = {};
    if (!DeviceIoControl(handle, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &deviceNumber,
            sizeof(deviceNumber), &returned, nullptr))
        throw windowsError("Querying the physical disk number");
    if (deviceNumber.DeviceType != FILE_DEVICE_DISK ||
            deviceNumber.DeviceNumber != requestedDiskNumber)
        throw std::string("The physical disk number changed while it was being queried.");

    std::vector<unsigned char> geometryBuffer(sizeof(DISK_GEOMETRY_EX) + 1024, 0);
    if (!DeviceIoControl(handle, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, nullptr, 0,
            geometryBuffer.data(), static_cast<DWORD>(geometryBuffer.size()), &returned, nullptr))
        throw windowsError("Querying physical disk geometry");
    const DISK_GEOMETRY_EX *geometry =
            reinterpret_cast<const DISK_GEOMETRY_EX*>(geometryBuffer.data());
    candidate.size = static_cast<std::uint64_t>(geometry->DiskSize.QuadPart);
    candidate.logicalSectorSize = geometry->Geometry.BytesPerSector;

    STORAGE_PROPERTY_QUERY propertyQuery = {};
    propertyQuery.PropertyId = StorageAccessAlignmentProperty;
    propertyQuery.QueryType = PropertyStandardQuery;
    STORAGE_ACCESS_ALIGNMENT_DESCRIPTOR alignment = {};
    if (DeviceIoControl(handle, IOCTL_STORAGE_QUERY_PROPERTY, &propertyQuery,
            sizeof(propertyQuery), &alignment, sizeof(alignment), &returned, nullptr))
        candidate.physicalSectorSize = alignment.BytesPerPhysicalSector;
    if (candidate.physicalSectorSize == 0)
        candidate.physicalSectorSize = candidate.logicalSectorSize;

    propertyQuery.PropertyId = StorageDeviceProperty;
    std::vector<unsigned char> descriptorBuffer(64 * 1024, 0);
    if (DeviceIoControl(handle, IOCTL_STORAGE_QUERY_PROPERTY, &propertyQuery,
            sizeof(propertyQuery), descriptorBuffer.data(),
            static_cast<DWORD>(descriptorBuffer.size()), &returned, nullptr))
    {
        const STORAGE_DEVICE_DESCRIPTOR *descriptor =
                reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR*>(descriptorBuffer.data());
        std::string vendor = descriptorString(descriptorBuffer, descriptor->VendorIdOffset);
        std::string product = descriptorString(descriptorBuffer, descriptor->ProductIdOffset);
        candidate.model = trimAscii(vendor + (vendor.empty() || product.empty() ? "" : " ") + product);
        candidate.serialNumber = descriptorString(descriptorBuffer, descriptor->SerialNumberOffset);
        candidate.busType = busTypeName(descriptor->BusType);
    }
    if (candidate.model.empty())
        candidate.model = "Unknown disk";
    if (candidate.busType.empty())
        candidate.busType = "Unknown";

    std::vector<unsigned char> layoutBuffer(sizeof(DRIVE_LAYOUT_INFORMATION_EX) +
            sizeof(PARTITION_INFORMATION_EX) * 128, 0);
    if (!DeviceIoControl(handle, IOCTL_DISK_GET_DRIVE_LAYOUT_EX, nullptr, 0,
            layoutBuffer.data(), static_cast<DWORD>(layoutBuffer.size()), &returned, nullptr))
        throw windowsError("Querying the Windows partition layout");
    const DRIVE_LAYOUT_INFORMATION_EX *layout =
            reinterpret_cast<const DRIVE_LAYOUT_INFORMATION_EX*>(layoutBuffer.data());
    candidate.partitionCount = layout->PartitionCount;
    // Some USB bridges return the zero-initialized MBR enum for an otherwise
    // RAW disk. A zero-entry layout is still empty; all other identity and
    // filesystem-signature checks remain mandatory before writing.
    candidate.rawPartitionStyle = layout->PartitionStyle == PARTITION_STYLE_RAW ||
            layout->PartitionCount == 0;
    candidate.systemDiskCheckAvailable = systemDisks.available;
    candidate.containsWindowsSystemVolume = std::find(systemDisks.numbers.begin(),
            systemDisks.numbers.end(), requestedDiskNumber) != systemDisks.numbers.end();
    candidate.containsBootPartition = layoutContainsBootPartition(layout);

    candidate.readOnly = false;
    if (!DeviceIoControl(handle, IOCTL_DISK_IS_WRITABLE, nullptr, 0, nullptr, 0,
            &returned, nullptr) && GetLastError() == ERROR_WRITE_PROTECT)
        candidate.readOnly = true;

    const std::array<std::uint64_t, 4> xtafOffsets = {
        static_cast<std::uint64_t>(HddOffsets::SystemAuxiliary),
        static_cast<std::uint64_t>(HddOffsets::SystemExtended),
        static_cast<std::uint64_t>(HddOffsets::SystemPartition),
        static_cast<std::uint64_t>(HddOffsets::Data)
    };
    for (std::uint64_t offset : xtafOffsets)
        if (hasXtafMagic(handle, offset, candidate.size))
            candidate.existingXtafVolumeCount++;

    if (candidate.size < FatxFormatter::MinimumDriveSize)
        candidate.eligibilityMessage = "Drive is smaller than the 8 GiB safety minimum.";
    else if (candidate.size > FatxFormatter::MaximumDriveSize)
        candidate.eligibilityMessage = "Drive exceeds the standard Xbox 360 2 TB limit.";
    else if (candidate.logicalSectorSize != 0x200)
        candidate.eligibilityMessage = "Only 512-byte logical-sector disks are supported.";
    else if ((candidate.size & 0x1FF) != 0)
        candidate.eligibilityMessage = "Disk capacity is not aligned to a 512-byte sector.";
    else if (candidate.busType == "Virtual" || candidate.busType == "File-backed virtual" ||
            candidate.busType == "Storage Spaces")
        candidate.eligibilityMessage = "Virtual and Storage Spaces devices are intentionally refused.";
    else if (candidate.readOnly)
        candidate.eligibilityMessage = "Disk reports that it is write-protected.";
    else if (candidate.containsWindowsSystemVolume)
        candidate.eligibilityMessage = "REFUSED: this disk contains the running Windows installation.";
    else if (candidate.containsBootPartition)
        candidate.eligibilityMessage = "REFUSED: an active or EFI/system-required partition was found.";
    else if (candidate.partitionCount != 0 && !candidate.systemDiskCheckAvailable)
        candidate.eligibilityMessage = "REFUSED: Windows system-disk detection was unavailable.";
    else
    {
        candidate.eligible = true;
        if (candidate.partitionCount != 0 || !candidate.rawPartitionStyle)
            candidate.eligibilityMessage = "Ready to erase " +
                    std::to_string(candidate.partitionCount) + " partition(s) and format.";
        else if (candidate.existingXtafVolumeCount != 0)
            candidate.eligibilityMessage = "Ready to erase and reformat existing XTAF metadata.";
        else
            candidate.eligibilityMessage = "Ready to format.";
    }

    return candidate;
}

void reportProgress(FatxFormatProgressCallback progress, void *context,
        const std::string &stage, std::uint64_t completed, std::uint64_t total)
{
    if (progress)
        progress(context, stage.c_str(), completed, total);
}

void writeRepeated(HANDLE handle, std::uint64_t offset, std::uint64_t size,
        unsigned char value, const std::string &stage, std::uint64_t &completed,
        std::uint64_t total, FatxFormatProgressCallback progress, void *context)
{
    std::vector<unsigned char> buffer(0x100000, value);
    while (size > 0)
    {
        const std::size_t chunk = static_cast<std::size_t>(
                std::min<std::uint64_t>(size, buffer.size()));
        writeAt(handle, offset, buffer.data(), chunk);
        offset += chunk;
        size -= chunk;
        completed += chunk;
        reportProgress(progress, context, stage, completed, total);
    }
}

void formatVolume(HANDLE handle, const FatxFormatVolume &volume, std::uint64_t &completed,
        std::uint64_t total, FatxFormatProgressCallback progress, void *context)
{
    const std::string stage = "Formatting " + volume.name;
    std::array<unsigned char, SuperblockSize> superblock;
    superblock.fill(0xFF);
    putBigEndian32(superblock.data(), FATX_MAGIC);
    putBigEndian32(superblock.data() + 4, randomVolumeId());
    putBigEndian32(superblock.data() + 8, volume.sectorsPerCluster);
    putBigEndian32(superblock.data() + 12, 1);
    superblock[16] = 0;
    superblock[17] = 0;
    writeAt(handle, volume.offset, superblock.data(), superblock.size());
    completed += superblock.size();
    reportProgress(progress, context, stage, completed, total);

    writeRepeated(handle, volume.offset + SuperblockSize, volume.fatSize, 0, stage,
            completed, total, progress, context);

    std::array<unsigned char, RawSectorSize> fatEntries = {};
    if (volume.fatEntrySize == 2)
    {
        fatEntries[0] = static_cast<unsigned char>(Fat16Reserved >> 8);
        fatEntries[1] = static_cast<unsigned char>(Fat16Reserved);
        fatEntries[2] = static_cast<unsigned char>(Fat16Last >> 8);
        fatEntries[3] = static_cast<unsigned char>(Fat16Last);
    }
    else
    {
        putBigEndian32(fatEntries.data(), Fat32Reserved);
        putBigEndian32(fatEntries.data() + 4, Fat32Last);
    }
    writeAt(handle, volume.offset + SuperblockSize, fatEntries.data(), fatEntries.size());

    const std::uint64_t clusterSize =
            static_cast<std::uint64_t>(volume.sectorsPerCluster) * 0x200;
    writeRepeated(handle, volume.offset + SuperblockSize + volume.fatSize, clusterSize,
            0xFF, stage, completed, total, progress, context);
}

void verifyVolume(HANDLE handle, const FatxFormatVolume &volume)
{
    std::array<unsigned char, RawSectorSize> superblock = {};
    readAt(handle, volume.offset, superblock.data(), superblock.size());
    if (std::memcmp(superblock.data(), "XTAF", 4) != 0 ||
            getBigEndian32(superblock.data() + 8) != volume.sectorsPerCluster ||
            getBigEndian32(superblock.data() + 12) != 1)
        throw std::string("Read-back verification failed for " + volume.name + " superblock.");

    std::array<unsigned char, RawSectorSize> fatEntries = {};
    readAt(handle, volume.offset + SuperblockSize, fatEntries.data(), fatEntries.size());
    if (volume.fatEntrySize == 2)
    {
        const std::uint32_t root =
                (static_cast<std::uint32_t>(fatEntries[2]) << 8) | fatEntries[3];
        if (root != Fat16Last)
            throw std::string("Read-back verification failed for " + volume.name + " FAT.");
    }
    else if (getBigEndian32(fatEntries.data() + 4) != Fat32Last)
        throw std::string("Read-back verification failed for " + volume.name + " FAT.");

    const std::uint64_t rootOffset = volume.offset + SuperblockSize + volume.fatSize;
    std::array<unsigned char, 512> root = {};
    readAt(handle, rootOffset, root.data(), root.size());
    if (!std::all_of(root.begin(), root.end(), [](unsigned char value) { return value == 0xFF; }))
        throw std::string("Read-back verification failed for " + volume.name + " root directory.");
}

#endif // _WIN32
}

std::vector<FatxFormatVolume> FatxFormatter::StandardXbox360Layout(std::uint64_t diskSize)
{
    if (diskSize < MinimumDriveSize || diskSize <= static_cast<std::uint64_t>(HddOffsets::Data))
        throw std::string("Disk is too small for the standard Xbox 360 hard-drive layout.");
    if (diskSize > MaximumDriveSize)
        throw std::string("Disk exceeds the standard Xbox 360 2 TB limit.");

    struct FixedVolume
    {
        const char *name;
        std::uint64_t offset;
        std::uint64_t size;
    };
    const std::array<FixedVolume, 2> fixed = {{
        { "System Partition (HddX)", static_cast<std::uint64_t>(HddOffsets::SystemPartition),
                static_cast<std::uint64_t>(HddSizes::SystemPartition) },
        { "Content (Hdd1)", static_cast<std::uint64_t>(HddOffsets::Data),
                diskSize - static_cast<std::uint64_t>(HddOffsets::Data) }
    }};

    std::vector<FatxFormatVolume> result;
    result.reserve(fixed.size());
    const std::uint64_t clusterSize =
            static_cast<std::uint64_t>(StandardSectorsPerCluster) * 0x200;
    for (const FixedVolume &item : fixed)
    {
        const std::uint64_t nominalClusters = item.size / clusterSize + 1;
        const std::uint32_t entrySize = nominalClusters >= Fat16Threshold ? 4 : 2;
        const std::uint64_t fatSize = alignUp(nominalClusters * entrySize, SuperblockSize);
        if (SuperblockSize + fatSize + clusterSize > item.size)
            throw std::string("A standard XTAF volume does not fit on the selected disk.");
        result.push_back({ item.name, item.offset, item.size, StandardSectorsPerCluster,
                entrySize, fatSize });
    }
    return result;
}

std::vector<FatxFormatCandidate> FatxFormatter::ScanCandidates()
{
#ifdef _WIN32
    std::vector<FatxFormatCandidate> candidates;
    const WindowsSystemDisks systemDisks = queryWindowsSystemDisks();
    bool accessDenied = false;
    for (std::uint32_t diskNumber = 0; diskNumber < 64; diskNumber++)
    {
        std::wstringstream path;
        path << L"\\\\.\\PHYSICALDRIVE" << diskNumber;
        HandleGuard handle(CreateFileW(path.str().c_str(), GENERIC_READ,
                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL, nullptr));
        if (handle.get() == INVALID_HANDLE_VALUE)
        {
            if (GetLastError() == ERROR_ACCESS_DENIED)
                accessDenied = true;
            continue;
        }

        try
        {
            candidates.push_back(queryCandidate(handle.get(), diskNumber, path.str(), systemDisks));
        }
        catch (const std::string &error)
        {
            FatxFormatCandidate rejected;
            rejected.diskNumber = diskNumber;
            rejected.devicePath = path.str();
            rejected.model = "Inspection failed";
            rejected.busType = "Unknown";
            rejected.eligibilityMessage = error;
            candidates.push_back(rejected);
        }
        catch (...)
        {
            FatxFormatCandidate rejected;
            rejected.diskNumber = diskNumber;
            rejected.devicePath = path.str();
            rejected.model = "Inspection failed";
            rejected.busType = "Unknown";
            rejected.eligibilityMessage = "An unknown error occurred while inspecting this disk.";
            candidates.push_back(rejected);
        }
    }
    if (candidates.empty() && accessDenied)
        throw std::string("Administrator access is required to inspect physical disks.");
    return candidates;
#else
    return std::vector<FatxFormatCandidate>();
#endif
}

void FatxFormatter::FormatXbox360Drive(const FatxFormatCandidate &candidate,
        FatxFormatProgressCallback progress, void *context)
{
#ifdef _WIN32
    HandleGuard handle(CreateFileW(candidate.devicePath.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
            FILE_FLAG_NO_BUFFERING | FILE_FLAG_WRITE_THROUGH, nullptr));
    if (handle.get() == INVALID_HANDLE_VALUE)
        throw windowsError("Opening the selected physical disk for writing");

    const WindowsSystemDisks systemDisks = queryWindowsSystemDisks();
    const FatxFormatCandidate current =
            queryCandidate(handle.get(), candidate.diskNumber, candidate.devicePath, systemDisks);
    const bool sameSerial = candidate.serialNumber.empty() || current.serialNumber.empty() ||
            candidate.serialNumber == current.serialNumber;
    if (current.devicePath != candidate.devicePath || current.diskNumber != candidate.diskNumber ||
            current.size != candidate.size || current.logicalSectorSize != candidate.logicalSectorSize ||
            current.physicalSectorSize != candidate.physicalSectorSize ||
            current.model != candidate.model || current.busType != candidate.busType ||
            !sameSerial || !current.eligible ||
            current.partitionCount != candidate.partitionCount ||
            current.rawPartitionStyle != candidate.rawPartitionStyle ||
            current.systemDiskCheckAvailable != candidate.systemDiskCheckAvailable ||
            current.containsWindowsSystemVolume != candidate.containsWindowsSystemVolume ||
            current.containsBootPartition != candidate.containsBootPartition ||
            current.existingXtafVolumeCount != candidate.existingXtafVolumeCount)
        throw std::string("The selected disk changed after confirmation. Nothing was written.");

    std::vector<HandleGuard> volumeLocks;
    if (current.partitionCount != 0 || !current.rawPartitionStyle)
    {
        reportProgress(progress, context, "Locking and dismounting existing volumes", 0, 1);
        lockAndDismountVolumes(current.diskNumber, volumeLocks);
    }

    const std::vector<FatxFormatVolume> volumes = StandardXbox360Layout(current.size);
    std::uint64_t total = ClearRegionSize * 2 + SuperblockSize * 3;
    for (const FatxFormatVolume &volume : volumes)
        total += SuperblockSize + volume.fatSize +
                static_cast<std::uint64_t>(volume.sectorsPerCluster) * 0x200;
    std::uint64_t completed = 0;

    reportProgress(progress, context, "Clearing Windows partition metadata", completed, total);
    writeRepeated(handle.get(), 0, ClearRegionSize, 0,
            "Clearing Windows partition metadata", completed, total, progress, context);
    writeRepeated(handle.get(), current.size - ClearRegionSize, ClearRegionSize, 0,
            "Clearing Windows partition metadata", completed, total, progress, context);
    writeRepeated(handle.get(), static_cast<std::uint64_t>(HddOffsets::GameCache),
            SuperblockSize, 0, "Clearing stale cache metadata", completed, total,
            progress, context);
    writeRepeated(handle.get(), static_cast<std::uint64_t>(HddOffsets::SystemAuxiliary),
            SuperblockSize, 0, "Clearing optional System Auxiliary metadata", completed,
            total, progress, context);
    writeRepeated(handle.get(), static_cast<std::uint64_t>(HddOffsets::SystemExtended),
            SuperblockSize, 0, "Clearing optional System Extended metadata", completed,
            total, progress, context);

    for (const FatxFormatVolume &volume : volumes)
        formatVolume(handle.get(), volume, completed, total, progress, context);

    if (!FlushFileBuffers(handle.get()))
        throw windowsError("Flushing the formatted disk");

    reportProgress(progress, context, "Verifying XTAF metadata", completed, total);
    for (const FatxFormatVolume &volume : volumes)
        verifyVolume(handle.get(), volume);

    DWORD returned = 0;
    DeviceIoControl(handle.get(), IOCTL_DISK_UPDATE_PROPERTIES, nullptr, 0, nullptr, 0,
            &returned, nullptr);
    reportProgress(progress, context, "Format and verification complete", total, total);
#else
    (void)candidate;
    (void)progress;
    (void)context;
    throw std::string("Physical-disk formatting is currently available on Windows only.");
#endif
}
