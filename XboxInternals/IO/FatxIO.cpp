#include <filesystem>
#include <ctime>
#include <memory>
#include <cstring>
#include "FatxIO.h"
#include "../Fatx/FatxDrive.h"

FatxIO::FatxIO(DeviceIO *device, FatxFileEntry *entry) : entry(entry), device(device)
{
    // if it's a new file, then don't do any seeking yet
    if (entry->startingCluster != 0)
        SetPosition(0);
}

FatxIO::~FatxIO()
{
}

void FatxIO::SetPosition(UINT64 position, std::ios_base::seekdir dir)
{
    if (dir == std::ios_base::cur)
        position += pos;
    else if (dir == std::ios_base::end)
        position = (Length() + position);

    // if they seek beyond the end of the stream, then we need to allocate memory
    if (position > entry->fileSize && !(entry->fileAttributes & FatxDirectory))
    {
        // calculate how far beyond the stream the caller is seeking
        AllocateMemory(position - entry->fileSize);
    }

    pos = position;

    if (pos == entry->fileSize && !(entry->fileAttributes & FatxDirectory))
        return;

    // calculate the cluster index to look at
    DWORD clusterIndex =  position / entry->partition->clusterSize;

    if (clusterIndex >= entry->clusterChain.size())
        throw std::string("FATX: Cluster chain not sufficient enough for file size.\n");

    DWORD cluster = entry->clusterChain.at(clusterIndex);

    // calculate the read position
    DWORD startInCluster = (position % entry->partition->clusterSize);
    INT64 driveOff = (entry->partition->clusterStartingAddress + (entry->partition->clusterSize *
            (INT64)(cluster - 1))) + startInCluster;

    // this stores how many bytes we have until we reach another cluster
    maxReadConsecutive = entry->partition->clusterSize - startInCluster;

    // set the position
    device->SetPosition(driveOff);
}

void FatxIO::Flush()
{
    device->Flush();
}

void FatxIO::Close()
{
    // nothing to close since this doesn't actually have a file open
}

int FatxIO::AllocateMemory(DWORD byteAmount)
{
    // preserve the position
    UINT64 pos = device->GetPosition();

    bool wasZero = (byteAmount == 0);
    if (wasZero)
        byteAmount++;

    // calcualte how many clusters to allocate
    DWORD clusterCount = (byteAmount + ((entry->partition->clusterSize - (entry->fileSize %
            entry->partition->clusterSize)) - 1)) / entry->partition->clusterSize;
    bool fileIsNull = (entry->fileSize == 0 || entry->startingCluster == 0);

    if (!(entry->fileAttributes & FatxDirectory) && !wasZero)
        entry->fileSize += byteAmount;

    // get the free clusters
    std::vector<DWORD> freeClusters = getFreeClusters(entry->partition, clusterCount);
    if (freeClusters.size() != clusterCount)
        throw std::string("FATX: Cannot find requested amount of free clusters.\n");

    // if it's a folder, then we need to 0xFF out all of the clusters allocated so that it doesn't pick up fake entries
    if (entry->fileAttributes & FatxDirectory)
    {
        BYTE *ffBuff = new BYTE[entry->partition->clusterSize];
        memset(ffBuff, 0xFF, entry->partition->clusterSize);

        for (size_t i = 0; i < freeClusters.size(); i++)
        {
            device->SetPosition(ClusterToOffset(entry->partition, freeClusters.at(i)));
            device->WriteBytes(ffBuff, entry->partition->clusterSize);
        }

        delete[] ffBuff;
    }

    // add the free clusters to the cluster chain
    for (size_t i = 0; i < freeClusters.size(); i++)
        entry->clusterChain.push_back(freeClusters.at(i));

    if (fileIsNull)
        entry->startingCluster = entry->clusterChain.at(0);

    // Write the cluster chain (only if it's changed)
    if (clusterCount != 0)
        WriteClusterChain(entry->partition, entry->startingCluster, entry->clusterChain);

    if (entry->address != -1)
        WriteEntryToDisk();

    // preserve the position
    device->SetPosition(pos);

    return clusterCount;
}

