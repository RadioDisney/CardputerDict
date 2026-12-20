#include <M5Cardputer.h>
#include <SD.h>
#include <SPI.h>
#include <Preferences.h>
#include "backlight.h"
#include "favorites_sd.h"
#include "recent_history.h"
#include "dict_core.h"
#include "demo_data.h"
#include "pinyin_data.h"
#include "body_font.h"
#include "ime_core.h"
#include "ui_text.h"
#include "pronunciation.h"
#include "audio_paths.h"
#include "key_repeat.h"
#include "keyboard_input.h"
#include "navigation_keys.h"
#include "text_selection.h"
#include "cursor_blink.h"
#include "device_hardware.h"
#include "wiki_sd.h"
#include "dictionary_sources.h"
#include <esp_heap_caps.h>

namespace {
constexpr uint16_t BG = 0x0863, FG = 0xef7d, MUTED = 0x8c92;
constexpr uint16_t ACCENT = 0x4e59, SELECT = 0x1a89, PANEL = 0x1105;
constexpr int kRows = 5;
constexpr int kWordListTop = 43;
constexpr int kWordListLineStep = 17;  // Previous 15-pixel row step plus 2 pixels.
constexpr int kDefinitionTop = 43;
constexpr int kDefinitionBottom = 121;
constexpr int kDefinitionLineGap = 4;
M5Canvas canvas(&M5Cardputer.Display);
bool spriteReady = false;

class SdReader : public dict::Reader {
public:
    File file;
    uint32_t size() const override { return file ? file.size() : 0; }
    size_t readAt(uint32_t offset, uint8_t* buffer, size_t length) override {
        return file && file.seek(offset) ? file.read(buffer, length) : 0;
    }
};
struct SdLexicon {
    SdReader indexFile, bodyFile;
    dict::StarDict dictionary;
    dict::Metadata meta;
    std::string path;
    bool loaded = false;
    bool cacheHit = false, cacheSaved = false;
    uint32_t loadMs = 0;
    void reset() {
        loaded = false;
        cacheHit = cacheSaved = false; loadMs = 0;
        indexFile.file.close(); bodyFile.file.close();
        dictionary = dict::StarDict();
        path.clear(); meta = {};
    }
};
SdLexicon englishLexicon, chineseLexicon, otherLexicon, pinyinLexicon;
SdLexicon* activeLexicon = nullptr;
wiki::SdArchive wikiStorage;
wiki::Pager wikiPager;
std::vector<wiki::Entry> wikiMatches;
bool wikiMode = false;
std::string dictionaryMode=dictionaries::kEnglish;
std::string wikiMessage;
dict::StarDict& dictionary() { return activeLexicon->dictionary; }
std::vector<std::string> dictionaryPaths;
std::vector<dict::Entry> matches;
std::vector<size_t> demoMatches;
ime::State composer;
std::string& composition = composer.input;
std::vector<std::string>& candidates = composer.candidates;
int& candidatePage = composer.page;
std::string query, definition, headword;
std::string sourceName = "内置演示", statusMessage;
std::vector<std::string> lines;
std::vector<textsel::Span> definitionSpans;
textsel::Selection textSelection;
std::string selectionNotice;
CursorBlink selectionBlink;
bool selectionLookupQueued=false,selectionLookupShown=false;
uint32_t selectionLookupQueuedMs=0,selectionLookupShownMs=0,lookupInputCutoff=0;
bool discardLookupInput=false;
KeyRepeat directionRepeats[4];
uint32_t directionRepeatEvents=0;
int selected = 0, definitionPage = 0, activeDictionary = -1;
bool sdMounted = false, usingSd = false, pinyin = false, dirty = true;
uint32_t sdFrequency = 0;
bool sdDirectoriesReady = false;
KeyRepeat backspaceRepeat;
bool searchPending = false;
uint32_t searchAt = 0;
uint32_t bootReadyMs = 0;
uint32_t audioNoticeUntil = 0;
uint8_t brightnessLevel=backlight::kDefaultLevel;
uint32_t brightnessNoticeUntil=0;
bool brightnessSaved=true;
bool audioIndexesSuspended = false;
std::string audioRestorePath, wifiSsid, wifiPassword, wifiError;
int wifiField = 0;
enum class Page { Search, Definition, Help, Wifi, Favorites };
Page page = Page::Search;
Page wifiReturnPage = Page::Search;
favorites::SdStore favoriteStore;
Page favoritesReturnPage=Page::Search;
int favoriteSelected=0;
bool favoriteReaderActive=false;
std::string favoriteReaderSource,favoriteReaderWord;
std::string favoriteNotice;
uint32_t favoriteNoticeUntil=0;
recent::History recentHistory;
recent::ListState recentList;
std::vector<std::string> recentMatches;

M5GFX& screen() { return M5Cardputer.Display; }
void loadBrightness() {
    Preferences preferences;
    if(preferences.begin("carddict-ui",false)) {
        const bool hasLevel=preferences.isKey("bl-level2");
        const auto stored=preferences.getUChar("bl-level2",backlight::kDefaultLevel);
        brightnessLevel=hasLevel?backlight::clampLevel(stored):
            preferences.isKey("bl-level")?backlight::fromLegacyLevel(preferences.getUChar("bl-level",14)):
            preferences.isKey("brightness")?backlight::fromPercent(preferences.getUChar("brightness",60)):
            backlight::kDefaultLevel;
        // Keep actual brightness when migrating the earlier, darker 16-step
        // curve. Its 8/16 (28) is now the new 1/16; older percentages migrate too.
        if(!hasLevel || stored!=brightnessLevel)
            brightnessSaved=preferences.putUChar("bl-level2",brightnessLevel)==1;
        preferences.end();
    } else brightnessSaved=false;
    screen().setBrightness(backlight::pwm(brightnessLevel));
}

void changeBrightness(int direction) {
    const auto next=backlight::adjust(brightnessLevel,direction);
    if(next!=brightnessLevel || !brightnessSaved) {
        brightnessLevel=next;screen().setBrightness(backlight::pwm(brightnessLevel));
        Preferences preferences;
        brightnessSaved=preferences.begin("carddict-ui",false);
        if(brightnessSaved) {
            brightnessSaved=preferences.putUChar("bl-level2",brightnessLevel)==1;
            preferences.end();
        }
    }
    brightnessNoticeUntil=millis()+2500;dirty=true;
    Serial.printf("BACKLIGHT level=%u levels=16 pwm=%u saved=%d\n",brightnessLevel,screen().getBrightness(),brightnessSaved);
}

bool loadLexicon(SdLexicon& lexicon, const std::string& path, bool rebuild = false);
void switchDirection(bool chinese);
void enterWiki();
void nextDictionary(int step=1);
std::string sourceId() {return wikiMode ? dictionaries::kWiki : dictionaryMode;}
std::string favoriteSource() {return wikiMode?"@wiki":usingSd?sourceId():"@demo";}

const char* sourceDirection() {
    const auto id=sourceId();
    return wikiMode?"wiki":id==dictionaries::kEnglish?"en-zh":id==dictionaries::kChinese?"zh-en":pinyin?"zh-en":"en-zh";
}
bool showingRecent() {return recentList.visible(query.empty() && composition.empty());}
size_t resultCount() {return showingRecent() ? recentMatches.size() : wikiMode ? wikiMatches.size() : usingSd ? matches.size() : demoMatches.size();}
std::string resultWord(size_t i) {return showingRecent() ? recentMatches[i] : wikiMode ? wikiMatches[i].title : usingSd ? matches[i].word : std::string(kDemo[demoMatches[i]].word);}
void render();

void suppressDirectionRepeats() {
    const auto held=keyboard::heldKeys();
    for(size_t i=0;i<keyboard::kDirectionKeyIds.size();++i)
        directionRepeats[i].update(millis(),held & (uint64_t(1)<<keyboard::kDirectionKeyIds[i]),false);
}

void cancelTextSelection() {
    textSelection.cancel();selectionBlink.hide();selectionNotice.clear();
    selectionLookupQueued=selectionLookupShown=false;
}

void printAt(const std::string& text, int x, int y, uint16_t color = FG) {
    canvas.setTextColor(color);
    ui::printText(canvas, text, x, y);
}

int textWidth(const std::string& text) { return ui::textWidth(canvas, text); }

void printScreenAt(std::string text, int x, int y) {
    while (!text.empty() && ui::textWidth(screen(), text) > screen().width() - x - 4) dict::popUtf8(text);
    ui::printText(screen(), text, x, y);
}

std::string fitEnd(std::string text, int width) {
    while (!text.empty() && textWidth(text) > width) dict::popUtf8(text);
    return text;
}

std::string fitTail(std::string text, int width) {
    while (!text.empty() && textWidth(text) > width)
        text.erase(0, dict::utf8Length(uint8_t(text[0])));
    return text;
}

// Only UI hints use this renderer; dictionary and article text keep their
// original colors. Keep spacing continuous across color boundaries.
void printHintAt(const std::string& text, int x, int y, int width=230) {
    static const char* const keys[] = {
        "Ctrl+方向键", "Ctrl+方向", "Ctrl+Space", "Shift+Tab", "Fn+退格",
        "Ctrl+F", "Ctrl+D", "Fn+B", "Fn+[", "Fn+]", "Fn+P", "Fn+W", "Fn+R", "Fn+H", "Fn+=", "Fn+-",
        "Enter", "Backspace", "Tab", "方向键", "下键", "空格/数字", "空格", "数字", "左右", "上下", "Fn", "`"
    };
    const auto visible=fitEnd(text,width);
    canvas.setCursor(x,y);
    int previousSpacing=0;bool havePrevious=false;
    size_t keyEnd=0;
    for(size_t pos=0;pos<visible.size();) {
        if(pos>=keyEnd)for(const auto* key:keys) {
            const size_t length=strlen(key);
            if(visible.compare(pos,length,key)==0) {keyEnd=pos+length;break;}
        }
        const auto character=ui::decode(visible,pos);
        const int spacing=ui::letterSpacing(character.code);
        if(spacing && havePrevious)canvas.setCursor(canvas.getCursorX()+previousSpacing,y);
        canvas.setTextColor(pos<keyEnd?ACCENT:MUTED);
        canvas.print(visible.substr(pos,character.bytes).c_str());
        if(spacing) {previousSpacing=spacing;havePrevious=true;}
        pos+=character.bytes;
    }
}

void paintProgress(uint32_t done, uint32_t total, const char* label="正在建立词库索引") {
    screen().setFont(&kBodyFont);
    screen().setTextColor(FG, BG);
    screen().fillScreen(BG);
    printScreenAt(label, 8, 30);
    printScreenAt(std::to_string(done) + " / " + std::to_string(total), 8, 55);
    screen().drawRect(8, 85, 224, 8, MUTED);
    screen().fillRect(9, 86, total ? uint64_t(done) * 222 / total : 0, 6, ACCENT);
    delay(1);
}

void updateCandidates() {
    composer.resetLayout();
    candidates.clear();
    if (composition.empty()) return;
    const std::string code = ime::normalize(composition);
    if (code.empty()) return;
    if (!pinyinLexicon.loaded && sdMounted && SD.exists("/dictionaries/pinyin.ifo"))
        loadLexicon(pinyinLexicon, "/dictionaries/pinyin.ifo");
    if (pinyinLexicon.loaded) {
        const auto entries = pinyinLexicon.dictionary.suggest(code, 4);
        const bool exact = !entries.empty() && entries[0].word == code;
        for (const auto& entry : entries) {
            if (!dict::startsWith(entry.word, code) || (exact && entry.word != code)) break;
            bool truncated = false, ok = false;
            const auto text = pinyinLexicon.dictionary.definition(entry, truncated, ok);
            if (ok) ime::addLines(candidates, text, exact ? ime::kMaxCandidates : 3);
        }
    }
    size_t lo = 0, hi = kPinyinCount;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (code.compare(kPinyin[mid].code) > 0) lo = mid + 1; else hi = mid;
    }
    if (lo < kPinyinCount && code == kPinyin[lo].code) {
        const std::string chars = kPinyin[lo].candidates;
        for (size_t pos = 0; pos < chars.size(); pos += dict::utf8Length(uint8_t(chars[pos])))
            ime::addUnique(candidates, chars.substr(pos, dict::utf8Length(uint8_t(chars[pos]))));
    }
    if (!query.empty() && !wikiMode && usingSd && activeLexicon) {
        std::vector<std::string> completions;
        for (const auto& entry : dictionary().suggest(query, 32)) {
            if (!dict::startsWith(entry.word, query)) break;
            completions.push_back(entry.word);
        }
        std::stable_partition(candidates.begin(), candidates.end(), [&](const std::string& candidate) {
            return std::find(completions.begin(), completions.end(), query + candidate) != completions.end();
        });
    }
    canvas.setFont(&kCjk16);
    composer.reflow([](const std::string& text) { return textWidth(text); });
}

