#include "../core/canon.h"
#include "json.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <unordered_map>
#include <vector>

using namespace skrif;

[[noreturn]] static void fail(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static std::string readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) fail("cannot open %s", path.c_str());
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (s.size() >= 3 && uint8_t(s[0]) == 0xEF && uint8_t(s[1]) == 0xBB && uint8_t(s[2]) == 0xBF) s.erase(0, 3);
    return s;
}

struct Pool {
    std::string data = std::string(1, '\0');
    std::unordered_map<std::string, uint32_t> seen;
    uint32_t add(std::string_view s) {
        if (s.empty()) return 0;
        std::string key(s);
        auto it = seen.find(key);
        if (it != seen.end()) return it->second;
        uint32_t off = uint32_t(data.size());
        data.append(key);
        data += '\0';
        seen.emplace(std::move(key), off);
        return off;
    }
};

struct Section {
    uint32_t id;
    uint32_t index;
    std::string data;
};

static std::vector<Section> g_sections;

template <class T>
static void addVec(uint32_t id, uint32_t index, const std::vector<T>& v) {
    Section s{id, index, {}};
    s.data.assign(reinterpret_cast<const char*>(v.data()), v.size() * sizeof(T));
    g_sections.push_back(std::move(s));
}

static void addRaw(uint32_t id, uint32_t index, std::string data) {
    g_sections.push_back(Section{id, index, std::move(data)});
}

static std::vector<std::string_view> splitTabs(std::string_view line) {
    std::vector<std::string_view> out;
    size_t p = 0;
    for (;;) {
        size_t e = line.find('\t', p);
        if (e == std::string_view::npos) { out.push_back(line.substr(p)); break; }
        out.push_back(line.substr(p, e - p));
        p = e + 1;
    }
    return out;
}

static std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
    return s;
}

template <class F>
static void eachLine(std::string_view s, F&& f) {
    size_t p = 0;
    while (p < s.size()) {
        size_t e = s.find('\n', p);
        if (e == std::string_view::npos) e = s.size();
        std::string_view line = s.substr(p, e - p);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        f(line);
        p = e + 1;
    }
}

static void decodeEntities(std::string_view t, std::string& out) {
    size_t i = 0;
    while (i < t.size()) {
        if (t[i] != '&') { out += t[i++]; continue; }
        size_t e = t.find(';', i);
        if (e == std::string_view::npos || e - i > 10) { out += t[i++]; continue; }
        std::string_view n = t.substr(i + 1, e - i - 1);
        if (n == "amp") out += '&';
        else if (n == "lt") out += '<';
        else if (n == "gt") out += '>';
        else if (n == "quot") out += '"';
        else if (n == "apos") out += '\'';
        else if (n == "nbsp") out += ' ';
        else if (!n.empty() && n[0] == '#') {
            uint32_t cp = 0;
            if (n.size() > 1 && (n[1] == 'x' || n[1] == 'X')) cp = uint32_t(strtoul(std::string(n.substr(2)).c_str(), nullptr, 16));
            else cp = uint32_t(strtoul(std::string(n.substr(1)).c_str(), nullptr, 10));
            appendUtf8(out, cp);
        } else { out += t[i++]; continue; }
        i = e + 1;
    }
}

struct Xml {
    enum Kind { Open, Close, Empty, Text, End };
    std::string_view s;
    size_t i = 0;
    Kind kind = End;
    std::string_view name, attrs, text;

    bool next() {
        for (;;) {
            if (i >= s.size()) { kind = End; return false; }
            if (s[i] != '<') {
                size_t e = s.find('<', i);
                if (e == std::string_view::npos) e = s.size();
                text = s.substr(i, e - i);
                i = e;
                kind = Text;
                return true;
            }
            if (s.compare(i, 4, "<!--") == 0) {
                size_t e = s.find("-->", i);
                i = e == std::string_view::npos ? s.size() : e + 3;
                continue;
            }
            if (i + 1 < s.size() && (s[i + 1] == '?' || s[i + 1] == '!')) {
                size_t e = s.find('>', i);
                i = e == std::string_view::npos ? s.size() : e + 1;
                continue;
            }
            size_t e = s.find('>', i);
            if (e == std::string_view::npos) { kind = End; return false; }
            std::string_view body = s.substr(i + 1, e - i - 1);
            i = e + 1;
            if (!body.empty() && body[0] == '/') {
                kind = Close;
                name = trim(body.substr(1));
                attrs = {};
                return true;
            }
            kind = Open;
            if (!body.empty() && body.back() == '/') { kind = Empty; body.remove_suffix(1); }
            size_t sp = body.find_first_of(" \t\r\n");
            name = body.substr(0, sp);
            attrs = sp == std::string_view::npos ? std::string_view() : body.substr(sp + 1);
            return true;
        }
    }
};

static std::string_view attr(std::string_view attrs, std::string_view key) {
    size_t p = 0;
    for (;;) {
        p = attrs.find(key, p);
        if (p == std::string_view::npos) return {};
        size_t q = p + key.size();
        bool startOk = p == 0 || attrs[p - 1] == ' ' || attrs[p - 1] == '\t' || attrs[p - 1] == '\n';
        if (startOk && q + 1 < attrs.size() && attrs[q] == '=' && (attrs[q + 1] == '"' || attrs[q + 1] == '\'')) {
            char quote = attrs[q + 1];
            size_t e = attrs.find(quote, q + 2);
            if (e == std::string_view::npos) return {};
            return attrs.substr(q + 2, e - q - 2);
        }
        p = q;
    }
}

struct Sink {
    std::string out;
    bool space = false;
    bool content = false;
    bool upper = false;

    void text(std::string_view t) {
        for (char c : t) {
            if (c == ' ' || c == '\n' || c == '\r' || c == '\t') { space = true; continue; }
            if (space && content) out += ' ';
            space = false;
            content = true;
            out += (upper && c >= 'a' && c <= 'z') ? char(c - 32) : c;
        }
    }
    void on(char code) {
        if (space && content) { out += ' '; space = false; }
        out += code;
    }
    void off(char code) { out += code; }
    void flushSpace() {
        if (space && content) out += ' ';
        space = false;
    }
};

struct TagTmp {
    uint16_t start;
    uint16_t len;
    std::vector<uint16_t> nums;
};

struct Kjv {
    uint16_t chapters[kBooks] = {};
    std::vector<uint16_t> versesIn;
    std::vector<std::string> verse;
    std::vector<std::vector<TagTmp>> tags;
    std::vector<std::string> note;
    std::vector<std::string> title;
};

static void parseLemma(std::string_view lemma, std::vector<uint16_t>& nums) {
    size_t p = 0;
    while ((p = lemma.find("strong:", p)) != std::string_view::npos) {
        p += 7;
        if (p < lemma.size() && (lemma[p] == 'H' || lemma[p] == 'G')) ++p;
        int v = 0;
        while (p < lemma.size() && lemma[p] >= '0' && lemma[p] <= '9') v = v * 10 + (lemma[p++] - '0');
        if (v > 0 && v < 65535) nums.push_back(uint16_t(v));
    }
}

