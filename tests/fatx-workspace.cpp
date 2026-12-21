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
int main() {
    std::string a="disk-a.img",b="disk-b.img",root="Drive:\\Content";
    std::vector<BYTE> payload(10907);
    for(size_t i=0;i<payload.size();i++) payload[i]=BYTE(i*17);
    try {
        createImage(a); createImage(b);
        std::ofstream("sample.bin",std::ios::binary).write(reinterpret_cast<char*>(payload.data()),payload.size());
        {
            FatxDrive src(new WorkspaceImage(a),FatxHarddrive),dst(new WorkspaceImage(b),FatxHarddrive);
            auto *left=src.GetFileEntry(root),*right=dst.GetFileEntry(root);
            assert(left && right);
            src.GetFreeMemory(left->partition); dst.GetFreeMemory(right->partition);
            src.CreateFolder(left,"Destination");
            src.InjectFile(left,"Track.bin","sample.bin");
            auto *e=src.GetFileEntry(root+"\\track.BIN");
            assert(e && e->fileSize==payload.size());
            auto before=left->partition->freeClusterCount;
            src.MoveEntry(e,src.GetFileEntry(root+"\\Destination"));
            assert(before==left->partition->freeClusterCount);
            assert(!src.GetFileEntry(root+"\\Track.bin"));
            auto *folder=src.GetFileEntry(root+"\\Destination");
            bool blocked=false;
            try { src.MoveEntry(folder,folder); } catch(const std::string&) {blocked=true;}
            assert(blocked);
            auto input=src.GetFatxIO(src.GetFileEntry(root+"\\Destination\\Track.bin"));
            dst.CreateFileX(right,"copy.bin");
            dst.GetFatxIO(dst.GetFileEntry(root+"\\copy.bin")).CopyFrom(input);
        }
        for(auto path:{a,b}) {
            FatxDrive drive(new WorkspaceImage(path),FatxHarddrive);
            auto *e=drive.GetFileEntry(root+(path==a?"\\Destination\\Track.bin":"\\copy.bin"));
            assert(e && e->fileSize==payload.size());
            std::vector<BYTE> bytes(payload.size());
            drive.GetFatxIO(e).ReadBytes(bytes.data(),bytes.size());
            assert(bytes==payload);
        }
        std::cout<<"PASS reopened both FATX images after move and direct copy\n";
    } catch(const std::string &s) {std::cerr<<s<<'\n';return 1;}
}
