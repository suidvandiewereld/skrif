#include "search.h"
#include <algorithm>

namespace skrif {

int SearchResult::find(uint32_t slot) const {
    auto it = std::lower_bound(slots.begin(), slots.end(), slot);
    return (it != slots.end() && *it == slot) ? int(it - slots.begin()) : -1;
}

static std::string foldAll(std::string_view s) {
    std::string out;
    size_t i = 0;
    while (i < s.size()) foldCodepoint(decodeUtf8(s, i), out);
    return out;
}

static int scriptOf(std::string_view folded) {
    size_t i = 0;
    while (i < folded.size()) {
        uint32_t cp = decodeUtf8(folded, i);
        if (cp >= 0x370 && cp <= 0x3FF) return 1;
        if (cp >= 0x5D0 && cp <= 0x5EA) return 2;
    }
    return 0;
}

void Searcher::prepare() {
    if (prepared_) return;
    prepared_ = true;
    Arr<LexEntry> lex = lib_.lexicon();
    for (size_t i = 0; i < lex.n; ++i) {
        std::string f = foldAll(lib_.str(lex[i].lemma));
        if (!f.empty()) lemmaMap_.emplace(std::move(f), int(i));
    }
}

std::vector<int> Searcher::lexByLemma(std::string_view folded) {
    prepare();
    std::vector<int> out;
    auto range = lemmaMap_.equal_range(std::string(folded));
    for (auto it = range.first; it != range.second; ++it) out.push_back(it->second);
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<int> Searcher::lexByText(std::string_view folded, int limit) {
    std::vector<std::pair<int, int>> scored;
    if (folded.size() < 2) return {};
    Arr<LexEntry> lex = lib_.lexicon();
    for (size_t i = 0; i < lex.n; ++i) {
        if (!lex[i].occCount) continue;
        std::string tl = foldAll(lib_.str(lex[i].translit));
        std::string gl = foldText(lib_.str(lex[i].gloss));
        int score = 0;
        if (tl == folded) score = 100;
        else if (tl.compare(0, folded.size(), folded) == 0) score = 60;
        if (gl == folded) score = std::max(score, 90);
        else if (gl.compare(0, folded.size(), folded) == 0 && (gl.size() == folded.size() || gl[folded.size()] == ' ')) score = std::max(score, 70);
        else if (gl.find(std::string(" ") + std::string(folded)) != std::string::npos) score = std::max(score, 30);
        if (score) scored.push_back({-(score * 100000 + int(std::min<uint32_t>(lex[i].occCount, 99999))), int(i)});
    }
    std::sort(scored.begin(), scored.end());
    std::vector<int> out;
    for (auto& s : scored) { if (int(out.size()) >= limit) break; out.push_back(s.second); }
    return out;
}

static void appendOcc(const Library& lib, int entry, std::vector<uint32_t>& out) {
    Arr<uint32_t> occ = lib.occurrences(entry);
    out.insert(out.end(), occ.begin(), occ.end());
}

Searcher::Term Searcher::word(std::string_view raw, int translation) {
    Term t;
    bool star = !raw.empty() && raw.back() == '*';
    if (star) raw.remove_suffix(1);
    if (raw.size() >= 2 && (raw[0] == 'G' || raw[0] == 'g' || raw[0] == 'H' || raw[0] == 'h') && raw[1] >= '0' && raw[1] <= '9') {
        int n = 0;
        size_t i = 1;
        while (i < raw.size() && raw[i] >= '0' && raw[i] <= '9') n = n * 10 + (raw[i++] - '0');
        if (i == raw.size() || (i + 1 == raw.size() && ((raw[i] | 32) >= 'a' && (raw[i] | 32) <= 'z'))) {
            char letter = char(raw[0] & ~32);
            auto range = lib_.lexRange(letter, n);
            for (int e = range.first; e < range.second; ++e) {
                if (i < raw.size() && (lib_.lexicon()[e].key[5] | 32) != (raw[i] | 32)) continue;
                appendOcc(lib_, e, t.post);
            }
            std::sort(t.post.begin(), t.post.end());
            t.original = true;
            return t;
        }
    }
    std::string f = foldAll(raw);
    if (f.empty()) return t;
    int script = scriptOf(f);
    if (script) {
        t.original = true;
        std::vector<int> entries = star ? std::vector<int>() : lexByLemma(f);
        if (!entries.empty()) {
            for (int e : entries) appendOcc(lib_, e, t.post);
        } else {
            const Index* ix = script == 1 ? lib_.greekIndex() : lib_.hebrewIndex();
            if (star) {
                auto pr = ix->prefix(f);
                for (int k = pr.first; k < pr.second; ++k) { auto p = ix->postings(k); t.post.insert(t.post.end(), p.begin(), p.end()); }
            } else {
                int k = ix->find(f);
                if (k >= 0) { auto p = ix->postings(k); t.post.assign(p.begin(), p.end()); }
            }
        }
        std::sort(t.post.begin(), t.post.end());
        return t;
    }
    const Index* ix = lib_.index(translation);
    if (star) {
        auto pr = ix->prefix(f);
        for (int k = pr.first; k < pr.second; ++k) { auto p = ix->postings(k); t.post.insert(t.post.end(), p.begin(), p.end()); }
        std::sort(t.post.begin(), t.post.end());
    } else {
        int k = ix->find(f);
        if (k >= 0) { auto p = ix->postings(k); t.post.assign(p.begin(), p.end()); }
    }
    return t;
}

Searcher::Term Searcher::phrase(const std::vector<std::string>& words, int translation) {
    Term acc;
    for (size_t w = 0; w < words.size(); ++w) {
        Term t = word(words[w], translation);
        if (w == 0) { acc = std::move(t); continue; }
        std::vector<uint32_t> next;
        size_t i = 0, j = 0;
        while (i < acc.post.size() && j < t.post.size()) {
            uint32_t want = acc.post[i] + uint32_t(w);
            if (want == t.post[j]) { next.push_back(acc.post[i]); ++i; ++j; }
            else if (want < t.post[j]) ++i;
            else ++j;
        }
        acc.post = std::move(next);
    }
    if (words.size() > 1) {
        std::vector<uint32_t> full;
        for (uint32_t p : acc.post)
            for (size_t w = 0; w < words.size(); ++w) full.push_back(p + uint32_t(w));
        acc.post = std::move(full);
    }
    return acc;
}

static void finish(const Library& lib, const std::vector<uint8_t>& books, const std::vector<uint32_t>& post, SearchResult& r) {
    int V = lib.canon.verseCount();
    int total = 0;
    for (size_t i = 0; i < post.size();) {
        uint32_t slot = post[i] >> 8;
        int ci = int(slot) < V ? lib.canon.chapterOf(int(slot)) : int(slot) - V;
        int book = lib.canon.bookOfChapter[ci];
        if (!books.empty() && !books[book]) {
            while (i < post.size() && (post[i] >> 8) == slot) ++i;
            continue;
        }
        r.slots.push_back(slot);
        r.posStart.push_back(uint32_t(r.pos.size()));
        while (i < post.size() && (post[i] >> 8) == slot) {
            uint8_t p = uint8_t(post[i] & 255);
            if (r.pos.size() == r.posStart.back() || r.pos.back() != p) r.pos.push_back(p);
            ++i;
            ++total;
        }
        r.perBook[book]++;
    }
    r.posStart.push_back(uint32_t(r.pos.size()));
    r.total = total;
}

void keepBooks(const Canon& c, const std::vector<uint8_t>& books, SearchResult& r) {
    if (books.empty() || r.posStart.empty()) return;
    int V = c.verseCount();
    SearchResult out;
    out.original = r.original;
    out.translation = r.translation;
    out.query = r.query;
    for (int i = 0; i < r.count(); ++i) {
        int slot = int(r.slots[i]);
        int ci = slot < V ? c.chapterOf(slot) : slot - V;
        int book = c.bookOfChapter[ci];
        if (!books[book]) continue;
        out.slots.push_back(r.slots[i]);
        out.posStart.push_back(uint32_t(out.pos.size()));
        for (uint8_t p : r.positions(i)) out.pos.push_back(p);
        out.perBook[book]++;
        out.total += std::max(1, int(r.positions(i).size()));
    }
    out.posStart.push_back(uint32_t(out.pos.size()));
    r = std::move(out);
}

SearchResult Searcher::lemma(const std::vector<int>& entries, std::string_view label) {
    SearchResult r;
    r.original = true;
    r.query = std::string(label);
    std::vector<uint32_t> post;
    for (int e : entries) appendOcc(lib_, e, post);
    std::sort(post.begin(), post.end());
    finish(lib_, books_, post, r);
    return r;
}

SearchResult Searcher::run(std::string_view query, int translation) {
    SearchResult r;
    r.translation = translation;
    r.query = std::string(query);
    struct Group { std::vector<Term> alts; bool neg = false; };
    std::vector<Group> groups;
    int scopeA = -1, scopeB = -1;
    const Canon& c = lib_.canon;
    size_t i = 0;
    while (i < query.size()) {
        while (i < query.size() && query[i] == ' ') ++i;
        if (i >= query.size()) break;
        bool neg = false;
        if (query[i] == '-' && i + 1 < query.size() && query[i + 1] != ' ') { neg = true; ++i; }
        if (query[i] == '"') {
            size_t e = query.find('"', i + 1);
            if (e == std::string_view::npos) e = query.size();
            std::vector<std::string> words;
            std::string_view inner = query.substr(i + 1, e - i - 1);
            size_t p = 0;
            while (p < inner.size()) {
                size_t q = inner.find(' ', p);
                if (q == std::string_view::npos) q = inner.size();
                if (q > p) words.emplace_back(inner.substr(p, q - p));
                p = q + 1;
            }
            Group g;
            g.neg = neg;
            if (!words.empty()) g.alts.push_back(phrase(words, translation));
            if (!g.alts.empty()) groups.push_back(std::move(g));
            i = e < query.size() ? e + 1 : e;
            continue;
        }
        size_t e = query.find(' ', i);
        if (e == std::string_view::npos) e = query.size();
        std::string_view tok = query.substr(i, e - i);
        i = e;
        if (tok[0] == '@') {
            std::string_view s = tok.substr(1);
            std::string low;
            for (char ch : s) low += char(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
            if (low == "ot") { scopeA = 0; scopeB = 38; }
            else if (low == "nt") { scopeA = 39; scopeB = 65; }
            else {
                size_t dash = s.find('-');
                int a = findBookName(s.substr(0, dash));
                int b = dash == std::string_view::npos ? a : findBookName(s.substr(dash + 1));
                if (a >= 0 && b >= a) { scopeA = a; scopeB = b; }
            }
            continue;
        }
        Group g;
        g.neg = neg;
        size_t p = 0;
        while (p <= tok.size()) {
            size_t q = tok.find('|', p);
            if (q == std::string_view::npos) q = tok.size();
            if (q > p) g.alts.push_back(word(tok.substr(p, q - p), translation));
            p = q + 1;
        }
        if (!g.alts.empty()) groups.push_back(std::move(g));
    }

    std::vector<uint32_t> acc;
    bool first = true;
    for (Group& g : groups) {
        if (g.neg) continue;
        std::vector<uint32_t> merged;
        bool orig = false;
        for (Term& t : g.alts) { merged.insert(merged.end(), t.post.begin(), t.post.end()); orig = orig || t.original; }
        if (g.alts.size() > 1) { std::sort(merged.begin(), merged.end()); merged.erase(std::unique(merged.begin(), merged.end()), merged.end()); }
        if (first) {
            acc = std::move(merged);
            r.original = orig;
            first = false;
            continue;
        }
        std::vector<uint32_t> next;
        size_t a = 0, b = 0;
        bool sameDomain = orig == r.original;
        while (a < acc.size() && b < merged.size()) {
            uint32_t sa = acc[a] >> 8, sb = merged[b] >> 8;
            if (sa < sb) ++a;
            else if (sb < sa) ++b;
            else {
                size_t a2 = a, b2 = b;
                while (a2 < acc.size() && (acc[a2] >> 8) == sa) next.push_back(acc[a2++]);
                while (b2 < merged.size() && (merged[b2] >> 8) == sa) { if (sameDomain) next.push_back(merged[b2]); ++b2; }
                a = a2;
                b = b2;
            }
        }
        std::sort(next.begin(), next.end());
        next.erase(std::unique(next.begin(), next.end()), next.end());
        acc = std::move(next);
    }
    for (Group& g : groups) {
        if (!g.neg || first) continue;
        std::vector<uint32_t> ban;
        for (Term& t : g.alts)
            for (uint32_t p : t.post) ban.push_back(p >> 8);
        std::sort(ban.begin(), ban.end());
        ban.erase(std::unique(ban.begin(), ban.end()), ban.end());
        acc.erase(std::remove_if(acc.begin(), acc.end(), [&](uint32_t p) { return std::binary_search(ban.begin(), ban.end(), p >> 8); }), acc.end());
    }
    if (scopeA >= 0) {
        int V = c.verseCount();
        acc.erase(std::remove_if(acc.begin(), acc.end(), [&](uint32_t p) {
            int slot = int(p >> 8);
            int ci = slot < V ? c.chapterOf(slot) : slot - V;
            int book = c.bookOfChapter[ci];
            return book < scopeA || book > scopeB;
        }), acc.end());
    }
    finish(lib_, books_, acc, r);
    return r;
}

}