static Kjv parseKjv(const std::string& path) {
    std::string src = readFile(path);
    Kjv k;
    Xml x{src};
    int book = -1, skipDepth = 0;
    bool inVerse = false, inRed = false, pendingPara = false;
    std::string pendingHead;
    Sink verse, title, head, note, none;
    std::vector<Sink*> stack{&none};
    std::vector<TagTmp> curTags;
    std::vector<std::string> curNotes;
    std::vector<int> wStack;
    enum Capture { CapNone, CapSkipTitle, CapPsalm, CapHead, CapNote };
    std::vector<Capture> caps;

    auto cur = [&]() -> Sink& { return *stack.back(); };
    auto endVerse = [&] {
        if (!inVerse) return;
        if (inRed) verse.off(mark::RedOff);
        k.verse.push_back(verse.out);
        k.tags.push_back(curTags);
        std::string n;
        for (auto& s : curNotes) { if (!n.empty()) n += '\n'; n += s; }
        k.note.push_back(n);
        curTags.clear();
        curNotes.clear();
        inVerse = false;
    };

    while (x.next()) {
        if (skipDepth > 0) {
            if (x.kind == Xml::Open && x.name == "div") ++skipDepth;
            else if (x.kind == Xml::Close && x.name == "div") --skipDepth;
            continue;
        }
        if (x.kind == Xml::Text) {
            if (book < 0) continue;
            std::string t;
            decodeEntities(x.text, t);
            cur().text(t);
            continue;
        }
        std::string_view n = x.name;
        if (n == "div") {
            if (x.kind == Xml::Open) {
                std::string_view type = attr(x.attrs, "type");
                if (type == "book") {
                    book = findBookOsis(attr(x.attrs, "osisID"));
                    if (book < 0) skipDepth = 1;
                } else if (type == "colophon") skipDepth = 1;
            }
            continue;
        }
        if (book < 0) continue;
        if (n == "chapter") {
            if (x.kind == Xml::Open) {
                endVerse();
                k.chapters[book]++;
                k.versesIn.push_back(0);
                k.title.emplace_back();
            }
            continue;
        }
        if (n == "verse") {
            if (!attr(x.attrs, "sID").empty()) {
                endVerse();
                std::string_view id = attr(x.attrs, "osisID");
                size_t dot = id.rfind('.');
                int v = atoi(std::string(id.substr(dot + 1)).c_str());
                int expect = k.versesIn.back() + 1;
                if (v != expect) fail("KJV verse order: %.*s expected %d", int(id.size()), id.data(), expect);
                k.versesIn.back()++;
                verse = Sink();
                inVerse = true;
                stack.assign(1, &verse);
                if (!pendingHead.empty()) {
                    verse.out += mark::HeadOn;
                    verse.out += pendingHead;
                    verse.out += mark::HeadOff;
                    pendingHead.clear();
                }
                if (pendingPara) { verse.out += mark::Para; pendingPara = false; }
                if (inRed) verse.on(mark::RedOn);
            } else {
                endVerse();
                stack.assign(1, &none);
            }
            continue;
        }
        if (n == "title") {
            if (x.kind == Xml::Open) {
                std::string_view type = attr(x.attrs, "type");
                if (type == "psalm") { title = Sink(); stack.push_back(&title); caps.push_back(CapPsalm); }
                else if (type == "acrostic") { head = Sink(); stack.push_back(&head); caps.push_back(CapHead); }
                else { stack.push_back(&none); caps.push_back(CapSkipTitle); }
            } else if (x.kind == Xml::Close && !caps.empty()) {
                Capture c = caps.back();
                caps.pop_back();
                if (stack.size() > 1) stack.pop_back();
                if (c == CapPsalm && !k.title.empty()) k.title.back() = title.out;
                if (c == CapHead) pendingHead = head.out;
                none = Sink();
            }
            continue;
        }
        if (n == "note") {
            if (x.kind == Xml::Open) { note = Sink(); stack.push_back(&note); caps.push_back(CapNote); }
            else if (x.kind == Xml::Close && !caps.empty() && caps.back() == CapNote) {
                caps.pop_back();
                if (stack.size() > 1) stack.pop_back();
                if (inVerse && !note.out.empty()) curNotes.push_back(note.out);
            }
            continue;
        }
        if (n == "catchWord") {
            if (x.kind == Xml::Open) cur().on(mark::AddOn);
            else if (x.kind == Xml::Close) cur().off(mark::AddOff);
            continue;
        }
        if (n == "w") {
            bool target = inVerse && stack.back() == &verse;
            if (x.kind == Xml::Open) {
                if (target) {
                    verse.flushSpace();
                    TagTmp t;
                    t.start = uint16_t(verse.out.size());
                    t.len = 0;
                    parseLemma(attr(x.attrs, "lemma"), t.nums);
                    curTags.push_back(std::move(t));
                    wStack.push_back(int(curTags.size()) - 1);
                } else wStack.push_back(-1);
            } else if (x.kind == Xml::Close && !wStack.empty()) {
                int idx = wStack.back();
                wStack.pop_back();
                if (idx >= 0 && idx < int(curTags.size())) curTags[idx].len = uint16_t(verse.out.size() - curTags[idx].start);
            }
            continue;
        }
        if (n == "transChange") {
            if (x.kind == Xml::Open) cur().on(mark::AddOn);
            else if (x.kind == Xml::Close) cur().off(mark::AddOff);
            continue;
        }
        if (n == "divineName") {
            if (x.kind == Xml::Open) { cur().on(mark::NameOn); cur().upper = true; }
            else if (x.kind == Xml::Close) { cur().off(mark::NameOff); cur().upper = false; }
            continue;
        }
        if (n == "q") {
            if (x.kind == Xml::Open) { inRed = true; if (inVerse) verse.on(mark::RedOn); }
            else if (x.kind == Xml::Close) { if (inVerse && inRed) verse.off(mark::RedOff); inRed = false; }
            continue;
        }
        if (n == "milestone") {
            if (attr(x.attrs, "type") == "x-p") {
                if (inVerse && !verse.content) verse.out += mark::Para;
                else pendingPara = true;
            }
            continue;
        }
        if (n == "lb") { cur().text(" "); continue; }
    }
    endVerse();
    for (auto& v : k.tags)
        v.erase(std::remove_if(v.begin(), v.end(), [](const TagTmp& t) { return t.len == 0 || t.nums.empty(); }), v.end());
    return k;
}

