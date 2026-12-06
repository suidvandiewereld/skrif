#include "quiz.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cwchar>
#include <cwctype>
#include <set>

namespace skrif {

namespace {

struct Piece {
    uint32_t start = 0, len = 0;
    std::wstring low;
};

std::vector<Piece> pieces(const std::wstring& s) {
    std::vector<Piece> out;
    Piece p;
    auto flush = [&](size_t at) {
        if (p.low.empty()) return;
        p.len = uint32_t(at) - p.start;
        out.push_back(p);
        p = Piece();
    };
    for (size_t i = 0; i < s.size(); ++i) {
        wchar_t ch = s[i];
        if (iswalnum(ch)) {
            if (p.low.empty()) p.start = uint32_t(i);
            p.low += wchar_t(towlower(ch));
        } else if ((ch == L'\'' || ch == 0x2019) && !p.low.empty() && i + 1 < s.size() && iswalpha(s[i + 1])) {
            continue;
        } else flush(i);
    }
    flush(s.size());
    return out;
}

std::vector<std::wstring> wordsOf(const std::wstring& s) {
    std::vector<std::wstring> out;
    std::wstring w;
    for (wchar_t ch : s) {
        if (iswalpha(ch)) w += ch;
        else if (!w.empty()) {
            out.push_back(w);
            w.clear();
        }
    }
    if (!w.empty()) out.push_back(w);
    return out;
}

std::wstring lower(std::wstring w) {
    for (auto& ch : w) ch = wchar_t(towlower(ch));
    return w;
}

std::wstring shorten(const std::wstring& s, size_t n) {
    std::wstring flat;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == L'[') {
            size_t e = s.find(L']', i);
            if (e != std::wstring::npos && e - i < 5) {
                i = e;
                continue;
            }
        }
        flat += s[i] == L'\n' ? L' ' : s[i];
    }
    if (flat.size() <= n) return flat;
    size_t cut = flat.rfind(L' ', n);
    std::wstring head = flat.substr(0, cut == std::wstring::npos ? n : cut);
    while (!head.empty() && (head.back() == L',' || head.back() == L';' || head.back() == L':')) head.pop_back();
    return head + L"\x2026";
}

std::wstring fold(const std::wstring& s) {
    std::wstring out;
    std::vector<Piece> ps = pieces(s);
    for (size_t i = 0; i < ps.size(); ++i) {
        if (i == 0 && ps.size() > 1 && (ps[i].low == L"the" || ps[i].low == L"a" || ps[i].low == L"an" || ps[i].low == L"die")) continue;
        if (!out.empty()) out += L' ';
        out += ps[i].low;
    }
    return out;
}

int commonRun(const std::vector<Piece>& a, const std::vector<Piece>& b) {
    int best = 0;
    std::vector<int> prev(b.size() + 1, 0), cur(b.size() + 1, 0);
    for (size_t i = 1; i <= a.size(); ++i) {
        for (size_t j = 1; j <= b.size(); ++j) {
            cur[j] = a[i - 1].low == b[j - 1].low ? prev[j - 1] + 1 : 0;
            best = std::max(best, cur[j]);
        }
        std::swap(prev, cur);
    }
    return best;
}

std::wstring plainStored(std::string_view stored) {
    std::string out;
    bool head = false;
    for (char ch : stored) {
        if (ch == mark::HeadOn) head = true;
        else if (ch == mark::HeadOff) head = false;
        else if (!head && uint8_t(ch) >= 0x20) out += ch;
    }
    return widen(out);
}

void shuffleOptions(Question& q, std::mt19937& rng) {
    if (q.mode != QuizMode::Choice) return;
    std::vector<size_t> order(q.options.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::shuffle(order.begin(), order.end(), rng);
    Question copy = q;
    for (size_t i = 0; i < order.size(); ++i) {
        q.options[i] = copy.options[order[i]];
        q.correct[i] = copy.correct[order[i]];
    }
}

void add(Question& q, const std::wstring& option, bool right) {
    q.options.push_back(option);
    q.correct.push_back(right);
}

}

bool Question::sound() const {
    if (prompt.empty()) return false;
    switch (mode) {
        case QuizMode::Choice: return options.size() >= 2 && options.size() <= 8 && answers() >= 1 && (multi || answers() < int(options.size()));
        case QuizMode::Order: return options.size() >= 3 && options.size() <= 8;
        case QuizMode::Recall: return !answer.empty();
        case QuizMode::Place: return place >= 0;
        case QuizMode::Argue: return !answer.empty() && options.size() >= 2 && options.size() <= 8;
    }
    return false;
}

RecallMark markRecall(const std::wstring& answer, const std::wstring& typed) {
    RecallMark m;
    std::vector<Piece> a = pieces(answer), t = pieces(typed);
    size_t n = a.size(), k = t.size();
    std::vector<std::vector<uint16_t>> dp(n + 1, std::vector<uint16_t>(k + 1, 0));
    for (size_t i = n; i-- > 0;)
        for (size_t j = k; j-- > 0;) dp[i][j] = a[i].low == t[j].low ? uint16_t(dp[i + 1][j + 1] + 1) : std::max(dp[i + 1][j], dp[i][j + 1]);
    size_t i = 0, j = 0;
    for (const Piece& p : a) m.words.push_back(RecallMark::Word{p.start, p.len, false});
    while (i < n && j < k) {
        if (a[i].low == t[j].low) {
            m.words[i].hit = true;
            ++i;
            ++j;
        } else if (dp[i + 1][j] >= dp[i][j + 1]) ++i;
        else ++j;
    }
    m.right = n ? int(dp[0][0]) : 0;
    m.typed = int(k);
    m.score = n ? float(m.right) / float(std::max(n, k)) : 0;
    return m;
}

bool shortAnswerRight(const std::wstring& answer, const std::wstring& typed) {
    std::wstring t = fold(typed);
    if (t.empty()) return false;
    size_t p = 0;
    while (p <= answer.size()) {
        size_t e = answer.find(L'|', p);
        if (e == std::wstring::npos) e = answer.size();
        if (fold(answer.substr(p, e - p)) == t) return true;
        p = e + 1;
    }
    return false;
}

std::wstring firstAnswer(const std::wstring& answer) {
    std::wstring a = answer.substr(0, answer.find(L'|'));
    while (!a.empty() && a.back() == L' ') a.pop_back();
    return a;
}

std::wstring nextWord(const std::wstring& answer, const std::wstring& typed) {
    std::vector<Piece> a = pieces(answer), t = pieces(typed);
    std::wstring out = typed;
    size_t k = t.size();
    bool open = !typed.empty() && typed.back() != L' ' && typed.back() != L'\n';
    if (open && k > 0 && (k > a.size() || t[k - 1].low != a[k - 1].low)) {
        out = typed.substr(0, t[k - 1].start);
        --k;
    } else if (open) out += L' ';
    if (k >= a.size()) return out;
    size_t end = k + 1 < a.size() ? a[k + 1].start : answer.size();
    std::wstring word = answer.substr(a[k].start, end - a[k].start);
    while (!word.empty() && (word.back() == L' ' || word.back() == L'\n')) word.pop_back();
    return out + word + L' ';
}

MapFrame quizFrame(double lon, double lat) {
    if (lon >= 34.15 && lon <= 36.3 && lat >= 30.85 && lat <= 33.45) return MapFrame{33.7, 30.6, 36.8, 33.7, 15.0f};
    if (lon < 30.0) return MapFrame{10.5, 31.5, 38.5, 43.5, 150.0f};
    return MapFrame{28.5, 27.0, 49.5, 39.0, 110.0f};
}

void QuizBank::load(const std::wstring& path, const Canon& canon, std::vector<std::string>* problems) {
    written_.clear();
    std::string text = readFile(path);
    Question q;
    std::set<std::wstring> seen;
    int lineNo = 0, startLine = 0;
    auto complain = [&](const std::string& what) {
        if (problems) problems->push_back("quiz.md line " + std::to_string(startLine) + ": " + what);
    };
    auto flush = [&] {
        if (q.prompt.empty()) {
            q = Question();
            return;
        }
        if (!q.answer.empty()) q.mode = QuizMode::Recall;
        else if (q.options.size() >= 3 && q.answers() == int(q.options.size()) && q.multi) q.mode = QuizMode::Order;
        else q.multi = q.answers() > 1;
        q.topic = QuizTopic::Knowledge;
        if (!q.sound()) complain("no usable answer for: " + narrow(q.prompt));
        else if (!seen.insert(q.prompt).second) complain("asked twice: " + narrow(q.prompt));
        else written_.push_back(q);
        q = Question();
    };
    size_t p = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(p, e - p);
        p = e + 1;
        ++lineNo;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.size() < 2) continue;
        size_t from = line.compare(0, 2, "##") == 0 ? 2 : 1;
        while (from < line.size() && line[from] == ' ') ++from;
        std::string rest = line.substr(from);
        if (line.compare(0, 2, "##") == 0) {
            flush();
            startLine = lineNo;
            q.prompt = widen(rest);
        } else if (line[0] == '@') {
            Span s;
            if (parseRef(canon, rest, s)) q.ref = s;
            else complain("cannot read the reference " + rest);
        } else if (line[0] == '+' || line[0] == '-') {
            q.options.push_back(widen(rest));
            q.correct.push_back(line[0] == '+');
        } else if (line[0] == '=') {
            q.options.push_back(widen(rest));
            q.correct.push_back(true);
            q.multi = true;
        } else if (line[0] == '~') q.answer = widen(rest);
        else if (line[0] == '>') q.note = widen(rest);
    }
    flush();
}

void QuizBank::loadKeys(const std::wstring& path, const Canon& canon, std::vector<std::string>* problems) {
    keys_.clear();
    std::string text = readFile(path), book;
    size_t p = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(p, e - p);
        p = e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty()) continue;
        if (line[0] == '#') {
            book = line.substr(line.find_first_not_of("# "));
            continue;
        }
        size_t at = 0;
        while (at <= line.size()) {
            size_t bar = line.find('|', at);
            if (bar == std::string::npos) bar = line.size();
            std::string token = line.substr(at, bar - at);
            while (!token.empty() && token.front() == ' ') token.erase(0, 1);
            while (!token.empty() && token.back() == ' ') token.pop_back();
            at = bar + 1;
            if (token.empty()) continue;
            Span sp;
            if (parseRef(canon, book + " " + token, sp) && sp.b - sp.a < 60) keys_.push_back(sp);
            else if (problems) problems->push_back("keyverses.md: cannot read " + book + " " + token);
        }
    }
}

