#include "canon.h"
#include <algorithm>

namespace skrif {

const BookInfo kBookInfo[kBooks] = {
    {"Gen", "Gen", "Genesis", "Gen.", "Genesis", "Gen.", "Genesis", "", "gn ge"},
    {"Exod", "Exo", "Exodus", "Exod.", "Eksodus", "Eks.", "Exodus", "", "ex"},
    {"Lev", "Lev", "Leviticus", "Lev.", "Levitikus", "Lev.", "Leviticus", "", "lv"},
    {"Num", "Num", "Numbers", "Num.", "Numeri", "Num.", "Numeri", "", "nm nb"},
    {"Deut", "Deu", "Deuteronomy", "Deut.", "Deuteronomium", "Deut.", "Deuteronomium", "", "dt"},
    {"Josh", "Jos", "Joshua", "Josh.", "Josua", "Jos.", "Jozua", "", "jos"},
    {"Judg", "Jdg", "Judges", "Judg.", "Rigters", "Rig.", "Richteren", "", "jdg jdgs jg rig"},
    {"Ruth", "Rut", "Ruth", "Ruth", "Rut", "Rut", "Ruth", "", "rt ru"},
    {"1Sam", "1Sa", "1 Samuel", "1 Sam.", "1 Samuel", "1 Sam.", "1 Samuël", "", "1sm 1sa"},
    {"2Sam", "2Sa", "2 Samuel", "2 Sam.", "2 Samuel", "2 Sam.", "2 Samuël", "", "2sm 2sa"},
    {"1Kgs", "1Ki", "1 Kings", "1 Kgs.", "1 Konings", "1 Kon.", "1 Koningen", "", "1kgs 1kg 1ki"},
    {"2Kgs", "2Ki", "2 Kings", "2 Kgs.", "2 Konings", "2 Kon.", "2 Koningen", "", "2kgs 2kg 2ki"},
    {"1Chr", "1Ch", "1 Chronicles", "1 Chron.", "1 Kronieke", "1 Kron.", "1 Kronieken", "", "1chr 1ch"},
    {"2Chr", "2Ch", "2 Chronicles", "2 Chron.", "2 Kronieke", "2 Kron.", "2 Kronieken", "", "2chr 2ch"},
    {"Ezra", "Ezr", "Ezra", "Ezra", "Esra", "Esra", "Ezra", "", "ezr"},
    {"Neh", "Neh", "Nehemiah", "Neh.", "Nehemia", "Neh.", "Nehemia", "", "ne"},
    {"Esth", "Est", "Esther", "Esther", "Ester", "Est.", "Esther", "", "est es"},
    {"Job", "Job", "Job", "Job", "Job", "Job", "Job", "", "jb"},
    {"Ps", "Psa", "Psalms", "Ps.", "Psalms", "Ps.", "Psalmen", "Psalm", "ps psm pss"},
    {"Prov", "Pro", "Proverbs", "Prov.", "Spreuke", "Spr.", "Spreuken", "", "prv pr spr"},
    {"Eccl", "Ecc", "Ecclesiastes", "Eccles.", "Prediker", "Pred.", "Prediker", "Qoheleth", "eccl ecc pred"},
    {"Song", "Sng", "Song of Solomon", "Song", "Hooglied", "Hoogl.", "Hooglied", "Song of Songs", "sng sos cant canticles hoogl"},
    {"Isa", "Isa", "Isaiah", "Isa.", "Jesaja", "Jes.", "Jesaja", "", "is jes"},
    {"Jer", "Jer", "Jeremiah", "Jer.", "Jeremia", "Jer.", "Jeremia", "", "jr"},
    {"Lam", "Lam", "Lamentations", "Lam.", "Klaagliedere", "Klaagl.", "Klaagliederen", "", "la klaagl"},
    {"Ezek", "Ezk", "Ezekiel", "Ezek.", "Esegiël", "Eseg.", "Ezechiël", "", "ezk eze eseg"},
    {"Dan", "Dan", "Daniel", "Dan.", "Daniël", "Dan.", "Daniël", "", "dn"},
    {"Hos", "Hos", "Hosea", "Hos.", "Hosea", "Hos.", "Hosea", "", "ho"},
    {"Joel", "Jol", "Joel", "Joel", "Joël", "Joël", "Joël", "", "jl jol"},
    {"Amos", "Amo", "Amos", "Amos", "Amos", "Amos", "Amos", "", "am"},
    {"Obad", "Oba", "Obadiah", "Obad.", "Obadja", "Ob.", "Obadja", "", "ob"},
    {"Jonah", "Jon", "Jonah", "Jonah", "Jona", "Jona", "Jona", "", "jon jnh"},
    {"Mic", "Mic", "Micah", "Mic.", "Miga", "Miga", "Micha", "", "mi"},
    {"Nah", "Nam", "Nahum", "Nah.", "Nahum", "Nah.", "Nahum", "", "nam na"},
    {"Hab", "Hab", "Habakkuk", "Hab.", "Habakuk", "Hab.", "Habakuk", "", "hb"},
    {"Zeph", "Zep", "Zephaniah", "Zeph.", "Sefanja", "Sef.", "Zefanja", "", "zep zp sef"},
    {"Hag", "Hag", "Haggai", "Hag.", "Haggai", "Hag.", "Haggaï", "", "hg"},
    {"Zech", "Zec", "Zechariah", "Zech.", "Sagaria", "Sag.", "Zacharia", "", "zec zc sag"},
    {"Mal", "Mal", "Malachi", "Mal.", "Maleagi", "Mal.", "Maleachi", "", "ml"},
    {"Matt", "Mat", "Matthew", "Matt.", "Matteus", "Matt.", "Mattheüs", "Mattheus", "mt"},
    {"Mark", "Mrk", "Mark", "Mark", "Markus", "Mark.", "Markus", "", "mk mrk mr"},
    {"Luke", "Luk", "Luke", "Luke", "Lukas", "Luk.", "Lukas", "", "lk"},
    {"John", "Jhn", "John", "John", "Johannes", "Joh.", "Johannes", "", "jn jhn joh"},
    {"Acts", "Act", "Acts", "Acts", "Handelinge", "Hand.", "Handelingen", "", "ac hand"},
    {"Rom", "Rom", "Romans", "Rom.", "Romeine", "Rom.", "Romeinen", "", "rm ro"},
    {"1Cor", "1Co", "1 Corinthians", "1 Cor.", "1 Korintiërs", "1 Kor.", "1 Korinthe", "", "1co"},
    {"2Cor", "2Co", "2 Corinthians", "2 Cor.", "2 Korintiërs", "2 Kor.", "2 Korinthe", "", "2co"},
    {"Gal", "Gal", "Galatians", "Gal.", "Galasiërs", "Gal.", "Galaten", "", "ga"},
    {"Eph", "Eph", "Ephesians", "Eph.", "Efesiërs", "Ef.", "Efeze", "", "ef"},
    {"Phil", "Php", "Philippians", "Phil.", "Filippense", "Fil.", "Filippenzen", "", "php phl pp fil"},
    {"Col", "Col", "Colossians", "Col.", "Kolossense", "Kol.", "Kolossenzen", "", "kol"},
    {"1Thess", "1Th", "1 Thessalonians", "1 Thess.", "1 Tessalonisense", "1 Tess.", "1 Thessalonicenzen", "", "1th 1tess"},
    {"2Thess", "2Th", "2 Thessalonians", "2 Thess.", "2 Tessalonisense", "2 Tess.", "2 Thessalonicenzen", "", "2th 2tess"},
    {"1Tim", "1Ti", "1 Timothy", "1 Tim.", "1 Timoteus", "1 Tim.", "1 Timotheüs", "1 Timotheus", "1ti 1tm"},
    {"2Tim", "2Ti", "2 Timothy", "2 Tim.", "2 Timoteus", "2 Tim.", "2 Timotheüs", "2 Timotheus", "2ti 2tm"},
    {"Titus", "Tit", "Titus", "Titus", "Titus", "Tit.", "Titus", "", "tit"},
    {"Phlm", "Phm", "Philemon", "Philem.", "Filemon", "Filem.", "Filemon", "", "phm phlm philem filem"},
    {"Heb", "Heb", "Hebrews", "Heb.", "Hebreërs", "Hebr.", "Hebreeën", "", "hb"},
    {"Jas", "Jas", "James", "Jas.", "Jakobus", "Jak.", "Jakobus", "", "jas jm jak"},
    {"1Pet", "1Pe", "1 Peter", "1 Pet.", "1 Petrus", "1 Pet.", "1 Petrus", "", "1pe 1pt 1p"},
    {"2Pet", "2Pe", "2 Peter", "2 Pet.", "2 Petrus", "2 Pet.", "2 Petrus", "", "2pe 2pt 2p"},
    {"1John", "1Jn", "1 John", "1 John", "1 Johannes", "1 Joh.", "1 Johannes", "", "1jn 1jo 1jhn 1joh"},
    {"2John", "2Jn", "2 John", "2 John", "2 Johannes", "2 Joh.", "2 Johannes", "", "2jn 2jo 2jhn 2joh"},
    {"3John", "3Jn", "3 John", "3 John", "3 Johannes", "3 Joh.", "3 Johannes", "", "3jn 3jo 3jhn 3joh"},
    {"Jude", "Jud", "Jude", "Jude", "Judas", "Jud.", "Judas", "", "jud jude jd"},
    {"Rev", "Rev", "Revelation", "Rev.", "Openbaring", "Openb.", "Openbaring", "Apocalypse", "rv re op openb"},
    {"Tob", "", "Tobit", "Tob.", "Tobit", "Tob.", "Tobias", "Tobias", "tb tob"},
    {"Jdt", "", "Judith", "Jdt.", "Judit", "Judit", "Judith", "", "jdt jdth"},
    {"AddEsth", "", "Additions to Esther", "Add. Esth.", "Byvoegings tot Ester", "Byv. Est.", "Toevoegsel op Esther", "Rest of Esther", "esg addesth"},
    {"Wis", "", "Wisdom", "Wis.", "Wysheid", "Wysh.", "Wijsheid", "Wisdom of Solomon", "wis ws wisd"},
    {"Sir", "", "Sirach", "Sir.", "Sirag", "Sir.", "Jezus Sirach", "Ecclesiasticus", "sir ecclus"},
    {"Bar", "", "Baruch", "Bar.", "Barug", "Bar.", "Baruch", "", "bar"},
    {"PrAzar", "", "Song of the Three", "Song Three", "Lied van die drie jongmanne", "Lied Drie", "Gezang der drie mannen", "Prayer of Azariah", "s3y prazar"},
    {"Sus", "", "Susanna", "Sus.", "Susanna", "Sus.", "Susanna", "", "sus"},
    {"Bel", "", "Bel and the Dragon", "Bel", "Bel en die draak", "Bel", "Bel en de draak", "", "bel"},
    {"1Macc", "", "1 Maccabees", "1 Macc.", "1 Makkabeërs", "1 Makk.", "1 Makkabeeën", "", "1ma 1mac 1macc 1makk"},
    {"2Macc", "", "2 Maccabees", "2 Macc.", "2 Makkabeërs", "2 Makk.", "2 Makkabeeën", "", "2ma 2mac 2macc 2makk"},
    {"1Esd", "", "1 Esdras", "1 Esd.", "1 Esdras", "1 Esdr.", "3 Esdras", "3 Esdras", "1es 1esd"},
    {"PrMan", "", "Prayer of Manasseh", "Pr. Man.", "Gebed van Manasse", "Geb. Man.", "Gebed van Manasse", "", "prman man"},
    {"2Esd", "", "2 Esdras", "2 Esd.", "2 Esdras", "2 Esdr.", "4 Esdras", "4 Esdras", "2es 2esd"},
};

void Canon::build(const uint16_t* chapters, const uint16_t* verses) {
    int total = 0;
    for (int b = 0; b < kBooks; ++b) {
        chaptersIn[b] = chapters[b];
        chapterStart[b] = uint16_t(total);
        total += chapters[b];
    }
    chapterStart[kBooks] = uint16_t(total);
    versesIn.assign(verses, verses + total);
    verseStart.resize(total + 1);
    bookOfChapter.resize(total);
    uint32_t v = 0;
    for (int b = 0; b < kBooks; ++b)
        for (int c = chapterStart[b]; c < chapterStart[b + 1]; ++c) {
            bookOfChapter[c] = uint8_t(b);
            verseStart[c] = v;
            v += versesIn[c];
        }
    verseStart[total] = v;
}

int Canon::chapterIndex(int book, int chapter) const {
    if (book < 0 || book >= kBooks || chapter < 1 || chapter > chaptersIn[book]) return -1;
    return chapterStart[book] + chapter - 1;
}

int Canon::vid(int book, int chapter, int verse) const {
    int c = chapterIndex(book, chapter);
    if (c < 0 || verse < 1 || verse > versesIn[c]) return -1;
    return int(verseStart[c]) + verse - 1;
}

int Canon::chapterOf(int vid) const {
    auto it = std::upper_bound(verseStart.begin(), verseStart.end(), uint32_t(vid));
    return int(it - verseStart.begin()) - 1;
}

Ref Canon::ref(int vid) const {
    Ref r;
    if (vid < 0 || vid >= verseCount()) return r;
    int c = chapterOf(vid);
    r.book = bookOfChapter[c];
    r.chapter = c - chapterStart[r.book] + 1;
    r.verse = vid - int(verseStart[c]) + 1;
    return r;
}

Ref Canon::chapterRef(int chapterIdx) const {
    Ref r;
    if (chapterIdx < 0 || chapterIdx >= chapterCount()) return r;
    r.book = bookOfChapter[chapterIdx];
    r.chapter = chapterIdx - chapterStart[r.book] + 1;
    return r;
}

static std::string foldKey(std::string_view s) {
    std::string out;
    size_t i = 0;
    while (i < s.size()) foldCodepoint(decodeUtf8(s, i), out);
    return out;
}

struct BookKeys {
    std::vector<std::string> names[kBooks];
    std::vector<std::string> aliases[kBooks];
    BookKeys() {
        for (int b = 0; b < kBooks; ++b) {
            const BookInfo& k = kBookInfo[b];
            for (const char* n : {k.name, k.af, k.nl, k.alt, k.osis, k.step, k.abbr, k.afAbbr}) {
                std::string f = foldKey(n);
                if (f.empty()) continue;
                if (std::find(names[b].begin(), names[b].end(), f) == names[b].end()) names[b].push_back(f);
            }
            std::string_view a = k.aliases;
            size_t p = 0;
            while (p < a.size()) {
                size_t e = a.find(' ', p);
                if (e == std::string_view::npos) e = a.size();
                if (e > p) aliases[b].emplace_back(a.substr(p, e - p));
                p = e + 1;
            }
        }
    }
};

static const BookKeys& keys() {
    static const BookKeys k;
    return k;
}

static int lookupBook(const std::string& key, bool prefixOnly) {
    const BookKeys& k = keys();
    if (key.empty()) return -1;
    if (!prefixOnly)
        for (int b = 0; b < kBooks; ++b)
            for (const auto& a : k.aliases[b])
                if (a == key) return b;
    for (int b = 0; b < kBooks; ++b)
        for (const auto& n : k.names[b])
            if (n == key) return b;
    bool numbered = key[0] >= '1' && key[0] <= '3';
    size_t need = numbered ? 2 : 2;
    if (key.size() < need) return -1;
    for (int b = 0; b < kBooks; ++b)
        for (const auto& n : k.names[b])
            if (n.size() > key.size() && n.compare(0, key.size(), key) == 0) return b;
    return -1;
}

static bool isLetterAt(std::string_view s, size_t i) {
    if (i >= s.size()) return false;
    size_t j = i;
    uint32_t cp = decodeUtf8(s, j);
    if (cp >= '0' && cp <= '9') return false;
    std::string tmp;
    return foldCodepoint(cp, tmp);
}

static size_t readWord(std::string_view s, size_t i, std::string& out) {
    while (i < s.size()) {
        size_t j = i;
        uint32_t cp = decodeUtf8(s, j);
        if (cp >= '0' && cp <= '9') break;
        if (isJoiner(cp)) { i = j; continue; }
        if (!foldCodepoint(cp, out)) break;
        i = j;
    }
    return i;
}

static size_t skipSpace(std::string_view s, size_t i) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || uint8_t(s[i]) == 0xA0)) ++i;
    while (i + 1 < s.size() && uint8_t(s[i]) == 0xC2 && uint8_t(s[i + 1]) == 0xA0) i += 2;
    return i;
}

