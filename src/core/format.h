#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace skrif {

constexpr uint32_t kMagic = 0x46524B53u;
constexpr uint32_t kVersion = 4;
constexpr int kBooks = 80;
constexpr int kProtoBooks = 66;
constexpr uint32_t kNone = 0xFFFFFFFFu;

constexpr uint32_t tag(char a, char b, char c, char d) {
    return uint32_t(uint8_t(a)) | uint32_t(uint8_t(b)) << 8 | uint32_t(uint8_t(c)) << 16 | uint32_t(uint8_t(d)) << 24;
}

namespace sec {
constexpr uint32_t Canon = tag('C', 'A', 'N', 'O');
constexpr uint32_t Strings = tag('S', 'T', 'R', 'P');
constexpr uint32_t TransInfo = tag('T', 'R', 'A', 'N');
constexpr uint32_t TextOff = tag('T', 'O', 'F', 'F');
constexpr uint32_t TextData = tag('T', 'T', 'X', 'T');
constexpr uint32_t Shift = tag('T', 'S', 'H', 'F');
constexpr uint32_t TagStart = tag('K', 'T', 'S', 'V');
constexpr uint32_t TagSpans = tag('K', 'T', 'S', 'P');
constexpr uint32_t TagNums = tag('K', 'T', 'S', 'N');
constexpr uint32_t NoteOff = tag('N', 'O', 'F', 'F');
constexpr uint32_t NoteData = tag('N', 'T', 'X', 'T');
constexpr uint32_t OrigStart = tag('O', 'W', 'O', 'F');
constexpr uint32_t OrigWords = tag('O', 'W', 'R', 'D');
constexpr uint32_t Lexicon = tag('L', 'E', 'X', 'I');
constexpr uint32_t LexOcc = tag('L', 'O', 'C', 'C');
constexpr uint32_t Morph = tag('M', 'O', 'R', 'F');
constexpr uint32_t XrefStart = tag('X', 'R', 'F', 'O');
constexpr uint32_t Xrefs = tag('X', 'R', 'F', 'S');
constexpr uint32_t ConfDocs = tag('C', 'D', 'O', 'C');
constexpr uint32_t ConfSecs = tag('C', 'S', 'E', 'C');
constexpr uint32_t ConfProofs = tag('C', 'P', 'R', 'F');
constexpr uint32_t ConfRefs = tag('C', 'R', 'E', 'F');
constexpr uint32_t ConfRevStart = tag('C', 'R', 'V', 'O');
constexpr uint32_t ConfRev = tag('C', 'R', 'V', 'S');
constexpr uint32_t IdxVocabOff = tag('I', 'V', 'O', 'C');
constexpr uint32_t IdxVocab = tag('I', 'V', 'T', 'X');
constexpr uint32_t IdxPostStart = tag('I', 'P', 'S', 'T');
constexpr uint32_t IdxPost = tag('I', 'P', 'O', 'S');
constexpr uint32_t CalRoman = tag('C', 'R', 'O', 'M');
constexpr uint32_t CalSaints = tag('C', 'S', 'N', 'T');
constexpr uint32_t CalLuther = tag('C', 'L', 'U', 'T');
constexpr uint32_t CalPlan = tag('C', 'P', 'L', 'N');
constexpr uint32_t Devotion = tag('D', 'E', 'V', 'O');
}

constexpr uint32_t kIdxHebrew = 100;
constexpr uint32_t kIdxGreek = 101;

#pragma pack(push, 1)

struct PackHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t sections;
    uint32_t verses;
    uint32_t chapters;
    uint32_t translations;
    uint64_t reserved;
};

struct SectionEntry {
    uint32_t id;
    uint32_t index;
    uint64_t offset;
    uint64_t size;
};

struct TransInfo {
    char code[12];
    char name[64];
    char lang[4];
    uint32_t flags;
};

struct TagSpan {
    uint16_t start;
    uint16_t len;
    uint32_t first;
    uint16_t count;
    uint16_t pad;
};

struct OrigWord {
    uint32_t text;
    uint32_t translit;
    uint32_t gloss;
    uint32_t lex;
    uint32_t morph;
    uint32_t tags;
    uint16_t strong;
    uint16_t flags;
};

struct LexEntry {
    char key[8];
    uint32_t lemma;
    uint32_t translit;
    uint32_t gloss;
    uint32_t def;
    uint32_t morph;
    uint32_t occStart;
    uint32_t occCount;
};

struct MorphEntry {
    uint32_t code;
    uint32_t desc;
    uint32_t detail;
};

struct XRef {
    uint16_t a;
    uint16_t b;
    int16_t votes;
};

struct ConfDoc {
    uint32_t code;
    uint32_t title;
    uint32_t year;
    uint32_t kind;
    uint32_t secStart;
    uint32_t secCount;
    uint32_t family;
};

namespace family {
constexpr uint32_t Catholic = 1;
constexpr uint32_t Continental = 2;
constexpr uint32_t Presbyterian = 4;
constexpr uint32_t Baptist = 8;
constexpr uint32_t Lutheran = 16;
constexpr uint32_t Other = 32;
constexpr uint32_t All = 63;
}

