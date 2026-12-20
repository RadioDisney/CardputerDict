#pragma once
#include "dict_core.h"
#include <string>
#include <vector>

namespace recent {
constexpr size_t kMaxEntries=32;
struct Entry { std::string source,word; };
struct ListState {
    bool expanded=false;
    bool visible(bool inputEmpty) const {return expanded && inputEmpty;}
    bool reveal(bool down,bool inputEmpty,size_t count) {
        if(expanded || !down || !inputEmpty || !count)return false;
        expanded=true;return true;
    }
    void hide() {expanded=false;}
};
class History {
    std::vector<Entry> entries;
public:
    bool record(const std::string& source,const std::string& word) {
        if(source.empty() || source.size()>255 || word.empty() || word.size()>768)return false;
        const auto existing=std::find_if(entries.begin(),entries.end(),[&](const Entry& entry) {
            return entry.source==source && dict::compare(entry.word,word)==0;
        });
        if(existing!=entries.end())entries.erase(existing);
        entries.insert(entries.begin(),{source,word});
        if(entries.size()>kMaxEntries)entries.pop_back();
        return true;
    }
    std::vector<std::string> words(const std::string& source) const {
        std::vector<std::string> result;
        for(const auto& entry:entries)if(entry.source==source)result.push_back(entry.word);
        return result;
    }
};
} // namespace recent
