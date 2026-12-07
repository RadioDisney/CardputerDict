#pragma once
#include "dict_core.h"
#include <string>
#include <vector>

namespace favorites {
constexpr size_t kMaxEntries=256,kMaxBytes=32768,kHeaderBytes=32;
struct Entry { std::string source,word;uint64_t added=0; };
inline bool validSource(const std::string& source) {
    if(source=="@wiki" || source=="@demo")return true;
    const std::string prefix="/dictionaries/";
    if(source.size()<=prefix.size()+4 || source.size()>255 || source.rfind(prefix,0)!=0 || source.substr(source.size()-4)!=".ifo")return false;
    const auto stem=source.substr(prefix.size(),source.size()-prefix.size()-4);
    return stem!="." && stem!=".." && std::none_of(stem.begin(),stem.end(),[](char c){
        return c=='/' || c=='\\' || uint8_t(c)<32 || uint8_t(c)==127;
    });
}
inline bool validWord(const std::string& word) {
    return !word.empty() && word.size()<=768 && std::none_of(word.begin(),word.end(),[](char c){return uint8_t(c)<32 || uint8_t(c)==127;});
}
inline uint64_t le64(const uint8_t* p) {return uint64_t(dict::little32(p)) | (uint64_t(dict::little32(p+4))<<32);}
inline void put64(uint8_t* p,uint64_t value) {dict::putLittle32(p,uint32_t(value));dict::putLittle32(p+4,uint32_t(value>>32));}
struct Book {
    uint64_t revision=0;
    std::vector<Entry> entries;
    size_t bytes() const {size_t result=kHeaderBytes;for(const auto& e:entries)result+=12+e.source.size()+e.word.size();return result;}
    int find(const std::string& source,const std::string& word) const {
        for(size_t i=0;i<entries.size();++i)if(entries[i].source==source && dict::compare(entries[i].word,word)==0)return int(i);
        return -1;
    }
    bool toggle(const std::string& source,const std::string& word,bool& added) {
        if(!validSource(source) || !validWord(word) || revision==UINT64_MAX)return false;
        const int existing=find(source,word);
        if(existing>=0) {entries.erase(entries.begin()+existing);++revision;added=false;return true;}
        if(entries.size()>=kMaxEntries || bytes()+12+source.size()+word.size()>kMaxBytes)return false;
        entries.insert(entries.begin(),{source,word,++revision});added=true;return true;
    }
    std::vector<uint8_t> encode() const {
        if(entries.size()>kMaxEntries || bytes()>kMaxBytes)return {};
        std::vector<uint8_t> out(bytes(),0);memcpy(out.data(),"CPFAV01",7);
        put64(out.data()+8,revision);dict::putLittle32(out.data()+16,uint32_t(entries.size()));dict::putLittle32(out.data()+20,uint32_t(out.size()));
        size_t at=kHeaderBytes;
        for(const auto& e:entries) {
            put64(out.data()+at,e.added);out[at+8]=e.source.size()&255;out[at+9]=(e.source.size()>>8)&255;
            out[at+10]=e.word.size()&255;out[at+11]=(e.word.size()>>8)&255;at+=12;
            memcpy(out.data()+at,e.source.data(),e.source.size());at+=e.source.size();memcpy(out.data()+at,e.word.data(),e.word.size());at+=e.word.size();
        }
        dict::putLittle32(out.data()+24,~dict::crc32(out.data()+kHeaderBytes,out.size()-kHeaderBytes));
        dict::putLittle32(out.data()+28,~dict::crc32(out.data(),28));return out;
    }
    bool decode(const std::vector<uint8_t>& data) {
        if(data.size()<kHeaderBytes || data.size()>kMaxBytes || memcmp(data.data(),"CPFAV01\0",8) ||
           dict::little32(data.data()+20)!=data.size() || dict::little32(data.data()+16)>kMaxEntries ||
           dict::little32(data.data()+28)!=~dict::crc32(data.data(),28) ||
           dict::little32(data.data()+24)!=~dict::crc32(data.data()+kHeaderBytes,data.size()-kHeaderBytes))return false;
        Book next;next.revision=le64(data.data()+8);size_t at=kHeaderBytes;
        for(size_t i=0;i<dict::little32(data.data()+16);++i) {
            if(at+12>data.size())return false;
            Entry e;e.added=le64(data.data()+at);
            const size_t sourceBytes=data[at+8]+(size_t(data[at+9])<<8),wordBytes=data[at+10]+(size_t(data[at+11])<<8);at+=12;
            if(sourceBytes>255 || wordBytes>768 || at+sourceBytes+wordBytes>data.size())return false;
            e.source.assign(reinterpret_cast<const char*>(data.data()+at),sourceBytes);at+=sourceBytes;
            e.word.assign(reinterpret_cast<const char*>(data.data()+at),wordBytes);at+=wordBytes;
            if(!validSource(e.source) || !validWord(e.word) || !e.added || e.added>next.revision ||
               (!next.entries.empty() && e.added>=next.entries.back().added) || next.find(e.source,e.word)>=0)return false;
            next.entries.push_back(std::move(e));
        }
        if(at!=data.size())return false;*this=std::move(next);return true;
    }
};
} // namespace favorites