struct ConfSection {
    uint32_t doc;
    uint32_t label;
    uint32_t title;
    uint32_t question;
    uint32_t text;
    uint32_t group;
    uint32_t proofStart;
    uint32_t proofCount;
};

struct ConfProof {
    uint32_t id;
    uint32_t refStart;
    uint32_t refCount;
};

struct VRange {
    uint16_t a;
    uint16_t b;
};

#pragma pack(pop)

namespace mark {
constexpr char AddOn = 0x01;
constexpr char AddOff = 0x02;
constexpr char RedOn = 0x03;
constexpr char RedOff = 0x04;
constexpr char NameOn = 0x05;
constexpr char NameOff = 0x06;
constexpr char Para = 0x0E;
constexpr char HeadOn = 0x0F;
constexpr char HeadOff = 0x10;
constexpr char Joined = 0x11;
constexpr char BoldOn = 0x12;
constexpr char BoldOff = 0x13;
}

namespace wflag {
constexpr uint16_t NA = 1;
constexpr uint16_t TR = 2;
constexpr uint16_t Byz = 4;
constexpr uint16_t Qere = 8;
constexpr uint16_t Aramaic = 16;
}

inline uint32_t decodeUtf8(std::string_view s, size_t& i) {
    uint8_t c = uint8_t(s[i]);
    if (c < 0x80) { i += 1; return c; }
    if ((c >> 5) == 6 && i + 1 < s.size()) { uint32_t r = (c & 31u) << 6 | (uint8_t(s[i + 1]) & 63u); i += 2; return r; }
    if ((c >> 4) == 14 && i + 2 < s.size()) { uint32_t r = (c & 15u) << 12 | (uint8_t(s[i + 1]) & 63u) << 6 | (uint8_t(s[i + 2]) & 63u); i += 3; return r; }
    if ((c >> 3) == 30 && i + 3 < s.size()) { uint32_t r = (c & 7u) << 18 | (uint8_t(s[i + 1]) & 63u) << 12 | (uint8_t(s[i + 2]) & 63u) << 6 | (uint8_t(s[i + 3]) & 63u); i += 4; return r; }
    i += 1;
    return 0xFFFD;
}

inline void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) out += char(cp);
    else if (cp < 0x800) { out += char(0xC0 | cp >> 6); out += char(0x80 | (cp & 63)); }
    else if (cp < 0x10000) { out += char(0xE0 | cp >> 12); out += char(0x80 | (cp >> 6 & 63)); out += char(0x80 | (cp & 63)); }
    else { out += char(0xF0 | cp >> 18); out += char(0x80 | (cp >> 12 & 63)); out += char(0x80 | (cp >> 6 & 63)); out += char(0x80 | (cp & 63)); }
}

inline uint32_t greekBase(uint32_t cp) {
    if (cp >= 0x391 && cp <= 0x3A9) return cp + 0x20;
    if (cp >= 0x3B1 && cp <= 0x3C9) return cp == 0x3C2 ? 0x3C3 : cp;
    switch (cp) {
        case 0x386: case 0x3AC: return 0x3B1;
        case 0x388: case 0x3AD: return 0x3B5;
        case 0x389: case 0x3AE: return 0x3B7;
        case 0x38A: case 0x390: case 0x3AA: case 0x3AF: case 0x3CA: return 0x3B9;
        case 0x38C: case 0x3CC: return 0x3BF;
        case 0x38E: case 0x3AB: case 0x3B0: case 0x3CB: case 0x3CD: return 0x3C5;
        case 0x38F: case 0x3CE: return 0x3C9;
    }
    if (cp < 0x1F00 || cp > 0x1FFF) return 0;
    uint32_t r = cp & 0xFFF0u, k = cp & 15u;
    switch (r) {
        case 0x1F00: return 0x3B1;
        case 0x1F10: return 0x3B5;
        case 0x1F20: return 0x3B7;
        case 0x1F30: return 0x3B9;
        case 0x1F40: return 0x3BF;
        case 0x1F50: return 0x3C5;
        case 0x1F60: return 0x3C9;
        case 0x1F70: return k < 2 ? 0x3B1 : k < 4 ? 0x3B5 : k < 6 ? 0x3B7 : k < 8 ? 0x3B9 : k < 10 ? 0x3BF : k < 12 ? 0x3C5 : k < 14 ? 0x3C9 : 0;
        case 0x1F80: return 0x3B1;
        case 0x1F90: return 0x3B7;
        case 0x1FA0: return 0x3C9;
        case 0x1FB0: return (k == 5 || k > 12) ? 0 : 0x3B1;
        case 0x1FC0: return (k >= 2 && k <= 7 && k != 5) ? 0x3B7 : (k == 8 || k == 9) ? 0x3B5 : (k >= 10 && k <= 12) ? 0x3B7 : 0;
        case 0x1FD0: return (k <= 3 || (k >= 6 && k <= 11)) ? 0x3B9 : 0;
        case 0x1FE0: return (k == 4 || k == 5 || k == 12) ? 0x3C1 : (k <= 11) ? 0x3C5 : 0;
        case 0x1FF0: return (k >= 2 && k <= 7 && k != 5) ? 0x3C9 : (k == 8 || k == 9) ? 0x3BF : (k >= 10 && k <= 12) ? 0x3C9 : 0;
    }
    return 0;
}