static int matchBook(std::string_view s, size_t pos, size_t& end, size_t& keyLen) {
    size_t i = skipSpace(s, pos);
    auto attempt = [&](size_t wordAt, char ord) -> int {
        std::string word;
        size_t e = readWord(s, wordAt, word);
        if (word.empty()) return -1;
        std::string key = ord ? std::string(1, ord) + word : word;
        int b = lookupBook(key, false);
        if (b < 0) return -1;
        size_t stop = e;
        for (;;) {
            size_t n = skipSpace(s, stop);
            if (n == stop || !isLetterAt(s, n)) break;
            std::string more;
            size_t e2 = readWord(s, n, more);
            int b2 = lookupBook(key + more, true);
            if (b2 < 0) break;
            key += more;
            b = b2;
            stop = e2;
        }
        end = stop;
        keyLen = key.size();
        return b;
    };
    if (i < s.size() && s[i] >= '1' && s[i] <= '3' && !(i + 1 < s.size() && s[i + 1] >= '0' && s[i + 1] <= '9')) {
        size_t j = i + 1;
        if (j + 1 < s.size() && ((s[j] == 's' && s[j + 1] == 't') || (s[j] == 'n' && s[j + 1] == 'd') || (s[j] == 'r' && s[j + 1] == 'd'))) j += 2;
        if (j < s.size() && s[j] == '.') ++j;
        j = skipSpace(s, j);
        int b = attempt(j, s[i]);
        if (b >= 0) return b;
        return -1;
    }
    {
        size_t j = i;
        int n = 0;
        while (j < s.size() && (s[j] == 'I' || s[j] == 'i') && n < 3) { ++j; ++n; }
        if (n > 0 && j < s.size() && (s[j] == ' ' || s[j] == '.')) {
            size_t w = skipSpace(s, s[j] == '.' ? j + 1 : j);
            if (isLetterAt(s, w)) {
                int b = attempt(w, char('0' + n));
                if (b >= 0) return b;
            }
        }
    }
    static const char* const ordWords[] = {"first", "second", "third"};
    for (int n = 0; n < 3; ++n) {
        size_t L = strlen(ordWords[n]);
        if (i + L < s.size() && s[i + L] == ' ') {
            bool same = true;
            for (size_t q = 0; q < L && same; ++q) same = (s[i + q] | 32) == ordWords[n][q];
            if (same) {
                int b = attempt(skipSpace(s, i + L), char('1' + n));
                if (b >= 0) return b;
            }
        }
    }
    return attempt(i, 0);
}