UINT64 FatxIO::GetPosition()
{
    return pos;
}

UINT64 FatxIO::Length()
{
    return entry->fileSize;
}

UINT64 FatxIO::GetDrivePosition()
{
    return device->GetPosition();
}

FatxFileEntry* FatxIO::GetFatxFileEntry()
{
    return entry;
}

void FatxIO::ReadBytes(BYTE *outBuffer, DWORD len)
{
    // get the length
    DWORD origLen = len;

    DWORD bytesToRead = (len <= maxReadConsecutive) ? len : maxReadConsecutive;
    device->ReadBytes(outBuffer, bytesToRead);
    len -= bytesToRead;
    SetPosition(pos + bytesToRead);

    while (len >= entry->partition->clusterSize)
    {
        // calculate how many bytes to read
        device->ReadBytes(outBuffer + (origLen - len), maxReadConsecutive);

        // update the position
        SetPosition(pos + maxReadConsecutive);

        // update the length
        len -= maxReadConsecutive;
    }

    if (len > 0)
    {
        device->ReadBytes(outBuffer + (origLen - len), len);
        SetPosition(pos + len);
    }
}

void FatxIO::WriteBytes(BYTE *buffer, DWORD len)
{
    // get the length
    DWORD origLen = len;

    DWORD bytesToWrite = (len <= maxReadConsecutive) ? len : maxReadConsecutive;
    device->WriteBytes(buffer, bytesToWrite);
    len -= bytesToWrite;
    SetPosition(pos + bytesToWrite);

    while (len >= entry->partition->clusterSize)
    {
        // calculate how many bytes to read
        device->WriteBytes(buffer + (origLen - len), maxReadConsecutive);

        // update the position
        SetPosition(pos + maxReadConsecutive);

        // update the length
        len -= maxReadConsecutive;
    }

    if (len > 0)
        device->WriteBytes(buffer + (origLen - len), len);
}

std::vector<DWORD> FatxIO::getFreeClusters(Partition *part, DWORD count)
{
    if (count == 0)
        return std::vector<DWORD>();

    // Free space is scanned lazily. The old implementation retained every free cluster number,
    // which consumed roughly 500 MiB on a nearly empty 2 TiB/16 KiB FATX partition.
    if (!part->freeSpaceScanned)
        part->drive->GetFreeMemory(part);

    // check to see if we have enough free clusters left
    if (count > part->freeClusterCount)
    {
        std::stringstream ss;
        ss << "FATX: Out of memory. There are only ";
        ss << ByteSizeToString(part->freeClusterCount * part->clusterSize).c_str();
        ss << " of free memory remaining on this partition.\n";

        throw ss.str();
    }

    std::vector<DWORD> freeClusters;
    freeClusters.reserve(count);
    DWORD remaining = count;
    while (remaining > 0)
    {
        // Prefer the largest run so each file gets the fewest possible fragments.
        auto range = std::max_element(part->freeClusterRanges.begin(), part->freeClusterRanges.end(),
                [](const FatxClusterRange &a, const FatxClusterRange &b) {
            return a.length < b.length;
        });
        if (range == part->freeClusterRanges.end())
            throw std::string("FATX: Free-cluster range map is inconsistent.\n");

        const DWORD take = std::min(remaining, range->length);
        for (DWORD i = 0; i < take; i++)
            freeClusters.push_back(range->start + i);
        range->start += take;
        range->length -= take;
        remaining -= take;
        if (range->length == 0)
            part->freeClusterRanges.erase(range);
    }

    part->freeClusterCount -= count;
    part->freeMemory = part->freeClusterCount * static_cast<UINT64>(part->clusterSize);
    return freeClusters;
}

