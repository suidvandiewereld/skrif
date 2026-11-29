#include "library.h"
#include <windows.h>
#include <algorithm>

namespace skrif {

int Index::find(std::string_view t) const {
    int lo = 0, hi = count();
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (token(mid) < t) lo = mid + 1;
        else hi = mid;
    }
    return (lo < count() && token(lo) == t) ? lo : -1;
}

std::pair<int, int> Index::prefix(std::string_view t) const {
    int lo = 0, hi = count();
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (token(mid) < t) lo = mid + 1;
        else hi = mid;
    }
    int end = lo;
    while (end < count() && token(end).substr(0, t.size()) == t) ++end;
    return {lo, end};
}

Library::~Library() {
    if (base_) UnmapViewOfFile(base_);
    if (mapping_) CloseHandle(HANDLE(mapping_));
    if (file_ && file_ != INVALID_HANDLE_VALUE) CloseHandle(HANDLE(file_));
}

template <class T>
Arr<T> Library::section(uint32_t id, uint32_t index) const {
    for (uint32_t i = 0; i < header_->sections; ++i)
        if (table_[i].id == id && table_[i].index == index)
            return Arr<T>{reinterpret_cast<const T*>(base_ + table_[i].offset), size_t(table_[i].size / sizeof(T))};
    return {};
}

Index Library::loadIndex(uint32_t index) const {
    Index ix;
    ix.vocOff = section<uint32_t>(sec::IdxVocabOff, index);
    ix.voc = section<char>(sec::IdxVocab, index).p;
    ix.postStart = section<uint32_t>(sec::IdxPostStart, index);
    ix.post = section<uint32_t>(sec::IdxPost, index);
    return ix;
}

bool Library::open(const wchar_t* path, std::string& error) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) { error = "The data pack skrif.pack was not found beside the program."; return false; }
    file_ = f;
    LARGE_INTEGER sz;
    GetFileSizeEx(f, &sz);
    size_ = size_t(sz.QuadPart);
    HANDLE m = CreateFileMappingW(f, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!m) { error = "The data pack could not be mapped."; return false; }
    mapping_ = m;
    base_ = static_cast<const uint8_t*>(MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0));
    if (!base_ || size_ < sizeof(PackHeader)) { error = "The data pack could not be read."; return false; }
    header_ = reinterpret_cast<const PackHeader*>(base_);
    if (header_->magic != kMagic || header_->version != kVersion) { error = "The data pack was built for another version. Run skrif-pack again."; return false; }
    table_ = reinterpret_cast<const SectionEntry*>(base_ + sizeof(PackHeader));

    Arr<uint16_t> cano = section<uint16_t>(sec::Canon, 0);
    if (cano.n < kBooks + header_->chapters) { error = "The data pack has no canon table."; return false; }
    canon.build(cano.p, cano.p + kBooks);
    otChapters_ = canon.chapterStart[39];
    otVerses_ = int(canon.verseStart[otChapters_]);

    trans_.resize(header_->translations);
    for (uint32_t t = 0; t < header_->translations; ++t) {
        Trans& tr = trans_[t];
        tr.info = section<TransInfo>(sec::TransInfo, t).p;
        tr.off = section<uint32_t>(sec::TextOff, t);
        tr.data = section<char>(sec::TextData, t).p;
        tr.shift = section<uint8_t>(sec::Shift, t);
        tr.index = loadIndex(t);
        if (tr.info->flags & 1) tagged_ = int(t);
    }
    if (tagged_ >= 0) {
        tagStart_ = section<uint32_t>(sec::TagStart, tagged_);
        tagSpans_ = section<TagSpan>(sec::TagSpans, tagged_);
        tagNums_ = section<uint16_t>(sec::TagNums, tagged_);
        noteOff_ = section<uint32_t>(sec::NoteOff, tagged_);
        noteData_ = section<char>(sec::NoteData, tagged_).p;
    }
    for (int l = 0; l < 2; ++l) {
        origStart_[l] = section<uint32_t>(sec::OrigStart, l);
        origWords_[l] = section<OrigWord>(sec::OrigWords, l);
        morph_[l] = section<MorphEntry>(sec::Morph, l);
    }
    hebIndex_ = loadIndex(kIdxHebrew);
    grkIndex_ = loadIndex(kIdxGreek);
    strings_ = section<char>(sec::Strings, 0).p;
    lex_ = section<LexEntry>(sec::Lexicon, 0);
    occ_ = section<uint32_t>(sec::LexOcc, 0);
    xrefStart_ = section<uint32_t>(sec::XrefStart, 0);
    xrefs_ = section<XRef>(sec::Xrefs, 0);
    docs = section<ConfDoc>(sec::ConfDocs, 0);
    secs = section<ConfSection>(sec::ConfSecs, 0);
    proofs = section<ConfProof>(sec::ConfProofs, 0);
    refs = section<VRange>(sec::ConfRefs, 0);
    revStart_ = section<uint32_t>(sec::ConfRevStart, 0);
    rev_ = section<uint32_t>(sec::ConfRev, 0);
    if (!strings_ || lex_.empty() || trans_.empty()) { error = "The data pack is incomplete."; return false; }
    return true;
}