void refreshMatches() {
    recentList.hide();
    selected = 0;
    matches.clear(); demoMatches.clear(); wikiMatches.clear();recentMatches.clear();
    if (query.empty()) {
        recentMatches=recentHistory.words(favoriteSource());
        searchPending = false; dirty = true; return;
    }
    if (wikiMode) {
        if (wikiStorage.archive.loaded() && !wikiStorage.archive.suggest(query, wikiMatches, kRows)) wikiMessage="百科索引读取失败，Fn+R重载";
    } else if (usingSd) matches = dictionary().suggest(query, kRows);
    else {
        for (size_t i = 0; i < kDemoCount && demoMatches.size() < kRows; ++i)
            if (dict::compare(kDemo[i].word, query) >= 0) demoMatches.push_back(i);
    }
    searchPending = false;
    dirty = true;
}

void scheduleSearch() {
    searchPending = true;
    searchAt = millis() + 100;
    dirty = true;
}

void clearQuery() {
    favoriteReaderActive=false;favoriteReaderSource.clear();favoriteReaderWord.clear();
    cancelTextSelection();suppressDirectionRepeats();
    query.clear(); composition.clear(); candidates.clear();
    composer.resetLayout();
    page = Page::Search;
    refreshMatches();
}

bool writeIndexCache(const std::string& path, const std::vector<uint8_t>& data) {
    const std::string temporary = path + ".tmp";
    // Only disposable derived cache files are replaced; source dictionaries stay intact.
    if (SD.exists(temporary.c_str()) && !SD.remove(temporary.c_str())) return false;
    File output = SD.open(temporary.c_str(), FILE_WRITE);
    if (!output) return false;
    const bool written = output.write(data.data(), data.size()) == data.size();
    output.flush(); output.close();
    if (!written) { SD.remove(temporary.c_str()); return false; }
    File verify = SD.open(temporary.c_str(), FILE_READ);
    bool ok = verify && verify.size() == data.size();
    uint8_t bytes[1024];
    for (size_t pos = 0; ok && pos < data.size(); pos += sizeof(bytes)) {
        const size_t length = std::min(sizeof(bytes), data.size() - pos);
        ok = verify.read(bytes, length) == length && memcmp(bytes, data.data() + pos, length) == 0;
    }
    verify.close();
    if (!ok) { SD.remove(temporary.c_str()); return false; }
    if (SD.exists(path.c_str()) && !SD.remove(path.c_str())) return false;
    return SD.rename(temporary.c_str(), path.c_str());
}

bool loadLexicon(SdLexicon& lexicon, const std::string& ifoPath, bool rebuild) {
    if (!rebuild && lexicon.loaded && lexicon.path == ifoPath) return true;
    const uint32_t started = millis();
    lexicon.reset();
    File ifo = SD.open(ifoPath.c_str(), FILE_READ);
    if (!ifo || ifo.size() > 16384) { statusMessage = "Cannot read .ifo"; return false; }
    std::string source;
    source.reserve(ifo.size());
    while (ifo.available()) source.push_back(char(ifo.read()));
    const uint32_t ifoModified = uint32_t(ifo.getLastWrite());
    ifo.close();
    dict::Metadata meta;
    std::string error;
    if (!dict::parseMetadata(source, meta, error)) { statusMessage = error; return false; }
    const size_t anchorBytes = ((meta.count + dict::kStride - 1) / dict::kStride) * sizeof(uint32_t);
    const size_t needed = anchorBytes + 16384;
    if (ESP.getFreeHeap() < needed) { statusMessage = "Not enough RAM for dictionary index"; return false; }
    const auto prefix = ifoPath.substr(0, ifoPath.size() - 4);
    lexicon.indexFile.file = SD.open((prefix + ".idx").c_str(), FILE_READ);
    lexicon.bodyFile.file = SD.open((prefix + ".dict").c_str(), FILE_READ);
    if (!lexicon.indexFile.file || !lexicon.bodyFile.file) { statusMessage = "Need .idx and uncompressed .dict"; lexicon.reset(); return false; }
    dict::CacheIdentity identity;
    identity.ifoCrc = ~dict::crc32(reinterpret_cast<const uint8_t*>(source.data()), source.size());
    identity.ifoModified = ifoModified;
    identity.indexModified = uint32_t(lexicon.indexFile.file.getLastWrite());
    identity.bodyModified = uint32_t(lexicon.bodyFile.file.getLastWrite());
    const bool identified = dict::sampleCrc(lexicon.indexFile, identity.indexSampleCrc) &&
                            dict::sampleCrc(lexicon.bodyFile, identity.bodySampleCrc);
    const std::string cachePath = prefix + ".cidx";
    if (!rebuild && identified) {
        SdReader cached;
        cached.file = SD.open(cachePath.c_str(), FILE_READ);
        if (cached.file) {
            lexicon.cacheHit = lexicon.dictionary.restoreIndex(lexicon.indexFile, lexicon.bodyFile, meta, identity, cached, error);
            if (!lexicon.cacheHit) Serial.printf("Index cache rejected %s: %s\n", ifoPath.c_str(), error.c_str());
        }
    }
    uint32_t lastDraw = 0;
    if (!lexicon.cacheHit && !lexicon.dictionary.open(lexicon.indexFile, lexicon.bodyFile, meta, error, [&](uint32_t done, uint32_t total) {
        delay(1);
        if (done == total || millis() - lastDraw >= 250) {
            paintProgress(done, total);
            lastDraw = millis();
        }
    })) {
        statusMessage = error;
        Serial.printf("Dictionary error: %s\n", error.c_str());
        lexicon.reset();
        return false;
    }
    if (!lexicon.cacheHit && identified && heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) > anchorBytes + dict::kCacheHeaderBytes + 4096) {
        const auto serialized = lexicon.dictionary.serializeIndex(identity);
        lexicon.cacheSaved = !serialized.empty() && writeIndexCache(cachePath, serialized);
        if (!lexicon.cacheSaved) Serial.printf("Index cache save failed %s; dictionary usable\n", ifoPath.c_str());
    }
    lexicon.path = ifoPath; lexicon.meta = meta; lexicon.loaded = true;
    lexicon.loadMs = millis() - started;
    Serial.printf("INDEX %s mode=%s ms=%lu bytes=%u saved=%d\n", ifoPath.c_str(), lexicon.cacheHit ? "cache" : "scan",
                  (unsigned long)lexicon.loadMs, unsigned(dict::kCacheHeaderBytes + lexicon.dictionary.indexRamBytes()), lexicon.cacheSaved);
    Serial.printf("Loaded %s: %lu headwords, %u sparse index bytes\n", meta.name.c_str(),
                  (unsigned long)lexicon.dictionary.count(), unsigned(lexicon.dictionary.indexRamBytes()));
    return true;
}

bool loadDictionary(const std::string& path, bool rebuild = false) {
    SdLexicon* slot = path == "/dictionaries/ecdict.ifo" ? &englishLexicon :
                      path == "/dictionaries/cedict.ifo" ? &chineseLexicon : &otherLexicon;
    if (!loadLexicon(*slot, path, rebuild)) return false;
    activeLexicon = slot;dictionaryMode=path;
    sourceName = slot->meta.name;
    usingSd = true; statusMessage.clear();
    const auto found = std::find(dictionaryPaths.begin(), dictionaryPaths.end(), path);
    activeDictionary = found == dictionaryPaths.end() ? -1 : int(found - dictionaryPaths.begin());
    return true;
}

void switchDirection(bool chinese) {
    if (!wikiMode) dictionaryMode=chinese?dictionaries::kChinese:dictionaries::kEnglish;
    pinyin = chinese;
    if (wikiMode) {
        if (chinese && sdMounted && SD.exists("/dictionaries/pinyin.ifo")) loadLexicon(pinyinLexicon,"/dictionaries/pinyin.ifo");
        clearQuery(); return;
    }
    const std::string path = chinese ? "/dictionaries/cedict.ifo" : "/dictionaries/ecdict.ifo";
    if (!sdMounted || !SD.exists(path.c_str()) || !loadDictionary(path)) {
        usingSd = false; activeLexicon = nullptr; activeDictionary = -1; sourceName = "内置演示";
        statusMessage = chinese ? "未安装 cedict 汉英词库" : "未安装 ecdict 英汉词库";
    }
    if (chinese && sdMounted && SD.exists("/dictionaries/pinyin.ifo")) {
        if (!loadLexicon(pinyinLexicon, "/dictionaries/pinyin.ifo"))
            Serial.printf("IME fallback: %s\n", statusMessage.c_str());
    }
    clearQuery();
}

void scanSd(bool rebuild = false) {
    const bool restoreWiki = wikiMode;
    wikiMode=false;wikiStorage.close();wikiMatches.clear();
    usingSd = false;
    activeLexicon = nullptr;
    englishLexicon.reset(); chineseLexicon.reset(); otherLexicon.reset(); pinyinLexicon.reset();
    pinyin = false;dictionaryMode=dictionaries::kEnglish;
    dictionaryPaths.clear(); activeDictionary = -1;
    pronunciation::stop();
    SD.end();
    SPI.end();
    const auto& hardware = device::profile();
    pinMode(hardware.sdCs, OUTPUT); digitalWrite(hardware.sdCs, HIGH);
    SPI.begin(hardware.sdSck, hardware.sdMiso, hardware.sdMosi, hardware.sdCs);
    sdMounted = false;
    sdDirectoriesReady = false; sdFrequency = 0;
    // Some cards need an extra initialization attempt after a USB warm reset.
    for (const uint32_t frequency : {10000000u, 4000000u, 1000000u}) {
        delay(100);
        if (SD.begin(hardware.sdCs, SPI, frequency, "/sd", 16, false) && SD.cardType() != CARD_NONE) {
            sdMounted = true;
            sdFrequency = frequency;
            break;
        }
        SD.end();
    }
    if (!sdMounted) {
        sourceName = "内置演示"; statusMessage = "SD 未就绪，使用演示词库";
    } else {
        sdDirectoriesReady = true;
        for (const char* path : {"/dictionaries", "/licenses", "/audio", "/audio/en", "/audio/cache", "/audio/cache/en", "/wikipedia"}) {
            if (!SD.exists(path) && !SD.mkdir(path)) sdDirectoriesReady = false;
        }
        Serial.printf("SD mounted frequency=%lu card_type=%u size_mb=%llu dirs_ready=%d\n", (unsigned long)sdFrequency,
            unsigned(SD.cardType()), (unsigned long long)(SD.cardSize() / (1024 * 1024)), sdDirectoriesReady);
        File dir = SD.open("/dictionaries");
        if (dir && dir.isDirectory()) {
            for (File item = dir.openNextFile(); item; item = dir.openNextFile()) {
                const std::string name = item.name();
                if (!item.isDirectory() && name.size() > 4 && name.substr(name.size() - 4) == ".ifo") {
                    const auto slash = name.find_last_of('/');
                    const auto base = slash == std::string::npos ? name : name.substr(slash + 1);
                    if (base.rfind("._", 0) != 0 && base != "pinyin.ifo") dictionaryPaths.push_back("/dictionaries/" + base);
                }
                item.close();
                if (dictionaryPaths.size() == 16) break;
            }
        }
        dir.close();
        std::sort(dictionaryPaths.begin(), dictionaryPaths.end());
        // Prefer the useful full dictionary over the bundled demonstration.
        auto preferred = std::find(dictionaryPaths.begin(), dictionaryPaths.end(), "/dictionaries/ecdict.ifo");
        if (preferred != dictionaryPaths.end()) std::rotate(dictionaryPaths.begin(), preferred, preferred + 1);
        for(const auto& path:dictionaryPaths) {
            if(loadDictionary(path,rebuild)) {pinyin=path==dictionaries::kChinese;break;}
        }
        if (!usingSd) {
            sourceName = "内置演示";
            if (statusMessage.empty()) statusMessage = "SD 内未找到词库";
        }
    }
    if (rebuild && sdMounted) {
        if (SD.exists("/dictionaries/cedict.ifo")) loadLexicon(chineseLexicon, "/dictionaries/cedict.ifo", true);
        if (SD.exists("/dictionaries/pinyin.ifo")) loadLexicon(pinyinLexicon, "/dictionaries/pinyin.ifo", true);
    }
    favoriteStore.load(sdMounted);
    favoriteSelected=std::max(0,std::min(favoriteSelected,int(favoriteStore.book.entries.size())-1));
    clearQuery();
    if (restoreWiki) enterWiki();
}

