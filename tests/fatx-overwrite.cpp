// Regression fixture: only an ordinary scratch file, never a physical disk.
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include "IO/FatxIO.h"

constexpr DWORD unitBytes = 4096;
constexpr DWORD dataStart = 0x20000;
constexpr DWORD imageBytes = dataStart + 1024 * unitBytes;
constexpr DWORD recordAddress = dataStart + 64;

struct Image : DeviceIO {
    int fault = 0;
    Image() : DeviceIO(std::string("overwrite-test.img")) {}
    ~Image() { Close(); }
    UINT64 Length() override { return imageBytes; }
    void WriteBytes(BYTE *p, DWORD n) override {
        const auto at = GetPosition();
        if ((fault == 1 && at > dataStart) || (fault == 2 && at == 4096)) {
            fault = 0;
            throw std::string("injected write error");
        }
        DeviceIO::WriteBytes(p, n);
        if (fault == 3 && at == dataStart) {
            fault = 0;
            throw std::string("injected commit failure after write");
        }
    }
    void ReadBytes(BYTE *p, DWORD n) override {
        const auto at = GetPosition();
        DeviceIO::ReadBytes(p, n);
        if (fault == 4 && at > dataStart) { fault = 0; p[0] ^= 1; }
    }
};

void run(DWORD width, DWORD oldSize, DWORD size, int fault) {
    const DWORD end = width == 2 ? 0xffffu : 0xffffffffu;
    Partition part{};
    part.clusterEntrySize = width;
    part.rootDirectoryCluster = 1;
    part.clusterCount = 1024;
    part.clusterSize = unitBytes;
    part.clusterStartingAddress = dataStart;
    part.freeSpaceScanned = true;
    part.freeClusterRanges = {{10,2},{20,3},{40,600}};
    part.freeClusterCount = fault == 5 ? 0 : 605;
    FatxFileEntry entry{};
    entry.partition=&part;
    entry.name="test.cfg";
    entry.nameLen=8;
    entry.address=recordAddress;
    entry.fileSize=oldSize;
    entry.startingCluster=oldSize ? 2 : 0;
    std::vector<BYTE> initial(imageBytes,0);
    auto put=[&](DWORD at, DWORD value, DWORD n=4) {
        while (n) { initial[at + --n] = value & 255; value >>= 8; }
    };
    initial[dataStart]=0x77;
    initial[recordAddress]=8;
    memcpy(&initial[recordAddress+2],"test.cfg",8);
    put(recordAddress+44,entry.startingCluster);
    put(recordAddress+48,oldSize);
    put(recordAddress+52,0x12345678);
    put(recordAddress+60,0x12345679);
    put(4096 + width,end,width);
    for (DWORD i=0; i*unitBytes<oldSize; ++i) {
        entry.clusterChain.push_back(i+2);
        put(4096+(i+2)*width,(i+1)*unitBytes<oldSize ? i+3 : end,width);
    }
    memset(&initial[dataStart+unitBytes],0x5a,oldSize);
    std::ofstream("overwrite-test.img",std::ios::binary).write((char*)initial.data(),imageBytes);
    std::vector<BYTE> bytes(size+1);
    for (DWORD i=0; i<size; ++i) bytes[i]=BYTE(i*37+9);
    std::ofstream("payload.bin",std::ios::binary).write((char*)bytes.data(),size);
    {
        Image disk;
        FatxIO stream(&disk,&entry);
        disk.fault=fault;
        bool failed=false;
        try { stream.ReplaceFile("payload.bin"); }
        catch(const std::string &error) {
            if (!fault) throw;
            failed=true;
        }
        assert(failed == (fault!=0));
        if (fault && fault!=5) assert(!disk.fault);
    }
    std::ifstream pc("payload.bin",std::ios::binary | std::ios::ate);
    assert(pc && pc.tellg()==std::streamoff(size));
    pc.seekg(0);
    std::vector<BYTE> original(size+1);
    assert(pc.read((char*)original.data(),size));
    assert(original==bytes);
    std::vector<BYTE> actual(imageBytes);
    assert(std::ifstream("overwrite-test.img",std::ios::binary).read((char*)actual.data(),imageBytes));
    auto get=[&](DWORD at,DWORD n=4) {
        DWORD value=0;
        for(DWORD j=0;j<n;j++) value=(value<<8)|actual.at(at+j);
        return value;
    };
    if (fault) {
        assert(entry.lastWriteDate==0);
        assert(!memcmp(initial.data(),actual.data(),dataStart+unitBytes+oldSize));
        assert(entry.fileSize==oldSize && entry.startingCluster==2);
        return;
    }
    assert(actual[dataStart]==0x77);
    assert(get(recordAddress+52)==0x12345678 && get(recordAddress+60)==0x12345679);
    assert(get(recordAddress+56)!=0 && get(recordAddress+56)==entry.lastWriteDate);
    assert(get(recordAddress+48)==size && entry.fileSize==size);
    DWORD cluster=get(recordAddress+44);
    assert(cluster==entry.startingCluster);
    if(!size) assert(!cluster);
    for(DWORD offset=0;offset<size;offset+=unitBytes) {
        assert(cluster>=10 && cluster<1024);
        const DWORD amount=(std::min)(size-offset,unitBytes);
        assert(!memcmp(&actual[dataStart+(cluster-1)*unitBytes], &bytes[offset],amount));
        cluster=get(4096+cluster*width,width);
    }
    if(size) assert(cluster==end);
    for(DWORD i=0;i*unitBytes<oldSize;++i) assert(!get(4096+(i+2)*width,width));
    assert(part.freeClusterCount==605+(oldSize+4095)/4096-(size+4095)/4096);
}
int main() {
    try {
        for (DWORD width : {2u,4u}) {
            for(DWORD size : {0u,1u,511u,512u,513u,4096u,9000u,24000u,601u*4096+5})
                run(width,9000,size,0);
            run(width,12393,12428,0);
            run(width,12428,12428,0);
            run(width,12428,12393,0);
            run(width,0,8192,0);
            for(int fault=1; fault<=5; ++fault) run(width,9000,11001,fault);
        }
        std::cout<<"PASS 36 FAT16/FAT32 overwrite and injected failure cases\n";
    } catch(const std::string &e) { std::cerr<<e<<"\n"; return 1; }
}