void QuizBank::loadObjections(const std::wstring& path, const Canon& canon, std::vector<std::string>* problems) {
    objections_.clear();
    std::string text = readFile(path);
    Objection o;
    auto complain = [&](const std::string& what) {
        if (problems) problems->push_back("objections.md: " + narrow(o.title) + ": " + what);
    };
    auto flush = [&] {
        if (!o.title.empty()) {
            if (o.objection.empty() || o.strong.empty() || o.reply.empty() || o.weak.size() < 2 || o.points.size() < 3 || o.bad.size() < 2 || o.texts.empty() || o.standard.empty() || o.against.empty()) complain("a part is missing");
            else objections_.push_back(o);
        }
        o = Objection();
    };
    size_t p = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(p, e - p);
        p = e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.size() < 2) continue;
        auto after = [&](size_t n) {
            while (n < line.size() && line[n] == ' ') ++n;
            return line.substr(n);
        };
        if (line[0] == '#') {
            flush();
            o.title = widen(after(1));
        } else if (line[0] == '+') o.points.push_back(widen(after(1)));
        else if (line[0] == '-') {
            std::string body = after(1);
            size_t bar = body.find(" | ");
            if (bar == std::string::npos) complain("a wrong reply has no reason");
            else o.bad.push_back(Objection::Bad{widen(body.substr(0, bar)), widen(body.substr(bar + 3))});
        } else {
            size_t colon = line.find(':');
            if (colon == std::string::npos) continue;
            std::string key = line.substr(0, colon), value = after(colon + 1);
            if (key == "against") o.against = widen(value);
            else if (key == "standard") o.standard = widen(value);
            else if (key == "objection") o.objection = widen(value);
            else if (key == "strong") o.strong = widen(value);
            else if (key == "weak") o.weak.push_back(widen(value));
            else if (key == "reply") o.reply = widen(value);
            else if (key == "texts") {
                size_t at = 0;
                while (at <= value.size()) {
                    size_t bar = value.find('|', at);
                    if (bar == std::string::npos) bar = value.size();
                    std::string token = value.substr(at, bar - at);
                    while (!token.empty() && token.front() == ' ') token.erase(0, 1);
                    while (!token.empty() && token.back() == ' ') token.pop_back();
                    at = bar + 1;
                    Span sp;
                    if (token.empty()) continue;
                    if (parseRef(canon, token, sp)) o.texts.push_back(sp);
                    else complain("cannot read " + token);
                }
            }
        }
    }
    flush();
}

int QuizBank::writtenFor(int book, const Canon& canon) const {
    int n = 0;
    for (const Question& q : written_) n += q.ref.valid() && canon.ref(q.ref.a).book == book ? 1 : 0;
    return n;
}

namespace {

enum Gen { GWritten, GWhere, GMissing, GFinish, GVerseOrder, GWhichBook, GQuoted, GParallel, GTheme, GOutlineOrder, GOutlineWhere, GBookOrder, GBookNext, GLemma, GBehind, GGloss, GPin, GMark, GRoute, GCatAnswer, GCatCloze, GCatProof, GCatRecite, GObjStrong, GObjReply, GObjText, GObjStandard, GObjWho, GObjArgue };

struct Maker {
    const QuizSources& s;
    const Library& lib;
    const Canon& c;
    QuizScope scope;
    int book;
    std::mt19937& rng;
    bool af;
    std::vector<int> pool, known;
    std::vector<Span> keys, passages;
    const std::vector<Objection>* objections = nullptr;
    std::set<int> usedVerses;
    std::set<std::wstring> usedWords;
    std::vector<int> places, placeRef, placesWide;
    bool placesBuilt = false;
    std::vector<uint32_t> catItems;
    bool catBuilt = false;
    std::vector<Question> authored;
    size_t authoredAt = 0;
    int protoEnd = 0;

    Maker(const QuizSources& src, QuizScope sc, int bk, std::mt19937& r) : s(src), lib(*src.lib), c(src.lib->canon), scope(sc), book(bk), rng(r), af(src.lang == Lang::Afrikaans) {
        protoEnd = int(c.verseStart[c.chapterStart[kProtoBooks]]);
    }

    size_t pick(size_t n) { return size_t(std::uniform_int_distribution<size_t>(0, n - 1)(rng)); }
    std::wstring T(const wchar_t* en, const wchar_t* afr) const { return af ? afr : en; }
    bool inScope(int b) const {
        if (b < 0 || b >= kProtoBooks || !s.shelved(b)) return false;
        switch (scope) {
            case QuizScope::Book: return b == book;
            case QuizScope::Old: return b < 39;
            case QuizScope::New: return b >= 39;
            default: return true;
        }
    }
    std::wstring refText(Span sp) const { return widen(formatSpan(c, sp, RefStyle::Full, s.lang)); }
    std::wstring bookW(int b) const { return widen(bookName(b, s.lang)); }
    static int groupOf(int b) {
        int g = 0;
        for (int end : {5, 17, 22, 27, 39, 44, 57, 66}) {
            if (b < end) return g;
            ++g;
        }
        return g;
    }
    int nearVerse(int v, int reach) {
        int b = c.ref(v).book;
        int lo = std::max(firstVerse(b), v - reach), hi = std::min(endVerse(b), v + reach);
        return lo + int(pick(size_t(hi - lo)));
    }
    int firstVerse(int b) const { return int(c.verseStart[c.chapterStart[b]]); }
    int endVerse(int b) const { return int(c.verseStart[c.chapterStart[b + 1]]); }
    std::wstring tongue(int v) const { return c.isOT(v) ? T(L"Hebrew", L"Hebreeuse") : T(L"Greek", L"Griekse"); }

    void buildPool() {
        if (scope != QuizScope::Whole && scope != QuizScope::Old && scope != QuizScope::New && scope != QuizScope::Book) return;
        std::vector<uint8_t> rank(size_t(protoEnd), 0);
        for (Span k : keys)
            for (int v = k.a; v <= k.b && v < protoEnd; ++v) rank[v] = std::max<uint8_t>(rank[v], k.b - k.a < 3 ? 3 : 2);
        for (Span k : keys)
            if (k.b - k.a >= 3 && k.b < protoEnd && inScope(c.ref(k.a).book)) passages.push_back(k);
        std::vector<int> tiers[4];
        for (int v = 0; v < protoEnd; ++v) {
            if (!inScope(c.ref(v).book)) continue;
            std::wstring t = s.verse(v);
            if (t.size() < (rank[v] ? 30u : 50u) || t.size() > 240) continue;
            pool.push_back(v);
            size_t x = lib.xrefs(v).size(), cited = lib.citing(v).size();
            int tier = rank[v] == 3 ? 0 : rank[v] == 2 || cited >= 3 ? 1 : cited >= 1 || x >= 30 ? 2 : x >= 12 ? 3 : -1;
            if (tier >= 0) tiers[tier].push_back(v);
        }
        int reach = s.level < 0.35f ? 0 : s.level < 0.65f ? 1 : 2;
        for (int t = 0; t < 4; ++t)
            if (t <= reach || known.size() < 24) known.insert(known.end(), tiers[t].begin(), tiers[t].end());
        if (known.size() < 24) known = pool;
    }

    int frequency(const std::wstring& w) const {
        const Index* ix = lib.index(s.translation);
        int i = ix->find(foldText(narrow(w)));
        return i < 0 ? 0 : int(ix->postings(i).size());
    }

    static int ending(const std::wstring& w) {
        static const wchar_t* const tails[] = {L"eth", L"est", L"ness", L"ing", L"tion", L"ed", L"ly", L"s"};
        for (int k = 0; k < 8; ++k) {
            size_t n = wcslen(tails[k]);
            if (k == 7 && w.size() > 3 && (w.compare(w.size() - 2, 2, L"ss") == 0 || w.compare(w.size() - 2, 2, L"us") == 0 || w.compare(w.size() - 2, 2, L"is") == 0)) continue;
            if (w.size() > n + 2 && w.compare(w.size() - n, n, tails[k]) == 0) return k + 1;
        }
        return 0;
    }

    bool blank(const std::wstring& text, size_t skip, std::wstring& answer, std::vector<std::wstring>& wrong) {
        std::vector<Piece> ps = pieces(text);
        std::vector<std::pair<float, size_t>> ranked;
        std::set<std::wstring> here;
        for (const Piece& p : ps) here.insert(p.low);
        for (size_t i = skip; i < ps.size(); ++i) {
            if (ps[i].low.size() < 4 || ps[i].len != ps[i].low.size()) continue;
            int f = frequency(ps[i].low);
            if (f < 2 || f > 2500) continue;
            ranked.push_back({std::fabs(std::log(float(f)) - std::log(90.0f)), i});
        }
        if (ranked.empty()) return false;
        std::sort(ranked.begin(), ranked.end());
        const Piece& p = ps[ranked[pick(std::min<size_t>(ranked.size(), 3))].second];
        answer = text.substr(p.start, p.len);
        int f = frequency(p.low), tail = ending(p.low);
        bool capital = iswupper(answer[0]) != 0;
        const Index* ix = lib.index(s.translation);
        for (int k = 0; k < 6000 && wrong.size() < 3; ++k) {
            int i = int(pick(size_t(ix->count())));
            std::wstring w = widen(ix->token(i));
            int g = int(ix->postings(i).size());
            if (w.size() < 4 || std::abs(int(w.size()) - int(p.low.size())) > 2 || ending(w) != tail || g * 5 < f || g > f * 5 + 6 || here.count(w)) continue;
            bool plain = true;
            for (wchar_t ch : w) plain = plain && iswalpha(ch);
            if (!plain || std::count(wrong.begin(), wrong.end(), w)) continue;
            if (capital) w[0] = wchar_t(towupper(w[0]));
            here.insert(lower(w));
            wrong.push_back(w);
        }
        return wrong.size() == 3;
    }

    int anyVerse() {
        if (!pool.empty()) return pool[pick(pool.size())];
        for (int k = 0; k < 200; ++k) {
            int v = int(pick(size_t(protoEnd)));
            if (inScope(c.ref(v).book)) return v;
        }
        return -1;
    }