void enterWiki() {
    pronunciation::stop();wikiMode=true;pinyin=true;wikiMessage.clear();
    if (!sdMounted || !wikiStorage.open()) wikiMessage="未安装百科，请复制 wikipedia/";
    if (sdMounted && SD.exists("/dictionaries/pinyin.ifo")) loadLexicon(pinyinLexicon,"/dictionaries/pinyin.ifo");
    clearQuery();
}

void nextDictionary(int step) {
    // A reader may have opened a suggestion from a shorter prefix. Carry the
    // actual entry being read; in the search list, keep the entered query.
    const std::string retainedQuery=page==Page::Definition?headword:query;
    const auto order=dictionaries::sources(dictionaryPaths,sdMounted && SD.exists("/wikipedia/wiki.wki"));
    const auto target=dictionaries::advance(order,sourceId(),step);
    if(target==dictionaries::kWiki) enterWiki();
    else {
        pronunciation::stop();wikiMode=false;wikiStorage.close();wikiMessage.clear();dictionaryMode=target;
        if(target==dictionaries::kEnglish || target==dictionaries::kChinese) switchDirection(target==dictionaries::kChinese);
        else {
            pinyin=false;
            if(!loadDictionary(target)) {usingSd=false;activeLexicon=nullptr;sourceName="内置演示";}
            clearQuery();
        }
    }
    query=retainedQuery;
    refreshMatches();
}

void toggleInput() {
    favoriteReaderActive=false;favoriteReaderSource.clear();favoriteReaderWord.clear();
    pinyin=!pinyin;composition.clear();candidates.clear();composer.resetLayout();page=Page::Search;
    if(pinyin && sdMounted && SD.exists("/dictionaries/pinyin.ifo"))loadLexicon(pinyinLexicon,"/dictionaries/pinyin.ifo");
    refreshMatches();
}

int bodyFontHeight() {
    lgfx::FontMetrics metrics = {};
    kBodyFont.getDefaultMetric(&metrics);
    return std::max(1, int(metrics.height));
}

int definitionLineStep() { return bodyFontHeight() + kDefinitionLineGap; }

int definitionRows() {
    return std::max(1, (kDefinitionBottom - kDefinitionTop + kDefinitionLineGap) / definitionLineStep());
}

int definitionPageCount() {
    return std::max(1, int((lines.size() + definitionRows() - 1) / definitionRows()));
}

int wordListRows() {
    const int bottom = composition.empty() ? 121 : 88;
    return std::min(kRows, std::max(1, (bottom - kWordListTop + kWordListLineStep - bodyFontHeight()) / kWordListLineStep));
}

int wordListStart() {
    const int total = int(resultCount());
    const int rows = wordListRows();
    return std::max(0, std::min(selected - rows + 1, std::max(0, total - rows)));
}

void wrapDefinition() {
    lines.clear();definitionSpans.clear();
    canvas.setFont(&kBodyFont);
    std::string current;size_t lineStart=0;
    for (size_t pos = 0; pos < definition.size();) {
        const uint8_t c = uint8_t(definition[pos]);
        if (c == '\r') { ++pos; continue; }
        if (c == '\n') { lines.push_back(current);definitionSpans.push_back({uint32_t(lineStart),uint32_t(pos)});current.clear();++pos;lineStart=pos;continue; }
        const size_t bytes = std::min(dict::utf8Length(c), definition.size() - pos);
        const auto glyph = c == '\t' ? std::string(" ") : definition.substr(pos, bytes);
        pos += bytes;
        if (!current.empty() && textWidth(current + glyph) > 228) {
            lines.push_back(current);definitionSpans.push_back({uint32_t(lineStart),uint32_t(pos-bytes)});current.clear();lineStart=pos-bytes;
        }
        current += glyph;
    }
    if (!current.empty() || lines.empty()) {lines.push_back(current);definitionSpans.push_back({uint32_t(lineStart),uint32_t(definition.size())});}
    definitionPage = 0;
}

void recordRecent(const std::string& word) {
    if(!recentHistory.record(favoriteSource(),word))
        Serial.printf("RECENT_NOTE entry too long or invalid source=%s\n",favoriteSource().c_str());
}

void openSelected() {
    favoriteReaderActive=false;favoriteReaderSource.clear();favoriteReaderWord.clear();
    cancelTextSelection();suppressDirectionRepeats();
    if (searchPending) refreshMatches();
    const bool fromRecent=showingRecent();
    const auto restoreSearchMatches=[fromRecent] {
        if(!fromRecent)return;
        refreshMatches();
        for(size_t i=0;i<resultCount();++i)if(resultWord(i)==query) {selected=int(i);break;}
    };
    if(fromRecent) {
        if(selected<0 || size_t(selected)>=recentMatches.size())return;
        const auto word=recentMatches[size_t(selected)];
        bool found=false;
        if(wikiMode) {
            wiki::Entry entry;
            found=wikiStorage.archive.findExact(word,entry);
            if(found)wikiMatches={std::move(entry)};
        } else if(usingSd) {
            dict::Entry entry;
            found=dictionary().findExact(word,entry);
            if(found)matches={std::move(entry)};
        } else {
            for(size_t i=0;i<kDemoCount;++i)if(word==kDemo[i].word) {
                demoMatches={i};found=true;break;
            }
        }
        if(!found) {
            favoriteNotice="原词条不存在或读取失败，Fn+R重载";
            favoriteNoticeUntil=millis()+2500;
            Serial.printf("RECENT_NOTE entry not found or unreadable word=%s\n",word.c_str());
            dirty=true;return;
        }
        query=word;recentList.hide();selected=0;
    }
    if (wikiMode) {
        if (selected<0 || selected>=int(wikiMatches.size())) return;
        canvas.setFont(&kBodyFont);
        auto article=wikiMatches[selected];
        std::string articleTitle=article.title;
        // Pack text starts with its canonical title and a blank line. Keep the
        // title in the header, leaving all four body rows for article content.
        uint8_t titleBuffer[wiki::kMaxTitleBytes+2];
        const size_t titleBytes=wikiStorage.archive.read(article,0,titleBuffer,std::min(sizeof(titleBuffer),size_t(article.length)));
        const std::string prefix(reinterpret_cast<const char*>(titleBuffer),titleBytes);
        const auto separator=prefix.find("\n\n");
        if (separator!=std::string::npos && separator>0 && separator<=wiki::kMaxTitleBytes && separator+2<article.length) {
            articleTitle=prefix.substr(0,separator);
            canvas.setFont(&kCjk16);const bool titleFits=textWidth(articleTitle)<=228;canvas.setFont(&kBodyFont);
            if (titleFits) {article.offset+=separator+2;article.length-=uint32_t(separator+2);}
        }
        const bool opened=wikiPager.open(wikiStorage.archive,article,228,definitionRows(),
            [](const std::string& text){canvas.setFont(&kBodyFont);return textWidth(text);},
            [](uint32_t done,uint32_t total){
                delay(1);
                if (keyboard::heldKeys() & keyboard::keyBit(0,0)) return false;
                static uint32_t draw=0;
                if (millis()-draw>=250) {paintProgress(done,total,"正在定位百科页面");draw=millis();}
                return true;
            });
        if (!opened) {wikiMessage="百科正文读取失败，Fn+R重载";dirty=true;return;}
        headword=articleTitle;definition.clear();lines.clear();wikiMessage.clear();
        page=Page::Definition;dirty=true;
        recordRecent(wikiMatches[size_t(selected)].title);
        restoreSearchMatches();
        Serial.printf("WIKI_LOOKUP: %s bytes=%lu\n",headword.c_str(),(unsigned long)wikiPager.length());return;
    }
    if (usingSd) {
        if (matches.empty() || selected >= int(matches.size())) return;
        const auto& entry = matches[selected];
        headword = entry.word;
        bool truncated = false, ok = false;
        definition = dictionary().definition(entry, truncated, ok);
        if (!ok) definition = "读取失败。请检查 SD 卡，并按 Fn+R 重新加载。";
        else recordRecent(headword);
        if (truncated) definition += "\n[释义过长，已截断]";
    } else {
        if (demoMatches.empty() || selected >= int(demoMatches.size())) return;
        const auto& entry = kDemo[demoMatches[selected]];
        headword = entry.word; definition = entry.text;
        recordRecent(headword);
    }
    wrapDefinition();
    page = Page::Definition; dirty = true;
    restoreSearchMatches();
    Serial.printf("LOOKUP: %s\n", headword.c_str());
}

std::string favoriteSourceLabel(const std::string& source) {
    if(source=="@wiki")return "百科";
    if(source==dictionaries::kEnglish)return "英汉";
    if(source==dictionaries::kChinese)return "汉英";
    return source=="@demo"?"演示":"词库";
}

void favoriteMessage(const std::string& text) {
    favoriteNotice=text;favoriteNoticeUntil=millis()+2500;dirty=true;
    Serial.printf("FAVORITES_NOTE %s\n",text.c_str());
}

void returnToFavorites() {
    const int found=favoriteStore.book.find(favoriteReaderSource,favoriteReaderWord);
    if(found>=0)favoriteSelected=found;
    favoriteSelected=std::max(0,std::min(favoriteSelected,int(favoriteStore.book.entries.size())-1));
    favoriteReaderActive=false;favoriteReaderSource.clear();favoriteReaderWord.clear();
    cancelTextSelection();suppressDirectionRepeats();
    // One held Backspace returns once, without dismissing the list again.
    backspaceRepeat.update(millis(),keyboard::heldKeys() & keyboard::keyBit(13,0),false);
    favoriteNotice.clear();favoriteNoticeUntil=0;page=Page::Favorites;dirty=true;
}

void toggleFavoritesPage() {
    if(page==Page::Definition && favoriteReaderActive) {returnToFavorites();return;}
    cancelTextSelection();suppressDirectionRepeats();favoriteNotice.clear();favoriteNoticeUntil=0;
    if(page==Page::Favorites)page=favoritesReturnPage;
    else {favoritesReturnPage=page==Page::Definition?Page::Definition:Page::Search;page=Page::Favorites;
        favoriteSelected=0;
        if(favoriteStore.recovered)favoriteMessage("已从备用文件恢复收藏");
    }
    dirty=true;
}

void toggleFavorite() {
    if(!sdMounted) {favoriteMessage("收藏需要插入SD卡");return;}
    if(!favoriteStore.ready) {favoriteMessage("收藏文件损坏，Fn+R重载");return;}
    std::string word,source;
    if(page==Page::Favorites) {
        if(favoriteStore.book.entries.empty()) {favoriteMessage("收藏夹为空");return;}
        const auto& entry=favoriteStore.book.entries[size_t(favoriteSelected)];word=entry.word;source=entry.source;
    } else if(page==Page::Definition) {word=headword;source=favoriteSource();}
    else if(page==Page::Search && composition.empty()) {
        if(searchPending)refreshMatches();
        if(selected>=0 && size_t(selected)<resultCount()) {word=resultWord(size_t(selected));source=favoriteSource();}
    }
    if(word.empty()) {favoriteMessage("请先选择词条再收藏");return;}
    const size_t bytes=favoriteStore.book.bytes();
    if(ESP.getFreeHeap()<bytes*3+favoriteStore.book.entries.size()*sizeof(favorites::Entry)+8192) {
        favoriteMessage("内存不足，重启后重试");return;
    }
    auto next=favoriteStore.book;bool added=false;
    if(!next.toggle(source,word,added)) {favoriteMessage("收藏夹已满或词条无效");return;}
    if(!favoriteStore.save(std::move(next))) {favoriteMessage("收藏保存失败，请检查SD卡");return;}
    favoriteSelected=std::max(0,std::min(favoriteSelected,int(favoriteStore.book.entries.size())-1));
    favoriteMessage(added?"已收藏，最新在最上面":"已取消收藏");
    Serial.printf("FAVORITES_CHANGE added=%d count=%u revision=%llu source=%s word=%s\n",added,unsigned(favoriteStore.book.entries.size()),
        (unsigned long long)favoriteStore.book.revision,source.c_str(),word.c_str());
}

