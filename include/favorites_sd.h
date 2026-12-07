#pragma once
#include "favorites.h"
#include <SD.h>

namespace favorites {
class SdStore {
public:
    Book book;
    bool ready=false,recovered=false;
    int active=-1;
    static const char* path(int slot) {return slot?"/favorites/b.bin":"/favorites/a.bin";}
    bool load(bool mounted) {
        book={};ready=recovered=false;active=-1;if(!mounted)return false;
        bool present=false,invalid=false;
        bool valid[2]={false,false};uint64_t revision[2]={0,0};
        // Check both snapshots with a small buffer before allocating a book;
        // never retain two decoded collections plus two serialized images.
        for(int slot=0;slot<2;++slot) {
            if(!SD.exists(path(slot)))continue;present=true;
            File file=SD.open(path(slot),FILE_READ);uint8_t header[kHeaderBytes];
            if(!file || file.isDirectory() || file.size()<kHeaderBytes || file.size()>kMaxBytes ||
               file.read(header,sizeof(header))!=sizeof(header) || memcmp(header,"CPFAV01\0",8) ||
               dict::little32(header+20)!=file.size() || dict::little32(header+16)>kMaxEntries ||
               dict::little32(header+28)!=~dict::crc32(header,28)) {invalid=true;continue;}
            uint32_t crc=0xffffffffu;uint8_t buffer[512];size_t read=kHeaderBytes;
            while(file.available()) {const size_t n=file.read(buffer,sizeof(buffer));if(!n)break;crc=dict::crc32(buffer,n,crc);read+=n;}
            valid[slot]=read==file.size() && ~crc==dict::little32(header+24);
            revision[slot]=le64(header+8);if(!valid[slot])invalid=true;
        }
        const int preferred=valid[1] && (!valid[0] || revision[1]>revision[0])?1:0;
        for(const int slot:{preferred,1-preferred}) {
            if(!valid[slot])continue;
            File file=SD.open(path(slot),FILE_READ);if(!file || file.size()>kMaxBytes) {invalid=true;continue;}
            std::vector<uint8_t> bytes(file.size());
            if(file.read(bytes.data(),bytes.size())!=bytes.size() || !book.decode(bytes)) {invalid=true;continue;}
            active=slot;break;
        }
        ready=active>=0 || !present;recovered=ready && invalid;return ready;
    }

    bool save(Book&& next) {
        if(!ready)return false;
        if(!SD.exists("/favorites") && !SD.mkdir("/favorites"))return false;
        const auto bytes=next.encode();if(bytes.empty())return false;
        const int slot=active==0?1:0;
        File file=SD.open(path(slot),FILE_WRITE);
        if(!file || file.isDirectory())return false;
        const bool written=file.write(bytes.data(),bytes.size())==bytes.size();file.flush();file.close();if(!written)return false;
        File verify=SD.open(path(slot),FILE_READ);if(!verify || verify.size()!=bytes.size())return false;
        uint8_t buffer[512];
        for(size_t at=0;at<bytes.size();at+=sizeof(buffer)) {
            const size_t n=std::min(sizeof(buffer),bytes.size()-at);
            if(verify.read(buffer,n)!=n || memcmp(buffer,bytes.data()+at,n))return false;
        }
        verify.close();book=std::move(next);active=slot;recovered=false;return true;
    }
};
} // namespace favorites