    int freshKnown() {
        if (known.empty()) return -1;
        for (int k = 0; k < 60; ++k) {
            int v = known[pick(known.size())];
            if (!usedVerses.count(v)) return v;
        }
        return -1;
    }

    bool written(Question& q) {
        if (authoredAt >= authored.size()) return false;
        q = authored[authoredAt++];
        q.kind = T(L"Knowledge", L"Kennis");
        return true;
    }

    bool where(Question& q) {
        int v = freshKnown();
        if (v < 0) return false;
        Ref r = c.ref(v);
        q.ref = Span{v, v};
        q.kind = T(L"Where is it written", L"Waar staan dit geskryf");
        q.prompt = T(L"Where is this verse found?", L"Waar staan hierdie vers?");
        q.quote = s.verse(v);
        add(q, refText(q.ref), true);
        std::set<std::wstring> seen{q.options[0]};
        const std::vector<int>& from = scope == QuizScope::Book ? pool : known;
        for (int k = 0; k < 400 && q.options.size() < 4; ++k) {
            int o = from[pick(from.size())];
            if (o == v || (scope != QuizScope::Book && c.ref(o).book == r.book)) continue;
            if (scope == QuizScope::Book && c.ref(o).chapter == r.chapter) continue;
            if (scope != QuizScope::Book && k < 300 && groupOf(c.ref(o).book) != groupOf(r.book)) continue;
            if (scope != QuizScope::Book && (c.ref(o).book < 39) != (r.book < 39)) continue;
            if (seen.insert(refText(Span{o, o})).second) add(q, refText(Span{o, o}), false);
        }
        usedVerses.insert(v);
        return true;
    }

    char speech(const LexEntry& e) const {
        std::string m = lib.str(e.morph);
        size_t colon = m.find(':');
        return colon != std::string::npos && colon + 1 < m.size() ? m[colon + 1] : '?';
    }

    struct Tagged {
        std::wstring word;
        char speech = '?';
    };

    std::vector<Tagged> taggedWords(int v) const {
        std::vector<Tagged> out;
        int tagged = lib.taggedTranslation();
        std::string_view stored = lib.text(tagged, v);
        char letter = c.isOT(v) ? 'H' : 'G';
        for (const TagSpan& sp : lib.tags(v)) {
            Arr<uint16_t> nums = lib.tagNums(sp);
            if (nums.empty() || size_t(sp.start) + sp.len > stored.size()) continue;
            auto range = lib.lexRange(letter, nums[nums.n - 1]);
            if (range.first >= range.second) continue;
            std::vector<Piece> ps = pieces(plainStored(stored.substr(sp.start, sp.len)));
            if (ps.empty()) continue;
            std::wstring phrase = plainStored(stored.substr(sp.start, sp.len));
            const Piece& last = ps.back();
            if (last.len != last.low.size()) continue;
            out.push_back(Tagged{phrase.substr(last.start, last.len), speech(lib.lexicon()[range.first])});
        }
        return out;
    }

    bool blankTagged(int v, const std::wstring& text, std::wstring& answer, std::vector<std::wstring>& wrong) {
        if (lib.taggedTranslation() < 0 || s.translation != lib.taggedTranslation()) return false;
        std::vector<Piece> ps = pieces(text);
        std::map<std::wstring, int> seen;
        for (const Piece& p : ps) seen[p.low]++;
        std::vector<std::pair<float, Tagged>> ranked;
        for (const Tagged& t : taggedWords(v)) {
            std::wstring low = lower(t.word);
            if (t.word.size() < 5 || iswupper(t.word[0]) || seen[low] != 1 || (t.speech != 'N' && t.speech != 'V' && t.speech != 'A')) continue;
            int f = frequency(low);
            if (f < 2 || f > 2500) continue;
            ranked.push_back({std::fabs(std::log(float(f)) - std::log(90.0f)), t});
        }
        if (ranked.empty()) return false;
        std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        Tagged target = ranked[pick(std::min<size_t>(ranked.size(), 3))].second;
        answer = target.word;
        int f = frequency(lower(answer)), tail = ending(lower(answer));
        std::set<std::wstring> used;
        for (const Piece& p : ps) used.insert(p.low);
        for (int k = 0; k < 1500 && wrong.size() < 3; ++k) {
            std::vector<Tagged> others = taggedWords(nearVerse(v, k < 900 ? 300 : 4000));
            if (others.empty()) continue;
            const Tagged& o = others[pick(others.size())];
            std::wstring low = lower(o.word);
            if (o.speech != target.speech || o.word.size() < 4 || iswupper(o.word[0]) || ending(low) != tail || std::abs(int(low.size()) - int(answer.size())) > 3) continue;
            int g = frequency(low);
            if (g * 10 < f || g > f * 10 + 20 || !used.insert(low).second) continue;
            wrong.push_back(o.word);
        }
        return wrong.size() == 3;
    }

    bool missing(Question& q) {
        int v = freshKnown();
        if (v < 0) return false;
        std::wstring text = s.verse(v), answer;
        std::vector<std::wstring> wrong;
        if (!blankTagged(v, text, answer, wrong)) {
            wrong.clear();
            if (s.translation == lib.taggedTranslation() || !blank(text, 1, answer, wrong)) return false;
        }
        q.ref = Span{v, v};
        q.kind = T(L"The missing word", L"Die ontbrekende woord");
        size_t at = 0;
        for (const Piece& p : pieces(text))
            if (text.substr(p.start, p.len) == answer) at = p.start;
        q.quote = text.substr(0, at) + L"________" + text.substr(at + answer.size());
        usedVerses.insert(v);
        if (s.level >= 0.5f && pick(2) == 0) {
            q.mode = QuizMode::Recall;
            q.prompt = T(L"Write the word that is missing from ", L"Skryf die woord wat ontbreek in ") + refText(q.ref) + L".";
            q.answer = answer;
            return true;
        }
        q.prompt = T(L"Which word completes ", L"Watter woord voltooi ") + refText(q.ref) + L"?";
        add(q, answer, true);
        for (const std::wstring& w : wrong) add(q, w, false);
        return true;
    }

    static size_t clause(const std::wstring& t) {
        size_t best = std::wstring::npos;
        float mid = t.size() * 0.5f;
        for (size_t i = t.size() / 4; i + 12 < t.size() && i < t.size() * 3 / 4; ++i)
            if ((t[i] == L',' || t[i] == L';' || t[i] == L':') && t[i + 1] == L' ' && (best == std::wstring::npos || std::fabs(float(i) - mid) < std::fabs(float(best) - mid))) best = i;
        if (best != std::wstring::npos) return best + 1;
        size_t at = t.find(L' ', t.size() / 2);
        return at == std::wstring::npos ? t.size() : at;
    }

    bool finish(Question& q) {
        int v = freshKnown();
        if (v < 0) return false;
        std::wstring text = s.verse(v);
        size_t at = clause(text);
        if (at + 10 >= text.size()) return false;
        q.ref = Span{v, v};
        q.kind = T(L"Finish the verse", L"Voltooi die vers");
        q.prompt = T(L"How does ", L"Hoe gaan ") + refText(q.ref) + T(L" go on?", L" verder?");
        q.quote = text.substr(0, at) + L" \x2026";
        add(q, shorten(text.substr(at + 1), 130), true);
        std::set<std::wstring> seen{q.options[0]};
        bool small_ = iswlower(text[at + 1]) != 0;
        for (int k = 0; k < 900 && q.options.size() < 4; ++k) {
            int o = k < 500 ? known[pick(known.size())] : nearVerse(v, 80);
            std::wstring t = s.verse(o);
            if (o == v || t.size() < 40) continue;
            size_t cutAt = clause(t);
            if (cutAt + 10 >= t.size() || (iswlower(t[cutAt + 1]) != 0) != small_) continue;
            if (k < 500 && (c.ref(o).book < 39) != (c.ref(v).book < 39)) continue;
            std::wstring tail = shorten(t.substr(cutAt + 1), 130);
            if (tail.size() * 2 < q.options[0].size() || tail.size() > q.options[0].size() * 2 + 12) continue;
            if (seen.insert(tail).second) add(q, tail, false);
        }
        usedVerses.insert(v);
        return q.options.size() == 4;
    }

    bool verseOrder(Question& q) {
        int v = -1;
        if (!passages.empty() && (s.level < 0.65f || pick(2) == 0)) {
            Span p = passages[pick(passages.size())];
            v = p.a + int(pick(size_t(p.b - p.a - 2)));
        } else if (s.level >= 0.65f) v = freshKnown();
        if (v < 0) return false;
        int ci = c.chapterOf(v);
        if (v + 3 >= int(c.verseStart[ci + 1])) return false;
        for (int k = 0; k < 4; ++k) {
            std::wstring t = s.verse(v + k);
            if (t.size() < 24 || usedVerses.count(v + k)) return false;
            q.options.push_back(shorten(t, 100));
            q.correct.push_back(true);
        }
        Ref r = c.ref(v);
        q.mode = QuizMode::Order;
        q.ref = Span{v, v + 3};
        q.kind = T(L"The order of the text", L"Die volgorde van die teks");
        q.prompt = T(L"Put these verses of ", L"Sit hierdie verse van ") + bookW(r.book) + L" " + std::to_wstring(r.chapter) + T(L" in the order they stand.", L" in die volgorde waarin hulle staan.");
        for (int k = 0; k < 4; ++k) usedVerses.insert(v + k);
        return true;
    }

    bool whichBook(Question& q) {
        if (scope == QuizScope::Book) return false;
        int v = freshKnown();
        if (v < 0) return false;
        Ref r = c.ref(v);
        q.ref = Span{v, v};
        q.multi = true;
        q.kind = T(L"Choose every answer", L"Kies elke antwoord");
        q.prompt = T(L"Which of these verses are from ", L"Watter van hierdie verse kom uit ") + bookW(r.book) + L"?";
        std::set<int> chosen{v};
        int right = 2 + int(pick(2));
        int base = firstVerse(r.book), end = endVerse(r.book);
        add(q, shorten(s.verse(v), 110), true);
        for (int k = 0; k < 800 && int(q.options.size()) < right; ++k) {
            int o = known[pick(known.size())];
            if (o < base || o >= end) o = base + int(pick(size_t(end - base)));
            std::wstring t = s.verse(o);
            if (t.size() >= 40 && chosen.insert(o).second) add(q, shorten(t, 110), true);
        }
        for (int k = 0; k < 800 && q.options.size() < 5; ++k) {
            int o = known[pick(known.size())];
            if (c.ref(o).book != r.book && chosen.insert(o).second) add(q, shorten(s.verse(o), 110), false);
        }
        q.note = T(L"The first of them is ", L"Die eerste daarvan is ") + refText(q.ref) + L".";
        usedVerses.insert(v);
        return q.options.size() == 5;
    }