static bool readNumber(std::string_view s, size_t& i, int& out) {
    size_t j = i;
    int v = 0, digits = 0;
    while (j < s.size() && s[j] >= '0' && s[j] <= '9' && digits < 4) { v = v * 10 + (s[j] - '0'); ++j; ++digits; }
    if (!digits) return false;
    if (j < s.size() && s[j] >= '0' && s[j] <= '9') return false;
    out = v;
    i = j;
    return true;
}

static bool rangeMark(std::string_view s, size_t& i) {
    size_t j = skipSpace(s, i);
    if (j < s.size() && s[j] == '-') { i = skipSpace(s, j + 1); return true; }
    if (j + 2 < s.size() && uint8_t(s[j]) == 0xE2 && uint8_t(s[j + 1]) == 0x80 && (uint8_t(s[j + 2]) == 0x93 || uint8_t(s[j + 2]) == 0x94)) { i = skipSpace(s, j + 3); return true; }
    if (j > i && j + 2 < s.size() && s[j] == 't' && s[j + 1] == 'o' && s[j + 2] == ' ') { i = skipSpace(s, j + 3); return true; }
    if (j > i && j + 3 < s.size() && s[j] == 't' && s[j + 1] == 'o' && s[j + 2] == 't' && s[j + 3] == ' ') { i = skipSpace(s, j + 4); return true; }
    return false;
}

