#include "intros.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>

namespace skrif {

static std::string slurp(const std::wstring& path) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return {};
    std::string s;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    if (s.size() >= 3 && uint8_t(s[0]) == 0xEF && uint8_t(s[1]) == 0xBB && uint8_t(s[2]) == 0xBF) s.erase(0, 3);
    return s;
}

static std::string_view trimmed(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

static bool numericToken(std::string_view t) {
    if (t == "to") return true;
    bool digit = false;
    for (char ch : t) {
        if (ch >= '0' && ch <= '9') digit = true;
        else if (ch != ':' && ch != ',' && ch != '.') return false;
    }
    return digit;
}

static bool hasLetter(std::string_view t) {
    for (char ch : t)
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || uint8_t(ch) >= 0x80) return true;
    return false;
}

std::vector<TextRef> findRefs(const Canon& canon, std::string_view text, int contextBook) {
    ShiftGuard guard(canon);
    std::vector<TextRef> out;
    size_t i = 0;
    while (i < text.size()) {
        size_t open = text.find('(', i);
        if (open == std::string_view::npos) break;
        size_t close = text.find(')', open);
        if (close == std::string_view::npos || close - open > 160) { i = open + 1; continue; }
        int lastBook = contextBook;
        auto parsePiece = [&](size_t a, size_t b, Span& sp) -> bool {
            std::string_view part = text.substr(a, b - a);
            std::vector<std::string_view> tokens;
            size_t q = 0;
            while (q < part.size()) {
                size_t e = part.find(' ', q);
                if (e == std::string_view::npos) e = part.size();
                if (e > q) tokens.push_back(part.substr(q, e - q));
                q = e + 1;
            }
            int lastName = -1;
            for (int k = 0; k < int(tokens.size()); ++k)
                if (hasLetter(tokens[k]) && tokens[k] != "to") lastName = k;
            bool numbers = lastName + 1 < int(tokens.size());
            for (int k = lastName + 1; k < int(tokens.size()) && numbers; ++k) numbers = numericToken(tokens[k]);
            if (!numbers || part.empty()) return false;
            std::string_view name = lastName >= 0 ? part.substr(0, size_t(tokens[lastName].data() + tokens[lastName].size() - part.data())) : std::string_view();
            std::string_view rest = lastName >= 0 ? part.substr(name.size()) : part;
            if (name.empty() || name == "chapter" || name == "chapters") return lastBook >= 0 && parseRef(canon, rest, sp, lastBook, 0);
            return findBookName(name) >= 0 && parseRef(canon, part, sp);
        };
        auto lastNumber = [&](size_t a, size_t b) {
            size_t e = b;
            while (e > a && !(text[e - 1] >= '0' && text[e - 1] <= '9')) --e;
            size_t s = e;
            while (s > a && text[s - 1] >= '0' && text[s - 1] <= '9') --s;
            int v = -1;
            if (e > s) { v = 0; for (size_t k = s; k < e; ++k) v = v * 10 + (text[k] - '0'); }
            return v;
        };
        size_t p = open + 1;
        while (p < close) {
            size_t semi = text.find(';', p), sepLen = 1;
            size_t andAt = text.find(" and ", p);
            if (andAt != std::string_view::npos && andAt < close && (semi == std::string_view::npos || andAt < semi)) { semi = andAt; sepLen = 5; }
            if (semi == std::string_view::npos || semi > close) { semi = close; sepLen = 1; }
            size_t a = p, b = semi;
            while (a < b && text[a] == ' ') ++a;
            while (b > a && text[b - 1] == ' ') --b;
            Span sp;
            if (b > a && parsePiece(a, b, sp)) {
                Ref end = canon.ref(sp.b);
                int ln = lastNumber(a, b);
                size_t comma = text.substr(a, b - a).find(", ");
                if (comma == std::string_view::npos || ln == end.verse || ln == end.chapter) {
                    out.push_back(TextRef{a, b - a, sp});
                    lastBook = end.book;
                } else {
                    size_t s = a;
                    Span prev;
                    bool prevVerse = false;
                    while (s < b) {
                        size_t e = text.find(", ", s);
                        if (e == std::string_view::npos || e > b) e = b;
                        std::string_view piece = text.substr(s, e - s);
                        Span one;
                        bool ok = false;
                        if (prev.valid() && prevVerse && piece.find(':') == std::string_view::npos && !hasLetter(piece)) {
                            Ref pr = canon.ref(prev.b);
                            std::string full = std::to_string(pr.chapter) + ":" + std::string(piece);
                            ok = parseRef(canon, full, one, pr.book, 0);
                        } else ok = parsePiece(s, e, one);
                        if (ok) {
                            out.push_back(TextRef{s, e - s, one});
                            prev = one;
                            prevVerse = prevVerse || piece.find(':') != std::string_view::npos || canon.chaptersIn[canon.ref(one.a).book] == 1;
                            lastBook = canon.ref(one.a).book;
                        }
                        s = e + 2;
                    }
                }
            }
            p = semi + sepLen;
        }
        i = close + 1;
    }
    std::vector<TextRef> loose;
    scanRefs(canon, text, [&](size_t s, size_t e, Span sp) { loose.push_back(TextRef{s, e - s, sp}); });
    for (const TextRef& r : loose) {
        bool overlaps = false;
        for (const TextRef& o : out) overlaps = overlaps || (r.start < o.start + o.length && o.start < r.start + r.length);
        if (!overlaps) out.push_back(r);
    }
    std::sort(out.begin(), out.end(), [](const TextRef& x, const TextRef& y) { return x.start < y.start; });
    return out;
}

