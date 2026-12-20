#include "recent_history.h"
#include <cassert>
#include <iostream>
int main() {
    recent::ListState list;
    assert(!list.visible(true));
    assert(!list.reveal(false,true,2) && !list.visible(true));
    assert(!list.reveal(true,false,2) && !list.visible(true));
    assert(!list.reveal(true,true,0) && !list.visible(true));
    assert(list.reveal(true,true,2) && list.visible(true));
    assert(!list.reveal(true,true,2));
    assert(!list.visible(false));
    list.hide();
    assert(!list.visible(true));
    assert(list.reveal(true,true,1) && list.visible(true));
    list.hide();
    assert(!list.visible(true));
    recent::History history;
    assert(history.words("@demo").empty());
    assert(history.record("@demo","apple"));
    assert(history.record("@demo","banana"));
    assert(history.record("@wiki","苹果"));
    assert((history.words("@demo")==std::vector<std::string>{"banana","apple"}));
    assert((history.words("@wiki")==std::vector<std::string>{"苹果"}));
    assert(history.record("@demo","APPLE"));
    assert((history.words("@demo")==std::vector<std::string>{"APPLE","banana"}));
    assert(history.record("/dictionaries/ecdict.ifo","apple"));
    assert((history.words("/dictionaries/ecdict.ifo")==std::vector<std::string>{"apple"}));
    assert(history.words("/dictionaries/cedict.ifo").empty());
    const auto before=history.words("@demo");
    assert(!history.record("@demo",""));
    assert(!history.record("@demo",std::string(769,'a')));
    assert(!history.record("","apple"));
    assert(history.words("@demo")==before);
    recent::History full;
    for(size_t i=0;i<recent::kMaxEntries;++i)assert(full.record("@demo",std::to_string(i)));
    assert(full.record("@demo","0"));
    assert(full.words("@demo").size()==recent::kMaxEntries && full.words("@demo").front()=="0");
    assert(full.record("@wiki","newest"));
    const auto remaining=full.words("@demo");
    assert(remaining.size()==recent::kMaxEntries-1 && remaining.front()=="0");
    assert(std::find(remaining.begin(),remaining.end(),"1")==remaining.end());
    assert(recent::History().words("@demo").empty());
    std::cout<<"Recent history passed.\n";
}