    int famousOld() {
        int oldEnd = firstVerse(39);
        for (int k = 0; k < 400; ++k) {
            int v = int(pick(size_t(oldEnd)));
            if (s.shelved(c.ref(v).book) && lib.xrefs(v).size() >= 18) return v;
        }
        return -1;
    }

    bool quoted(Question& q) {
        if (pool.empty()) return false;
        for (int attempt = 0; attempt < 120; ++attempt) {
            int v = pool[pick(pool.size())];
            if (c.isOT(v) || usedVerses.count(v)) continue;
            std::vector<Piece> mine = pieces(s.verse(v));
            int best = 0, source = -1;
            for (const XRef& x : lib.xrefs(v)) {
                if (!c.isOT(x.a) || !s.shelved(c.ref(x.a).book)) continue;
                std::vector<Piece> theirs = pieces(s.verse(x.a));
                int run = commonRun(mine, theirs);
                std::set<std::wstring> shared;
                for (const Piece& p : mine)
                    if (p.low.size() >= 5)
                        for (const Piece& o : theirs)
                            if (o.low == p.low) shared.insert(p.low);
                if (shared.size() < 4) continue;
                if (run > best) {
                    best = run;
                    source = x.a;
                }
            }
            if (best < 5) continue;
            q.ref = Span{v, v};
            q.kind = T(L"The Old Testament in the New", L"Die Ou Testament in die Nuwe");
            q.prompt = T(L"Which Old Testament verse does ", L"Watter vers uit die Ou Testament haal ") + refText(q.ref) + T(L" quote?", L" aan?");
            q.quote = s.verse(v);
            add(q, refText(Span{source, source}), true);
            std::set<int> books{c.ref(source).book};
            for (int k = 0; k < 60 && q.options.size() < 4; ++k) {
                int o = famousOld();
                if (o >= 0 && books.insert(c.ref(o).book).second) add(q, refText(Span{o, o}), false);
            }
            q.note = refText(Span{source, source}) + L": " + shorten(s.verse(source), 240);
            usedVerses.insert(v);
            return q.options.size() == 4;
        }
        return false;
    }

    bool parallel(Question& q) {
        if (!s.parallels || scope == QuizScope::Old) return false;
        const Parallels& par = *s.parallels;
        int group = -1;
        for (size_t g = 0; g < par.groups().size(); ++g)
            if (par.groups()[g].columns == 4) {
                group = int(g);
                break;
            }
        if (group < 0) return false;
        const ParallelGroup& pg = par.groups()[group];
        for (int attempt = 0; attempt < 40; ++attempt) {
            const ParallelSection& sec = par.section(pg.first + int(pick(size_t(pg.count))));
            if (sec.cols.size() != 4) continue;
            Span first;
            bool mine = scope != QuizScope::Book;
            for (int k = 0; k < 4; ++k) {
                if (sec.cols[k].empty()) continue;
                if (!first.valid()) first = sec.cols[k][0];
                if (scope == QuizScope::Book && c.ref(sec.cols[k][0].a).book == book) {
                    mine = true;
                    first = sec.cols[k][0];
                }
            }
            if (!mine || !first.valid() || !s.shelved(c.ref(first.a).book)) continue;
            std::wstring title = widen(sec.title);
            if (!usedWords.insert(title).second) continue;
            q.multi = true;
            q.topic = QuizTopic::Knowledge;
            q.ref = first;
            q.kind = T(L"The four Gospels", L"Die vier Evangelies");
            q.prompt = T(L"Which Gospels record this?", L"Watter Evangelies vertel hiervan?");
            q.quote = title;
            for (int k = 0; k < 4; ++k) add(q, bookW(39 + k), !sec.cols[k].empty());
            std::wstring where;
            for (int k = 0; k < 4; ++k)
                if (!sec.cols[k].empty()) where += (where.empty() ? L"" : L"; ") + refText(sec.cols[k][0]);
            q.note = where + L".";
            return true;
        }
        return false;
    }

    bool theme(Question& q) {
        if (!s.intros || scope == QuizScope::Book) return false;
        for (int attempt = 0; attempt < 40; ++attempt) {
            int b = int(pick(kProtoBooks));
            if (!inScope(b)) continue;
            const BookIntro& in = s.intros->book(b);
            std::wstring th = widen(in.theme);
            for (size_t open = th.find(L" ("); open != std::wstring::npos; open = th.find(L" (")) {
                size_t close = th.find(L')', open);
                if (close == std::wstring::npos) break;
                th.erase(open, close - open + 1);
            }
            if (!in.present || th.size() < 30 || lower(th).find(lower(widen(bookName(b, Lang::English)))) != std::wstring::npos) continue;
            if (!usedWords.insert(L"theme" + std::to_wstring(b)).second) continue;
            q.topic = QuizTopic::Knowledge;
            q.ref = Span{firstVerse(b), firstVerse(b)};
            q.kind = T(L"The books", L"Die boeke");
            q.prompt = T(L"Which book does this describe?", L"Watter boek word hier beskryf?");
            q.quote = th;
            add(q, bookW(b), true);
            std::set<int> seen{b};
            for (int k = 0; k < 200 && q.options.size() < 4; ++k) {
                int o = b < 39 ? int(pick(39)) : 39 + int(pick(27));
                if (s.shelved(o) && seen.insert(o).second) add(q, bookW(o), false);
            }
            return q.options.size() == 4;
        }
        return false;
    }

    int outlineBook() {
        if (!s.intros) return -1;
        for (int attempt = 0; attempt < 40; ++attempt) {
            int b = scope == QuizScope::Book ? book : int(pick(kProtoBooks));
            if (inScope(b) && s.intros->book(b).outline.size() >= 4) return b;
        }
        return -1;
    }

    bool outlineOrder(Question& q) {
        int b = outlineBook();
        if (b < 0) return false;
        const auto& parts = s.intros->book(b).outline;
        size_t start = pick(parts.size() - 3);
        if (!usedWords.insert(L"order" + std::to_wstring(b) + L"." + std::to_wstring(start)).second) return false;
        q.mode = QuizMode::Order;
        q.topic = QuizTopic::Knowledge;
        q.ref = Span{parts[start].span.a, parts[start + 3].span.b};
        q.kind = T(L"The shape of the book", L"Die bou van die boek");
        q.prompt = T(L"Put these parts of ", L"Sit hierdie dele van ") + bookW(b) + T(L" in order.", L" in volgorde.");
        for (size_t k = start; k < start + 4; ++k) {
            q.options.push_back(widen(parts[k].title));
            q.correct.push_back(true);
        }
        return true;
    }

    bool outlineWhere(Question& q) {
        int b = outlineBook();
        if (b < 0) return false;
        const auto& parts = s.intros->book(b).outline;
        size_t at = pick(parts.size());
        if (!usedWords.insert(L"part" + std::to_wstring(b) + L"." + std::to_wstring(at)).second) return false;
        q.topic = QuizTopic::Knowledge;
        q.ref = parts[at].span;
        q.kind = T(L"The shape of the book", L"Die bou van die boek");
        q.prompt = T(L"What does ", L"Waaroor handel ") + refText(parts[at].span) + T(L" deal with?", L"?");
        add(q, widen(parts[at].title), true);
        std::set<size_t> seen{at};
        for (int k = 0; k < 100 && q.options.size() < 4; ++k) {
            size_t o = pick(parts.size());
            if (seen.insert(o).second && parts[o].title != parts[at].title) add(q, widen(parts[o].title), false);
        }
        return q.options.size() == 4;
    }

    bool bookOrder(Question& q) {
        if (scope == QuizScope::Book) return false;
        std::set<int> chosen;
        for (int k = 0; k < 200 && chosen.size() < 5; ++k) {
            int b = int(pick(kProtoBooks));
            if (inScope(b)) chosen.insert(b);
        }
        if (chosen.size() < 5) return false;
        q.mode = QuizMode::Order;
        q.topic = QuizTopic::Knowledge;
        q.kind = T(L"The books", L"Die boeke");
        q.prompt = T(L"Put these books in the order they stand in the Bible.", L"Sit hierdie boeke in die volgorde waarin hulle in die Bybel staan.");
        for (int b : chosen) {
            q.options.push_back(bookW(b));
            q.correct.push_back(true);
        }
        q.note = bookW(*chosen.begin()) + T(L" comes first of these.", L" kom eerste van hulle.");
        return usedWords.insert(q.options[0] + q.options[2] + q.options[4]).second;
    }

    bool bookNext(Question& q) {
        if (scope == QuizScope::Book) return false;
        for (int attempt = 0; attempt < 40; ++attempt) {
            int b = int(pick(kProtoBooks - 1));
            if (!inScope(b) || !inScope(b + 1) || !usedWords.insert(L"next" + std::to_wstring(b)).second) continue;
            q.topic = QuizTopic::Knowledge;
            q.kind = T(L"The books", L"Die boeke");
            q.prompt = T(L"Which book stands straight after ", L"Watter boek staan direk na ") + bookW(b) + L"?";
            add(q, bookW(b + 1), true);
            for (int o : {b + 2, b - 1, b + 3, b - 2, b + 4})
                if (o >= 0 && o < kProtoBooks && s.shelved(o) && q.options.size() < 4) add(q, bookW(o), false);
            return q.options.size() == 4;
        }
        return false;
    }