void openFavorite() {
    if(favoriteStore.book.entries.empty() || favoriteSelected<0 || size_t(favoriteSelected)>=favoriteStore.book.entries.size())return;
    const auto entry=favoriteStore.book.entries[size_t(favoriteSelected)];
    if(!sdMounted || (entry.source!="@wiki" && entry.source!="@demo" && !SD.exists(entry.source.c_str()))) {
        favoriteMessage("原词库未安装，收藏仍保留");return;
    }
    // Once the source changes, an old reading page cannot be restored safely.
    favoritesReturnPage=Page::Search;cancelTextSelection();suppressDirectionRepeats();
    if(entry.source=="@wiki")enterWiki();
    else {
        wikiMode=false;wikiStorage.close();wikiMessage.clear();
        if(entry.source=="@demo") {
            usingSd=false;activeLexicon=nullptr;sourceName="内置演示";dictionaryMode=dictionaries::kEnglish;pinyin=false;clearQuery();
        } else if(entry.source==dictionaries::kEnglish || entry.source==dictionaries::kChinese) switchDirection(entry.source==dictionaries::kChinese);
        else {
            pinyin=false;
            if(!loadDictionary(entry.source)) {page=Page::Favorites;favoriteMessage("词库读取失败，收藏仍保留");return;}
            clearQuery();
        }
    }
    query=entry.word;refreshMatches();
    if(resultCount()==0 || dict::compare(resultWord(0),entry.word)!=0 || favoriteSource()!=entry.source) {
        page=Page::Favorites;favoriteMessage("未找到原词条，收藏仍保留");return;
    }
    page=Page::Search;openSelected();
    if(page!=Page::Definition) {page=Page::Favorites;favoriteMessage("词条读取失败，收藏仍保留");return;}
    favoriteReaderActive=true;favoriteReaderSource=entry.source;favoriteReaderWord=entry.word;
    favoriteNotice.clear();favoriteNoticeUntil=0;
    Serial.printf("FAVORITES_OPEN source=%s word=%s\n",entry.source.c_str(),entry.word.c_str());
}

void chooseCandidate(int number) {
    if (composer.select(number, query)) scheduleSearch();
}

void prepareAudioNetwork() {
    if (audioIndexesSuspended) return;
    audioRestorePath = usingSd && activeLexicon ? activeLexicon->path : "";
    audioIndexesSuspended = true;
    activeLexicon = nullptr; usingSd = false;
    englishLexicon.reset(); chineseLexicon.reset(); pinyinLexicon.reset(); otherLexicon.reset();
}

void restoreAfterAudioNetwork() {
    if (!audioIndexesSuspended || pronunciation::busy()) return;
    audioIndexesSuspended = false;
    const int oldSelected = selected;
    if (!audioRestorePath.empty()) loadDictionary(audioRestorePath);
    audioRestorePath.clear();
    refreshMatches();
    const int count = int(resultCount());
    selected = std::max(0, std::min(oldSelected, std::max(0, count - 1)));
    dirty = true;
}

void openWifiSettings() {
    cancelTextSelection();suppressDirectionRepeats();
    pronunciation::stop(); restoreAfterAudioNetwork();
    wifiReturnPage = page == Page::Wifi ? Page::Search : page;
    wifiSsid = pronunciation::savedSsid(); wifiPassword.clear(); wifiError.clear(); wifiField = 0;
    page = Page::Wifi; dirty = true;
}

void pronounceSelected() {
    if (wikiMode) return;
    if (pronunciation::busy()) { pronunciation::stop(); dirty = true; return; }
    if (page == Page::Help || page == Page::Wifi || !composition.empty()) return;
    std::string value;
    if (page == Page::Definition) value = headword;
    else {
        if (searchPending) refreshMatches();
        if (selected>=0 && size_t(selected)<resultCount()) value = resultWord(size_t(selected));
    }
    pronunciation::request(value, sdMounted);
    dirty = true;
}

void move(int amount) {
    cancelTextSelection();
    if (page == Page::Definition && wikiMode) {
        if (!wikiPager.move(amount)) wikiMessage="读取失败或已取消，Fn+R重载";
    } else if (page == Page::Definition) {
        const int pages = definitionPageCount();
        definitionPage = (definitionPage + amount % pages + pages) % pages;
    } else if (page == Page::Search) {
        if (searchPending) refreshMatches();
        const int total = int(resultCount());
        selected = std::max(0, std::min(std::max(0, total - 1), selected + amount));
    }
    dirty = true;
}

bool readSelectionBytes(textsel::Span span,std::string& text) {
    if(span.end<span.begin)return false;
    const uint32_t size=span.end-span.begin;
    if(size>4096)return false;
    text.assign(size,'\0');
    if(!size)return true;
    if(wikiMode) return wikiStorage.archive.read(wikiPager.entry(),span.begin,reinterpret_cast<uint8_t*>(&text[0]),size)==size;
    if(span.end>definition.size())return false;
    text=definition.substr(span.begin,size);return true;
}

bool selectionRows(std::vector<textsel::Row>& rows) {
    rows.clear();canvas.setFont(&kBodyFont);
    const int count=definitionRows();
    for(int row=0;row<count;++row) {
        textsel::Span span;
        if(wikiMode) {
            if(size_t(row)>=wikiPager.frame().spans.size())break;
            const auto source=wikiPager.frame().spans[row];span={source.begin,source.end};
        } else {
            const size_t at=size_t(definitionPage*count+row);
            if(at>=definitionSpans.size())break;
            span=definitionSpans[at];
        }
        // Existing reader rows are width-limited; reject corrupt geometry
        // without attempting an article-sized allocation.
        if(span.end<span.begin || span.end-span.begin>4096)return false;
        std::string raw;if(!readSelectionBytes(span,raw))return false;
        rows.push_back(textsel::makeRow(raw,span.begin,[](const std::string& glyph){return canvas.textWidth(glyph.c_str());}));
    }
    return !rows.empty();
}

void toggleTextSelection() {
    suppressDirectionRepeats();selectionNotice.clear();
    if(textSelection.active())cancelTextSelection();
    else {
        std::vector<textsel::Row> rows;
        if(!selectionRows(rows) || !textSelection.start(std::move(rows)))selectionNotice="无法读取当前页，请重试";
        else selectionBlink.show(millis());
    }
    dirty=true;
}

void moveTextSelection(textsel::Direction direction,bool extend) {
    selectionNotice.clear();
    const auto boundary=textSelection.move(direction,extend);
    if(boundary!=textsel::Boundary::None) {
        const bool previous=boundary==textsel::Boundary::Previous;
        const bool allowed=wikiMode ? (previous?wikiPager.frame().begin>0:!wikiPager.frame().end) :
            (previous?definitionPage>0:definitionPage+1<definitionPageCount());
        if(allowed) {
            bool moved=true;
            if(wikiMode)moved=wikiPager.move(previous?-1:1);
            else definitionPage+=previous?-1:1;
            if(moved) {
                std::vector<textsel::Row> rows;
                if(!selectionRows(rows) || !textSelection.setPage(std::move(rows),previous,direction,extend)) {
                    textSelection.cancel();selectionNotice="读取失败，请重新选词";
                }
            } else selectionNotice="翻页失败或已取消";
        }
    }
    if(textSelection.active())selectionBlink.show(millis());
    dirty=true;
}

bool exactSelectionMatch(SdLexicon& lexicon,const std::string& term) {
    const auto items=lexicon.dictionary.suggest(term,1);
    return !items.empty() && dict::compare(items.front().word,term)==0;
}

void requestSelectionLookup() {
    if(selectionLookupQueued)return;
    const auto range=textSelection.range();
    if(range.begin==range.end) {selectionNotice="请用Ctrl+方向键框选";dirty=true;return;}
    selectionLookupQueued=true;selectionLookupShown=false;selectionLookupQueuedMs=millis();
    selectionNotice="查询中…";selectionBlink.hide();suppressDirectionRepeats();dirty=true;
    // Present the progress message before even extracting text or touching an
    // index. The actual lookup runs on the next loop iteration.
    Serial.printf("SELECTION_LOOKUP state=queued ms=%lu\n",(unsigned long)selectionLookupQueuedMs);
    render();
}

void lookupTextSelection() {
    const auto range=textSelection.range();
    if(range.begin==range.end) {selectionNotice="请用Ctrl+方向键框选";dirty=true;return;}
    if(range.end-range.begin>dict::kMaxWordBytes) {selectionNotice="选词过长，请缩小范围";dirty=true;return;}
    std::string raw;
    if(!readSelectionBytes(range,raw)) {selectionNotice="选词读取失败，请重试";dirty=true;return;}
    const auto term=textsel::queryText(raw);
    if(term.empty()) {selectionNotice="请选择文字后查询";dirty=true;return;}
    if(wikiMode) {
        std::vector<wiki::Entry> found;
        if(wikiStorage.archive.suggest(term,found,kRows) && !found.empty() && dict::compare(found.front().title,term)==0) {
            query=term;composition.clear();candidates.clear();wikiMatches=std::move(found);selected=0;searchPending=false;openSelected();return;
        }
    } else if(usingSd && activeLexicon && exactSelectionMatch(*activeLexicon,term)) {
        query=term;composition.clear();candidates.clear();refreshMatches();openSelected();return;
    } else if(!usingSd && !wikiMode) {
        for(size_t i=0;i<kDemoCount;++i)if(dict::compare(kDemo[i].word,term)==0) {
            query=term;composition.clear();candidates.clear();refreshMatches();openSelected();return;
        }
    }
    const bool chinese=ime::hasHan(term);
    auto& target=chinese?chineseLexicon:englishLexicon;
    const std::string path=chinese?dictionaries::kChinese:dictionaries::kEnglish;
    if(!sdMounted || !SD.exists(path.c_str()) || !loadLexicon(target,path) || !exactSelectionMatch(target,term)) {
        selectionNotice="未找到所选词，可调整范围";dirty=true;return;
    }
    // Resolve first, then change the reader. An ordinary missing-word lookup
    // leaves the current article, page and selected range intact.
    wikiMode=false;wikiStorage.close();wikiMessage.clear();switchDirection(chinese);
    query=term;refreshMatches();openSelected();
}

void paintTextSelection() {
    if(!textSelection.active())return;
    const auto& rows=textSelection.rows();
    for(size_t row=0;row<rows.size();++row)for(const auto& cell:rows[row].cells)if(textSelection.selected(cell)) {
        canvas.fillRect(5+cell.x,kDefinitionTop+int(row)*definitionLineStep()-1,std::max(2,cell.width+1),bodyFontHeight()+2,SELECT);
    }
}

void paintSelectionCursor() {
    if(!textSelection.active() || !selectionBlink.visible() || selectionLookupQueued)return;
    const int x=std::min(235,5+textSelection.cursorX());
    const int y=kDefinitionTop+int(textSelection.row())*definitionLineStep();
    canvas.drawFastVLine(x,y,bodyFontHeight(),ACCENT);
}