static void appendUsfm(Kjv& k, const std::string& path, int book) {
    std::string src = readFile(path);
    int chapter = 0, verse = 0;
    std::string text, note;
    bool inVerse = false;
    auto endVerse = [&] {
        if (!inVerse) return;
        Sink s;
        s.text(text);
        k.verse.push_back(s.out);
        k.tags.emplace_back();
        k.note.push_back(note);
        text.clear();
        note.clear();
        inVerse = false;
    };
    auto marker = [&](size_t& i) -> std::string {
        size_t j = i + 1;
        while (j < src.size() && (isalnum(uint8_t(src[j])) || src[j] == '+' || src[j] == '*')) ++j;
        std::string m = src.substr(i + 1, j - i - 1);
        if (j < src.size() && src[j] == ' ' && (m.empty() || m.back() != '*')) ++j;
        i = j;
        return m;
    };
    size_t i = 0;
    bool skipLine = false;
    std::string* target = &text;
    while (i < src.size()) {
        char c = src[i];
        if (c == '\n' || c == '\r') {
            skipLine = false;
            if (target == &text) text += ' ';
            ++i;
            continue;
        }
        if (skipLine) { ++i; continue; }
        if (c != '\\') { *target += c; ++i; continue; }
        std::string m = marker(i);
        if (m == "c") {
            endVerse();
            size_t e = i;
            while (e < src.size() && isdigit(uint8_t(src[e]))) ++e;
            int n = atoi(src.substr(i, e - i).c_str());
            i = e;
            while (chapter < n) {
                ++chapter;
                k.chapters[book]++;
                k.versesIn.push_back(0);
                k.title.emplace_back();
            }
            verse = 0;
            continue;
        }
        if (m == "v") {
            endVerse();
            size_t e = i;
            while (e < src.size() && isdigit(uint8_t(src[e]))) ++e;
            int n = atoi(src.substr(i, e - i).c_str());
            i = e;
            while (i < src.size() && src[i] == ' ') ++i;
            while (verse + 1 < n) {
                ++verse;
                k.versesIn.back()++;
                k.verse.emplace_back();
                k.tags.emplace_back();
                k.note.emplace_back();
            }
            verse = n;
            k.versesIn.back()++;
            inVerse = true;
            target = &text;
            continue;
        }
        if (m == "id" || m == "ide" || m == "h" || m.rfind("toc", 0) == 0 || m.rfind("mt", 0) == 0 || m.rfind("is", 0) == 0 || m.rfind("ms", 0) == 0 || m.rfind("s", 0) == 0) {
            if (m != "sc" && m != "sc*") { skipLine = true; continue; }
        }
        if (m == "add") { text += mark::AddOn; continue; }
        if (m == "add*") { text += mark::AddOff; continue; }
        if (m == "nd") { text += mark::NameOn; continue; }
        if (m == "nd*") { text += mark::NameOff; continue; }
        if (m == "f") { target = &note; if (!note.empty()) note += '\n'; continue; }
        if (m == "f*") { target = &text; continue; }
        if (m == "fr") {
            while (i < src.size() && src[i] != '\\') ++i;
            continue;
        }
        if (m == "w" || m == "+w") continue;
        if (m == "w*" || m == "+w*") continue;
    }
    endVerse();
    for (std::string& n : k.note) {
        while (!n.empty() && (n.back() == ' ' || n.back() == '+')) n.pop_back();
        size_t p = 0;
        while (p < n.size() && (n[p] == ' ' || n[p] == '+')) ++p;
        n.erase(0, p);
    }
}

static const char* const kApocrypha[][2] = {
    {"41-TOB", "Tob"}, {"42-JDT", "Jdt"}, {"43-ESG", "AddEsth"}, {"45-WIS", "Wis"}, {"46-SIR", "Sir"}, {"47-BAR", "Bar"}, {"49-S3Y", "PrAzar"},
    {"50-SUS", "Sus"}, {"51-BEL", "Bel"}, {"52-1MA", "1Macc"}, {"53-2MA", "2Macc"}, {"54-1ES", "1Esd"}, {"55-MAN", "PrMan"}, {"58-2ES", "2Esd"}};

static std::string squeeze(std::string_view t) {
    std::string out;
    bool space = false;
    for (char c : t) {
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t') { space = true; continue; }
        if (space && !out.empty()) out += ' ';
        space = false;
        out += c;
    }
    return out;
}

struct Translation {
    std::string code, name, lang;
    uint32_t flags = 0;
    std::vector<std::string> slot;
    std::vector<uint8_t> shift;
};

struct RawVerse {
    int book, chapter, verse;
    std::string text;
};

static std::vector<RawVerse> loadJsonBible(const std::string& path) {
    std::string src = readFile(path);
    JsonParser p(src);
    Json root = p.parse();
    const Json* books = root.get("books");
    if (!books) fail("no books in %s", path.c_str());
    std::vector<RawVerse> out;
    for (const Json& b : books->arr) {
        int book = -1;
        if (b.get("nr")) book = b.integer("nr") - 1;
        else book = findBookName(b.text("name"));
        if (book < 0 || book >= kBooks) continue;
        const Json* chapters = b.get("chapters");
        if (!chapters) continue;
        for (const Json& c : chapters->arr) {
            int ch = c.integer("chapter");
            const Json* verses = c.get("verses");
            if (!verses) continue;
            for (const Json& v : verses->arr) out.push_back(RawVerse{book, ch, v.integer("verse"), squeeze(v.text("text"))});
        }
    }
    return out;
}

static Translation mapTranslation(const Canon& c, std::vector<RawVerse> raw, const std::vector<uint8_t>* psalmShift, const char* code, const char* name, const char* lang) {
    Translation t;
    t.code = code;
    t.name = name;
    t.lang = lang;
    t.slot.assign(c.slotCount(), {});
    t.shift.assign(c.chapterCount(), 0);
    std::vector<std::vector<const RawVerse*>> byChapter(c.chapterCount());
    int dropped = 0;
    for (const RawVerse& r : raw) {
        int ci = c.chapterIndex(r.book, r.chapter);
        if (ci < 0 || r.verse < 0) { ++dropped; continue; }
        if (r.verse == 0) {
            std::string& title = t.slot[c.titleSlot(ci)];
            if (!title.empty()) title += ' ';
            title += r.text;
            continue;
        }
        byChapter[ci].push_back(&r);
    }
    int overflow = 0, empty = 0, joined = 0, shifted = 0;
    for (int ci = 0; ci < c.chapterCount(); ++ci) {
        int N = c.versesIn[ci];
        int base = int(c.verseStart[ci]);
        std::vector<std::string> T(1);
        for (const RawVerse* r : byChapter[ci]) {
            if (int(T.size()) <= r->verse) T.resize(r->verse + 1);
            if (!T[r->verse].empty()) T[r->verse] += ' ';
            T[r->verse] += r->text;
        }
        int M = int(T.size()) - 1;
        int d = psalmShift ? (*psalmShift)[ci] : 0;
        if (d > 0 && M >= N) {
            t.shift[ci] = uint8_t(d);
            ++shifted;
            std::string head;
            for (int v = 1; v <= d; ++v) { if (!head.empty() && !T[v].empty()) head += ' '; head += T[v]; }
            t.slot[c.titleSlot(ci)] = head;
            for (int j = 1; j <= N; ++j) {
                int srcV = j + d;
                if (srcV < M) t.slot[base + j - 1] = T[srcV];
                else if (srcV == M) {
                    std::string block = T[M];
                    t.slot[base + j - 1] = block;
                } else { t.slot[base + j - 1] = std::string(1, mark::Joined); ++joined; }
            }
            for (int v = M + 1; v < int(T.size()); ++v) { t.slot[base + N - 1] += ' '; t.slot[base + N - 1] += T[v]; }
            continue;
        }
        for (int v = 1; v <= M; ++v) {
            if (T[v].empty()) continue;
            if (v <= N) t.slot[base + v - 1] = T[v];
            else { std::string& last = t.slot[base + N - 1]; if (!last.empty()) last += ' '; last += T[v]; ++overflow; }
        }
        for (int v = 1; v <= N; ++v)
            if (t.slot[base + v - 1].empty()) ++empty;
    }
    printf("  %-8s verses in %zu, dropped %d, overflow %d, empty %d, shifted psalms %d, joined %d\n", code, raw.size(), dropped, overflow, empty, shifted, joined);
    return t;
}

struct WordTmp {
    std::string text, translit, gloss, key, morph, tags;
    uint16_t strong = 0;
    uint16_t flags = 0;
};

