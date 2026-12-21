#pragma once
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include "Fatx/FatxDrive.h"

struct WorkspaceImage : DeviceIO {
    explicit WorkspaceImage(std::string path):DeviceIO(path) {}
    UINT64 Length() override { return 0x410000; }
};
static void createImage(const std::string &name) {
    std::vector<BYTE> bytes(0x410000);
    auto put=[&](size_t pos,DWORD word){
        for(int i=3;i>=0;--i) { bytes[pos+i]=BYTE(word); word>>=8; }
    };
    put(0,2<<16);
    put(4,(1525<<16)+1);
    put(8,128);
    put(12,8192);
    put(16,64);
    put(0x10000,FATX_MAGIC);
    put(0x10008,8);
    put(0x1000c,1);
    put(0x11000,0xffff'ffff);
    memset(bytes.data()+0x12000,0xff,4096);
    std::ofstream f(name,std::ios::binary);
    f.write(reinterpret_cast<char*>(bytes.data()),bytes.size());
    assert(f.good());
}