void handleKey(int x, int y, const Keyboard_Class::KeysState& physicalState) {
    const auto key = M5Cardputer.Keyboard.getKeyValue({x, y});
    const char base = key.value_first;
    if(selectionLookupQueued)return;
    auto state=physicalState;
    state.fn=keyboard::directionFn(base,physicalState.fn);
    if(physicalState.fn && !physicalState.ctrl && !physicalState.alt && !physicalState.opt && (base=='[' || base==']')) {
        changeBrightness(base=='['?-1:1);return;
    }
    if (pronunciation::busy()) {
        if (base == '`' || (state.fn && base == 'p')) pronunciation::stop();
        else if (state.fn && base == '=') pronunciation::volume(16);
        else if (state.fn && base == '-') pronunciation::volume(-16);
        dirty = true; return;
    }
    if (page == Page::Wifi) {
        if (keyboard::isDirectionKey(base) && state.fn && !state.ctrl && !state.alt && !state.opt) {
            if (base==';') wifiField=0;
            else if (base=='.') wifiField=1;
            dirty=true;return;
        }
        if (base == '`') { wifiPassword.clear(); page = wifiReturnPage; dirty = true; return; }
        if (x == 0 && y == 1) { wifiField = 1 - wifiField; dirty = true; return; }
        auto& field = wifiField ? wifiPassword : wifiSsid;
        if (x == 13 && y == 0) { dict::popUtf8(field); dirty = true; return; }
        if (x == 13 && y == 2) {
            if (wifiField == 0) wifiField = 1;
            else if (pronunciation::saveWifi(wifiSsid, wifiPassword)) {
                wifiPassword.clear(); page = wifiReturnPage;
            } else wifiError = "SSID不能为空，密码至少8位";
            dirty = true; return;
        }
        if (!state.fn && !state.ctrl && !state.alt && uint8_t(base) >= 32 && uint8_t(base) < 127) {
            const char c = state.shift ? key.value_second : base;
            if (field.size() < (wifiField ? 63u : 32u)) field += c;
            wifiError.clear(); dirty = true;
        }
        return;
    }
    if(!physicalState.alt && !physicalState.opt) {
        if(physicalState.fn && !physicalState.ctrl && base=='b') {toggleFavoritesPage();return;}
        if(physicalState.ctrl && !physicalState.fn && base=='d') {toggleFavorite();return;}
    }
    if(page==Page::Favorites) {
        if(state.fn && base=='r') {scanSd();page=Page::Favorites;favoritesReturnPage=Page::Search;dirty=true;return;}
        if(!physicalState.fn && !physicalState.ctrl && !physicalState.alt && !physicalState.opt) {
            if(base=='`' || (x==13 && y==0)) {page=favoritesReturnPage;dirty=true;return;}
            if(x==13 && y==2) {openFavorite();return;}
            if(keyboard::isDirectionKey(base)) {
                const int step=(base==';' || base==',')?-1:1;
                const int amount=(base==',' || base=='/')?4:1;
                favoriteSelected=std::max(0,std::min(std::max(0,int(favoriteStore.book.entries.size())-1),favoriteSelected+step*amount));
                dirty=true;
            }
        }
        return;
    }
    if(page==Page::Definition && !physicalState.fn && !physicalState.alt && !physicalState.opt) {
        if(physicalState.ctrl && base=='f') {toggleTextSelection();return;}
        if(physicalState.ctrl && x==13 && y==2) {
            if(textSelection.active())requestSelectionLookup();
            else {selectionNotice="Ctrl+F开启选词";dirty=true;}
            return;
        }
        if(textSelection.active()) {
            if(x==13 && y==2) {requestSelectionLookup();return;}
            if(keyboard::isDirectionKey(base)) {
                const auto direction=base==';'?textsel::Direction::Up:base=='.'?textsel::Direction::Down:
                    base==','?textsel::Direction::Left:textsel::Direction::Right;
                moveTextSelection(direction,physicalState.ctrl);return;
            }
            if(base=='`' || (x==13 && y==0)) {
                if(x==13 && y==0)backspaceRepeat.update(millis(),true,false);
                cancelTextSelection();dirty=true;return;
            }
            if(x==0 && y==1) {cancelTextSelection();}
            else return;
        }
    }
    if(textSelection.active()) {cancelTextSelection();}
    if (state.ctrl && !state.fn && !state.alt && !state.opt && base==' ') {toggleInput();return;}
    if (state.fn) {
        if (keyboard::isDirectionKey(base)) {
            if (state.ctrl || state.alt || state.opt) return;
            if(page==Page::Search && query.empty() && composition.empty() && !showingRecent()) {
                if(searchPending)refreshMatches();
                if(recentList.reveal(base=='.',true,recentMatches.size())) {
                    selected=0;suppressDirectionRepeats();dirty=true;
                }
                return;
            }
            const int amount=(base==';' || base==',')?-1:1;
            if (page==Page::Search && !composition.empty() && (base==',' || base=='/')) {
                composer.turnPage(amount);dirty=true;
            } else move(amount);
            return;
        }
        if (base == 'h') { cancelTextSelection();suppressDirectionRepeats();page = page == Page::Help ? Page::Search : Page::Help; dirty = true; }
        else if (base == 'r') scanSd(state.shift);

        else if (base == 'p') pronounceSelected();
        else if (base == 'w') openWifiSettings();
        else if (base == '=') pronunciation::volume(16);
        else if (base == '-') pronunciation::volume(-16);
        else if (x == 13 && y == 0) clearQuery();
        return;
    }
    if (x == 0 && y == 1) {
        nextDictionary(state.shift?-1:1); return;
    }
    if (base == '`') {
        if(page==Page::Definition && favoriteReaderActive) {returnToFavorites();return;}
        if (page != Page::Search) page = Page::Search;
        else if (!composition.empty()) { composition.clear(); candidates.clear(); composer.resetLayout(); }
        else clearQuery();
        dirty = true; return;
    }
    if (x == 13 && y == 0) {
        if(page==Page::Definition && favoriteReaderActive) {returnToFavorites();return;}
        if(page==Page::Search && showingRecent()) {
            backspaceRepeat.update(millis(),true,false);clearQuery();return;
        }
        if (page != Page::Search) page = Page::Search;
        else if (!composition.empty()) { composition.pop_back(); updateCandidates(); }
        else { dict::popUtf8(query); scheduleSearch(); }
        dirty = true; return;
    }
    if (x == 13 && y == 2) {
        if (page == Page::Help) page = Page::Search;
        else if (page == Page::Definition) move(1);
        else if (!composition.empty()) chooseCandidate(0);
        else openSelected();
        dirty = true; return;
    }
    if (uint8_t(base) >= 0x80 || base == 0 || state.ctrl || state.alt || state.opt) return;
    if (page == Page::Help) return;
    if (page == Page::Definition && base == ' ') { move(1); return; }
    if (page != Page::Search) { favoriteReaderActive=false;favoriteReaderSource.clear();favoriteReaderWord.clear();page = Page::Search; query.clear(); }
    recentList.hide();
    const char c = state.shift ? key.value_second : base;
    if (pinyin && !composition.empty()) {
        if (c >= '1' && c <= '9') { chooseCandidate(c - '1'); return; }
        if (c >= '0' && c <= '9') return;
        if (c == ' ') { chooseCandidate(0); return; }
        if (c == '[' || c == ']') {
            composer.turnPage(c == ']' ? 1 : -1);
            dirty = true; return;
        }
    }
    if (pinyin && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '\'')) {
        composer.append(c);
        updateCandidates(); dirty = true;
    } else if (c >= 32 && c <= 126 && query.size() < 120) {
        query += c; scheduleSearch();
    }
}

Keyboard_Class::KeysState keyState(uint64_t held) {
    Keyboard_Class::KeysState result;
    const uint8_t flags = keyboard::modifiers(held);
    result.fn = flags & keyboard::kFn; result.shift = flags & keyboard::kShift;
    result.ctrl = flags & keyboard::kCtrl; result.opt = flags & keyboard::kOpt; result.alt = flags & keyboard::kAlt;
    return result;
}

bool allowDirectionRepeat(const Keyboard_Class::KeysState& state,bool capturedAudio=false) {
    return keyboard::repeatDirectionAllowed(state.fn,state.ctrl,state.alt,state.opt,
        page==Page::Definition && textSelection.active(),capturedAudio || pronunciation::busy() || selectionLookupQueued || page==Page::Help);
}

void handleKeyEvent(const keyboard::Event& event) {
    auto state=keyState(event.held);
    const bool backspace=event.key==13;
    const int direction=keyboard::directionIndex(event.key);
    const bool plain=!state.fn && !state.ctrl && !state.alt && !state.opt;
    const bool heldBackspace=event.held & keyboard::keyBit(13,0);
    if(!plain || event.audio || pronunciation::busy())backspaceRepeat.update(millis(),heldBackspace,false);
    if(!event.pressed) {
        if(backspace)backspaceRepeat.update(millis(),false);
        if(direction>=0)directionRepeats[direction].update(event.at,false);
        return;
    }
    if(discardLookupInput) {
        if(int32_t(event.at-lookupInputCutoff)<=0) {
            if(direction>=0)directionRepeats[direction].update(event.at,true,false);
            if(backspace)backspaceRepeat.update(millis(),true,false);
            return;
        }
        discardLookupInput=false;
    }
    if(event.audio && !pronunciation::busy()) {
        if(direction>=0)directionRepeats[direction].update(event.at,true,false);
        return;
    }
    if(direction>=0) {
        const bool allowed=allowDirectionRepeat(state,event.audio);
        const bool initial=directionRepeats[direction].update(event.at,true,allowed);
        if(initial || !allowed)handleKey(event.key%14,event.key/14,state);
    } else if(backspace && plain) {
        if(backspaceRepeat.update(millis(),true,!pronunciation::busy() && !selectionLookupQueued))handleKey(13,0,state);
    } else handleKey(event.key%14,event.key/14,state);
}