static bool parseNumbers(const Canon& c, std::string_view s, size_t& i, int book, int ctxChapter, Span& out, bool& hadVerse) {
    size_t j = skipSpace(s, i);
    int ch = 0, v1 = 0;
    hadVerse = false;
    bool lead = j < s.size() && s[j] == ':';
    if (lead) {
        ++j;
        if (ctxChapter < 1 || !readNumber(s, j, v1)) return false;
        ch = ctxChapter;
        hadVerse = true;
    } else {
        if (!readNumber(s, j, ch)) return false;
        size_t k = j;
        if (k < s.size() && (s[k] == ':' || s[k] == '.')) {
            size_t q = skipSpace(s, k + 1);
            int v = 0;
            if (readNumber(s, q, v)) { v1 = v; j = q; hadVerse = true; }
        }
    }
    if (!hadVerse && c.chaptersIn[book] == 1 && ch > 1) { v1 = ch; ch = 1; hadVerse = true; }
    int ch2 = ch, v2 = v1;
    size_t r = j;
    if (rangeMark(s, r)) {
        int n = 0;
        size_t q = r;
        if (readNumber(s, q, n)) {
            if (q < s.size() && (s[q] == ':' || s[q] == '.') && q + 1 < s.size() && s[q + 1] >= '0' && s[q + 1] <= '9') {
                size_t q2 = q + 1;
                int v = 0;
                if (readNumber(s, q2, v)) { ch2 = n; v2 = v; j = q2; if (!hadVerse) { v1 = 1; hadVerse = true; } }
            } else if (hadVerse) { v2 = n; j = q; }
            else { ch2 = n; j = q; }
        }
    } else if (hadVerse) {
        size_t q = j;
        while (q < s.size() && s[q] == ',') {
            size_t q2 = skipSpace(s, q + 1);
            int n = 0;
            if (!readNumber(s, q2, n) || n != v2 + 1) break;
            if (q2 < s.size() && (s[q2] == ':' || s[q2] == '.') && q2 + 1 < s.size() && s[q2 + 1] >= '0' && s[q2 + 1] <= '9') break;
            v2 = n;
            j = q2;
            q = q2;
        }
    }
    int ci = c.chapterIndex(book, ch), ci2 = c.chapterIndex(book, ch2);
    if (ci < 0 || ci2 < 0) return false;
    if (c.shift && hadVerse) {
        v1 = std::max(1, v1 - c.shift[ci]);
        v2 = std::max(1, v2 - c.shift[ci2]);
    }
    if (!hadVerse) {
        out.a = int(c.verseStart[ci]);
        out.b = int(c.verseStart[ci2 + 1]) - 1;
    } else {
        if (v1 < 1 || v1 > c.versesIn[ci]) return false;
        if (v2 > c.versesIn[ci2]) v2 = c.versesIn[ci2];
        if (v2 < 1) return false;
        out.a = int(c.verseStart[ci]) + v1 - 1;
        out.b = int(c.verseStart[ci2]) + v2 - 1;
    }
    if (out.b < out.a) out.b = out.a;
    i = j;
    return true;
}