    bool goodGloss(const std::wstring& g) const { return g.size() >= 2 && g.size() <= 30 && g.find(L'<') == std::wstring::npos && g.find(L'(') == std::wstring::npos && (!iswupper(g[0]) || g == L"God" || g == L"Lord"); }
    std::wstring glossOf(const LexEntry& e) const {
        std::wstring g = widen(lib.str(e.gloss));
        size_t colon = g.find(L':');
        if (colon != std::wstring::npos) g = g.substr(0, colon);
        while (!g.empty() && g.back() == L' ') g.pop_back();
        return g;
    }
    bool weighty(const LexEntry& e) const {
        static const std::set<std::wstring> light{L"who", L"what", L"which", L"that", L"this", L"these", L"those", L"not", L"and", L"but", L"for", L"from", L"with", L"they", L"she", L"you", L"behold", L"one", L"two", L"three", L"four", L"five", L"six", L"seven", L"eight", L"nine", L"ten", L"hundred", L"thousand", L"all", L"every", L"also", L"then", L"there", L"here", L"now", L"how", L"why", L"when", L"where", L"before", L"after", L"upon", L"over", L"under", L"until", L"because", L"therefore", L"whether", L"thus", L"like", L"much", L"many", L"more", L"very", L"again", L"yet", L"still", L"only", L"who?", L"what?", L"to be", L"to say", L"to go", L"to come", L"to do", L"to give", L"to make", L"to have", L"to speak", L"to see", L"day", L"man", L"son", L"if", L"or", L"so", L"as", L"in", L"on", L"to", L"he", L"it", L"we", L"no", L"in order that/to", L"thing", L"other", L"another", L"first", L"second", L"third", L"twenty", L"thirty", L"forty", L"fifty", L"each", L"some", L"any", L"same", L"such", L"out", L"up", L"down", L"into", L"between", L"against", L"toward", L"through", L"without", L"within", L"among", L"about", L"around"};
        return plainWord(e) && !light.count(lower(glossOf(e))) && glossOf(e).find(L'?') == std::wstring::npos && glossOf(e).find(L'/') == std::wstring::npos;
    }
    bool plainWord(const LexEntry& e) const { return widen(lib.str(e.lemma)).size() >= 2 && widen(lib.str(e.translit)).size() >= 2 && goodGloss(glossOf(e)); }
    std::wstring lexLabel(const LexEntry& e) const { return widen(lib.str(e.lemma)) + L"  " + widen(lib.str(e.translit)); }

    bool lemma(Question& q, bool reverse) {
        uint32_t floor = s.level < 0.35f ? 60u : s.level < 0.65f ? 25u : 10u;
        for (int attempt = 0; attempt < 60; ++attempt) {
            int v = anyVerse();
            if (v < 0) return false;
            std::vector<int> lexes;
            for (const OrigWord& w : lib.words(v))
                if (w.lex != kNone && lib.lexicon()[w.lex].occCount >= floor && lib.lexicon()[w.lex].occCount < 1200 && weighty(lib.lexicon()[w.lex])) lexes.push_back(int(w.lex));
            if (lexes.empty()) continue;
            const LexEntry& e = lib.lexicon()[lexes[pick(lexes.size())]];
            std::wstring word = widen(lib.str(e.lemma)), gloss = glossOf(e);
            if (!usedWords.insert(word).second) continue;
            q.topic = QuizTopic::Tongues;
            q.ref = Span{v, v};
            q.kind = tongue(v) == T(L"Hebrew", L"Hebreeuse") ? T(L"Hebrew", L"Hebreeus") : T(L"Greek", L"Grieks");
            std::set<std::wstring> seen{reverse ? word : gloss};
            if (reverse) {
                q.prompt = T(L"Which ", L"Watter ") + tongue(v) + T(L" word means \x201C", L" woord beteken \x201C") + gloss + L"\x201D?";
                add(q, lexLabel(e), true);
            } else {
                q.prompt = T(L"What does ", L"Wat beteken ") + word + L" (" + widen(lib.str(e.translit)) + T(L") mean?", L")?");
                add(q, gloss, true);
            }
            std::set<std::wstring> glosses{lower(gloss)};
            for (int k = 0; k < 1500 && q.options.size() < 4; ++k) {
                const LexEntry& o = lib.lexicon()[pick(lib.lexicon().size())];
                if (o.key[0] != e.key[0] || o.occCount < floor) continue;
                std::wstring g = glossOf(o);
                if (!weighty(o) || speech(o) != speech(e) || !glosses.insert(lower(g)).second) continue;
                add(q, reverse ? lexLabel(o) : g, false);
            }
            q.note = word + L" (" + widen(lib.str(e.translit)) + L"): " + gloss + T(L". It stands in ", L". Dit staan in ") + refText(q.ref) + L".";
            return q.options.size() == 4;
        }
        return false;
    }

    bool behind(Question& q) {
        int tagged = lib.taggedTranslation();
        if (tagged < 0) return false;
        for (int attempt = 0; attempt < 80; ++attempt) {
            int v = anyVerse();
            if (v < 0) return false;
            if (usedVerses.count(v)) continue;
            std::string_view stored = lib.text(tagged, v);
            Arr<TagSpan> spans = lib.tags(v);
            if (spans.empty() || stored.size() > 260) continue;
            char letter = c.isOT(v) ? 'H' : 'G';
            struct Cand {
                std::wstring phrase;
                int lex;
            };
            std::vector<Cand> cands;
            std::set<int> here;
            for (const TagSpan& sp : spans) {
                Arr<uint16_t> nums = lib.tagNums(sp);
                if (nums.empty() || size_t(sp.start) + sp.len > stored.size()) continue;
                auto range = lib.lexRange(letter, nums[nums.n - 1]);
                if (range.first >= range.second) continue;
                here.insert(range.first);
                const LexEntry& e = lib.lexicon()[range.first];
                std::wstring phrase = plainStored(stored.substr(sp.start, sp.len));
                while (!phrase.empty() && !iswalpha(phrase.back())) phrase.pop_back();
                while (!phrase.empty() && !iswalpha(phrase.front())) phrase.erase(0, 1);
                if (nums.n != 1 || phrase.size() < 4 || phrase.size() > 16 || std::count(phrase.begin(), phrase.end(), L' ') > 1 || e.occCount < 8 || e.occCount > 1500) continue;
                if (!weighty(e) || phrase.find(L' ') != std::wstring::npos || iswupper(phrase[0])) continue;
                cands.push_back(Cand{phrase, range.first});
            }
            if (cands.empty()) continue;
            const Cand& pickd = cands[pick(cands.size())];
            const LexEntry& e = lib.lexicon()[pickd.lex];
            if (!usedWords.insert(L"behind" + widen(lib.str(e.lemma))).second) continue;
            q.topic = QuizTopic::Tongues;
            q.ref = Span{v, v};
            q.kind = letter == 'H' ? T(L"Hebrew", L"Hebreeus") : T(L"Greek", L"Grieks");
            q.prompt = T(L"In ", L"In ") + refText(q.ref) + T(L", which ", L", watter ") + tongue(v) + T(L" word stands behind \x201C", L" woord staan agter \x201C") + pickd.phrase + L"\x201D?";
            q.quote = plainStored(stored);
            add(q, lexLabel(e), true);
            std::set<int> seen = here;
            int ci = c.chapterOf(v);
            for (int k = 0; k < 300 && q.options.size() < 4; ++k) {
                int o = int(c.verseStart[ci]) + int(pick(size_t(c.versesIn[ci])));
                Arr<OrigWord> ws = lib.words(o);
                if (o == v || ws.empty()) continue;
                const OrigWord& w = ws[pick(ws.size())];
                if (w.lex == kNone || lib.lexicon()[w.lex].occCount > 1500 || !weighty(lib.lexicon()[w.lex]) || speech(lib.lexicon()[w.lex]) != speech(e)) continue;
                if (seen.insert(int(w.lex)).second) add(q, lexLabel(lib.lexicon()[w.lex]), false);
            }
            q.note = widen(lib.str(e.lemma)) + L" (" + widen(lib.str(e.translit)) + L"): " + glossOf(e) + L".";
            usedVerses.insert(v);
            return q.options.size() == 4;
        }
        return false;
    }

    std::wstring placeName(int i) const {
        std::wstring n = widen(s.atlas->str(s.atlas->place(i).name));
        if (!n.empty()) n[0] = wchar_t(towupper(n[0]));
        return n;
    }

    void buildPlaces() {
        if (placesBuilt) return;
        placesBuilt = true;
        if (!s.atlas || !s.atlas->ready()) return;
        const Atlas& at = *s.atlas;
        uint32_t floor = scope == QuizScope::Book ? 1u : s.level < 0.35f ? 10u : s.level < 0.65f ? 5u : 2u;
        std::map<std::wstring, int> names;
        for (int i = 0; i < at.placeCount(); ++i) names[placeName(i)]++;
        for (int i = 0; i < at.placeCount(); ++i) {
            const PlaceRec& p = at.place(i);
            PlaceType t = PlaceType(p.type);
            if ((p.flags & pflag::NoPosition) || p.confidence < 0.5f) continue;
            if (t != PlaceType::Settlement && t != PlaceType::Mountain && t != PlaceType::Island) continue;
            if (names[placeName(i)] != 1 || placeName(i).find(L' ') != std::wstring::npos) continue;
            if (p.kjvCount >= (quizFrame(p.lon, p.lat).tolerance < 20 ? 7u : 2u)) placesWide.push_back(i);
            if (p.kjvCount < floor) continue;
            for (uint32_t v : at.verses(i))
                if (int(v) < protoEnd && inScope(c.ref(int(v)).book)) {
                    places.push_back(i);
                    placeRef.push_back(int(v));
                    break;
                }
        }
    }

    bool pin(Question& q, bool marked) {
        buildPlaces();
        if (places.size() < 4) return false;
        const Atlas& at = *s.atlas;
        for (int attempt = 0; attempt < 30; ++attempt) {
            size_t k = pick(places.size());
            int i = places[k];
            const PlaceRec& p = at.place(i);
            std::wstring name = placeName(i);
            if (!usedWords.insert(L"place" + name).second) continue;
            q.topic = QuizTopic::Land;
            q.place = i;
            q.ref = Span{placeRef[k], placeRef[k]};
            q.kind = T(L"The land", L"Die land");
            std::wstring modern = widen(at.str(p.modern));
            q.note = name + T(L" is named in ", L" word genoem in ") + std::to_wstring(p.kjvCount ? p.kjvCount : p.verseCount) + T(L" verses", L" verse") + (modern.empty() || modern == name ? L"." : T(L". Today: ", L". Vandag: ") + modern + L".");
            if (!marked) {
                q.mode = QuizMode::Place;
                q.prompt = T(L"Find ", L"Vind ") + name + T(L" on the map.", L" op die kaart.");
                return true;
            }
            q.mark = true;
            q.prompt = T(L"Which place is marked?", L"Watter plek is gemerk?");
            MapFrame f = quizFrame(p.lon, p.lat);
            std::vector<std::pair<double, int>> near;
            for (int o : placesWide) {
                const PlaceRec& r = at.place(o);
                if (o == i || r.lon < f.lon0 || r.lon > f.lon1 || r.lat < f.lat0 || r.lat > f.lat1) continue;
                double d = std::hypot(double(r.x) - p.x, double(r.y) - p.y) / 1000.0;
                if (d > f.tolerance * 1.2) near.push_back({d, o});
            }
            if (near.size() < 3) return false;
            std::sort(near.begin(), near.end());
            near.resize(std::min<size_t>(near.size(), 7));
            std::shuffle(near.begin(), near.end(), rng);
            add(q, name, true);
            for (size_t n = 0; n < 3; ++n) add(q, placeName(near[n].second), false);
            return true;
        }
        return false;
    }