void render() {
    canvas.fillSprite(BG);
    canvas.setTextWrap(false);
    canvas.setFont(&kCjk12);
    canvas.fillRect(0, 0, 240, 18, PANEL);
    printAt("CARDPUTER DICT", 5, 2, ACCENT);
    const std::string direction = page==Page::Favorites?"收藏夹":wikiMode ? "百科" : dictionaryMode==dictionaries::kChinese ? "汉英" : dictionaryMode==dictionaries::kEnglish ? "英汉" : "词库";
    const std::string shortcut = page==Page::Favorites?"[Fn+B]":"[Tab]";
    const int directionX = canvas.width() - 5 - textWidth(direction);
    printAt(shortcut, directionX - 5 - textWidth(shortcut), 2, MUTED);
    printAt(direction, directionX, 2, ACCENT);
    if (pronunciation::busy()) {
        canvas.setFont(&kBodyFont);
        printAt(fitEnd(pronunciation::word(), 228), 5, 25, ACCENT);
        printAt(fitEnd(pronunciation::message(), 228), 5, 49);
        printHintAt("Fn+P 或 ` 停止", 5, 77);
        printHintAt("Fn+= / Fn+- 调整音量", 5, 96);
        canvas.setFont(&kCjk12);
        printAt("音量 " + std::to_string(pronunciation::volume() * 100 / 255) + "%", 5, 121, MUTED);
    } else if (page == Page::Wifi) {
        canvas.setFont(&kBodyFont);
        printAt("WiFi设置（2.4GHz）", 5, 22, ACCENT);
        printAt((wifiField == 0 ? "> " : "  ") + std::string("SSID: ") + fitTail(wifiSsid, 150), 5, 43);
        printAt((wifiField == 1 ? "> " : "  ") + std::string("密码: ") + fitTail(std::string(wifiPassword.size(), '*'), 150), 5, 62);
        printHintAt("Tab/上下换字段 Enter保存", 5, 82);
        canvas.setFont(&kCjk12);
        printAt("联网获取将发送所选英文词", 5, 102, MUTED);
        if(wifiError.empty())printHintAt("`取消，空密码连接开放网络",5,120);
        else printAt(fitEnd(wifiError,230),5,120,FG);
    } else if (page == Page::Help) {
        canvas.setFont(&kCjk12);
        const std::string help[] = {"Tab词库 Shift+Tab反向", "Ctrl+Space 拼音/直接输入", "Ctrl+F选词 Enter查询", "方向键选择/翻页 Fn标点", "Ctrl+D收藏 Fn+B收藏夹", "Fn+退格清空  ` 返回", wikiMode?"Fn+R重载  ` 返回搜索":"Fn+P朗读 Fn+W设置WiFi", "Fn+[暗 Fn+]亮 亮度"+std::to_string(brightnessLevel)+"/16"};
        for (size_t i = 0; i < sizeof(help)/sizeof(help[0]); ++i) printHintAt(help[i], 4, 22 + int(i) * 14,232);
    } else if(page==Page::Favorites) {
        canvas.setFont(&kCjk16);printAt("收藏夹",5,21,ACCENT);
        canvas.setFont(&kCjk12);printAt("最新在上 "+std::to_string(favoriteStore.book.entries.size())+"条",98,25,MUTED);
        canvas.drawFastHLine(4,40,232,SELECT);canvas.setFont(&kBodyFont);
        const int total=int(favoriteStore.book.entries.size());
        const int start=std::max(0,favoriteSelected-3);
        for(int i=start;i<std::min(total,start+4);++i) {
            const auto& item=favoriteStore.book.entries[size_t(i)];const int y=43+(i-start)*17;
            if(i==favoriteSelected)canvas.fillRoundRect(3,y-1,234,15,2,SELECT);
            printAt(fitEnd(item.word,182),7,y);
            canvas.setFont(&kCjk12);printAt(favoriteSourceLabel(item.source),202,y+1,ACCENT);canvas.setFont(&kBodyFont);
        }
        if(!total) {
            printAt(!sdMounted?"收藏需要插入SD卡":!favoriteStore.ready?"收藏文件读取失败":"还没有收藏词条",5,48,MUTED);
            printHintAt("Ctrl+D收藏 Fn+B返回",5,71);
        }
        canvas.setFont(&kCjk12);
        printHintAt(std::to_string(total?favoriteSelected+1:0)+"/"+std::to_string(total)+" Enter打开 Ctrl+D取消",4,121,232);
    } else if (page == Page::Definition) {
        canvas.setFont(&kCjk16);
        printAt(fitEnd((favoriteStore.book.find(favoriteSource(),headword)>=0?"* ":"")+headword, 228), 5, 21, ACCENT);
        canvas.drawFastHLine(4, 40, 232, SELECT);
        canvas.setFont(&kBodyFont);
        paintTextSelection();
        const int rows = definitionRows();
        for (int row = 0; row < rows; ++row) {
            const size_t i = size_t(definitionPage * rows + row);
            if (wikiMode) {
                if (size_t(row)<wikiPager.frame().lines.size()) printAt(wikiPager.frame().lines[row],5,kDefinitionTop+row*definitionLineStep());
            } else if (i < lines.size()) printAt(lines[i], 5, kDefinitionTop + row * definitionLineStep());
        }
        paintSelectionCursor();
        canvas.setFont(&kCjk12);
        const std::string footer = textSelection.active() ? (selectionNotice.empty()?"Ctrl+方向框选 Enter查询":selectionNotice) : !selectionNotice.empty()?selectionNotice : wikiMode ? (std::string(wikiStorage.sample()?"试读 ":"")+std::to_string(wikiPager.page()+1)+"页 "+
            std::to_string(uint64_t(wikiPager.frame().next)*100/wikiPager.length())+"% Ctrl+F选词") :
            std::to_string(definitionPage + 1) + "/" + std::to_string(definitionPageCount()) + " Ctrl+F选词 Ctrl+D收藏";
        printHintAt(footer, 5, 121);
    } else {
        canvas.setFont(&kCjk16);
        printAt(showingRecent() ? "最近查询" : query.empty() ? (pinyin ? "输入拼音…" : "输入单词…") : fitTail(query, 214),
            5,21,showingRecent()?ACCENT:query.empty()?MUTED:FG);
        canvas.drawFastHLine(4, 40, 232, SELECT);
        canvas.setFont(&kBodyFont);
        const size_t count = resultCount();
        const size_t start = wordListStart();
        const size_t end = std::min(count, start + wordListRows());
        for (size_t index = start; index < end; ++index) {
            const int y = kWordListTop + int(index - start) * kWordListLineStep;
            const auto word = resultWord(index);
            if (int(index) == selected) canvas.fillRoundRect(3, y - 1, 234, 15, 2, SELECT);
            printAt(fitEnd(word, 222), 7, y);
        }
        if (query.empty() && !showingRecent()) {
            printHintAt(pinyin ? "全拼输入，空格或数字选词" : "输入英文后按Enter查询", 5, 45);
            if (wikiMode && !wikiStorage.archive.loaded()) {canvas.fillRect(0,42,240,44,BG);printAt("未安装中文维基数据",5,45,MUTED);printAt("复制 wikipedia/ 到SD根目录",5,63,MUTED);}
            printHintAt(pinyin ? (wikiMode?"Enter阅读 Ctrl+Space输入":"Enter查词 Ctrl+Space输入") : "Ctrl+Space 切换拼音输入",5,63);
            if(composition.empty() && !recentMatches.empty())printHintAt("下键 查看最近查询",5,81);
        } else if (count == 0) printAt("未找到；可换词库或缩短输入", 5, 45, MUTED);
        if (!composition.empty()) {
            canvas.fillRect(0, 88, 240, 33, PANEL);
            canvas.setFont(&kCjk12);
            printAt(fitTail(composition, 170), 4, 88, ACCENT);
            printAt(std::to_string(candidatePage + 1) + "/" + std::to_string(composer.pageCount()), 196, 88, ACCENT);
            canvas.setFont(&kCjk16);
            for (size_t i = 0; i < composer.visibleCount(); ++i) {
                const size_t index = composer.pageStart() + i;
                if (index >= candidates.size() || index >= composer.placements.size()) break;
                const auto& word = candidates[index];
                const auto& position = composer.placements[index];
                auto label = fitEnd(word, position.wordWidth);
                if (label != word) {
                    while (!label.empty() && textWidth(label + "…") > position.wordWidth) dict::popUtf8(label);
                    label += "…";
                }
                const int x = 4 + position.x, y = 102;
                printAt(std::to_string(i + 1), x, y, ACCENT);
                printAt(label, x + position.labelWidth + 1, y);
            }
            if (candidates.empty()) printAt("无候选，请检查拼音", 4, 102);
        }
        canvas.setFont(&kCjk12);
        const std::string footer = wikiMode ? (std::string(wikiStorage.sample()?"测试 ":"")+std::to_string(wikiStorage.archive.loaded()?wikiStorage.archive.header().count:0)+"条 "+(pinyin?"拼音":"ABC")+" Fn+B收藏夹") :
            usingSd ? "SD " + std::to_string(dictionary().count()) + "词 "+(pinyin?"拼音":"ABC")+" Fn+B收藏夹" : "演示 " + std::to_string(kDemoCount) + "词 "+(pinyin?"拼音":"ABC")+" Fn+B收藏夹";
        printHintAt(showingRecent() ? "上下选择 Enter打开  ` 返回" : footer, 4, 121,232);
    }
    if (!selectionLookupQueued && wikiMode && !wikiMessage.empty() && page!=Page::Help && page!=Page::Wifi && page!=Page::Favorites) {
        canvas.fillRect(0,118,240,17,PANEL);canvas.setFont(&kCjk12);printHintAt(wikiMessage,4,120,232);
    }
    if (!textSelection.active() && !wikiMode && !pronunciation::busy() && page != Page::Wifi && page!=Page::Favorites && !pronunciation::message().empty() && int32_t(audioNoticeUntil - millis()) > 0) {
        canvas.fillRect(0, 118, 240, 17, PANEL);
        canvas.setFont(&kCjk12);
        printAt(fitEnd(pronunciation::message(), 230), 4, 120, ACCENT);
    }
    if(favoriteNoticeUntil && !selectionLookupQueued) {
        canvas.fillRect(0,118,240,17,PANEL);canvas.setFont(&kCjk12);printHintAt(favoriteNotice,4,120,232);
    }
    if(brightnessNoticeUntil && !selectionLookupQueued) {
        canvas.fillRect(0,118,240,17,PANEL);canvas.setFont(&kCjk12);
        if(brightnessSaved)printHintAt("亮度 "+std::to_string(brightnessLevel)+"/16  Fn+[暗 Fn+]亮",4,120,232);
        else printAt("亮度已调整，保存失败",4,120,ACCENT);
    }
    canvas.pushSprite(0, 0);
    if(selectionLookupQueued && !selectionLookupShown) {
        selectionLookupShown=true;selectionLookupShownMs=millis();
        Serial.printf("SELECTION_LOOKUP state=shown ms=%lu\n",(unsigned long)selectionLookupShownMs);
    }
    dirty = false;
}

uint32_t fnvUpdate(uint32_t hash, const uint8_t* bytes, size_t length) {
    for (size_t i = 0; i < length; ++i) hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

void receiveFile(const std::string& request) {
    char name[64] = {};
    unsigned long length = 0, expectedHash = 0;
    const bool audioUpload = request.rfind("putaudio ", 0) == 0;
    const bool wikiUpload = request.rfind("putwiki ",0)==0;
    if (sscanf(request.c_str(), wikiUpload ? "putwiki %63s %lu %lx" : audioUpload ? "putaudio %63s %lu %lx" : "put %63s %lu %lx", name, &length, &expectedHash) != 3 ||
        !length || length > (wikiUpload ? wiki::kMaxChunkBytes : 64u*1024*1024) || !sdMounted) {
        Serial.println("ERR invalid request or SD unavailable"); return;
    }
    const std::string base = name;
    if (base.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-%") != std::string::npos ||
        base[0] == '.' || base.find("..") != std::string::npos) {
        Serial.println("ERR invalid filename"); return;
    }
    const auto dot = base.find_last_of('.');
    if (wikiUpload ? !wiki::uploadName(base) : audioUpload ? (dot == std::string::npos || (base.substr(dot) != ".mp3" && base.substr(dot) != ".wav") || length > 512 * 1024) :
        (dot == std::string::npos || (base.substr(dot) != ".ifo" && base.substr(dot) != ".idx" && base.substr(dot) != ".dict" &&
        base.substr(dot) != ".txt" && base.substr(dot) != ".json"))) {
        Serial.println("ERR only dictionary data and license files allowed"); return;
    }
    const std::string directory = wikiUpload ? "/wikipedia" : audioUpload ?
        pronunciation::userAudioDirectory(base, [](const std::string& path) {
            File folder = SD.open(path.c_str(), FILE_READ);
            return folder && folder.isDirectory();
        }) : "/dictionaries";
    if (wikiUpload) wikiStorage.close();
    const std::string target = directory + "/" + base;
    const std::string partial = directory + "/." + base + ".part";
    // Keep this out of serialCommand's stack frame when the compiler inlines
    // receiveFile; normal commands can invoke nested index-cache/file routines.
    static uint8_t buffer[4096];
    if (SD.exists(target.c_str())) {
        File existing = SD.open(target.c_str(), FILE_READ);
        uint32_t hash = 2166136261u;
        if (!existing || existing.size() != length) { Serial.println("ERR existing file differs; preserved"); return; }
        while (existing.available()) {
            const size_t n = existing.read(buffer, sizeof(buffer));
            if (!n) { Serial.println("ERR existing file read failed"); return; }
            hash = fnvUpdate(hash, buffer, n); delay(1);
        }
        existing.close();
        Serial.println(hash == uint32_t(expectedHash) ? "SKIP verified identical" : "ERR existing file differs; preserved");
        return;
    }
    if (SD.exists(partial.c_str())) { Serial.println("ERR partial file exists; remove it before retrying"); return; }
    if (SD.totalBytes() - SD.usedBytes() < uint64_t(length) + 65536) { Serial.println("ERR insufficient SD space"); return; }
    if (audioUpload && !SD.exists("/audio")) SD.mkdir("/audio");
    if (!SD.exists(directory.c_str()) && !SD.mkdir(directory.c_str())) { Serial.println("ERR mkdir failed"); return; }
    File output = SD.open(partial.c_str(), FILE_WRITE);
    if (!output) { Serial.println("ERR cannot create partial file"); return; }
    Serial.println("READY 4096");
    uint32_t received = 0, hash = 2166136261u, lastDraw = 0;
    while (received < length) {
        const size_t chunk = std::min(sizeof(buffer), size_t(length - received));
        size_t available = 0;
        const uint32_t started = millis();
        uint32_t lastAck = started;
        while (available < chunk && millis() - started < 60000) {
            const int n = Serial.read(buffer + available, chunk - available);
            if (n > 0) available += size_t(n); else delay(1);
            // Repeat the cumulative acknowledgement if one was lost by the
            // host's USB stack. The host ignores acknowledgements already seen.
            if (!available && millis() - lastAck > 1000) {
                Serial.printf("ACK %lu\n", (unsigned long)received);
                Serial.flush();
                lastAck = millis();
            }
        }
        if (available != chunk || output.write(buffer, chunk) != chunk) {
            output.close(); SD.remove(partial.c_str());
            Serial.printf("ERR transfer incomplete %u/%u bytes\n", unsigned(available), unsigned(chunk));
            dirty = true; return;
        }
        hash = fnvUpdate(hash, buffer, chunk);
        received += chunk;
        Serial.printf("ACK %lu\n", (unsigned long)received);
        Serial.flush();
        if (millis() - lastDraw > 500) {
            screen().fillScreen(BG); screen().setFont(&kBodyFont);
            screen().setTextColor(FG);
            printScreenAt(audioUpload ? "USB 音频传输中" : "USB 词库传输中", 6, 30);
            printScreenAt(name, 6, 55);
            printScreenAt(std::to_string(received / 1024) + " / " + std::to_string(length / 1024) + " KB", 6, 80);
            lastDraw = millis();
        }
        delay(1);
    }
    output.flush(); output.close();
    // Verify bytes read back from the card before committing the new filename.
    File verify = SD.open(partial.c_str(), FILE_READ);
    uint32_t savedHash = 2166136261u, savedBytes = 0;
    while (verify && verify.available()) {
        const size_t n = verify.read(buffer, sizeof(buffer));
        if (!n) break;
        savedHash = fnvUpdate(savedHash, buffer, n); savedBytes += n; delay(1);
    }
    verify.close();
    if (hash != uint32_t(expectedHash) || savedHash != hash || savedBytes != length) {
        SD.remove(partial.c_str()); Serial.println("ERR checksum mismatch");
    } else if (!SD.rename(partial.c_str(), target.c_str())) Serial.println("ERR rename failed; partial retained");
    else {
        // A new source file invalidates its derived cache even if FAT timestamps match.
        if (!wikiUpload && (base.substr(dot) == ".ifo" || base.substr(dot) == ".idx" || base.substr(dot) == ".dict")) {
            const std::string derived = "/dictionaries/" + base.substr(0, dot) + ".cidx";
            if (SD.exists(derived.c_str())) SD.remove(derived.c_str());
        }
        Serial.println("DONE verified");
    }
    dirty = true;
}

bool injectCharacter(char c) {
    Keyboard_Class::KeysState state;
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 14; ++x) {
        const auto key = M5Cardputer.Keyboard.getKeyValue({x, y});
        if (key.value_first == c || key.value_second == c) {
            state.shift = key.value_first != c;
            // The diagnostic text path represents literal text, including
            // punctuation now typed physically with Fn+arrow.
            state.fn = keyboard::isDirectionKey(key.value_first);
            handleKey(x, y, state);
            return true;
        }
    }
    return false;
}