bool parseRef(const Canon& c, std::string_view text, Span& out, int contextBook, int contextChapter) {
    size_t end = 0, keyLen = 0;
    size_t i = skipSpace(text, 0);
    if (i >= text.size()) return false;
    int book = -1;
    bool numericStart = (text[i] >= '0' && text[i] <= '9') || text[i] == ':';
    if (!numericStart || (text[i] >= '1' && text[i] <= '3')) book = matchBook(text, i, end, keyLen);
    if (book >= 0) {
        i = end;
        if (i < text.size() && text[i] == '.') ++i;
        size_t j = skipSpace(text, i);
        if (j >= text.size()) {
            out.a = int(c.verseStart[c.chapterStart[book]]);
            out.b = int(c.verseStart[c.chapterStart[book] + 1]) - 1;
            return true;
        }
        bool hv;
        return parseNumbers(c, text, i, book, 0, out, hv);
    }
    if (contextBook < 0 || !numericStart) return false;
    bool hv;
    return parseNumbers(c, text, i, contextBook, contextChapter, out, hv);
}

bool parseOsis(const Canon& c, std::string_view text, Span& out) {
    auto one = [&](std::string_view t, int& book, int& ch, int& v) -> bool {
        size_t d = t.find('.');
        std::string_view name = t.substr(0, d);
        int b = findBookOsis(name);
        if (b < 0) b = findBookStep(name);
        if (b < 0) return false;
        book = b;
        ch = 0;
        v = 0;
        if (d == std::string_view::npos) return true;
        size_t i = d + 1;
        if (!readNumber(t, i, ch)) return false;
        if (i < t.size() && t[i] == '.') { ++i; readNumber(t, i, v); }
        return true;
    };
    size_t dash = text.find('-');
    int b1, c1, v1;
    if (!one(text.substr(0, dash), b1, c1, v1)) return false;
    int b2 = b1, c2 = c1, v2 = v1;
    if (dash != std::string_view::npos) {
        std::string_view rest = text.substr(dash + 1);
        if (!rest.empty() && rest[0] >= '0' && rest[0] <= '9' && rest.find('.') == std::string_view::npos) {
            size_t i = 0;
            int n = 0;
            if (readNumber(rest, i, n)) { if (v1) v2 = n; else c2 = n; }
        } else if (!one(rest, b2, c2, v2)) { b2 = b1; c2 = c1; v2 = v1; }
    }
    if (c1 == 0) { c1 = 1; c2 = c.chaptersIn[b2]; }
    int ci = c.chapterIndex(b1, c1), ci2 = c.chapterIndex(b2, c2);
    if (ci < 0 || ci2 < 0) return false;
    if (v1 == 0) {
        out.a = int(c.verseStart[ci]);
        out.b = int(c.verseStart[ci2 + 1]) - 1;
    } else {
        if (v1 > c.versesIn[ci]) return false;
        if (v2 == 0 || v2 > c.versesIn[ci2]) v2 = c.versesIn[ci2];
        out.a = int(c.verseStart[ci]) + v1 - 1;
        out.b = int(c.verseStart[ci2]) + v2 - 1;
    }
    if (out.b < out.a) out.b = out.a;
    return true;
}