void FatxIO::ReleaseClusters(DeviceIO *device, Partition *part, std::vector<DWORD> clusters)
{
    if (clusters.empty())
        return;

    std::sort(clusters.begin(), clusters.end());
    clusters.erase(std::unique(clusters.begin(), clusters.end()), clusters.end());
    SetAllClusters(device, part, clusters, FAT_CLUSTER_AVAILABLE);

    // If no free-space scan has happened yet, leave the compact map uninitialised. The later scan
    // will see the newly freed FAT entries and build the correct ranges in one pass.
    if (!part->freeSpaceScanned)
        return;

    DWORD start = clusters.front();
    DWORD length = 1;
    for (size_t i = 1; i < clusters.size(); i++)
    {
        if (clusters.at(i) == start + length)
            length++;
        else
        {
            part->freeClusterRanges.push_back({ start, length });
            start = clusters.at(i);
            length = 1;
        }
    }
    part->freeClusterRanges.push_back({ start, length });

    std::sort(part->freeClusterRanges.begin(), part->freeClusterRanges.end(),
            [](const FatxClusterRange &a, const FatxClusterRange &b) { return a.start < b.start; });
    std::vector<FatxClusterRange> merged;
    for (const FatxClusterRange &range : part->freeClusterRanges)
    {
        if (!merged.empty() && range.start <= merged.back().start + merged.back().length)
        {
            const UINT64 end = std::max<UINT64>(merged.back().start + merged.back().length,
                    static_cast<UINT64>(range.start) + range.length);
            merged.back().length = static_cast<DWORD>(end - merged.back().start);
        }
        else
            merged.push_back(range);
    }
    part->freeClusterRanges.swap(merged);
    part->freeClusterCount = 0;
    for (const FatxClusterRange &range : part->freeClusterRanges)
        part->freeClusterCount += range.length;
    part->freeMemory = part->freeClusterCount * static_cast<UINT64>(part->clusterSize);
}

void FatxIO::SetAllClusters(DeviceIO *device, Partition *part, std::vector<DWORD> &clusters,
        DWORD value)
{
    // sort the clusters numerically, order doesn't matter any more since we're just setting them all to the same value
    XeCrypt::InsertionSort(clusters.begin(), clusters.end());

    // we'll work with the clusters in 0x10000 chunks to minimize the amount of reads
    BYTE buffer[0x10000];

    for (DWORD i = 0; i < clusters.size(); i++)
    {
        // seek to the lowest cluster in the chainmap, but round to get a fast read
        UINT64 clusterEntryAddr = (part->address + 0x1000 + clusters.at(i) * part->clusterEntrySize);
        device->SetPosition(DOWN_TO_NEAREST_SECTOR(clusterEntryAddr));

        // read in a chunk of the chainmap
        device->ReadBytes(buffer, 0x10000);

        // open a MemoryIO on the memory for easier access
        MemoryIO bufferIO(buffer, 0x10000);

        // calculate the offset of the cluster in the buffer
        UINT64 clusterEntryOffset = clusterEntryAddr - DOWN_TO_NEAREST_SECTOR(clusterEntryAddr);

        // loop while still in the bounds of the buffer
        while (clusterEntryOffset < 0x10000)
        {
            // seek to the address of the cluster in the buffer
            bufferIO.SetPosition(clusterEntryOffset);

            // set the cluster chain map entry to the value requested
            if (part->clusterEntrySize == 2)
                bufferIO.Write((WORD)value);
            else
                bufferIO.Write((DWORD)value);

            if (i + 1 == clusters.size())
            {
                ++i;
                break;
            }

            // calculate the value of the next cluster entry
            clusterEntryOffset = (part->address + 0x1000 + clusters.at(++i) * part->clusterEntrySize) -
                    DOWN_TO_NEAREST_SECTOR(clusterEntryAddr);
        }
        --i;

        // once we're done then Write the block of memory back
        device->SetPosition(DOWN_TO_NEAREST_SECTOR(clusterEntryAddr));
        device->WriteBytes(buffer, 0x10000);
    }

    // flush the device just to be safe
    device->Flush();
}