void printInputState() {
    Serial.printf("STATE direction=%s query=%s composition=%s page=%d candidate_page=%d visible=%u candidate_start=%u selected=%d list_start=%d list_rows=%d input=%s\n",
                  sourceDirection(), query.c_str(), composition.c_str(), int(page), candidatePage,
                  unsigned(composer.visibleCount()), unsigned(composer.pageStart()), selected, wordListStart(), wordListRows(),pinyin?"pinyin":"latin");
    Serial.printf("SOURCE %s\n",sourceId().c_str());
    Serial.printf("MODE %s\n",wikiMode?"wikipedia":"dictionary");
    const auto range=textSelection.range();
    Serial.printf("TEXT_SELECTION active=%d cursor=%lu begin=%lu end=%lu row=%u column=%u\n",textSelection.active(),
        (unsigned long)textSelection.caret(),(unsigned long)range.begin,(unsigned long)range.end,
        unsigned(textSelection.row()),unsigned(textSelection.column()));
    Serial.printf("SELECTION_UI cursor_visible=%d lookup_pending=%d blink_ms=%lu direction_repeats=%lu\n",selectionBlink.visible(),selectionLookupQueued,
        (unsigned long)CursorBlink::kIntervalMs,(unsigned long)directionRepeatEvents);
    if(textSelection.active() && !selectionLookupQueued && range.end-range.begin<=dict::kMaxWordBytes) {
        std::string raw;if(readSelectionBytes(range,raw))Serial.printf("SELECTION_TEXT: %s\n",textsel::queryText(raw).c_str());
    }
    Serial.printf("FAVORITES_NAV reader=%d selected=%d start=%d\n",favoriteReaderActive,favoriteSelected,std::max(0,favoriteSelected-3));
    if(!selectionNotice.empty())Serial.printf("SELECTION_NOTE: %s\n",selectionNotice.c_str());
    if (page == Page::Definition && wikiMode) {
        Serial.printf("WIKI_PAGE page=%lu pages=%lu offset=%lu next=%lu bytes=%lu end=%d absolute=%llu\n",(unsigned long)wikiPager.page(),
            (unsigned long)wikiPager.knownPages(),(unsigned long)wikiPager.frame().begin,(unsigned long)wikiPager.frame().next,
            (unsigned long)wikiPager.length(),wikiPager.frame().end,(unsigned long long)wikiPager.entry().offset);
        for (const auto& line:wikiPager.frame().lines) Serial.printf("WIKI_LINE: %s\n",line.c_str());
    }
    if (page == Page::Definition && !wikiMode) Serial.printf("TEXT: %s\n", definition.c_str());
    if (page == Page::Definition && !wikiMode) Serial.printf("DEFINITION page=%d pages=%d\n", definitionPage, definitionPageCount());
}

void listSdDictionaries() {
    if(!sdMounted) {Serial.println("ERR SD unavailable");return;}
    File dir=SD.open("/dictionaries");
    if(!dir || !dir.isDirectory()) {Serial.println("ERR dictionary directory unavailable");return;}
    Serial.println("SD_DICTIONARIES_BEGIN");
    for(File item=dir.openNextFile();item;item=dir.openNextFile()) {
        if(!item.isDirectory()) {
            std::string name=item.name();const auto slash=name.find_last_of('/');
            if(slash!=std::string::npos)name=name.substr(slash+1);
            Serial.printf("SD_FILE %s %lu\n",name.c_str(),(unsigned long)item.size());
        }
        item.close();
    }
    dir.close();
    Serial.printf("SD_WIKIPEDIA installed=%d\n",SD.exists("/wikipedia/wiki.wki"));
    Serial.println("SD_DICTIONARIES_END");
}

void removeSdDictionary(const std::string& stem) {
    const auto files=dictionaries::removalFiles(stem);
    if(files.empty() || !sdMounted) {Serial.println("ERR protected or invalid dictionary name");return;}
    const auto prefix="/dictionaries/"+stem;
    if(activeLexicon && activeLexicon->path==prefix+".ifo") {
        activeLexicon=nullptr;usingSd=false;
    }
    if(otherLexicon.path==prefix+".ifo")otherLexicon.reset();
    uint32_t removed=0;
    for(const auto& path:files)if(SD.exists(path.c_str())) {
        if(!SD.remove(path.c_str())) {Serial.printf("ERR remove failed %s\n",path.c_str());return;}
        ++removed;Serial.printf("SD_REMOVED %s\n",path.c_str());
    }
    scanSd();
    Serial.printf("SD_REMOVE_DONE %s files=%lu\n",stem.c_str(),(unsigned long)removed);
}