static int stepRef(const Canon& c, std::string_view f, int& book, int& chapter, int& verse, int& altVerse, std::string_view& type) {
    if (f.size() < 7 || f[3] != '.') return -1;
    book = findBookStep(f.substr(0, 3));
    if (book < 0) return -1;
    size_t i = 4;
    chapter = 0;
    while (i < f.size() && f[i] >= '0' && f[i] <= '9') chapter = chapter * 10 + (f[i++] - '0');
    if (i >= f.size() || f[i] != '.') return -1;
    ++i;
    verse = 0;
    size_t vs = i;
    while (i < f.size() && f[i] >= '0' && f[i] <= '9') verse = verse * 10 + (f[i++] - '0');
    if (i == vs) return -1;
    altVerse = -1;
    if (i < f.size() && (f[i] == '(' || f[i] == '[' || f[i] == '{')) {
        char open = f[i], close = open == '(' ? ')' : open == '[' ? ']' : '}';
        size_t e = f.find(close, i);
        if (e != std::string_view::npos) {
            if (open == '(') {
                std::string_view in = f.substr(i + 1, e - i - 1);
                size_t dot = in.rfind('.');
                std::string_view vv = dot == std::string_view::npos ? in : in.substr(dot + 1);
                int a = 0;
                bool any = false;
                for (char ch : vv) { if (ch >= '0' && ch <= '9') { a = a * 10 + (ch - '0'); any = true; } else break; }
                if (any) altVerse = a;
            }
            i = e + 1;
        }
    }
    size_t hash = f.find('#', i);
    if (hash == std::string_view::npos) return -1;
    size_t eq = f.find('=', hash);
    type = eq == std::string_view::npos ? std::string_view() : f.substr(eq + 1);
    int ci = c.chapterIndex(book, chapter);
    if (ci < 0) return -2;
    if (verse == 0) return c.titleSlot(ci);
    if (verse > c.versesIn[ci]) return int(c.verseStart[ci]) + c.versesIn[ci] - 1;
    return int(c.verseStart[ci]) + verse - 1;
}

static std::string without(std::string_view s, char drop) {
    std::string out;
    for (char ch : s) if (ch != drop) out += ch;
    return out;
}

static uint16_t strongNumber(std::string_view key) {
    int v = 0;
    for (size_t i = 1; i < key.size() && key[i] >= '0' && key[i] <= '9'; ++i) v = v * 10 + (key[i] - '0');
    return uint16_t(v);
}

static void loadHebrew(const Canon& c, const std::string& dir, std::vector<std::vector<WordTmp>>& words, std::vector<uint8_t>& psalmShift) {
    psalmShift.assign(c.chapterCount(), 0);
    std::vector<int> minHeb(c.chapterCount(), 999);
    int rows = 0, skipped = 0, bad = 0;
    for (const char* name : {"tahot_1_gen_deu.txt", "tahot_2_jos_est.txt", "tahot_3_job_sng.txt", "tahot_4_isa_mal.txt"}) {
        std::string src = readFile(dir + "/" + name);
        eachLine(src, [&](std::string_view line) {
            if (line.size() < 8 || line[3] != '.' || line[0] == '#') return;
            auto f = splitTabs(line);
            if (f.size() < 6) return;
            int book, chapter, verse, alt;
            std::string_view type;
            int slot = stepRef(c, f[0], book, chapter, verse, alt, type);
            if (slot == -1) return;
            if (slot < 0) { ++bad; return; }
            if (type.empty() || (type[0] != 'L' && type[0] != 'Q' && type[0] != 'R')) { ++skipped; return; }
            int ci = c.chapterIndex(book, chapter);
            if (book == 18 && verse == 1 && alt > 0 && alt < minHeb[ci]) minHeb[ci] = alt;
            if (book == 18 && verse == 1 && alt < 0) minHeb[ci] = 1;
            WordTmp w;
            w.text = without(trim(f[1]), '\\');
            w.translit = std::string(trim(f[2]));
            w.gloss = std::string(trim(f[3]));
            std::string_view tags = trim(f[4]);
            std::string clean;
            for (size_t i = 0; i < tags.size(); ++i) {
                if (tags[i] == '\\') { while (i + 1 < tags.size() && tags[i + 1] != '/') ++i; continue; }
                clean += tags[i];
            }
            w.tags = clean;
            size_t ob = clean.find('{'), cb = clean.find('}');
            if (ob != std::string::npos && cb != std::string::npos && cb > ob) w.key = clean.substr(ob + 1, cb - ob - 1);
            else {
                size_t sl = clean.find('/');
                w.key = clean.substr(0, sl);
            }
            w.morph = std::string(trim(f[5]));
            w.strong = strongNumber(w.key);
            if (type[0] == 'Q') w.flags |= wflag::Qere;
            if (!w.morph.empty() && w.morph[0] == 'A') w.flags |= wflag::Aramaic;
            words[slot].push_back(std::move(w));
            ++rows;
        });
    }
    for (int ci = c.chapterStart[18]; ci < c.chapterStart[19]; ++ci)
        if (minHeb[ci] != 999 && minHeb[ci] > 1) psalmShift[ci] = uint8_t(minHeb[ci] - 1);
    printf("  hebrew words %d, variant rows skipped %d, unmapped %d\n", rows, skipped, bad);
}

static void loadGreek(const Canon& c, const std::string& dir, std::vector<std::vector<WordTmp>>& words) {
    int rows = 0, bad = 0;
    for (const char* name : {"tagnt_1_mat_jhn.txt", "tagnt_2_act_rev.txt"}) {
        std::string src = readFile(dir + "/" + name);
        eachLine(src, [&](std::string_view line) {
            if (line.size() < 8 || line[3] != '.' || line[0] == '#') return;
            auto f = splitTabs(line);
            if (f.size() < 6) return;
            int book, chapter, verse, alt;
            std::string_view type;
            int slot = stepRef(c, f[0], book, chapter, verse, alt, type);
            if (slot == -1) return;
            if (slot < 0 || verse == 0) { ++bad; return; }
            WordTmp w;
            std::string_view g = trim(f[1]);
            size_t par = g.rfind(" (");
            if (par != std::string_view::npos && g.back() == ')') {
                w.text = std::string(trim(g.substr(0, par)));
                w.translit = std::string(g.substr(par + 2, g.size() - par - 3));
            } else w.text = std::string(g);
            for (size_t q; (q = w.text.find("\xC2\xB6")) != std::string::npos;) w.text.erase(q, 2);
            w.gloss = std::string(trim(f[2]));
            std::string_view dg = trim(f[3]);
            size_t eq = dg.find('=');
            std::string_view key = dg.substr(0, eq);
            size_t cut = key.find_first_of("+, ");
            if (cut != std::string_view::npos) key = key.substr(0, cut);
            w.key = std::string(key);
            w.tags = std::string(dg.substr(0, eq));
            if (eq != std::string_view::npos) w.morph = std::string(dg.substr(eq + 1));
            w.strong = strongNumber(w.key);
            std::string_view ed = f[5];
            if (ed.find("NA28") != std::string_view::npos || ed.find("NA27") != std::string_view::npos) w.flags |= wflag::NA;
            if (ed.find("TR") != std::string_view::npos) w.flags |= wflag::TR;
            if (ed.find("Byz") != std::string_view::npos) w.flags |= wflag::Byz;
            words[slot].push_back(std::move(w));
            ++rows;
        });
    }
    printf("  greek words %d, unmapped %d\n", rows, bad);
}