void FatxIO::WriteEntryToDisk(std::vector<DWORD> *clusterChain)
{
    bool isDeleted = (entry->nameLen == FATX_ENTRY_DELETED);
    BYTE nameLen;
    if (isDeleted)
        nameLen = FATX_ENTRY_DELETED;
    else
    {
        nameLen = entry->name.length();
        if (nameLen > FATX_ENTRY_MAX_NAME_LENGTH)
            throw std::string("FATX: Entry name must be less than 42 characters.\n");
    }
    bool wantsToWriteClusterChain = (clusterChain != NULL);

    if (wantsToWriteClusterChain && entry->startingCluster != clusterChain->at(0))
        throw std::string("FATX: Entry starting cluster does not match with cluster chain.\n");

    device->SetPosition(entry->address);
    device->Write(nameLen);
    device->Write(entry->fileAttributes);
    device->Write(entry->name, FATX_ENTRY_MAX_NAME_LENGTH, false, 0xFF);
    device->Write(entry->startingCluster);

    if (entry->fileAttributes & FatxDirectory)
        device->Write((DWORD)0);
    else
        device->Write(entry->fileSize);

    device->Write(entry->creationDate);
    device->Write(entry->lastWriteDate);
    device->Write(entry->lastAccessDate);

    if (wantsToWriteClusterChain)
    {
        SetAllClusters(device, entry->partition, entry->clusterChain, FAT_CLUSTER_AVAILABLE);
        WriteClusterChain(entry->partition, entry->startingCluster, *clusterChain);
    }
}

void FatxIO::ReplaceFile(std::string sourcePath, void (*progress)(void *, DWORD, DWORD), void *arg)
{
    replaceData(sourcePath,progress,arg,nullptr);
}

void FatxIO::CopyFrom(FatxIO &input)
{
    if(device==input.device || (input.entry->fileAttributes & FatxDirectory))
        throw std::string("Expected a file on a different disk.");
    if(input.entry->fileSize) input.SetPosition(0);
    replaceData({},nullptr,nullptr,&input);
}