void serialCommand() {
    static std::string command;
    static bool overflow = false;
    while (Serial.available()) {
        const char c = char(Serial.read());
        if (c == '\r') continue;
        if (c == '\n') {
            if (overflow) Serial.println("ERR command too long");
            else if (pronunciation::busy() && command != "status" && command != "audio status" && command != "audio stop" && command != "screenshot" && command != "press pronounce" && command != "press brightness-up" && command != "press brightness-down")
                Serial.println("ERR audio busy; use audio stop");
            else if (command.rfind("put ", 0) == 0 || command.rfind("putaudio ", 0) == 0 || command.rfind("putwiki ",0)==0) receiveFile(command);
            else if(command=="favorites list") {
                Serial.printf("FAVORITES count=%u revision=%llu ready=%d\n",unsigned(favoriteStore.book.entries.size()),(unsigned long long)favoriteStore.book.revision,favoriteStore.ready);
                for(const auto& item:favoriteStore.book.entries)Serial.printf("FAVORITE order=%llu source=%s word=%s\n",(unsigned long long)item.added,item.source.c_str(),item.word.c_str());
            }
            else if (command == "sd dictionaries") listSdDictionaries();
            else if (command.rfind("sd remove-dictionary ",0)==0) removeSdDictionary(command.substr(21));
            else if (command == "status") {
                Serial.printf("CardputerDict 0.8.2 board=%d heap=%u sd=%d words=%lu source=%s direction=%s\n", int(M5.getBoard()), ESP.getFreeHeap(), sdMounted,
                              (unsigned long)(wikiMode ? (wikiStorage.archive.loaded()?wikiStorage.archive.header().count:0) : usingSd ? dictionary().count() : kDemoCount), wikiMode ? "中文维基百科" : sourceName.c_str(), sourceDirection());
                Serial.printf("display=%dx%d rotation=%u\n", screen().width(), screen().height(), unsigned(screen().getRotation()));
                Serial.printf("boot_ready_ms=%lu\n", (unsigned long)bootReadyMs);
                Serial.printf("BACKLIGHT level=%u levels=16 pwm=%u saved=%d\n",brightnessLevel,screen().getBrightness(),brightnessSaved);
                Serial.printf("FAVORITES count=%u revision=%llu ready=%d recovered=%d selected=%d\n",unsigned(favoriteStore.book.entries.size()),
                    (unsigned long long)favoriteStore.book.revision,favoriteStore.ready,favoriteStore.recovered,favoriteSelected);
                keyboard::diagnostics();
                Serial.printf("navigation repeat_delay_ms=450 repeat_interval_ms=125 emitted=%lu\n",(unsigned long)directionRepeatEvents);
                device::diagnostics();
                Serial.printf("sd frequency=%lu dirs_ready=%d card_type=%u size_mb=%llu\n", (unsigned long)sdFrequency, sdDirectoriesReady,
                    unsigned(sdMounted ? SD.cardType() : CARD_NONE), (unsigned long long)(sdMounted ? SD.cardSize() / (1024 * 1024) : 0));
                Serial.println("spacing half=1 full=2");
                Serial.printf("definition font_height=%d line_gap=%d line_step=%d rows=%d\n", bodyFontHeight(), kDefinitionLineGap, definitionLineStep(), definitionRows());
                Serial.printf("results line_step=%d rows=%d start=%d selected=%d count=%u\n", kWordListLineStep, wordListRows(), wordListStart(), selected, unsigned(resultCount()));
                Serial.printf("lexicons en=%lu zh=%lu ime=%lu\n", (unsigned long)(englishLexicon.loaded ? englishLexicon.dictionary.count() : 0),
                              (unsigned long)(chineseLexicon.loaded ? chineseLexicon.dictionary.count() : 0),
                              (unsigned long)(pinyinLexicon.loaded ? pinyinLexicon.dictionary.count() : 0));
                for (const auto* lexicon : {&englishLexicon, &chineseLexicon, &pinyinLexicon}) {
                    if (lexicon->loaded) Serial.printf("cache path=%s mode=%s load_ms=%lu saved=%d\n", lexicon->path.c_str(), lexicon->cacheHit ? "cache" : "scan",
                        (unsigned long)lexicon->loadMs, lexicon->cacheSaved);
                }
                Serial.printf("WIKI mode=%d loaded=%d sample=%d entries=%lu text_bytes=%llu input=%s\n",wikiMode,wikiStorage.archive.loaded(),wikiStorage.sample(),
                    (unsigned long)(wikiStorage.archive.loaded()?wikiStorage.archive.header().count:0),
                    (unsigned long long)(wikiStorage.archive.loaded()?wikiStorage.archive.header().textBytes:0),pinyin?"pinyin":"latin");
                Serial.printf("note=%s\n", statusMessage.c_str());
                pronunciation::diagnostics();
            } else if (command == "wiki-backup-sample") {
                if (!SD.exists("/wikipedia/wiki.wki")) Serial.println("WIKI_SAMPLE_BACKUP none");
                else if (!wikiStorage.open() || !wikiStorage.sample() || wikiStorage.archive.header().textBytes>64u*1024*1024)
                    Serial.println("ERR only a small marked test pack may be replaced over USB");
                else {
                    wikiMode=false;wikiStorage.close();wikiMessage.clear();clearQuery();
                    char backup[64];snprintf(backup,sizeof(backup),"/wikipedia-test-%lu",(unsigned long)millis());
                    if (!SD.exists(backup) && SD.rename("/wikipedia",backup)) Serial.printf("WIKI_SAMPLE_BACKUP %s\n",backup);
                    else Serial.println("ERR sample backup failed; existing files preserved");
                }
            } else if (command == "wiki" || command.rfind("wiki ",0)==0) {
                if (!wikiMode) enterWiki();
                if (command.size()>5) {
                    query=command.substr(5);composition.clear();candidates.clear();page=Page::Search;wikiMessage.clear();pinyin=ime::hasHan(query);refreshMatches();
                    if (!wikiMatches.empty() && dict::compare(wikiMatches[0].title,query)==0) openSelected();else Serial.println("NOT_FOUND");
                }
                printInputState();
            } else if (command == "audio status") pronunciation::diagnostics();
            else if (command == "audio stop") pronunciation::stop();
            else if (command == "wifi") openWifiSettings();
            else if (command == "wifi state") {
                Serial.printf("WIFI_EDITOR active=%d field=%d ssid_bytes=%u password_bytes=%u\n",page==Page::Wifi,wifiField,unsigned(wifiSsid.size()),unsigned(wifiPassword.size()));
            }
            else if (command.rfind("speak ", 0) == 0) {
                pronunciation::request(command.substr(6), sdMounted); pronunciation::diagnostics();
            } else if (command.rfind("speaklocal ", 0) == 0) {
                pronunciation::request(command.substr(11), sdMounted, false); pronunciation::diagnostics();
            } else if (command == "reload") scanSd();
            else if (command == "reindex") scanSd(true);
            else if (command == "restart") { Serial.println("RESTARTING"); Serial.flush(); delay(10); ESP.restart(); }
            else if (command == "screenshot") {
                if (dirty) render();
                Serial.print("PPM_BEGIN\nP6\n240 135\n255\n");
                uint8_t pixels[240 * 3];
                for (int y = 0; y < 135; ++y) {
                    canvas.readRectRGB(0, y, 240, 1, pixels);
                    Serial.write(pixels, sizeof(pixels));
                }
                Serial.print("\nPPM_END\n");
            } else if (command.rfind("ime ", 0) == 0 && command.size() <= 4 + ime::kMaxComposition) {
                switchDirection(true);
                composition = command.substr(4);
                page = Page::Search; updateCandidates(); dirty = true;
                Serial.print("CANDIDATES:");
                for (const auto& word : candidates) { Serial.print(" "); Serial.print(word.c_str()); }
                Serial.println();
            } else if (command.rfind("type ", 0) == 0) {
                for (char c : command.substr(5)) {
                    if (uint8_t(c) < 32 || uint8_t(c) > 126 || !injectCharacter(c)) break;
                }
                printInputState();
            } else if (command.rfind("keytest ", 0) == 0) {
                const auto text = command.substr(8);
                uint8_t keys[32]; size_t count = 0;
                for (const auto c : text) {
                    bool found = false;
                    for (int y = 0; y < 4 && !found; ++y) for (int x = 0; x < 14 && !found; ++x) {
                        if (M5Cardputer.Keyboard.getKeyValue({x, y}).value_first == c && count < sizeof(keys)) {
                            keys[count++] = uint8_t(y * 14 + x); found = true;
                        }
                    }
                    if (!found) { count = 0; break; }
                }
                if (page != Page::Search || composition.size() || !count || !keyboard::injectTaps(keys, count)) Serial.println("ERR keytest needs a search input and 1..32 supported characters");
                else Serial.println("KEYTEST held_ms=8 gap_ms=4");
            } else if(command.rfind("keytest-hold-direction ",0)==0) {
                char key[32]={};unsigned long duration=0;
                if(sscanf(command.c_str(),"keytest-hold-direction %31s %lu",key,&duration)!=2 || duration<4 || duration>2000) Serial.println("ERR invalid direction trace");
                else {
                    std::string name=key;uint64_t modifiers=0;
                    if(name.rfind("ctrl-",0)==0) {modifiers=keyboard::keyBit(0,3);name=name.substr(5);}
                    else if(name.rfind("fn-",0)==0) {modifiers=keyboard::keyBit(0,2);name=name.substr(3);}
                    const int index=name=="up"?0:name=="down"?1:name=="left"?2:name=="right"?3:-1;
                    if(index<0 || !keyboard::injectTaps(&keyboard::kDirectionKeyIds[size_t(index)],1,uint32_t(duration),4,modifiers)) Serial.println("ERR direction trace busy or invalid");
                    else Serial.printf("KEYTEST direction=%s held_ms=%lu\n",key,duration);
                }
            } else if (command == "keytest-hold-backspace") {
                const uint8_t key = 13;
                Serial.println((page == Page::Search || page == Page::Definition) && keyboard::injectTaps(&key, 1, 1200, 4) ? "KEYTEST backspace held_ms=1200" : "ERR keytest busy");
            } else if (command == "input state") {
                printInputState();
            } else if (command.rfind("press ", 0) == 0) {
                const auto key = command.substr(6);
                Keyboard_Class::KeysState state;
                if (key == "select" || key == "ctrl-f") {state.ctrl=true;handleKey(5,2,state);}
                else if(key=="favorite" || key=="ctrl-d") {state.ctrl=true;handleKey(4,2,state);}
                else if(key=="favorites" || key=="fn-b") {state.fn=true;handleKey(7,3,state);}
                else if (key == "ctrl-s") {state.ctrl=true;handleKey(3,2,state);}
                else if (key == "query-selection") {state.ctrl=true;handleKey(13,2,state);}
                else if (key == "ctrl-up") {state.ctrl=true;handleKey(11,2,state);}
                else if (key == "ctrl-down") {state.ctrl=true;handleKey(11,3,state);}
                else if (key == "ctrl-left") {state.ctrl=true;handleKey(10,3,state);}
                else if (key == "ctrl-right") {state.ctrl=true;handleKey(12,3,state);}
                else if (key == "tab") handleKey(0,1,state);
                else if (key == "previous-dictionary") {state.shift=true;handleKey(0,1,state);}
                else if (key == "input") {state.ctrl=true;handleKey(13,3,state);}
                else if (key == "fn-e") {state.fn=true;handleKey(3,1,state);}
                else if (key == "enter") handleKey(13, 2, state);
                else if (key == "backspace") handleKey(13, 0, state);
                else if (key == "space") injectCharacter(' ');
                else if (key == "clear") { state.fn = true; handleKey(13, 0, state); }
                else if (key == "down") handleKey(11,3,state);
                else if (key == "up") handleKey(11,2,state);
                else if (key == "previous" || key == "left") handleKey(10,3,state);
                else if (key == "next" || key == "right") handleKey(12,3,state);
                else if (key == "fn-up") {state.fn=true;handleKey(11,2,state);}
                else if (key == "fn-down") {state.fn=true;handleKey(11,3,state);}
                else if (key == "fn-left") {state.fn=true;handleKey(10,3,state);}
                else if (key == "fn-right") {state.fn=true;handleKey(12,3,state);}
                else if (key == "fn-shift-up") {state.fn=state.shift=true;handleKey(11,2,state);}
                else if (key == "fn-shift-down") {state.fn=state.shift=true;handleKey(11,3,state);}
                else if (key == "fn-shift-left") {state.fn=state.shift=true;handleKey(10,3,state);}
                else if (key == "fn-shift-right") {state.fn=state.shift=true;handleKey(12,3,state);}
                else if(key=="brightness-up" || key=="brightness-down" || key=="fn-h" || key=="volume-up" || key=="volume-down") {
                    const char base=key=="brightness-up"?']':key=="brightness-down"?'[':key=="fn-h"?'h':key=="volume-up"?'=':'-';
                    state.fn=true;
                    for(int row=0;row<4;++row)for(int column=0;column<14;++column)
                        if(M5Cardputer.Keyboard.getKeyValue({column,row}).value_first==base)handleKey(column,row,state);
                }
                else if (key == "pronounce") { state.fn = true; handleKey(10, 1, state); }
                else if (key.size() == 1) injectCharacter(key[0]);
                else Serial.println("ERR unknown key");
                printInputState();
            }
            else if (command.rfind("lookup ", 0) == 0) {
                const std::string word = command.substr(7);
                if (wikiMode) {wikiMode=false;wikiStorage.close();wikiMessage.clear();}
                switchDirection(ime::hasHan(word));
                query = word;
                refreshMatches();
                const std::string first = usingSd ? (matches.empty() ? "" : matches[0].word) : (demoMatches.empty() ? "" : kDemo[demoMatches[0]].word);
                if (dict::compare(first, query) != 0 || first.empty()) Serial.println("NOT_FOUND");
                else { openSelected(); Serial.println(definition.c_str()); }
            } else if (!command.empty()) Serial.println("Commands: status | lookup WORD | reload | reindex | ime PINYIN | screenshot | type TEXT | press KEY");
            if (command != "screenshot" && command.rfind("put ", 0) != 0 && command.rfind("putaudio ", 0) != 0 && command.rfind("putwiki ",0)!=0) Serial.println("CMD_DONE");
            command.clear(); overflow = false;
        } else if (command.size() < 128) command += c;
        else overflow = true;
    }
}
} // namespace

void setup() {
    // The ESP32-S3 HW CDC default is only 256 bytes; uploads use 4 KB blocks.
    Serial.setRxBufferSize(8192);
    Serial.setTxBufferSize(4096);
    Serial.setTxTimeoutMs(2000);
    auto cfg = M5.config();
    cfg.serial_baudrate = 115200;
    cfg.internal_spk = true;
    cfg.internal_mic = false;
    // M5Unified/M5GFX detects the physical board before the keyboard driver is selected.
    M5Cardputer.begin(cfg, false);
    if (!device::detect()) {
        screen().setRotation(0); screen().fillScreen(BG); screen().setFont(&kBodyFont); screen().setTextColor(FG);
        printScreenAt("Unsupported hardware", 5, 30);
        return;
    }
    if (device::profile().model == device::Model::Cardputer) M5Cardputer.Keyboard.begin();
    pronunciation::begin();
    pronunciation::setPrepareNetwork(prepareAudioNetwork);
    screen().setRotation(0);  // M5GFX includes Cardputer's panel rotation offset.
    loadBrightness();
    canvas.setColorDepth(16);
    spriteReady = canvas.createSprite(screen().width(), screen().height()) != nullptr;
    if (!spriteReady) {
        screen().fillScreen(BG); screen().setTextColor(FG);
        screen().setFont(&kBodyFont);
        printScreenAt("Not enough RAM", 6, 30);
        printScreenAt("for screen buffer", 6, 50);
        return;
    }
    screen().fillScreen(BG); screen().setFont(&kBodyFont); screen().setTextColor(FG);
    printScreenAt(device::profile().name, 6, 30);
    printScreenAt("正在初始化 SD 卡", 6, 55);
    scanSd();
    query = "apple";
    refreshMatches();
    render();
    if (!keyboard::begin()) {
        screen().fillScreen(BG); screen().setFont(&kBodyFont); screen().setTextColor(FG);
        printScreenAt("Keyboard startup failed", 5, 30);
        spriteReady = false; return;
    }
    bootReadyMs = millis();
    Serial.printf("BOOT_READY ms=%lu\n", (unsigned long)bootReadyMs);
    Serial.println("CardputerDict ready. Commands: status, lookup apple, reload");
}

void loop() {
    if (!spriteReady) { delay(100); return; }
    if(selectionLookupQueued && selectionLookupShown) {
        const auto started=millis();selectionLookupQueued=selectionLookupShown=false;
        Serial.printf("SELECTION_LOOKUP state=started ms=%lu shown_ms=%lu\n",(unsigned long)started,(unsigned long)selectionLookupShownMs);
        lookupTextSelection();lookupInputCutoff=millis();discardLookupInput=true;suppressDirectionRepeats();
        if(textSelection.active())selectionBlink.show(millis());
        dirty=true;
    }
    M5.update();
    keyboard::Event event;
    for (int count = 0; count < 96 && keyboard::next(event); ++count) handleKeyEvent(event);
    const uint64_t held = keyboard::heldKeys();
    const auto state = keyState(held);
    const bool allowBackspace = !state.fn && !state.ctrl && !state.alt && !state.opt && !pronunciation::busy() && !selectionLookupQueued;
    if (backspaceRepeat.update(millis(), held & keyboard::keyBit(13, 0), allowBackspace)) handleKey(13, 0, state);
    for(size_t i=0;i<keyboard::kDirectionKeyIds.size();++i) {
        const auto key=keyboard::kDirectionKeyIds[i];
        if(directionRepeats[i].update(millis(),held & (uint64_t(1)<<key),allowDirectionRepeat(state))) {
            ++directionRepeatEvents;handleKey(key%14,key/14,state);
        }
    }
    pronunciation::tick();
    restoreAfterAudioNetwork();
    if(selectionBlink.update(millis(),page==Page::Definition && textSelection.active() && !selectionLookupQueued && !pronunciation::busy()))dirty=true;
    if (pronunciation::changed()) { audioNoticeUntil = millis() + 2500; dirty = true; }
    if (audioNoticeUntil && int32_t(millis() - audioNoticeUntil) >= 0) { audioNoticeUntil = 0; dirty = true; }
    if(favoriteNoticeUntil && int32_t(millis()-favoriteNoticeUntil)>=0) {favoriteNoticeUntil=0;dirty=true;}
    if(brightnessNoticeUntil && int32_t(millis()-brightnessNoticeUntil)>=0) {brightnessNoticeUntil=0;dirty=true;}
    // Repeated deletion must not wait for an SD lookup between every repeat.
    // Keep the input responsive, then refresh matches after physical release.
    if (searchPending && !(keyboard::heldKeys() & keyboard::keyBit(13, 0)) && int32_t(millis() - searchAt) >= 0) refreshMatches();
    if (M5Cardputer.BtnA.wasPressed() && !pronunciation::busy() && page != Page::Wifi) { cancelTextSelection();suppressDirectionRepeats();page = page == Page::Help ? Page::Search : Page::Help; dirty = true; }
    serialCommand();
    if (dirty) render();
    delay(1);
}