void Intros::load(const std::wstring& dir, const Canon& canon, std::vector<std::string>* problems) {
    for (BookIntro& b : books_) b = BookIntro();
    std::vector<std::wstring> files;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*.md").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do { files.push_back(fd.cFileName); } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(files.begin(), files.end());
    ShiftGuard guard(canon);
    auto note = [&](const std::string& s) { if (problems) problems->push_back(s); };
    for (const std::wstring& name : files) {
        std::string src = slurp(dir + L"\\" + name);
        int cur = -1;
        std::string para;
        auto flush = [&] {
            if (cur >= 0 && !para.empty()) books_[cur].synopsis.push_back(para);
            para.clear();
        };
        size_t p = 0;
        while (p <= src.size()) {
            size_t e = src.find('\n', p);
            if (e == std::string::npos) e = src.size();
            std::string_view line = trimmed(std::string_view(src).substr(p, e - p));
            p = e + 1;
            if (line.empty()) { flush(); continue; }
            if (line.size() > 2 && line[0] == '#' && line[1] == ' ') {
                flush();
                cur = findBookName(line.substr(2));
                if (cur < 0) note("unknown book heading: " + std::string(line));
                else books_[cur].present = true;
                continue;
            }
            if (cur < 0) continue;
            BookIntro& b = books_[cur];
            auto field = [&](std::string_view key, std::string& into) {
                if (line.size() <= key.size() || line.substr(0, key.size()) != key) return false;
                into = std::string(trimmed(line.substr(key.size())));
                return true;
            };
            if (field("author:", b.author) || field("date:", b.date) || field("theme:", b.theme) || field("purpose:", b.purpose)) continue;
            if (line.size() > 2 && line[0] == '*' && line[1] == ' ') {
                size_t bar = line.find(" | ");
                BookIntro::Part part;
                std::string_view ref = bar == std::string_view::npos ? line.substr(2) : trimmed(line.substr(2, bar - 2));
                if (bar != std::string_view::npos) part.title = std::string(trimmed(line.substr(bar + 3)));
                if (!parseRef(canon, ref, part.span, cur, 0) || canon.ref(part.span.a).book != cur)
                    note(std::string(kBookInfo[cur].name) + ": outline reference not understood: " + std::string(ref));
                else b.outline.push_back(std::move(part));
                continue;
            }
            if (!para.empty()) para += ' ';
            para += line;
        }
        flush();
    }
    for (int b = 0; b < kBooks; ++b) {
        const BookIntro& bi = books_[b];
        std::string n = kBookInfo[b].name;
        if (!bi.present) { note(n + ": no introduction"); continue; }
        if (bi.author.empty()) note(n + ": no author");
        if (bi.date.empty()) note(n + ": no date");
        if (bi.theme.empty()) note(n + ": no theme");
        if (bi.purpose.empty()) note(n + ": no purpose");
        if (bi.outline.empty()) note(n + ": no outline");
        if (bi.synopsis.empty()) note(n + ": no synopsis");
        int next = int(canon.verseStart[canon.chapterStart[b]]);
        int end = int(canon.verseStart[canon.chapterStart[b + 1]]) - 1;
        for (const BookIntro::Part& part : bi.outline) {
            if (part.span.a != next) note(n + ": outline part does not follow the one before: " + part.title);
            next = part.span.b + 1;
        }
        if (!bi.outline.empty() && next - 1 != end) note(n + ": outline does not reach the end of the book");
    }
}

int Intros::count() const {
    int n = 0;
    for (const BookIntro& b : books_) n += b.present ? 1 : 0;
    return n;
}

}