void FatxIO::replaceData(std::string sourcePath, void (*progress)(void *, DWORD, DWORD), void *arg, FatxIO *input)
{
    // Never resize a live chain in place. A failed copy must not point the
    // original name at an incomplete file or release any of its clusters.
    Partition *part = entry->partition;
    const DWORD unit = part->clusterSize;
    if ((entry->fileAttributes & FatxDirectory) || entry->address < 0 ||
            entry->address % FATX_ENTRY_SIZE || !unit || unit % FAT_SECTOR_SIZE ||
            unit > 0x100000 || (part->clusterEntrySize != FAT16 && part->clusterEntrySize != FAT32))
        throw std::string("FATX: Invalid replacement target.");

    std::ifstream source;
    DWORD size;
    if(input) size=input->entry->fileSize;
    else {
        source.open(std::filesystem::u8path(sourcePath),std::ios::binary | std::ios::ate);
        const auto length=source.tellg();
        if(!source || length<0 || static_cast<UINT64>(length)>=0x100000000ULL)
            throw std::string("FATX: Cannot read source or file is at least 4 GiB.");
        source.seekg(0);
        size=static_cast<DWORD>(length);
    }
    const DWORD count = (static_cast<UINT64>(size) + unit - 1) / unit;
    const UINT64 sector = DOWN_TO_NEAREST_SECTOR(entry->address);
    const DWORD offset = entry->address - sector;
    alignas(4096) BYTE original[FAT_SECTOR_SIZE], changed[FAT_SECTOR_SIZE], check[FAT_SECTOR_SIZE];
    auto readSector = [&](UINT64 address, BYTE *data) {
        device->SetPosition(address);
        device->ReadBytes(data, FAT_SECTOR_SIZE);
    };
    readSector(sector, original);
    MemoryIO record(original + offset, FATX_ENTRY_SIZE);
    record.SetPosition(44);
    if (entry->name.empty() || entry->name.size() > FATX_ENTRY_MAX_NAME_LENGTH ||
            original[offset] != entry->name.size() ||
            memcmp(original + offset + 2, entry->name.data(), entry->name.size()) ||
            record.ReadDword() != entry->startingCluster || record.ReadDword() != entry->fileSize)
        throw std::string("FATX: Destination changed. Reload devices before retrying.");

    // Check both the old links and free-space cache against the disk.
    const DWORD last = part->clusterEntrySize == FAT16 ? FAT_CLUSTER16_LAST : FAT_CLUSTER_LAST;
    auto checkChain = [&](const std::vector<DWORD> &chain, bool free) {
        UINT64 cached = ~UINT64(0);
        for (size_t i = 0; i < chain.size(); ++i)
        {
            const DWORD cluster = chain[i];
            if (!cluster || cluster > part->clusterCount || cluster == part->rootDirectoryCluster)
                throw std::string("FATX: Invalid cluster in replacement.");
            const UINT64 address = part->address + 0x1000 + UINT64(cluster) * part->clusterEntrySize;
            if (cached != DOWN_TO_NEAREST_SECTOR(address))
            {
                cached = DOWN_TO_NEAREST_SECTOR(address);
                readSector(cached, check);
            }
            MemoryIO fat(check, sizeof(check));
            fat.SetPosition(address - cached);
            const DWORD link = part->clusterEntrySize == FAT16 ? fat.ReadWord() : fat.ReadDword();
            if (link != (free ? 0 : (i + 1 == chain.size() ? last : chain[i + 1])))
                throw std::string("FATX: Allocation map changed. Reload devices.");
        }
    };
    if ((entry->clusterChain.empty() ? 0 : entry->clusterChain.front()) != entry->startingCluster ||
            entry->clusterChain.size() != (UINT64(entry->fileSize) + unit - 1) / unit)
        throw std::string("FATX: Unexpected old chain length. Preserve the disk and inspect the file.");
    checkChain(entry->clusterChain, false);

    std::vector<DWORD> fresh;
    bool linked = false;
    bool switched = false;
    try
    {
        fresh = getFreeClusters(part, count);
        checkChain(fresh, true);
        if (count)
        {
            constexpr DWORD chunk = 0x100000;
            std::vector<BYTE> storage(chunk * 2 + 4096);
            void *aligned = storage.data();
            size_t space = storage.size();
            BYTE *data = static_cast<BYTE*>(std::align(4096, chunk * 2, aligned, space));
            BYTE *verify = data + chunk;
            DWORD remaining = size;
            for (DWORD i = 0; i < count; )
            {
                const DWORD first = fresh[i++];
                DWORD span = unit;
                while (i < count && span <= chunk - unit && fresh[i] == fresh[i - 1] + 1)
                {
                    span += unit;
                    ++i;
                }
                const DWORD bytes = (std::min)(remaining, span);
                if(input) input->ReadBytes(data,bytes);
                else if (!source.read(reinterpret_cast<char*>(data), bytes))
                    throw std::string("FATX: Source read failed before replacement.");
                const DWORD padded = (bytes + 511u) & ~511u;
                memset(data + bytes, 0, padded - bytes);
                const UINT64 at = ClusterToOffset(part, first);
                device->SetPosition(at);
                device->WriteBytes(data, padded);
                device->SetPosition(at);
                device->ReadBytes(verify, padded);
                if (memcmp(data, verify, padded))
                    throw std::string("FATX: Replacement data verification failed.");
                remaining -= bytes;
                if (progress && i < count)
                    progress(arg, i, count);
            }
        }
        if (!input && (source.peek() != std::char_traits<char>::eof() || source.bad()))
            throw std::string("FATX: Source changed during replacement.");
        if (count)
        {
            linked = true;
            WriteClusterChain(part, fresh.front(), fresh);
            checkChain(fresh, false);
        }
        readSector(sector, changed);
        if (memcmp(original, changed, sizeof(original)))
            throw std::string("FATX: Directory changed during replacement.");
        // Commit the FATX write time with the new chain. Preserve creation/access.
        const auto now = std::time(nullptr);
        std::tm local{};
#ifdef _WIN32
        if (localtime_s(&local, &now) != 0)
#else
        if (!localtime_r(&now, &local))
#endif
            throw std::string("FATX: Could not read local time.");
        if (local.tm_year < 80 || local.tm_year > 207)
            throw std::string("FATX: System clock outside supported date range.");
        const DWORD modified = (DWORD(local.tm_year - 80) << 25)
                | (DWORD(local.tm_mon + 1) << 21) | (DWORD(local.tm_mday) << 16)
                | (DWORD(local.tm_hour) << 11) | (DWORD(local.tm_min) << 5)
                | DWORD(local.tm_sec / 2);
        const DWORD start = count ? fresh.front() : 0;
        MemoryIO fields(changed + offset, FATX_ENTRY_SIZE);
        fields.SetPosition(44);
        fields.Write(start);
        fields.Write(size);
        fields.SetPosition(56);
        fields.Write(modified);
        try
        {
            device->SetPosition(sector);
            device->WriteBytes(changed, sizeof(changed));
            device->Flush();
            readSector(sector, check);
            if (memcmp(check, changed, sizeof(check)))
                throw std::string("FATX: Directory verification failed.");
        }
        catch (...)
        {
            try
            {
                device->SetPosition(sector);
                device->WriteBytes(original, sizeof(original));
                device->Flush();
                readSector(sector, check);
                if (memcmp(check, original, sizeof(check)))
                    throw std::string("FATX: Rollback verification failed.");
            }
            catch (...)
            {
                linked = false; // Uncertain on-disk pointer. Retain BOTH chains.
                throw std::string("FATX: Directory rollback uncertain. Stop writes and inspect the disk.");
            }
            throw;
        }
        switched = true;
        entry->clusterChain.swap(fresh);
        entry->startingCluster = start;
        entry->fileSize = size;
        entry->lastWriteDate = modified;
        entry->magic = 0;
        ReleaseClusters(device, part, fresh);
        maxReadConsecutive = 0;
        SetPosition(0);
    }
    catch (...)
    {
        part->freeSpaceScanned = false;
        if (switched)
            throw std::string("FATX: Replacement committed, but old cluster cleanup failed. Stop writes and inspect the disk.");
        if (linked)
            ReleaseClusters(device, part, fresh);
        throw;
    }
    if (progress)
        progress(arg, 1, 1);
}