    bool route(Question& q) {
        std::vector<const QuizRoute*> fit;
        for (const QuizRoute& r : s.routes)
            if (r.range.valid() && inScope(c.ref(r.range.a).book) && r.stops.size() >= 4) fit.push_back(&r);
        if (fit.empty()) return false;
        for (int attempt = 0; attempt < 20; ++attempt) {
            const QuizRoute& r = *fit[pick(fit.size())];
            size_t start = pick(r.stops.size() - 3);
            std::set<std::wstring> distinct(r.stops.begin() + start, r.stops.begin() + start + 4);
            if (distinct.size() < 4 || !usedWords.insert(r.title + std::to_wstring(start)).second) continue;
            q.mode = QuizMode::Order;
            q.topic = QuizTopic::Land;
            q.ref = r.range;
            q.kind = T(L"Journeys", L"Reise");
            q.prompt = T(L"Put these stops of ", L"Sit hierdie stilhouplekke van ") + r.title + T(L" in order.", L" in volgorde.");
            for (size_t k = start; k < start + 4; ++k) {
                q.options.push_back(r.stops[k]);
                q.correct.push_back(true);
            }
            return true;
        }
        return false;
    }

    void buildCatechism() {
        if (catBuilt) return;
        catBuilt = true;
        if (s.doc < 0 || s.doc >= int(lib.docs.n)) return;
        const ConfDoc& d = lib.docs[s.doc];
        int ordinal = 0;
        for (uint32_t i = d.secStart; i < d.secStart + d.secCount; ++i) {
            if (!*lib.str(lib.secs[i].question) || !*lib.str(lib.secs[i].text)) continue;
            ++ordinal;
            if (s.firstQ > 0 && (ordinal < s.firstQ || ordinal > s.lastQ)) continue;
            catItems.push_back(i);
        }
    }

    std::wstring catKind(const ConfSection& sec) const { return widen(lib.str(lib.docs[sec.doc].title)) + L"  " + widen(lib.str(sec.label)); }

    uint32_t anyAnswer(uint32_t near = kNone) {
        const ConfDoc& d = lib.docs[s.doc];
        for (int k = 0; k < 200; ++k) {
            uint32_t i = d.secStart + uint32_t(pick(d.secCount));
            if (near != kNone) {
                uint32_t lo = near > d.secStart + 9 ? near - 9 : d.secStart, hi = std::min(d.secStart + d.secCount, near + 10);
                i = lo + uint32_t(pick(hi - lo));
            }
            if (*lib.str(lib.secs[i].question) && *lib.str(lib.secs[i].text)) return i;
        }
        return catItems[0];
    }

    static bool dullWord(const std::wstring& low) {
        static const std::set<std::wstring> dull{L"because", L"through", L"therefore", L"should", L"according", L"without", L"before", L"against", L"whereby", L"wherein", L"thereby", L"although", L"between", L"become", L"ourselves", L"himself", L"themselves", L"whether", L"neither", L"another", L"others", L"things", L"second", L"further", L"always", L"indeed", L"rather", L"cannot", L"having", L"which", L"their", L"these", L"those", L"would", L"could", L"christ", L"jesus", L"father", L"spirit"};
        return dull.count(low) != 0;
    }

    bool catechism(Question& q, int form) {
        buildCatechism();
        if (catItems.empty()) return false;
        for (int attempt = 0; attempt < 30; ++attempt) {
            uint32_t si = catItems[pick(catItems.size())];
            const ConfSection& sec = lib.secs[si];
            std::wstring ask = widen(lib.str(sec.question)), text = shorten(widen(lib.str(sec.text)), 100000);
            for (size_t dash = text.find(L"--"); dash != std::wstring::npos; dash = text.find(L"--")) text.replace(dash, text.compare(dash, 3, L"-- ") == 0 ? 3 : 2, L", ");
            for (size_t gap = text.find(L"  "); gap != std::wstring::npos; gap = text.find(L"  ")) text.erase(gap, 1);
            for (size_t gap = text.find(L" ,"); gap != std::wstring::npos; gap = text.find(L" ,")) text.erase(gap, 1);
            for (size_t gap = text.find(L" ."); gap != std::wstring::npos; gap = text.find(L" .")) text.erase(gap, 1);
            if (usedWords.count(std::to_wstring(form) + L"cat" + std::to_wstring(si))) continue;
            Question fresh;
            q = fresh;
            q.topic = QuizTopic::Doctrine;
            q.kind = catKind(sec);
            bool made = false;
            if (form == 0) {
                q.prompt = shorten(ask, 240);
                add(q, shorten(text, 150), true);
                std::set<uint32_t> used{si};
                bool yes = text.compare(0, 2, L"No") == 0 || text.compare(0, 3, L"Yes") == 0 || text.compare(0, 3, L"Nee") == 0 || text.compare(0, 2, L"Ja") == 0;
                for (int k = 0; k < 300 && q.options.size() < 4; ++k) {
                    uint32_t other = anyAnswer(k < 200 ? si : kNone);
                    std::wstring o = widen(lib.str(lib.secs[other].text));
                    bool oyes = o.compare(0, 2, L"No") == 0 || o.compare(0, 3, L"Yes") == 0 || o.compare(0, 3, L"Nee") == 0 || o.compare(0, 2, L"Ja") == 0;
                    if (k < 120 && oyes != yes) continue;
                    if (used.insert(other).second) add(q, shorten(o, 150), false);
                }
                q.note = shorten(text, 700);
                made = q.options.size() == 4;
            } else if (form == 1) {
                std::wstring body = shorten(text, 320);
                std::vector<Piece> ps = pieces(body);
                std::vector<size_t> cands;
                for (size_t i = 2; i < ps.size(); ++i)
                    if (ps[i].low.size() >= 6 && ps[i].len == ps[i].low.size() && !dullWord(ps[i].low) && iswlower(body[ps[i].start])) cands.push_back(i);
                if (cands.empty()) continue;
                const Piece& p = ps[cands[pick(cands.size())]];
                std::wstring answer = body.substr(p.start, p.len);
                q.prompt = shorten(ask, 240);
                q.quote = body.substr(0, p.start) + L"________" + body.substr(p.start + p.len);
                q.note = shorten(text, 700);
                if (s.level >= 0.5f && pick(2) == 0) {
                    q.mode = QuizMode::Recall;
                    q.answer = answer;
                    made = true;
                } else {
                    add(q, answer, true);
                    std::set<std::wstring> here;
                    for (const Piece& w : pieces(text)) here.insert(w.low);
                    for (int k = 0; k < 900 && q.options.size() < 4; ++k) {
                        std::wstring from = widen(lib.str(lib.secs[anyAnswer(k < 600 ? si : kNone)].text));
                        std::vector<Piece> others = pieces(from);
                        if (others.empty()) continue;
                        const Piece& w = others[pick(others.size())];
                        if (w.low.size() < 6 || w.len != w.low.size() || dullWord(w.low) || !iswlower(from[w.start]) || ending(w.low) != ending(p.low)) continue;
                        if (here.insert(w.low).second) add(q, from.substr(w.start, w.len), false);
                    }
                    made = q.options.size() == 4;
                }
            } else if (form == 3) {
                std::wstring say = text;
                if (pieces(say).size() > 50) {
                    size_t end = 0;
                    while (true) {
                        size_t stop = say.find_first_of(L".?!", end);
                        if (stop == std::wstring::npos) break;
                        end = stop + 1;
                        if (pieces(say.substr(0, end)).size() >= 10) break;
                    }
                    say = say.substr(0, end);
                }
                size_t words = pieces(say).size();
                if (words < 6 || words > 50 || say.find(L'|') != std::wstring::npos) continue;
                q.mode = QuizMode::Recall;
                q.prompt = shorten(ask, 240);
                q.answer = say;
                q.note = say.size() < text.size() ? T(L"The first sentence of the answer is asked.", L"Die eerste sin van die antwoord word gevra.") : L"";
                made = true;
            } else {
                std::vector<Span> cited;
                for (uint32_t pi = sec.proofStart; pi < sec.proofStart + sec.proofCount; ++pi)
                    for (uint32_t ri = lib.proofs[pi].refStart; ri < lib.proofs[pi].refStart + lib.proofs[pi].refCount; ++ri)
                        if (s.shelved(c.ref(lib.refs[ri].a).book)) cited.push_back(Span{lib.refs[ri].a, lib.refs[ri].b});
                if (cited.empty()) continue;
                Span right = cited[pick(cited.size())];
                if (right.b - right.a > 3 || s.verse(right.a).size() < 30) continue;
                std::set<int> avoid;
                for (Span sp : cited)
                    for (int v = sp.a; v <= sp.b; ++v) avoid.insert(v);
                q.ref = right;
                q.prompt = T(L"Which of these texts does the catechism cite here?", L"Watter van hierdie tekste haal die kategismus hier aan?");
                q.quote = shorten(ask, 200) + L"\n" + shorten(text, 260);
                add(q, shorten(s.verse(right.a), 150), true);
                for (int k = 0; k < 300 && q.options.size() < 4; ++k) {
                    const ConfSection& other = lib.secs[anyAnswer(k < 200 ? si : kNone)];
                    if (!other.proofCount) continue;
                    const ConfProof& pr = lib.proofs[other.proofStart + uint32_t(pick(other.proofCount))];
                    if (!pr.refCount) continue;
                    int v = lib.refs[pr.refStart + uint32_t(pick(pr.refCount))].a;
                    std::wstring t = s.verse(v);
                    if (t.size() >= 30 && s.shelved(c.ref(v).book) && avoid.insert(v).second) add(q, shorten(t, 150), false);
                }
                q.note = refText(right) + L".";
                made = q.options.size() == 4;
            }
            if (!made) continue;
            usedWords.insert(std::to_wstring(form) + L"cat" + std::to_wstring(si));
            return true;
        }
        return false;
    }

