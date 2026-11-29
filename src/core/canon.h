#pragma once
#include "format.h"
#include <functional>
#include <vector>

namespace skrif {

struct BookInfo {
    const char* osis;
    const char* step;
    const char* name;
    const char* abbr;
    const char* af;
    const char* afAbbr;
    const char* nl;
    const char* alt;
    const char* aliases;
};

extern const BookInfo kBookInfo[kBooks];

enum class Lang { English, Afrikaans, Dutch };

struct Ref {
    int book = -1;
    int chapter = 0;
    int verse = 0;
    bool valid() const { return book >= 0; }
};

struct Span {
    int a = -1;
    int b = -1;
    bool valid() const { return a >= 0; }
};

struct Canon {
    uint16_t chaptersIn[kBooks] = {};
    uint16_t chapterStart[kBooks + 1] = {};
    std::vector<uint16_t> versesIn;
    std::vector<uint32_t> verseStart;
    std::vector<uint8_t> bookOfChapter;
    const uint8_t* shift = nullptr;

    void build(const uint16_t* chapters, const uint16_t* verses);
    int chapterCount() const { return int(versesIn.size()); }
    int verseCount() const { return verseStart.empty() ? 0 : int(verseStart.back()); }
    int chapterIndex(int book, int chapter) const;
    int vid(int book, int chapter, int verse) const;
    int vid(const Ref& r) const { return vid(r.book, r.chapter, r.verse); }
    int chapterOf(int vid) const;
    Ref ref(int vid) const;
    Ref chapterRef(int chapterIdx) const;
    int titleSlot(int chapterIdx) const { return verseCount() + chapterIdx; }
    int slotCount() const { return verseCount() + chapterCount(); }
    bool isOT(int vid) const { return vid < int(verseStart[chapterStart[39]]); }
    int shown(int chapterIdx, int verse) const { return verse + ((shift && verse > 0) ? shift[chapterIdx] : 0); }
};

struct ShiftGuard {
    Canon& canon;
    const uint8_t* keep;
    explicit ShiftGuard(const Canon& c) : canon(const_cast<Canon&>(c)), keep(c.shift) { canon.shift = nullptr; }
    ~ShiftGuard() { canon.shift = keep; }
    ShiftGuard(const ShiftGuard&) = delete;
    ShiftGuard& operator=(const ShiftGuard&) = delete;
};

int findBookOsis(std::string_view id);
int findBookStep(std::string_view id);
int findBookName(std::string_view name);
const char* bookName(int book, Lang lang);

enum class RefStyle { Full, Abbrev, Thesis };

std::string formatRef(const Canon& c, const Ref& r, RefStyle style, Lang lang = Lang::English);
std::string formatSpan(const Canon& c, Span s, RefStyle style, Lang lang = Lang::English);
std::string formatSpanShort(const Canon& c, Span s, int contextBook, int contextChapter, Lang lang = Lang::English);
std::string roman(int n);

bool parseRef(const Canon& c, std::string_view text, Span& out, int contextBook = -1, int contextChapter = 0);
bool parseOsis(const Canon& c, std::string_view text, Span& out);
void scanRefs(const Canon& c, std::string_view text, const std::function<void(size_t, size_t, Span)>& emit);

}