std::string_view Library::text(int t, int slot) const {
    const Trans& tr = trans_[t];
    if (slot < 0 || size_t(slot) + 1 >= tr.off.n) return {};
    return std::string_view(tr.data + tr.off[slot], tr.off[slot + 1] - tr.off[slot]);
}

int Library::findTranslation(std::string_view code) const {
    for (int t = 0; t < translationCount(); ++t)
        if (code == trans_[t].info->code) return t;
    return -1;
}

Arr<TagSpan> Library::tags(int vid) const {
    if (vid < 0 || size_t(vid) + 1 >= tagStart_.n) return {};
    return Arr<TagSpan>{tagSpans_.p + tagStart_[vid], tagStart_[vid + 1] - tagStart_[vid]};
}

std::string_view Library::note(int vid) const {
    if (vid < 0 || size_t(vid) + 1 >= noteOff_.n) return {};
    return std::string_view(noteData_ + noteOff_[vid], noteOff_[vid + 1] - noteOff_[vid]);
}

bool Library::slotIsOT(int slot) const {
    int V = canon.verseCount();
    return slot < V ? slot < otVerses_ : (slot - V) < otChapters_;
}

Arr<OrigWord> Library::words(int slot) const {
    int l = slotIsOT(slot) ? 0 : 1;
    if (slot < 0 || size_t(slot) + 1 >= origStart_[l].n) return {};
    return Arr<OrigWord>{origWords_[l].p + origStart_[l][slot], origStart_[l][slot + 1] - origStart_[l][slot]};
}

int Library::findLex(std::string_view key) const {
    size_t lo = 0, hi = lex_.n;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (std::string_view(lex_[mid].key) < key) lo = mid + 1;
        else hi = mid;
    }
    return (lo < lex_.n && std::string_view(lex_[lo].key) == key) ? int(lo) : -1;
}

std::pair<int, int> Library::lexRange(char letter, int number) const {
    char key[8];
    snprintf(key, sizeof(key), "%c%04d", letter, number);
    std::string_view k(key);
    size_t lo = 0, hi = lex_.n;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (std::string_view(lex_[mid].key) < k) lo = mid + 1;
        else hi = mid;
    }
    size_t end = lo;
    while (end < lex_.n && std::string_view(lex_[end].key).substr(0, 5) == k) ++end;
    return {int(lo), int(end)};
}

const MorphEntry* Library::morph(int lang, std::string_view code) const {
    const Arr<MorphEntry>& m = morph_[lang];
    size_t lo = 0, hi = m.n;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (std::string_view(str(m[mid].code)) < code) lo = mid + 1;
        else hi = mid;
    }
    return (lo < m.n && std::string_view(str(m[lo].code)) == code) ? &m[lo] : nullptr;
}

Arr<XRef> Library::xrefs(int vid) const {
    if (vid < 0 || size_t(vid) + 1 >= xrefStart_.n) return {};
    return Arr<XRef>{xrefs_.p + xrefStart_[vid], xrefStart_[vid + 1] - xrefStart_[vid]};
}

std::string_view Library::raw(uint32_t id) const {
    Arr<char> a = section<char>(id, 0);
    return a.p ? std::string_view(a.p, a.n) : std::string_view();
}

Arr<uint32_t> Library::citing(int vid) const {
    if (vid < 0 || size_t(vid) + 1 >= revStart_.n) return {};
    return Arr<uint32_t>{rev_.p + revStart_[vid], revStart_[vid + 1] - revStart_[vid]};
}

}