    bool objection(Question& q, int form) {
        if (!objections || objections->size() < 4) return false;
        const std::vector<Objection>& all = *objections;
        for (int attempt = 0; attempt < 30; ++attempt) {
            size_t at = pick(all.size());
            const Objection& o = all[at];
            if (usedWords.count(std::to_wstring(form) + L"obj" + std::to_wstring(at))) continue;
            Question fresh;
            q = fresh;
            q.topic = QuizTopic::Objection;
            q.kind = o.title;
            if (!o.texts.empty()) q.ref = o.texts[0];
            std::wstring where = o.standard;
            for (Span sp : o.texts) where += L"; " + refText(sp);
            bool made = false;
            if (form == 0) {
                q.prompt = L"Which of these states the objection at its strongest?";
                add(q, o.strong, true);
                for (const std::wstring& w : o.weak) add(q, w, false);
                q.note = o.objection;
                made = q.options.size() >= 3;
            } else if (form == 1) {
                q.prompt = L"Which reply meets this objection?";
                q.quote = o.objection;
                size_t stop = o.reply.find(L". ");
                add(q, stop == std::wstring::npos ? o.reply : o.reply.substr(0, stop + 1), true);
                for (const Objection::Bad& b : o.bad) {
                    add(q, b.text, false);
                    q.note += (q.note.empty() ? L"" : L"\n") + std::wstring(L"\x201C") + b.text + L"\x201D " + b.why;
                }
                q.note = o.reply + L"\n" + q.note + L"\n" + where + L".";
                made = q.options.size() >= 3;
            } else if (form == 2) {
                if (o.texts.empty()) continue;
                Span right = o.texts[pick(o.texts.size())];
                std::set<int> mine;
                for (Span sp : o.texts)
                    for (int v = sp.a; v <= sp.b; ++v) mine.insert(v);
                q.ref = right;
                q.prompt = L"Which text carries the reply to this objection?";
                q.quote = o.strong;
                add(q, shorten(s.verse(right.a), 170), true);
                for (int k = 0; k < 200 && q.options.size() < 4; ++k) {
                    const Objection& other = all[pick(all.size())];
                    if (other.texts.empty() || (k < 120 && other.against != o.against)) continue;
                    int v = other.texts[pick(other.texts.size())].a;
                    if (mine.insert(v).second) add(q, shorten(s.verse(v), 170), false);
                }
                q.note = refText(right) + L". " + o.reply;
                made = q.options.size() == 4;
            } else if (form == 3 || form == 4) {
                auto first = [](const std::wstring& names) { return names.substr(0, names.find(L" and ")); };
                std::wstring mineW = form == 3 ? o.standard : first(o.against);
                q.prompt = form == 3 ? L"Where do the Three Forms of Unity answer this objection?" : L"Who presses this objection?";
                q.quote = o.strong;
                add(q, mineW, true);
                std::set<std::wstring> seen{mineW};
                for (int k = 0; k < 300 && q.options.size() < 4; ++k) {
                    const Objection& other = all[pick(all.size())];
                    std::wstring theirs = form == 3 ? other.standard : first(other.against);
                    if (form == 4 && pick(2) == 0 && other.against.find(L" and ") != std::wstring::npos) theirs = other.against.substr(other.against.find(L" and ") + 5);
                    bool overlap = form == 4 && o.against.find(theirs) != std::wstring::npos;
                    if (!overlap && seen.insert(theirs).second) add(q, theirs, false);
                }
                q.note = o.reply;
                made = q.options.size() == 4;
            } else {
                q.mode = QuizMode::Argue;
                q.prompt = L"Answer this objection.";
                q.quote = o.objection;
                q.answer = o.reply;
                for (const std::wstring& p : o.points) {
                    q.options.push_back(p);
                    q.correct.push_back(true);
                }
                q.multi = true;
                q.note = where + L".";
                made = q.options.size() >= 2;
            }
            if (!made) continue;
            usedWords.insert(std::to_wstring(form) + L"obj" + std::to_wstring(at));
            return true;
        }
        return false;
    }

    bool run(int gen, Question& q) {
        switch (gen) {
            case GWritten: return written(q);
            case GWhere: return where(q);
            case GMissing: return missing(q);
            case GFinish: return finish(q);
            case GVerseOrder: return verseOrder(q);
            case GWhichBook: return whichBook(q);
            case GQuoted: return quoted(q);
            case GParallel: return parallel(q);
            case GTheme: return theme(q);
            case GOutlineOrder: return outlineOrder(q);
            case GOutlineWhere: return outlineWhere(q);
            case GBookOrder: return bookOrder(q);
            case GBookNext: return bookNext(q);
            case GLemma: return lemma(q, false);
            case GGloss: return lemma(q, true);
            case GBehind: return behind(q);
            case GPin: return pin(q, false);
            case GMark: return pin(q, true);
            case GRoute: return route(q);
            case GCatAnswer: return catechism(q, 0);
            case GCatCloze: return catechism(q, 1);
            case GCatProof: return catechism(q, 2);
            case GCatRecite: return catechism(q, 3);
            case GObjStrong: return objection(q, 0);
            case GObjReply: return objection(q, 1);
            case GObjText: return objection(q, 2);
            case GObjStandard: return objection(q, 3);
            case GObjWho: return objection(q, 4);
            case GObjArgue: return objection(q, 5);
        }
        return false;
    }
};

}

std::vector<Question> QuizBank::make(const QuizSources& src, QuizScope scope, int book, int count, std::mt19937& rng) const {
    std::vector<Question> out;
    if (!src.lib || scope == QuizScope::Memory) return out;
    Maker m(src, scope, book, rng);
    m.keys = keys_;
    m.objections = &objections_;
    m.buildPool();
    bool bible = scope == QuizScope::Whole || scope == QuizScope::Old || scope == QuizScope::New || scope == QuizScope::Book;
    if (bible && m.pool.size() < 12) return out;
    if (bible) {
        for (const Question& w : written_) {
            if (w.ref.valid() ? m.inScope(m.c.ref(w.ref.a).book) : scope == QuizScope::Whole) m.authored.push_back(w);
        }
        std::shuffle(m.authored.begin(), m.authored.end(), rng);
    }
    std::vector<std::pair<int, int>> weights;
    switch (scope) {
        case QuizScope::Book:
            weights = {{GWritten, 6}, {GWhere, 2}, {GMissing, 2}, {GFinish, 2}, {GVerseOrder, 2}, {GOutlineOrder, 1}, {GOutlineWhere, 2}, {GLemma, 1}, {GBehind, 2}, {GPin, 1}, {GMark, 1}, {GParallel, 1}, {GQuoted, 1}, {GRoute, 1}};
            break;
        case QuizScope::Tongues: weights = {{GLemma, 3}, {GBehind, 4}, {GGloss, 2}}; break;
        case QuizScope::Land: weights = {{GPin, 9}, {GMark, 6}, {GRoute, 1}}; break;
        case QuizScope::Objections: weights = {{GObjStrong, 2}, {GObjReply, 3}, {GObjText, 2}, {GObjStandard, 1}, {GObjWho, 1}, {GObjArgue, 3}}; break;
        case QuizScope::Catechism: weights = {{GCatAnswer, 2}, {GCatCloze, 3}, {GCatProof, 2}, {GCatRecite, 2}}; break;
        default:
            weights = {{GWritten, 7}, {GWhere, 2}, {GMissing, 2}, {GFinish, 2}, {GVerseOrder, 1}, {GWhichBook, 1}, {GQuoted, 1}, {GParallel, 1}, {GTheme, 1}, {GOutlineOrder, 1}, {GBookOrder, 1}, {GBookNext, 1}, {GLemma, 1}, {GBehind, 1}, {GPin, 1}, {GMark, 1}, {GRoute, 1}};
    }
    std::vector<int> bag;
    for (auto [gen, weight] : weights)
        for (int k = 0; k < weight; ++k) bag.push_back(gen);
    std::set<std::wstring> keys;
    int idle = 0;
    while (int(out.size()) < count && idle < int(bag.size()) * 4) {
        std::shuffle(bag.begin(), bag.end(), rng);
        for (size_t k = 0; k < bag.size() && int(out.size()) < count; ++k) {
            Question q;
            bool ok = m.run(bag[k], q) && q.sound();
            if (ok && bag[k] != GWritten && q.mode == QuizMode::Choice && !q.multi && q.options.size() < 4 && q.topic != QuizTopic::Objection) ok = false;
            if (ok) ok = keys.insert(q.prompt + L"|" + q.quote + L"|" + (q.options.empty() ? q.answer : q.options[0])).second;
            if (!ok) {
                ++idle;
                continue;
            }
            idle = 0;
            shuffleOptions(q, rng);
            out.push_back(std::move(q));
        }
    }
    std::shuffle(out.begin(), out.end(), rng);
    return out;
}

namespace {

const int kWait[QuizDeck::kSteps + 1] = {0, 1, 3, 7, 16, 35};

std::string pack(const std::wstring& w) {
    std::string out;
    for (char ch : narrow(w)) {
        if (ch == '\t') out += ' ';
        else if (ch == '\n') out += "\\n";
        else if (ch != '\r') out += ch;
    }
    return out;
}

std::wstring unpack(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == 'n') {
            out += '\n';
            ++i;
        } else out += s[i];
    }
    return widen(out);
}

std::vector<std::string> fields(const std::string& line) {
    std::vector<std::string> out;
    size_t p = 0;
    while (true) {
        size_t e = line.find('\t', p);
        out.push_back(line.substr(p, e == std::string::npos ? std::string::npos : e - p));
        if (e == std::string::npos) return out;
        p = e + 1;
    }
}

int num(const std::string& s) { return atoi(s.c_str()); }

}

int QuizDeck::wait(int step) { return kWait[std::clamp(step, 0, kSteps)]; }