// InjectFile has already allocated this new entry. Do not reserve a second copy.
void FatxIO::WriteNewFile(std::string sourcePath, void (*progress)(void *, DWORD, DWORD), void *arg)
{
    FileIO inFile(sourcePath);
    if (inFile.Length() != entry->fileSize)
        throw std::string("FATX: Source changed during injection.");
    if (!entry->fileSize)
    {
        if (progress)
            progress(arg, 1, 1);
        return;
    }

    // calculate stuff
    DWORD bufferSize = (entry->fileSize / 0x10);
    if (bufferSize < 0x10000)
        bufferSize = 0x10000;
    else if (bufferSize > 0x100000)
        bufferSize = 0x100000;

    std::vector<Range> WriteRanges;
    BYTE *buffer = new BYTE[bufferSize];
    UINT64 pos;

    // generate the read ranges
    for (DWORD i = 0; i < entry->clusterChain.size() - 1; i++)
    {
        // calculate cluster's address
        pos = FatxIO::ClusterToOffset(entry->partition, entry->clusterChain.at(i));

        Range range = { pos, 0 };
        do
        {
            range.len += entry->partition->clusterSize;

            i++;
        }
        while ((entry->clusterChain.at(i - 1) + 1) == entry->clusterChain.at(i) &&
                i < (entry->clusterChain.size() - 2) && (range.len + entry->partition->clusterSize) <= bufferSize);
        i--;

        WriteRanges.push_back(range);
    }

    DWORD finalClusterSize = entry->fileSize % entry->partition->clusterSize;
    UINT64 finalClusterOffset = FatxIO::ClusterToOffset(entry->partition,
            entry->clusterChain.at(entry->clusterChain.size() - 1));
    Range lastRange = { finalClusterOffset , (finalClusterSize == 0) ? entry->partition->clusterSize : finalClusterSize };
    WriteRanges.push_back(lastRange);

    DWORD modulus = WriteRanges.size() / 100;
    if (modulus == 0)
        modulus = 1;
    else if (modulus > 3)
        modulus = 3;

    // read all the data in
    for (DWORD i = 0; i < WriteRanges.size(); i++)
    {
        // seek to the beginning of the range
        device->SetPosition(WriteRanges.at(i).start);

        // get the range from the device
        inFile.ReadBytes(buffer, WriteRanges.at(i).len);
        device->WriteBytes(buffer, WriteRanges.at(i).len);

        // update progress if needed
        if (progress && i % modulus == 0)
            progress(arg, i, WriteRanges.size());
    }

    // clean up
    inFile.Close();
    delete[] buffer;

    // make sure it hits the end
    if (progress)
        progress(arg, WriteRanges.size(), WriteRanges.size());
}

