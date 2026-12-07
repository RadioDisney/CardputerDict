#include "favorites.h"
#include <cassert>
#include <iostream>
int main() {
    favorites::Book book;bool added=false;
    assert(book.toggle("/dictionaries/ecdict.ifo","apple",added) && added);
    assert(book.toggle("/dictionaries/cedict.ifo","苹果",added) && added);
    assert(book.toggle("@wiki","苹果",added) && added);
    assert(book.entries[0].source=="@wiki" && book.entries[1].word=="苹果" && book.entries[2].word=="apple");
    const auto bytes=book.encode();favorites::Book restored;assert(restored.decode(bytes));assert(restored.revision==3 && restored.entries.size()==3);
    assert(restored.toggle("/dictionaries/ecdict.ifo","APPLE",added) && !added);
    assert(restored.toggle("/dictionaries/ecdict.ifo","apple",added) && added);
    assert(restored.entries[0].word=="apple" && restored.entries[0].added==5);
    for(size_t at=0;at<bytes.size();++at) {auto bad=bytes;bad[at]^=1;const auto revision=restored.revision;assert(!restored.decode(bad));assert(restored.revision==revision);}
    for(size_t n=0;n<bytes.size();++n)assert(!restored.decode(std::vector<uint8_t>(bytes.begin(),bytes.begin()+n)));
    assert(!restored.toggle("/dictionaries/../secret.ifo","x",added));assert(!restored.toggle("@wiki","bad\nword",added));
    favorites::Book full;
    for(size_t i=0;i<favorites::kMaxEntries;++i)assert(full.toggle("@demo",std::to_string(i),added));
    assert(!full.toggle("@demo","overflow",added));assert(full.toggle("@demo","1",added) && !added);
    assert(full.toggle("@demo","overflow",added));assert(full.entries.front().word=="overflow");
    assert(restored.toggle("@wiki","苹果",added) && !added);
    favorites::Book round;assert(round.decode(restored.encode()));assert(round.entries[0].word=="apple");
    favorites::Book custom;
    assert(custom.toggle("/dictionaries/自定义词典.ifo","test",added));
    favorites::Book customRestored;assert(customRestored.decode(custom.encode()));
    assert(customRestored.entries.front().source=="/dictionaries/自定义词典.ifo");
    favorites::Book longWords;
    for(size_t i=0;i<256;++i) {
        const auto before=longWords.revision;
        if(!longWords.toggle("@wiki",std::string(740,'x')+std::to_string(i),added)) {
            assert(longWords.bytes()<=favorites::kMaxBytes && longWords.revision==before);
            assert(longWords.entries.size()<favorites::kMaxEntries);break;
        }
    }
    favorites::Book empty;assert(empty.toggle("@demo","one",added));assert(empty.toggle("@demo","one",added) && !added);
    favorites::Book emptyRestored;assert(emptyRestored.decode(empty.encode()) && emptyRestored.entries.empty() && emptyRestored.revision==2);
    std::cout<<"Favorites passed: newest-first persistent ordering, distinct sources, casefold duplicates, re-add moves first, CRC/truncation rejection without mutation, limits.\n";
}