void scanRefs(const Canon& c, std::string_view text, const std::function<void(size_t, size_t, Span)>& emit) {
    size_t i = 0;
    int lastBook = -1;
    while (i < text.size()) {
        bool boundary = i == 0 || !(isLetterAt(text, i - 1) || (text[i - 1] >= '0' && text[i - 1] <= '9') || (uint8_t(text[i - 1]) & 0xC0) == 0x80);
        uint8_t ch = uint8_t(text[i]);
        bool upper = (ch >= 'A' && ch <= 'Z') || (ch >= '1' && ch <= '3');
        if (boundary && upper) {
            size_t end = 0, keyLen = 0;
            int b = matchBook(text, i, end, keyLen);
            if (b >= 0 && keyLen >= 2) {
                size_t j = end;
                if (j < text.size() && text[j] == '.') ++j;
                Span sp;
                bool hv = false;
                size_t k = j;
                if (parseNumbers(c, text, k, b, 0, sp, hv) && (hv || keyLen >= 4)) {
                    emit(i, k, sp);
                    lastBook = b;
                    size_t q = k;
                    Span last = sp;
                    for (;;) {
                        size_t n = q;
                        bool comma = n < text.size() && text[n] == ',';
                        if (n < text.size() && (text[n] == ';' || text[n] == ',')) n = skipSpace(text, n + 1);
                        else break;
                        if (n >= text.size() || !(text[n] >= '0' && text[n] <= '9')) break;
                        Span more;
                        bool hv2 = false;
                        size_t m = n;
                        Ref lr = c.ref(last.b);
                        if (parseNumbers(c, text, m, lastBook, 0, more, hv2) && hv2) {
                        } else if (comma && hv) {
                            m = n;
                            int v = 0;
                            if (!readNumber(text, m, v)) break;
                            int lci = c.chapterIndex(lr.book, lr.chapter);
                            v -= c.shift ? c.shift[lci] : 0;
                            if (v <= lr.verse || v > c.versesIn[lci]) break;
                            more.a = more.b = int(c.verseStart[lci]) + v - 1;
                        } else break;
                        emit(n, m, more);
                        last = more;
                        q = m;
                    }
                    i = q;
                    continue;
                }
            }
        }
        ++i;
    }
}