inline uint32_t hebrewBase(uint32_t cp) {
    if (cp < 0x5D0 || cp > 0x5EA) return 0;
    switch (cp) {
        case 0x5DA: return 0x5DB;
        case 0x5DD: return 0x5DE;
        case 0x5DF: return 0x5E0;
        case 0x5E3: return 0x5E4;
        case 0x5E5: return 0x5E6;
    }
    return cp;
}

inline const char* latinFold(uint32_t cp) {
    if (cp < 0xC0 || cp > 0x17F) return nullptr;
    static const char* const t[] = {
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
        "d", "n", "o", "o", "o", "o", "o", nullptr, "o", "u", "u", "u", "u", "y", "th", "ss",
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
        "d", "n", "o", "o", "o", "o", "o", nullptr, "o", "u", "u", "u", "u", "y", "th", "y"};
    if (cp <= 0xFF) return t[cp - 0xC0];
    if (cp == 0x152 || cp == 0x153) return "oe";
    if (cp >= 0x100 && cp <= 0x105) return "a";
    if (cp >= 0x106 && cp <= 0x10D) return "c";
    if (cp >= 0x10E && cp <= 0x111) return "d";
    if (cp >= 0x112 && cp <= 0x11B) return "e";
    if (cp >= 0x11C && cp <= 0x123) return "g";
    if (cp >= 0x124 && cp <= 0x127) return "h";
    if (cp >= 0x128 && cp <= 0x131) return "i";
    if (cp >= 0x132 && cp <= 0x133) return "ij";
    if (cp >= 0x134 && cp <= 0x135) return "j";
    if (cp >= 0x136 && cp <= 0x138) return "k";
    if (cp >= 0x139 && cp <= 0x142) return "l";
    if (cp >= 0x143 && cp <= 0x14B) return "n";
    if (cp >= 0x14C && cp <= 0x151) return "o";
    if (cp >= 0x154 && cp <= 0x159) return "r";
    if (cp >= 0x15A && cp <= 0x161) return "s";
    if (cp >= 0x162 && cp <= 0x167) return "t";
    if (cp >= 0x168 && cp <= 0x173) return "u";
    if (cp >= 0x174 && cp <= 0x175) return "w";
    if (cp >= 0x176 && cp <= 0x178) return "y";
    if (cp >= 0x179 && cp <= 0x17E) return "z";
    return nullptr;
}

inline bool foldCodepoint(uint32_t cp, std::string& out) {
    if (cp < 0x80) {
        if (cp >= 'a' && cp <= 'z') { out += char(cp); return true; }
        if (cp >= 'A' && cp <= 'Z') { out += char(cp + 32); return true; }
        if (cp >= '0' && cp <= '9') { out += char(cp); return true; }
        return false;
    }
    if (const char* f = latinFold(cp)) { out += f; return true; }
    if (uint32_t g = greekBase(cp)) { appendUtf8(out, g); return true; }
    if (uint32_t h = hebrewBase(cp)) { appendUtf8(out, h); return true; }
    return false;
}

inline bool isJoiner(uint32_t cp) {
    return cp < 0x20 || (cp >= 0x300 && cp <= 0x36F) || (cp >= 0x591 && cp <= 0x5C7 && cp != 0x5BE && cp != 0x5C0 && cp != 0x5C3) || cp == 0x200D || cp == 0x2060 || cp == 0x34F;
}

template <class F>
void tokenize(std::string_view s, F&& emit) {
    std::string tok;
    size_t i = 0, start = 0, end = 0;
    bool afterApostrophe = false, pendingApostrophe = false;
    auto flush = [&] {
        if (tok.empty()) return;
        bool drop = afterApostrophe && (tok == "s" || tok == "t" || tok == "d");
        if (!drop) emit(std::string_view(tok), uint32_t(start), uint32_t(end));
        tok.clear();
    };
    while (i < s.size()) {
        size_t at = i;
        uint32_t cp = decodeUtf8(s, i);
        if (isJoiner(cp)) { if (!tok.empty()) end = i; continue; }
        size_t before = tok.size();
        if (foldCodepoint(cp, tok)) {
            if (before == 0) { start = at; afterApostrophe = pendingApostrophe; }
            pendingApostrophe = false;
            end = i;
        } else {
            bool hadToken = !tok.empty();
            flush();
            pendingApostrophe = hadToken && (cp == '\'' || cp == 0x2019);
        }
    }
    flush();
}

inline std::string foldText(std::string_view s) {
    std::string out;
    tokenize(s, [&](std::string_view t, uint32_t, uint32_t) { if (!out.empty()) out += ' '; out += t; });
    return out;
}

}