static std::string lexMarkup(std::string_view s) {
    std::string out;
    size_t i = 0;
    while (i < s.size()) {
        if (s[i] == '<') {
            size_t e = s.find('>', i);
            if (e == std::string_view::npos) { out += s[i++]; continue; }
            std::string tagName;
            for (size_t k = i + 1; k < e; ++k) {
                char ch = s[k];
                if (ch == ' ' || ch == '=' || ch == '\'') break;
                tagName += char(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
            }
            if (tagName == "br" || tagName == "br/") out += '\n';
            else if (tagName == "b") out += mark::BoldOn;
            else if (tagName == "/b") out += mark::BoldOff;
            else if (tagName == "i") out += mark::AddOn;
            else if (tagName == "/i") out += mark::AddOff;
            i = e + 1;
            continue;
        }
        if (s[i] == '_' && i + 1 < s.size() && s[i + 1] == '_') { i += 2; continue; }
        out += s[i++];
    }
    std::string dec;
    decodeEntities(out, dec);
    std::string tidy;
    bool space = false, lineStart = true;
    for (char ch : dec) {
        if (ch == '\n') { while (!tidy.empty() && tidy.back() == ' ') tidy.pop_back(); if (!tidy.empty() && tidy.back() != '\n') tidy += '\n'; space = false; lineStart = true; continue; }
        if (ch == ' ' || ch == '\t') { space = true; continue; }
        if (space && !lineStart) tidy += ' ';
        space = false;
        lineStart = false;
        tidy += ch;
    }
    while (!tidy.empty() && (tidy.back() == '\n' || tidy.back() == ' ')) tidy.pop_back();
    return tidy;
}

struct LexTmp {
    std::string key, lemma, translit, gloss, def, morph;
};

static void loadLexicon(const std::string& path, char letter, std::vector<LexTmp>& out) {
    std::string src = readFile(path);
    eachLine(src, [&](std::string_view line) {
        if (line.size() < 6 || line[0] != letter || line[1] < '0' || line[1] > '9') return;
        auto f = splitTabs(line);
        if (f.size() < 8) return;
        std::string_view d = trim(f[1]);
        size_t sp = d.find_first_of(" =");
        LexTmp e;
        e.key = std::string(d.substr(0, sp));
        if (e.key.size() < 5 || e.key.size() > 7) return;
        e.lemma = std::string(trim(f[3]));
        e.translit = std::string(trim(f[4]));
        e.morph = std::string(trim(f[5]));
        e.gloss = std::string(trim(f[6]));
        e.def = lexMarkup(f[7]);
        out.push_back(std::move(e));
    });
}

struct MorphTmp {
    std::string code, desc, detail;
};

static void loadMorph(const std::string& path, std::vector<MorphTmp>& out) {
    std::string src = readFile(path);
    MorphTmp cur;
    int follow = -1;
    auto flush = [&] { if (!cur.code.empty()) out.push_back(cur); cur = MorphTmp(); follow = -1; };
    eachLine(src, [&](std::string_view line) {
        auto f = splitTabs(line);
        if (f.empty()) return;
        std::string_view a = trim(f[0]);
        if (a == "$") { flush(); return; }
        if (!a.empty() && f.size() > 1 && trim(f[1]).substr(0, 9) == "Function=") {
            flush();
            cur.code = std::string(a);
            follow = 0;
            return;
        }
        if (follow >= 0 && a.empty() && f.size() > 1) {
            std::string_view t = trim(f[1]);
            if (t.empty()) return;
            if (t.size() > 1 && t.front() == '"' && t.back() == '"') t = t.substr(1, t.size() - 2);
            if (follow == 0) cur.desc = std::string(t);
            else if (follow == 1) cur.detail = std::string(t);
            ++follow;
        }
    });
    flush();
}

struct ProofTmp {
    int id;
    std::vector<VRange> refs;
};

struct SecTmp {
    std::string label, title, question, text, group;
    std::vector<ProofTmp> proofs;
};

struct DocTmp {
    std::string code, title, year;
    int kind;
    uint32_t family = 0;
    std::vector<SecTmp> secs;
};

static int g_badProofRefs = 0;

static void readProofs(const Canon& c, const Json& node, SecTmp& sec) {
    const Json* proofs = node.get("Proofs");
    if (!proofs) return;
    for (const Json& p : proofs->arr) {
        ProofTmp pt;
        pt.id = p.integer("Id");
        const Json* refs = p.get("References");
        if (refs)
            for (const Json& r : refs->arr) {
                std::string_view all = r.str;
                size_t pos = 0;
                while (pos <= all.size()) {
                    size_t e = all.find(',', pos);
                    if (e == std::string_view::npos) e = all.size();
                    std::string_view one = trim(all.substr(pos, e - pos));
                    if (!one.empty()) {
                        Span sp;
                        if (parseOsis(c, one, sp)) pt.refs.push_back(VRange{uint16_t(sp.a), uint16_t(sp.b)});
                        else ++g_badProofRefs;
                    }
                    pos = e + 1;
                }
            }
        sec.proofs.push_back(std::move(pt));
    }
}

static void scanProofs(const Canon& c, SecTmp& sec) {
    if (!sec.proofs.empty()) return;
    ProofTmp pt;
    pt.id = 0;
    scanRefs(c, sec.text, [&](size_t, size_t, Span sp) { pt.refs.push_back(VRange{uint16_t(sp.a), uint16_t(sp.b)}); });
    if (!pt.refs.empty()) sec.proofs.push_back(std::move(pt));
}

enum Style { Creed = 0, Confession = 1, Catechism = 2, Canons = 3, Council = 4, Sessions = 5, Smalcald = 6, LargeCat = 7 };

static DocTmp loadCreed(const Canon& c, const std::string& path, const char* code, int style, uint32_t fam) {
    std::string src = readFile(path);
    JsonParser parser(src);
    Json root = parser.parse();
    DocTmp doc;
    doc.code = code;
    doc.family = fam;
    const Json* meta = root.get("Metadata");
    if (meta) { doc.title = meta->text("Title"); doc.year = meta->text("Year"); }
    if (doc.title.empty()) doc.title = code;
    doc.kind = style >= Sessions ? (style == LargeCat ? Catechism : Confession) : style;
    const Json* data = root.get("Data");
    if (!data) fail("no data in %s", path.c_str());
    if (data->type == Json::Obj) {
        SecTmp s;
        s.text = data->text("Content");
        doc.secs.push_back(std::move(s));
        return doc;
    }
    int chapterPos = 0;
    for (const Json& item : data->arr) {
        if (const Json* sections = item.get("Sections")) {
            ++chapterPos;
            std::string group = item.text("Title");
            static const char* const heads[] = {"I", "II", "III/IV", "V"};
            std::string chap = style == 3 ? std::string(chapterPos <= 4 ? heads[chapterPos - 1] : "") : roman(item.integer("Chapter", chapterPos));
            int chapNum = item.integer("Chapter", chapterPos);
            for (const Json& sj : sections->arr) {
                SecTmp s;
                std::string sid = sj.text("Section");
                bool digits = !sid.empty() && std::all_of(sid.begin(), sid.end(), [](char ch) { return ch >= '0' && ch <= '9'; });
                if (style == 3 && !sid.empty() && sid[0] == 'R') s.label = chap + ", Rej. " + sid.substr(1);
                else if (style == 3 && !sid.empty() && sid[0] == 'A') s.label = chap + "." + sid.substr(1);
                else if (style == Sessions) s.label = chap + (digits ? "." + sid : ", " + sid);
                else if (style == Smalcald && chapNum == 4) s.label = "Treatise";
                else if (style == LargeCat && chapNum == 0) s.label = "Pref. " + sid;
                else if (style == LargeCat && chapNum == 6) s.label = "Exh.";
                else s.label = chap + "." + sid;
                s.title = sj.text("Title");
                s.group = group;
                s.text = sj.get("ContentWithProofs") ? sj.text("ContentWithProofs") : sj.text("Content");
                readProofs(c, sj, s);
                scanProofs(c, s);
                doc.secs.push_back(std::move(s));
            }
        } else if (item.get("Question")) {
            SecTmp s;
            s.label = "Q. " + item.text("Number");
            s.question = item.text("Question");
            s.text = item.get("AnswerWithProofs") ? item.text("AnswerWithProofs") : item.text("Answer");
            readProofs(c, item, s);
            scanProofs(c, s);
            doc.secs.push_back(std::move(s));
        } else {
            SecTmp s;
            std::string art = item.text("Article");
            s.title = item.text("Title");
            if (style == 4) { s.label = s.title; s.title.clear(); }
            else s.label = "Art. " + art;
            s.text = item.get("ContentWithProofs") ? item.text("ContentWithProofs") : item.text("Content");
            readProofs(c, item, s);
            scanProofs(c, s);
            doc.secs.push_back(std::move(s));
        }
    }
    return doc;
}

static void buildIndex(uint32_t index, const std::vector<std::vector<std::string>>& tokensBySlot) {
    std::unordered_map<std::string, std::vector<uint32_t>> map;
    for (size_t slot = 0; slot < tokensBySlot.size(); ++slot) {
        uint32_t pos = 0;
        for (const std::string& t : tokensBySlot[slot]) {
            if (!t.empty()) map[t].push_back(uint32_t(slot) << 8 | (pos < 255 ? pos : 255));
            ++pos;
        }
    }
    std::vector<const std::pair<const std::string, std::vector<uint32_t>>*> order;
    order.reserve(map.size());
    for (const auto& kv : map) order.push_back(&kv);
    std::sort(order.begin(), order.end(), [](auto* a, auto* b) { return a->first < b->first; });
    std::vector<uint32_t> vocOff, postStart, post;
    std::string voc;
    for (auto* kv : order) {
        vocOff.push_back(uint32_t(voc.size()));
        voc += kv->first;
        postStart.push_back(uint32_t(post.size()));
        post.insert(post.end(), kv->second.begin(), kv->second.end());
    }
    vocOff.push_back(uint32_t(voc.size()));
    postStart.push_back(uint32_t(post.size()));
    addVec(sec::IdxVocabOff, index, vocOff);
    addRaw(sec::IdxVocab, index, voc);
    addVec(sec::IdxPostStart, index, postStart);
    addVec(sec::IdxPost, index, post);
    printf("  index %u: %zu forms, %zu postings\n", index, order.size(), post.size());
}

static std::string foldWord(std::string_view s) {
    std::string out;
    size_t i = 0;
    while (i < s.size()) foldCodepoint(decodeUtf8(s, i), out);
    return out;
}

int main(int argc, char** argv) {
    if (argc < 3) fail("usage: skrif-pack <data dir> <output pack>");
    std::string dir = argv[1], outPath = argv[2];

    printf("reading KJV\n");
    Kjv kjv = parseKjv(dir + "/kjv_crosswire.osis.xml");
    for (auto& a : kApocrypha) {
        int book = findBookOsis(a[1]);
        if (book < kProtoBooks) fail("apocrypha book %s", a[1]);
        appendUsfm(kjv, dir + "/traditions/bibles/eng-kjv/" + a[0] + "eng-kjv.usfm", book);
    }
    Canon canon;
    canon.build(kjv.chapters, kjv.versesIn.data());
    printf("  %d chapters, %d verses\n", canon.chapterCount(), canon.verseCount());
    if (canon.chapterStart[kProtoBooks] != 1189 || canon.verseStart[canon.chapterStart[kProtoBooks]] != 31102) fail("unexpected canon size");
    if (int(kjv.verse.size()) != canon.verseCount()) fail("verse table mismatch %zu", kjv.verse.size());
    const int V = canon.verseCount(), S = canon.slotCount();

    printf("reading Hebrew and Greek\n");
    std::vector<std::vector<WordTmp>> heb(S), grk(S);
    std::vector<uint8_t> psalmShift;
    loadHebrew(canon, dir, heb, psalmShift);
    loadGreek(canon, dir, grk);

    printf("reading translations\n");
    std::vector<Translation> trans;
    trans.push_back(mapTranslation(canon, loadJsonBible(dir + "/aov.json"), &psalmShift, "AFR", "Afrikaans 1933/1953", "af"));
    {
        Translation t;
        t.code = "KJV";
        t.name = "King James Version (1769)";
        t.lang = "en";
        t.flags = 1;
        t.slot.assign(S, {});
        t.shift.assign(canon.chapterCount(), 0);
        for (int v = 0; v < V; ++v) t.slot[v] = kjv.verse[v];
        for (int ci = 0; ci < canon.chapterCount(); ++ci) t.slot[canon.titleSlot(ci)] = kjv.title[ci];
        trans.push_back(std::move(t));
    }
    trans.push_back(mapTranslation(canon, loadJsonBible(dir + "/Geneva1599.json"), nullptr, "GNV", "Geneva Bible (1599)", "en"));
    trans.push_back(mapTranslation(canon, loadJsonBible(dir + "/YLT.json"), nullptr, "YLT", "Young's Literal Translation (1898)", "en"));
    trans.push_back(mapTranslation(canon, loadJsonBible(dir + "/traditions/dra.json"), nullptr, "DRA", "Douay-Rheims (1899)", "en"));
    const uint32_t kjvIndex = 1;

    {
        std::vector<uint16_t> cano(kjv.chapters, kjv.chapters + kBooks);
        cano.insert(cano.end(), kjv.versesIn.begin(), kjv.versesIn.end());
        addVec(sec::Canon, 0, cano);
    }
    for (uint32_t ti = 0; ti < trans.size(); ++ti) {
        const Translation& t = trans[ti];
        TransInfo info{};
        strncpy(info.code, t.code.c_str(), sizeof(info.code) - 1);
        strncpy(info.name, t.name.c_str(), sizeof(info.name) - 1);
        strncpy(info.lang, t.lang.c_str(), sizeof(info.lang) - 1);
        info.flags = t.flags;
        addRaw(sec::TransInfo, ti, std::string(reinterpret_cast<const char*>(&info), sizeof(info)));
        std::vector<uint32_t> off;
        std::string blob;
        for (const std::string& s : t.slot) { off.push_back(uint32_t(blob.size())); blob += s; }
        off.push_back(uint32_t(blob.size()));
        addVec(sec::TextOff, ti, off);
        addRaw(sec::TextData, ti, blob);
        addVec(sec::Shift, ti, t.shift);
        std::vector<std::vector<std::string>> toks(S);
        for (int s = 0; s < S; ++s)
            tokenize(t.slot[s], [&](std::string_view tok, uint32_t, uint32_t) { toks[s].emplace_back(tok); });
        buildIndex(ti, toks);
    }

    {
        std::vector<uint32_t> start;
        std::vector<TagSpan> spans;
        std::vector<uint16_t> nums;
        for (int v = 0; v < V; ++v) {
            start.push_back(uint32_t(spans.size()));
            for (const TagTmp& t : kjv.tags[v]) {
                spans.push_back(TagSpan{t.start, t.len, uint32_t(nums.size()), uint16_t(t.nums.size()), 0});
                nums.insert(nums.end(), t.nums.begin(), t.nums.end());
            }
        }
        start.push_back(uint32_t(spans.size()));
        addVec(sec::TagStart, kjvIndex, start);
        addVec(sec::TagSpans, kjvIndex, spans);
        addVec(sec::TagNums, kjvIndex, nums);
        std::vector<uint32_t> noff;
        std::string nblob;
        int notes = 0;
        for (int v = 0; v < V; ++v) { noff.push_back(uint32_t(nblob.size())); nblob += kjv.note[v]; if (!kjv.note[v].empty()) ++notes; }
        noff.push_back(uint32_t(nblob.size()));
        addVec(sec::NoteOff, kjvIndex, noff);
        addRaw(sec::NoteData, kjvIndex, nblob);
        printf("  KJV tagged spans %zu, verses with translators' notes %d\n", spans.size(), notes);
    }

    printf("reading lexicons\n");
    Pool pool;
    std::vector<LexTmp> lex;
    loadLexicon(dir + "/tbesh.txt", 'H', lex);
    loadLexicon(dir + "/tbesg.txt", 'G', lex);
    std::stable_sort(lex.begin(), lex.end(), [](const LexTmp& a, const LexTmp& b) { return a.key < b.key; });
    lex.erase(std::unique(lex.begin(), lex.end(), [](const LexTmp& a, const LexTmp& b) { return a.key == b.key; }), lex.end());
    std::unordered_map<std::string, uint32_t> lexIndex;
    for (uint32_t i = 0; i < lex.size(); ++i) lexIndex[lex[i].key] = i;
    printf("  %zu entries\n", lex.size());

    auto resolve = [&](const std::string& key) -> uint32_t {
        auto it = lexIndex.find(key);
        if (it != lexIndex.end()) return it->second;
        if (key.size() > 5) {
            it = lexIndex.find(key.substr(0, 5));
            if (it != lexIndex.end()) return it->second;
        }
        std::string base = key.substr(0, std::min<size_t>(5, key.size()));
        auto lo = std::lower_bound(lex.begin(), lex.end(), base, [](const LexTmp& a, const std::string& k) { return a.key < k; });
        if (lo != lex.end() && lo->key.compare(0, base.size(), base) == 0) return uint32_t(lo - lex.begin());
        return kNone;
    };

    std::vector<std::vector<uint32_t>> occ(lex.size());
    for (int lang = 0; lang < 2; ++lang) {
        auto& words = lang == 0 ? heb : grk;
        std::vector<uint32_t> start;
        std::vector<OrigWord> flat;
        std::vector<std::vector<std::string>> toks(S);
        int unresolved = 0;
        for (int s = 0; s < S; ++s) {
            start.push_back(uint32_t(flat.size()));
            uint32_t wi = 0;
            for (const WordTmp& w : words[s]) {
                OrigWord o{};
                o.text = pool.add(w.text);
                o.translit = pool.add(w.translit);
                o.gloss = pool.add(w.gloss);
                o.lex = resolve(w.key);
                o.morph = pool.add(w.morph);
                o.tags = pool.add(w.tags);
                o.strong = w.strong;
                o.flags = w.flags;
                if (o.lex == kNone) ++unresolved;
                else occ[o.lex].push_back(uint32_t(s) << 8 | (wi < 255 ? wi : 255));
                flat.push_back(o);
                toks[s].push_back(foldWord(w.text));
                ++wi;
            }
        }
        start.push_back(uint32_t(flat.size()));
        addVec(sec::OrigStart, lang, start);
        addVec(sec::OrigWords, lang, flat);
        printf("  %s words %zu, without lexicon entry %d\n", lang == 0 ? "hebrew" : "greek", flat.size(), unresolved);
        buildIndex(lang == 0 ? kIdxHebrew : kIdxGreek, toks);
    }

    {
        std::vector<LexEntry> entries;
        std::vector<uint32_t> occFlat;
        for (size_t i = 0; i < lex.size(); ++i) {
            LexEntry e{};
            strncpy(e.key, lex[i].key.c_str(), sizeof(e.key) - 1);
            e.lemma = pool.add(lex[i].lemma);
            e.translit = pool.add(lex[i].translit);
            e.gloss = pool.add(lex[i].gloss);
            e.def = pool.add(lex[i].def);
            e.morph = pool.add(lex[i].morph);
            e.occStart = uint32_t(occFlat.size());
            e.occCount = uint32_t(occ[i].size());
            occFlat.insert(occFlat.end(), occ[i].begin(), occ[i].end());
            entries.push_back(e);
        }
        addVec(sec::Lexicon, 0, entries);
        addVec(sec::LexOcc, 0, occFlat);
    }

    printf("reading morphology codes\n");
    for (int lang = 0; lang < 2; ++lang) {
        std::vector<MorphTmp> m;
        loadMorph(dir + (lang == 0 ? "/tehmc.txt" : "/tegmc.txt"), m);
        std::stable_sort(m.begin(), m.end(), [](const MorphTmp& a, const MorphTmp& b) { return a.code < b.code; });
        m.erase(std::unique(m.begin(), m.end(), [](const MorphTmp& a, const MorphTmp& b) { return a.code == b.code; }), m.end());
        std::vector<MorphEntry> out;
        for (const MorphTmp& e : m) out.push_back(MorphEntry{pool.add(e.code), pool.add(e.desc), pool.add(e.detail)});
        addVec(sec::Morph, lang, out);
        printf("  %s codes %zu\n", lang == 0 ? "hebrew" : "greek", out.size());
    }

    printf("reading cross references\n");
    {
        std::vector<std::vector<XRef>> by(V);
        std::string src = readFile(dir + "/cross_references.txt");
        int bad = 0, total = 0;
        eachLine(src, [&](std::string_view line) {
            auto f = splitTabs(line);
            if (f.size() < 3 || f[0].empty() || f[0][0] == 'F') return;
            Span from, to;
            if (!parseOsis(canon, f[0], from) || !parseOsis(canon, f[1], to)) { ++bad; return; }
            int votes = atoi(std::string(f[2]).c_str());
            if (votes < 0) return;
            by[from.a].push_back(XRef{uint16_t(to.a), uint16_t(to.b), int16_t(std::min(votes, 32000))});
            ++total;
        });
        std::vector<uint32_t> start;
        std::vector<XRef> flat;
        for (int v = 0; v < V; ++v) {
            start.push_back(uint32_t(flat.size()));
            std::stable_sort(by[v].begin(), by[v].end(), [](const XRef& a, const XRef& b) { return a.votes > b.votes; });
            flat.insert(flat.end(), by[v].begin(), by[v].end());
        }
        start.push_back(uint32_t(flat.size()));
        addVec(sec::XrefStart, 0, start);
        addVec(sec::Xrefs, 0, flat);
        printf("  %d kept, %d unparsed\n", total, bad);
    }

    printf("reading confessions\n");
    {
        std::vector<DocTmp> docs;
        std::string t = dir + "/traditions/creeds/";
        docs.push_back(loadCreed(canon, dir + "/belgic_confession_of_faith.json", "Belgic Conf.", Confession, family::Continental));
        docs.push_back(loadCreed(canon, dir + "/heidelberg_catechism.json", "Heid. Cat.", Catechism, family::Continental));
        docs.push_back(loadCreed(canon, dir + "/canons_of_dort.json", "Canons", Canons, family::Continental));
        docs.push_back(loadCreed(canon, dir + "/westminster_confession_of_faith.json", "WCF", Confession, family::Presbyterian));
        docs.push_back(loadCreed(canon, dir + "/westminster_larger_catechism.json", "WLC", Catechism, family::Presbyterian));
        docs.push_back(loadCreed(canon, dir + "/westminster_shorter_catechism.json", "WSC", Catechism, family::Presbyterian));
        docs.push_back(loadCreed(canon, dir + "/apostles_creed.json", "Apostles' Creed", Creed, family::All));
        docs.push_back(loadCreed(canon, dir + "/nicene_creed.json", "Nicene Creed", Creed, family::All));
        docs.push_back(loadCreed(canon, dir + "/athanasian_creed.json", "Athanasian Creed", Creed, family::All));
        docs.push_back(loadCreed(canon, dir + "/council_of_orange.json", "Orange", Council, family::All));
        docs.push_back(loadCreed(canon, t + "chalcedonian_definition.json", "Chalcedon", Creed, family::All));
        docs.push_back(loadCreed(canon, t + "london_baptist_1689.json", "1689", Confession, family::Baptist));
        docs.push_back(loadCreed(canon, t + "keachs_catechism.json", "Keach", Catechism, family::Baptist));
        docs.push_back(loadCreed(canon, t + "council_of_trent.json", "Trent", Sessions, family::Catholic));
        docs.push_back(loadCreed(canon, t + "augsburg_confession.json", "Aug. Conf.", Confession, family::Lutheran));
        docs.push_back(loadCreed(canon, t + "small_catechism.json", "Sm. Cat.", Catechism, family::Lutheran));
        docs.push_back(loadCreed(canon, t + "large_catechism.json", "Lg. Cat.", LargeCat, family::Lutheran));
        docs.push_back(loadCreed(canon, t + "smalcald_articles.json", "Smalc. Art.", Smalcald, family::Lutheran));
        docs.push_back(loadCreed(canon, t + "formula_of_concord_epitome.json", "FC Ep.", Confession, family::Lutheran));
        std::vector<ConfDoc> cdocs;
        std::vector<ConfSection> csecs;
        std::vector<ConfProof> cproofs;
        std::vector<VRange> crefs;
        std::vector<std::vector<uint32_t>> rev(V);
        for (uint32_t di = 0; di < docs.size(); ++di) {
            const DocTmp& d = docs[di];
            ConfDoc cd{pool.add(d.code), pool.add(d.title), pool.add(d.year), uint32_t(d.kind), uint32_t(csecs.size()), uint32_t(d.secs.size()), d.family};
            cdocs.push_back(cd);
            size_t refCount = 0;
            for (const SecTmp& s : d.secs) {
                uint32_t si = uint32_t(csecs.size());
                ConfSection cs{di, pool.add(s.label), pool.add(s.title), pool.add(s.question), pool.add(s.text), pool.add(s.group), uint32_t(cproofs.size()), uint32_t(s.proofs.size())};
                csecs.push_back(cs);
                for (const ProofTmp& p : s.proofs) {
                    cproofs.push_back(ConfProof{uint32_t(p.id), uint32_t(crefs.size()), uint32_t(p.refs.size())});
                    for (const VRange& r : p.refs) {
                        crefs.push_back(r);
                        ++refCount;
                        for (int v = r.a; v <= r.b && v < V; ++v)
                            if (rev[v].empty() || rev[v].back() != si) rev[v].push_back(si);
                    }
                }
            }
            printf("  %-18s %3zu sections, %zu references\n", d.code.c_str(), d.secs.size(), refCount);
        }
        std::vector<uint32_t> revStart, revFlat;
        for (int v = 0; v < V; ++v) {
            revStart.push_back(uint32_t(revFlat.size()));
            std::sort(rev[v].begin(), rev[v].end());
            rev[v].erase(std::unique(rev[v].begin(), rev[v].end()), rev[v].end());
            revFlat.insert(revFlat.end(), rev[v].begin(), rev[v].end());
        }
        revStart.push_back(uint32_t(revFlat.size()));
        addVec(sec::ConfDocs, 0, cdocs);
        addVec(sec::ConfSecs, 0, csecs);
        addVec(sec::ConfProofs, 0, cproofs);
        addVec(sec::ConfRefs, 0, crefs);
        addVec(sec::ConfRevStart, 0, revStart);
        addVec(sec::ConfRev, 0, revFlat);
        printf("  proof references not parsed %d\n", g_badProofRefs);
    }

    printf("reading calendars\n");
    {
        const std::pair<uint32_t, const char*> cal[] = {{sec::CalRoman, "roman.tsv"}, {sec::CalSaints, "roman-saints.tsv"}, {sec::CalLuther, "lutheran.tsv"},
                                                        {sec::CalPlan, "mcheyne.tsv"}, {sec::Devotion, "spurgeon.tsv"}};
        for (auto& [id, name] : cal) {
            std::string data = readFile(dir + "/traditions/" + name);
            size_t lines = std::count(data.begin(), data.end(), '\n');
            printf("  %-18s %zu rows\n", name, lines);
            addRaw(id, 0, std::move(data));
        }
    }

    addRaw(sec::Strings, 0, pool.data);

    PackHeader h{kMagic, kVersion, uint32_t(g_sections.size()), uint32_t(V), uint32_t(canon.chapterCount()), uint32_t(trans.size()), 0};
    std::vector<SectionEntry> table;
    uint64_t pos = sizeof(h) + sizeof(SectionEntry) * g_sections.size();
    for (const Section& s : g_sections) {
        pos = (pos + 15) & ~uint64_t(15);
        table.push_back(SectionEntry{s.id, s.index, pos, s.data.size()});
        pos += s.data.size();
    }
    FILE* f = fopen(outPath.c_str(), "wb");
    if (!f) fail("cannot write %s", outPath.c_str());
    fwrite(&h, sizeof(h), 1, f);
    fwrite(table.data(), sizeof(SectionEntry), table.size(), f);
    uint64_t at = sizeof(h) + sizeof(SectionEntry) * g_sections.size();
    static const char zeros[16] = {};
    for (size_t i = 0; i < g_sections.size(); ++i) {
        fwrite(zeros, 1, size_t(table[i].offset - at), f);
        fwrite(g_sections[i].data.data(), 1, g_sections[i].data.size(), f);
        at = table[i].offset + g_sections[i].data.size();
    }
    fclose(f);
    printf("wrote %s, %.1f MB, %zu sections\n", outPath.c_str(), double(at) / 1048576.0, g_sections.size());
    return 0;
}