int findBookOsis(std::string_view id) {
    for (int b = 0; b < kBooks; ++b)
        if (id == kBookInfo[b].osis) return b;
    return -1;
}

int findBookStep(std::string_view id) {
    for (int b = 0; b < kBooks; ++b)
        if (id == kBookInfo[b].step) return b;
    return -1;
}

int findBookName(std::string_view name) {
    size_t end = 0, keyLen = 0;
    return matchBook(name, 0, end, keyLen);
}

const char* bookName(int book, Lang lang) {
    const BookInfo& k = kBookInfo[book];
    return lang == Lang::Afrikaans ? k.af : lang == Lang::Dutch ? k.nl : k.name;
}

std::string roman(int n) {
    static const int v[] = {1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1};
    static const char* const s[] = {"M", "CM", "D", "CD", "C", "XC", "L", "XL", "X", "IX", "V", "IV", "I"};
    std::string out;
    for (int i = 0; i < 13; ++i)
        while (n >= v[i]) { out += s[i]; n -= v[i]; }
    return out;
}

static std::string bookLabel(int book, RefStyle style, Lang lang) {
    if (style == RefStyle::Full) return bookName(book, lang);
    if (lang == Lang::Afrikaans) return kBookInfo[book].afAbbr;
    if (lang != Lang::English) return bookName(book, lang);
    return kBookInfo[book].abbr;
}