void FatxIO::WriteClusterChain(Partition *part, DWORD startingCluster,
        std::vector<DWORD> clusterChain)
{
    if (startingCluster == 0 || clusterChain.size() == 0)
        return;
    else if (startingCluster > part->clusterCount)
        throw std::string("FATX: Cluster is greater than cluster count.\n");

    bool clusterSizeIs16 = part->clusterEntrySize == FAT16;

    clusterChain.push_back(FAT_CLUSTER_LAST);

    // we'll work with the clusters in 0x10000 chunks to minimize the amount of reads
    BYTE buffer[0x10000];

    for (DWORD i = 1; i < clusterChain.size(); i++)
    {
        // seek to the lowest cluster in the chainmap, but round to get a fast read
        UINT64 clusterEntryAddr = (part->address + 0x1000 + clusterChain.at(i - 1) *
                part->clusterEntrySize);
        device->SetPosition(DOWN_TO_NEAREST_SECTOR(clusterEntryAddr));

        // read in a chunk of the chainmap
        device->ReadBytes(buffer, 0x10000);

        // open a MemoryIO on the memory for easier access
        MemoryIO bufferIO(buffer, 0x10000);

        // calculate the offset of the cluster in the buffer
        UINT64 clusterEntryOffset = clusterEntryAddr - DOWN_TO_NEAREST_SECTOR(clusterEntryAddr);

        // loop while still in the bounds of the buffer
        while (clusterEntryOffset < 0x10000)
        {
            // seek to the address of the cluster in the buffer
            bufferIO.SetPosition(clusterEntryOffset);

            // set the cluster chain map entry to the value requested
            if (clusterSizeIs16)
                bufferIO.Write((WORD)clusterChain.at(i));
            else
                bufferIO.Write((DWORD)clusterChain.at(i));

            if (i + 1 == clusterChain.size())
            {
                ++i;
                break;
            }

            // calculate the value of the next cluster entry
            clusterEntryOffset = (part->address + 0x1000 + clusterChain.at(i++) * part->clusterEntrySize) -
                    DOWN_TO_NEAREST_SECTOR(clusterEntryAddr);
        }
        --i;

        // once we're done then Write the block of memory back
        device->SetPosition(DOWN_TO_NEAREST_SECTOR(clusterEntryAddr));
        device->WriteBytes(buffer, 0x10000);
    }

    // flush the device just to be safe
    device->Flush();

    /*for (int i = 0; i < clusterChain.size(); i++)
    {
        device->SetPosition(part->address + 0x1000 + (previousCluster * part->clusterEntrySize));

        if (clusterSizeIs16)
            device->Write((WORD)clusterChain.at(i));
        else
            device->Write((DWORD)clusterChain.at(i));

        previousCluster = clusterChain.at(i);
    }*/
}

