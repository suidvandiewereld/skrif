#pragma once
#include "canon.h"
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace skrif {

template <class T>
struct Arr {
    const T* p = nullptr;
    size_t n = 0;
    const T* begin() const { return p; }
    const T* end() const { return p + n; }
    const T& operator[](size_t i) const { return p[i]; }
    size_t size() const { return n; }
    bool empty() const { return n == 0; }
};

struct Index {
    Arr<uint32_t> vocOff;
    const char* voc = nullptr;
    Arr<uint32_t> postStart;
    Arr<uint32_t> post;

    int count() const { return vocOff.n ? int(vocOff.n) - 1 : 0; }
    std::string_view token(int i) const { return std::string_view(voc + vocOff[i], vocOff[i + 1] - vocOff[i]); }
    Arr<uint32_t> postings(int i) const { return Arr<uint32_t>{post.p + postStart[i], postStart[i + 1] - postStart[i]}; }
    int find(std::string_view t) const;
    std::pair<int, int> prefix(std::string_view t) const;
};

class Library {
public:
    ~Library();
    bool open(const wchar_t* path, std::string& error);

    Canon canon;

    int translationCount() const { return int(trans_.size()); }
    const TransInfo& translation(int t) const { return *trans_[t].info; }
    std::string_view text(int t, int slot) const;
    const uint8_t* shift(int t) const { return trans_[t].shift.p; }
    const Index* index(int t) const { return &trans_[t].index; }
    const Index* hebrewIndex() const { return &hebIndex_; }
    const Index* greekIndex() const { return &grkIndex_; }
    int taggedTranslation() const { return tagged_; }
    int findTranslation(std::string_view code) const;

    Arr<TagSpan> tags(int vid) const;
    Arr<uint16_t> tagNums(const TagSpan& s) const { return Arr<uint16_t>{tagNums_.p + s.first, s.count}; }
    std::string_view note(int vid) const;

    bool slotIsOT(int slot) const;
    Arr<OrigWord> words(int slot) const;
    const char* str(uint32_t off) const { return strings_ + off; }

    Arr<LexEntry> lexicon() const { return lex_; }
    int findLex(std::string_view key) const;
    std::pair<int, int> lexRange(char letter, int number) const;
    Arr<uint32_t> occurrences(int lex) const { return Arr<uint32_t>{occ_.p + lex_[lex].occStart, lex_[lex].occCount}; }
    const MorphEntry* morph(int lang, std::string_view code) const;

    Arr<XRef> xrefs(int vid) const;

    Arr<ConfDoc> docs;
    Arr<ConfSection> secs;
    Arr<ConfProof> proofs;
    Arr<VRange> refs;
    Arr<uint32_t> citing(int vid) const;
    std::string_view raw(uint32_t id) const;

private:
    struct Trans {
        const TransInfo* info = nullptr;
        Arr<uint32_t> off;
        const char* data = nullptr;
        Arr<uint8_t> shift;
        Index index;
    };
    template <class T>
    Arr<T> section(uint32_t id, uint32_t index) const;
    Index loadIndex(uint32_t index) const;

    void* file_ = nullptr;
    void* mapping_ = nullptr;
    const uint8_t* base_ = nullptr;
    size_t size_ = 0;
    const PackHeader* header_ = nullptr;
    const SectionEntry* table_ = nullptr;

    std::vector<Trans> trans_;
    int tagged_ = -1;
    Arr<uint32_t> tagStart_;
    Arr<TagSpan> tagSpans_;
    Arr<uint16_t> tagNums_;
    Arr<uint32_t> noteOff_;
    const char* noteData_ = nullptr;
    Arr<uint32_t> origStart_[2];
    Arr<OrigWord> origWords_[2];
    Index hebIndex_, grkIndex_;
    const char* strings_ = nullptr;
    Arr<LexEntry> lex_;
    Arr<uint32_t> occ_;
    Arr<MorphEntry> morph_[2];
    Arr<uint32_t> xrefStart_;
    Arr<XRef> xrefs_;
    Arr<uint32_t> revStart_;
    Arr<uint32_t> rev_;
    int otVerses_ = 0;
    int otChapters_ = 0;
};

}