void QuizDeck::load(const std::wstring& path) {
    path_ = path;
    cards_.clear();
    memos_.clear();
    days_.clear();
    for (Edge& e : edges_) e = Edge();
    for (Tally& t : topics_) t = Tally();
    mastered_ = 0;
    std::string text = readFile(path);
    size_t p = 0;
    while (p < text.size()) {
        size_t end = text.find('\n', p);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(p, end - p);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> f = fields(line);
        p = end + 1;
        if (f[0] == "mastered" && f.size() == 2) mastered_ = num(f[1]);
        else if (f[0] == "edge" && f.size() >= 4) {
            int b = num(f[1]);
            if (b >= 0 && b < kBooks) edges_[b] = Edge{float(atof(f[2].c_str())), num(f[3]), f.size() > 4 ? num(f[4]) : -1};
        } else if (f[0] == "day" && f.size() == 4) days_[num(f[1])] = Tally{num(f[2]), num(f[3])};
        else if (f[0] == "topic" && f.size() == 4) {
            int t = num(f[1]);
            if (t >= 0 && t < int(QuizTopic::Count)) topics_[t] = Tally{num(f[2]), num(f[3])};
        } else if (f[0] == "memo" && f.size() == 8) {
            Memo m;
            m.ref = Span{num(f[1]), num(f[2])};
            m.step = num(f[3]);
            m.due = num(f[4]);
            m.added = num(f[5]);
            m.misses = num(f[6]);
            m.kept = num(f[7]);
            if (m.ref.valid() && m.ref.b >= m.ref.a) memos_.push_back(m);
        } else if (f[0] == "card" && f.size() >= 11 && f.size() % 2 == 1) {
            Card card;
            card.step = num(f[1]);
            card.due = num(f[2]);
            card.q.ref = Span{num(f[3]), num(f[4])};
            card.q.kind = unpack(f[5]);
            card.q.prompt = unpack(f[6]);
            card.q.quote = unpack(f[7]);
            card.q.note = unpack(f[8]);
            for (size_t i = 9; i + 1 < f.size(); i += 2) {
                card.q.correct.push_back(f[i] == "1");
                card.q.options.push_back(unpack(f[i + 1]));
            }
            card.q.multi = card.q.answers() > 1;
            card.q.topic = card.q.kind == L"Knowledge" ? QuizTopic::Knowledge : card.q.ref.valid() ? QuizTopic::Text : QuizTopic::Doctrine;
            if (card.q.sound()) cards_[key(card.q)] = std::move(card);
        } else if (f[0] == "item" && f.size() >= 14 && f.size() % 2 == 0) {
            Card card;
            card.step = num(f[1]);
            card.due = num(f[2]);
            card.q.mode = QuizMode(std::clamp(num(f[3]), 0, 4));
            card.q.topic = QuizTopic(std::clamp(num(f[4]), 0, int(QuizTopic::Count) - 1));
            card.q.place = num(f[5]);
            card.q.multi = (num(f[6]) & 1) != 0;
            card.q.mark = (num(f[6]) & 2) != 0;
            card.q.ref = Span{num(f[7]), num(f[8])};
            card.q.kind = unpack(f[9]);
            card.q.prompt = unpack(f[10]);
            card.q.quote = unpack(f[11]);
            card.q.note = unpack(f[12]);
            card.q.answer = unpack(f[13]);
            for (size_t i = 14; i + 1 < f.size(); i += 2) {
                card.q.correct.push_back(f[i] == "1");
                card.q.options.push_back(unpack(f[i + 1]));
            }
            if (card.q.sound()) cards_[key(card.q)] = std::move(card);
        }
    }
}

void QuizDeck::save() const {
    if (path_.empty()) return;
    auto n = [](int v) { return std::to_string(v); };
    std::string out = "mastered\t" + n(mastered_) + "\n";
    for (int b = 0; b < kBooks; ++b)
        if (edges_[b].answered) out += "edge\t" + n(b) + "\t" + std::to_string(edges_[b].sharp) + "\t" + n(edges_[b].answered) + "\t" + n(edges_[b].last) + "\n";
    for (int t = 0; t < int(QuizTopic::Count); ++t)
        if (topics_[t].answered) out += "topic\t" + n(t) + "\t" + n(topics_[t].answered) + "\t" + n(topics_[t].right) + "\n";
    for (const auto& [day, tally] : days_) out += "day\t" + n(day) + "\t" + n(tally.answered) + "\t" + n(tally.right) + "\n";
    for (const Memo& m : memos_) out += "memo\t" + n(m.ref.a) + "\t" + n(m.ref.b) + "\t" + n(m.step) + "\t" + n(m.due) + "\t" + n(m.added) + "\t" + n(m.misses) + "\t" + n(m.kept) + "\n";
    for (const auto& kv : cards_) {
        const Card& k = kv.second;
        out += "item\t" + n(k.step) + "\t" + n(k.due) + "\t" + n(int(k.q.mode)) + "\t" + n(int(k.q.topic)) + "\t" + n(k.q.place) + "\t" + n((k.q.multi ? 1 : 0) | (k.q.mark ? 2 : 0)) + "\t" + n(k.q.ref.a) + "\t" + n(k.q.ref.b) + "\t" +
               pack(k.q.kind) + "\t" + pack(k.q.prompt) + "\t" + pack(k.q.quote) + "\t" + pack(k.q.note) + "\t" + pack(k.q.answer);
        for (size_t i = 0; i < k.q.options.size(); ++i) out += std::string("\t") + (k.q.correct[i] ? "1" : "0") + "\t" + pack(k.q.options[i]);
        out += "\n";
    }
    std::wstring temp = path_ + L".new";
    if (FILE* f = openFile(temp, "wb")) {
        bool ok = fwrite(out.data(), 1, out.size(), f) == out.size();
        ok = fclose(f) == 0 && ok;
        if (ok) replaceFile(temp, path_);
    }
}

void QuizDeck::tally(QuizTopic t, bool right, int day) {
    Tally& d = days_[day];
    ++d.answered;
    d.right += right ? 1 : 0;
    Tally& tt = topics_[int(t)];
    ++tt.answered;
    tt.right += right ? 1 : 0;
}

void QuizDeck::answer(const Question& q, int book, bool right, int day) {
    tally(q.topic, right, day);
    if (book >= 0 && book < kBooks) {
        Edge& e = edges_[book];
        ++e.answered;
        e.last = day;
        float weight = std::max(0.12f, 1.0f / float(e.answered));
        e.sharp += ((right ? 1.0f : 0.0f) - e.sharp) * weight;
    }
    if (q.topic == QuizTopic::Memory) return;
    auto it = cards_.find(key(q));
    if (!right) {
        Card& card = cards_[key(q)];
        card.q = q;
        card.step = 0;
        card.due = day;
    } else if (it != cards_.end() && it->second.due <= day) {
        if (++it->second.step > kSteps) {
            cards_.erase(it);
            ++mastered_;
        } else it->second.due = day + kWait[it->second.step];
    }
}

std::vector<Question> QuizDeck::due(int day, int limit) const {
    std::vector<const Card*> ready;
    for (const auto& kv : cards_)
        if (kv.second.due <= day) ready.push_back(&kv.second);
    std::sort(ready.begin(), ready.end(), [](const Card* a, const Card* b) { return a->due != b->due ? a->due < b->due : a->step < b->step; });
    std::vector<Question> out;
    for (size_t i = 0; i < ready.size() && int(out.size()) < limit; ++i) out.push_back(ready[i]->q);
    return out;
}

int QuizDeck::dueCount(int day) const {
    int n = 0;
    for (const auto& kv : cards_) n += kv.second.due <= day ? 1 : 0;
    return n;
}

int QuizDeck::dueOn(int day) const {
    int n = 0;
    for (const auto& kv : cards_) n += kv.second.due == day ? 1 : 0;
    for (const Memo& m : memos_) n += m.due == day ? 1 : 0;
    return n;
}

int QuizDeck::step(const Question& q) const {
    auto it = cards_.find(key(q));
    return it == cards_.end() ? -1 : it->second.step;
}

float QuizDeck::edge(int book, int day) const {
    if (book < 0 || book >= kBooks) return 0;
    const Edge& e = edges_[book];
    float keen = e.sharp * std::min(1.0f, e.answered / 20.0f);
    int idle = e.last < 0 ? 0 : day - e.last;
    if (idle > 21) keen *= std::pow(0.5f, float(idle - 21) / 120.0f);
    return keen;
}

int QuizDeck::touched() const {
    int n = 0;
    for (const Edge& e : edges_) n += e.answered ? 1 : 0;
    return n;
}

int QuizDeck::streak(int day) const {
    auto worked = [&](int d) {
        auto it = days_.find(d);
        return it != days_.end() && it->second.answered > 0;
    };
    int d = worked(day) ? day : day - 1, n = 0;
    while (worked(d)) {
        ++n;
        --d;
    }
    return n;
}

QuizDeck::Tally QuizDeck::onDay(int day) const {
    auto it = days_.find(day);
    return it == days_.end() ? Tally() : it->second;
}

int QuizDeck::total() const {
    int n = 0;
    for (const Tally& t : topics_) n += t.answered;
    return n;
}

bool QuizDeck::hasMemo(Span ref) const { return memo(ref) != nullptr; }

const QuizDeck::Memo* QuizDeck::memo(Span ref) const {
    for (const Memo& m : memos_)
        if (m.ref.a == ref.a && m.ref.b == ref.b) return &m;
    return nullptr;
}

void QuizDeck::addMemo(Span ref, int day) {
    if (!ref.valid() || hasMemo(ref)) return;
    Memo m;
    m.ref = ref;
    m.due = m.added = day;
    memos_.push_back(m);
}

void QuizDeck::removeMemo(Span ref) {
    memos_.erase(std::remove_if(memos_.begin(), memos_.end(), [&](const Memo& m) { return m.ref.a == ref.a && m.ref.b == ref.b; }), memos_.end());
}

void QuizDeck::answerMemo(Span ref, bool right, int day) {
    for (Memo& m : memos_) {
        if (m.ref.a != ref.a || m.ref.b != ref.b) continue;
        if (!right) {
            m.step = 0;
            m.due = day;
            ++m.misses;
        } else if (m.due <= day) {
            ++m.kept;
            m.step = std::min(m.step + 1, kSteps);
            m.due = day + (m.kept > kSteps ? 70 : kWait[m.step]);
        }
    }
}

int QuizDeck::memoDue(int day) const {
    int n = 0;
    for (const Memo& m : memos_) n += m.due <= day ? 1 : 0;
    return n;
}

}