std::string formatRef(const Canon& c, const Ref& r, RefStyle style, Lang lang) {
    if (!r.valid()) return {};
    std::string out = bookLabel(r.book, style, lang);
    if (r.chapter > 0) {
        out += ' ';
        int shownVerse = c.shown(c.chapterIndex(r.book, r.chapter), r.verse);
        if (c.chaptersIn[r.book] == 1 && r.verse > 0) return out + std::to_string(shownVerse);
        out += std::to_string(r.chapter);
        if (r.verse > 0) { out += ':'; out += std::to_string(shownVerse); }
    }
    return out;
}

static const char* rangeWord(Lang lang) { return lang == Lang::English ? " to " : " tot "; }

static std::string spanTail(const Canon& c, Span s, bool withChapter, Lang lang) {
    const char* to = rangeWord(lang);
    Ref a = c.ref(s.a), b = c.ref(s.b);
    int ca = c.chapterIndex(a.book, a.chapter), cb = c.chapterIndex(b.book, b.chapter);
    bool single = c.chaptersIn[a.book] == 1;
    bool wholeA = a.verse == 1, wholeB = b.verse == c.versesIn[cb];
    std::string out;
    int sa = c.shown(ca, a.verse), sb = c.shown(cb, b.verse);
    auto cv = [&](const Ref& r) {
        int sv = c.shown(c.chapterIndex(r.book, r.chapter), r.verse);
        return single ? std::to_string(sv) : std::to_string(r.chapter) + ":" + std::to_string(sv);
    };
    if (wholeA && wholeB && !(ca == cb && c.versesIn[ca] == 1)) {
        if (single) return {};
        out = std::to_string(a.chapter);
        if (cb != ca) out += to + std::to_string(b.chapter);
        return out;
    }
    out = withChapter ? cv(a) : std::to_string(sa);
    if (s.b == s.a) return out;
    if (ca == cb) {
        out += (s.b == s.a + 1) ? ", " : to;
        out += std::to_string(sb);
    } else {
        out += to + cv(b);
    }
    return out;
}

std::string formatSpan(const Canon& c, Span s, RefStyle style, Lang lang) {
    if (!s.valid()) return {};
    Ref a = c.ref(s.a), b = c.ref(s.b);
    if (a.book != b.book) {
        return formatRef(c, a, style, lang) + rangeWord(lang) + formatRef(c, b, style, lang);
    }
    std::string tail = spanTail(c, s, true, lang);
    std::string out = bookLabel(a.book, style, lang);
    if (!tail.empty()) { out += ' '; out += tail; }
    return out;
}

std::string formatSpanShort(const Canon& c, Span s, int contextBook, int contextChapter, Lang lang) {
    if (!s.valid()) return {};
    Ref a = c.ref(s.a), b = c.ref(s.b);
    if (a.book != contextBook || b.book != contextBook) return formatSpan(c, s, RefStyle::Abbrev, lang);
    if (a.chapter == contextChapter && b.chapter == contextChapter) return "v. " + spanTail(c, s, false, lang);
    return spanTail(c, s, true, lang);
}

}