void FatxIO::GetConsecutive(std::vector<DWORD> &list, std::vector<Range> &outRanges,
        bool includeNonConsec)
{
    for (size_t i = 0; i < list.size(); i++)
    {
        UINT64 start = i++;
        UINT64 streak = 1;

        while (i < list.size() && list[i] - list[start] == i - start)
        {
            streak++;
            i++;
        }
        i--;

        if (includeNonConsec || streak > 1)
        {
            Range range = { start, streak };
            outRanges.push_back(range);
        }
    }
}

void FatxIO::SaveFile(std::string savePath, void(*progress)(void*, DWORD, DWORD), void *arg)
{
    // Zero-byte FATX files have no cluster chain. Create the local file before attempting to seek
    // or construct read ranges from the (correctly empty) chain.
    if (entry->fileSize == 0)
    {
        FileIO outFile(savePath, true);
        outFile.Close();
        if (progress)
            progress(arg, 1, 1);
        return;
    }

    // get the current position
    UINT64 pos;
    UINT64 originalPos = device->GetPosition();

    // seek to the beggining of the file
    SetPosition(0);

    // calculate stuff
    DWORD bufferSize = (entry->fileSize / 0x10);
    if (bufferSize < 0x10000)
        bufferSize = 0x10000;
    else if (bufferSize > 0x100000)
        bufferSize = 0x100000;

    std::vector<Range> readRanges;
    BYTE *buffer = new BYTE[bufferSize];

    // generate the read ranges
    for (DWORD i = 0; i < entry->clusterChain.size() - 1; i++)
    {
        // calculate cluster's address
        pos = ClusterToOffset(entry->partition, entry->clusterChain.at(i));

        Range range = { pos, 0 };
        do
        {
            range.len += entry->partition->clusterSize;

            i++;
        }
        while ((entry->clusterChain.at(i - 1) + 1) == entry->clusterChain.at(i) &&
                i < (entry->clusterChain.size() - 2) && (range.len + entry->partition->clusterSize) <= bufferSize);
        i--;

        readRanges.push_back(range);
    }

    DWORD finalClusterSize = entry->fileSize % entry->partition->clusterSize;
    UINT64 finalClusterOffset = ClusterToOffset(entry->partition,
            entry->clusterChain.at(entry->clusterChain.size() - 1));
    Range lastRange = { finalClusterOffset , (finalClusterSize == 0) ? entry->partition->clusterSize : finalClusterSize};
    readRanges.push_back(lastRange);

    DWORD modulus = readRanges.size() / 100;
    if (modulus == 0)
        modulus = 1;
    else if (modulus > 3)
        modulus = 3;

    // open the new file
    FileIO outFile(savePath, true);

    // read all the data in
    for (DWORD i = 0; i < readRanges.size(); i++)
    {
        // seek to the beginning of the range
        device->SetPosition(readRanges.at(i).start);

        // get the range from the device
        device->ReadBytes(buffer, readRanges.at(i).len);
        outFile.WriteBytes(buffer, readRanges.at(i).len);

        // update progress if needed
        if (progress && i % modulus == 0)
            progress(arg, i + 1, readRanges.size());
    }

    // make sure it hits the end
    if (progress)
        progress(arg, readRanges.size(), readRanges.size());

    outFile.Flush();
    outFile.Close();

    delete[] buffer;

    device->SetPosition(originalPos);
}

UINT64 FatxIO::ClusterToOffset(Partition *part, DWORD cluster)
{
    return part->clusterStartingAddress + (part->clusterSize * (INT64)(cluster - 1));
}

bool compareRanges(Range a, Range b)
{
    return a.len > b.len;
}
