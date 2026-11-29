#include "readings.h"
#include <algorithm>
#include <cstdio>

namespace skrif {

namespace {

std::string slurp(const std::wstring& path) {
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

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

std::vector<std::string_view> split(std::string_view s, char sep) {
    std::vector<std::string_view> out;
    size_t p = 0;
    while (p <= s.size()) {
        size_t e = s.find(sep, p);
        if (e == std::string_view::npos) e = s.size();
        std::string_view piece = trim(s.substr(p, e - p));
        if (!piece.empty()) out.push_back(piece);
        p = e + 1;
    }
    return out;
}

const char* const kKeys[] = {"catholic", "reformed", "continental", "presbyterian", "baptist", "lutheran"};
const char* const kNames[][2] = {
    {"Catholic", "Katoliek"}, {"Reformed", "Gereformeerd"}, {"Continental Reformed", "Kontinentaal Gereformeerd"},
    {"Presbyterian", "Presbiteriaans"}, {"Reformed Baptist", "Gereformeerde Baptis"}, {"Lutheran", "Luthers"},
};

}

const Reading* Locus::find(std::string_view key) const {
    for (const Reading& r : readings)
        if (r.key == key) return &r;
    return nullptr;
}

const char* readingName(std::string_view key, Lang lang) {
    for (int i = 0; i < 6; ++i)
        if (key == kKeys[i]) return kNames[i][lang == Lang::Afrikaans ? 1 : 0];
    return "";
}

const Reading* primaryReading(const Locus& l, Tradition t) {
    switch (t) {
        case Tradition::Catholic: return l.find("catholic");
        case Tradition::Lutheran: return l.find("lutheran");
        case Tradition::Continental:
        case Tradition::Presbyterian:
        case Tradition::Baptist: {
            const Reading* own = l.find(traditionKey(t));
            return own ? own : l.find("reformed");
        }
        default: return nullptr;
    }
}

std::vector<const Reading*> otherReadings(const Locus& l, Tradition t) {
    std::vector<const Reading*> out;
    const Reading* mine = primaryReading(l, t);
    for (const char* key : kKeys) {
        const Reading* r = l.find(key);
        if (r && r != mine) out.push_back(r);
    }
    return out;
}

bool Readings::load(const std::wstring& path, const Canon& canon, std::vector<std::string>* problems) {
    loci_.clear();
    topics_.clear();
    std::string text = slurp(path);
    if (text.empty()) {
        if (problems) problems->push_back("readings: file missing or empty");
        return false;
    }
    ShiftGuard guard(canon);
    auto problem = [&](int line, const std::string& what) {
        if (problems) problems->push_back("readings line " + std::to_string(line) + ": " + what);
    };
    auto spans = [&](std::string_view list, int line, std::vector<Span>& out) {
        int ctxBook = -1, ctxChapter = 0;
        for (std::string_view piece : split(list, ';')) {
            Span sp;
            if (!parseRef(canon, piece, sp, ctxBook, ctxChapter)) { problem(line, "cannot read \"" + std::string(piece) + "\""); continue; }
            out.push_back(sp);
            Ref last = canon.ref(sp.b);
            ctxBook = last.book;
            ctxChapter = last.chapter;
        }
    };
    Reading* cur = nullptr;
    std::string para;
    auto flush = [&] {
        if (cur && !para.empty()) cur->paras.push_back(para);
        para.clear();
    };
    size_t p = 0;
    int lineNo = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        std::string_view line = trim(std::string_view(text).substr(p, e - p));
        p = e + 1;
        ++lineNo;
        if (line.empty()) { flush(); continue; }
        if (line.rfind("### ", 0) == 0) {
            flush();
            if (loci_.empty()) { problem(lineNo, "reading before any locus"); cur = nullptr; continue; }
            std::string key(trim(line.substr(4)));
            if (std::find(std::begin(kKeys), std::end(kKeys), key) == std::end(kKeys)) problem(lineNo, "unknown tradition " + key);
            loci_.back().readings.push_back(Reading{key, {}, {}});
            cur = &loci_.back().readings.back();
        } else if (line.rfind("## ", 0) == 0) {
            flush();
            cur = nullptr;
            if (topics_.empty()) { problem(lineNo, "locus before any topic"); continue; }
            Locus l;
            l.title = std::string(trim(line.substr(3)));
            l.topic = int(topics_.size()) - 1;
            loci_.push_back(std::move(l));
            topics_.back().count++;
        } else if (line.rfind("# ", 0) == 0) {
            flush();
            cur = nullptr;
            topics_.push_back(ReadingTopic{std::string(trim(line.substr(2))), int(loci_.size()), 0});
        } else if (line.rfind("refs:", 0) == 0 && !cur) {
            if (!loci_.empty()) spans(line.substr(5), lineNo, loci_.back().refs);
        } else if (line.rfind("see:", 0) == 0 && !cur) {
            if (!loci_.empty()) spans(line.substr(4), lineNo, loci_.back().see);
        } else if (line.rfind("cite:", 0) == 0 && cur) {
            flush();
            for (std::string_view c : split(line.substr(5), ';')) cur->cites.emplace_back(c);
        } else if (cur) {
            if (!para.empty()) para += ' ';
            para += line;
        } else problem(lineNo, "text outside a reading");
    }
    flush();
    if (problems)
        for (const Locus& l : loci_) {
            if (l.refs.empty()) problems->push_back("readings: no refs for " + l.title);
            if (l.readings.size() < 2) problems->push_back("readings: fewer than two readings for " + l.title);
        }
    int V = canon.verseCount();
    std::vector<std::vector<uint16_t>> by(V);
    for (int i = 0; i < int(loci_.size()); ++i)
        for (const Span& s : loci_[i].refs)
            for (int v = s.a; v <= s.b && v < V; ++v)
                if (by[v].empty() || by[v].back() != i) by[v].push_back(uint16_t(i));
    start_.assign(V + 1, 0);
    flat_.clear();
    for (int v = 0; v < V; ++v) {
        start_[v] = uint32_t(flat_.size());
        flat_.insert(flat_.end(), by[v].begin(), by[v].end());
    }
    start_[V] = uint32_t(flat_.size());
    return true;
}

std::vector<int> Readings::at(int vid) const {
    std::vector<int> out;
    if (vid < 0 || size_t(vid) + 1 >= start_.size()) return out;
    for (uint32_t i = start_[vid]; i < start_[vid + 1]; ++i) out.push_back(flat_[i]);
    return out;
}

}
