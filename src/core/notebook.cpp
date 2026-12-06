#include "notebook.h"
#include "platform.h"
#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <set>

namespace skrif {

static std::wstring lowerW(std::wstring s) {
    for (wchar_t& c : s) c = wchar_t(towlower(c));
    return s;
}

static std::wstring trimW(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == L' ' || s[a] == L'\t')) ++a;
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t')) --b;
    return s.substr(a, b - a);
}

static std::vector<std::wstring> wordsOf(const std::wstring& s) {
    std::vector<std::wstring> out;
    std::wstring cur;
    for (wchar_t c : s) {
        if (iswalnum(c)) cur += wchar_t(towlower(c));
        else if (!cur.empty()) { out.push_back(cur); cur.clear(); }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

std::wstring Notebook::keyOf(const std::wstring& name) {
    std::wstring out;
    for (const std::wstring& w : wordsOf(name)) {
        if (!out.empty()) out += L' ';
        out += w;
    }
    return out;
}

std::wstring Notebook::tidy(const std::wstring& name) {
    std::wstring s = trimW(name);
    bool letters = false, lower = false;
    for (wchar_t c : s) {
        if (iswalpha(c)) letters = true;
        if (iswlower(c)) lower = true;
    }
    if (!letters || lower) return s;
    s = lowerW(s);
    s[0] = wchar_t(towupper(s[0]));
    return s;
}

struct Keyword {
    const wchar_t* word;
    LineKind kind;
};

static const Keyword kKeywords[] = {
    {L"example", LineKind::Example}, {L"voorbeeld", LineKind::Example},
    {L"objection", LineKind::Objection}, {L"beswaar", LineKind::Objection},
    {L"reply", LineKind::Reply}, {L"repliek", LineKind::Reply},
    {L"question", LineKind::Question}, {L"vraag", LineKind::Question}, {L"q", LineKind::Question},
    {L"answer", LineKind::Answer}, {L"antwoord", LineKind::Answer}, {L"a", LineKind::Answer}};

static bool headOnly(const std::wstring& line, const NoteLine& p) {
    return trimW(line.substr(std::min(line.size(), size_t(p.lead + p.head)))).empty();
}

std::vector<NoteLine> parseNote(const std::vector<std::wstring>& lines) {
    std::vector<NoteLine> out(lines.size());
    int prev = -1;
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::wstring& s = lines[i];
        NoteLine& n = out[i];
        if (i == 0) {
            n.kind = LineKind::Title;
            continue;
        }
        size_t ws = 0;
        int cols = 0;
        while (ws < s.size() && (s[ws] == L' ' || s[ws] == L'\t')) { cols += s[ws] == L'\t' ? 2 : 1; ++ws; }
        if (ws == s.size()) {
            n.kind = LineKind::Blank;
            n.lead = 0;
            prev = -1;
            continue;
        }
        n.depth = cols / 2;
        n.lead = int(ws);
        std::wstring rest = s.substr(ws);
        auto digitsAt = [&](size_t at) {
            size_t d = at;
            while (d < rest.size() && iswdigit(rest[d]) && d - at < 3) ++d;
            return d;
        };
        bool done = false;
        if (ws == 0 && rest.rfind(L"## ", 0) == 0) { n.kind = LineKind::Sub; n.lead = 3; done = true; }
        else if (ws == 0 && rest.rfind(L"# ", 0) == 0) { n.kind = LineKind::Heading; n.lead = 2; done = true; }
        else if (rest.rfind(L"> ", 0) == 0) { n.kind = LineKind::Quote; n.lead += 2; done = true; }
        else if (rest.rfind(L"- ", 0) == 0 || rest.rfind(L"* ", 0) == 0) { n.kind = LineKind::Bullet; n.lead += 2; done = true; }
        else if (rest.rfind(L"∴ ", 0) == 0) { n.kind = LineKind::Conclusion; n.lead += 2; n.marker = L"∴"; done = true; }
        if (!done && iswdigit(rest[0])) {
            size_t d = digitsAt(0);
            if (d + 1 < rest.size() && (rest[d] == L'.' || rest[d] == L')') && rest[d + 1] == L' ') {
                n.kind = LineKind::Number;
                n.marker = rest.substr(0, d) + L".";
                n.lead += int(d + 2);
                done = true;
            }
        }
        if (!done && (rest[0] == L'P' || rest[0] == L'p')) {
            size_t d = digitsAt(1);
            if (d + 1 < rest.size() && (rest[d] == L'.' || rest[d] == L')' || (rest[d] == L':' && d > 1)) && rest[d + 1] == L' ') {
                n.kind = LineKind::Premise;
                n.marker = L"P" + rest.substr(1, d - 1);
                n.lead += int(d + 2);
                done = true;
            }
        }
        if (!done && (rest[0] == L'C' || rest[0] == L'c') && rest.size() > 2 && (rest[1] == L'.' || rest[1] == L')') && rest[2] == L' ') {
            n.kind = LineKind::Conclusion;
            n.marker = L"C";
            n.lead += 3;
            done = true;
        }
        if (!done) {
            size_t c = rest.find(L':');
            if (c != std::wstring::npos && c > 0 && c <= 60 && (c + 1 == rest.size() || rest[c + 1] == L' ')) {
                std::wstring head = rest.substr(0, c);
                std::wstring low = lowerW(head);
                for (const Keyword& k : kKeywords)
                    if (low == k.word) { n.kind = k.kind; n.head = int(c + 1); done = true; break; }
                if (!done && iswalpha(head[0]) && !iswdigit(head.back()) && head.back() != L' ' && head.find_first_of(L".?!;,[]()") == std::wstring::npos && wordsOf(head).size() <= 6) {
                    n.kind = LineKind::Define;
                    n.head = int(c + 1);
                    done = true;
                }
            }
        }
        if (!done) {
            n.kind = LineKind::Body;
            if (prev >= 0) {
                const NoteLine& p = out[prev];
                bool opener = p.kind == LineKind::Define || p.kind == LineKind::Example || p.kind == LineKind::Objection || p.kind == LineKind::Reply || p.kind == LineKind::Question || p.kind == LineKind::Answer;
                if (ws > 0 && p.kind != LineKind::Title && p.kind != LineKind::Heading && p.kind != LineKind::Sub) {
                    n.kind = LineKind::Cont;
                    n.owner = p.kind == LineKind::Cont ? p.owner : prev;
                } else if (ws == 0 && opener && headOnly(lines[prev], p)) {
                    n.kind = LineKind::Cont;
                    n.owner = prev;
                } else if (ws == 0 && p.kind == LineKind::Cont && p.lead == 0) {
                    n.kind = LineKind::Cont;
                    n.owner = p.owner;
                }
            }
        }
        prev = int(i);
    }
    return out;
}

namespace {

struct Node {
    int op = 0;
    wchar_t var = 0;
    int a = -1, b = -1;
};

struct Formula {
    std::vector<Node> n;
    int root = -1;
};

struct Parser {
    const std::wstring& s;
    size_t i = 0;
    Formula f;
    bool ok = true;

    explicit Parser(const std::wstring& text) : s(text) {}
    void skip() { while (i < s.size() && s[i] == L' ') ++i; }
    bool eat(const wchar_t* tok) {
        skip();
        size_t n = wcslen(tok);
        if (s.compare(i, n, tok) != 0) return false;
        i += n;
        return true;
    }
    int add(int op, int a, int b) {
        f.n.push_back(Node{op, 0, a, b});
        return int(f.n.size()) - 1;
    }
    bool isNot() { return eat(L"¬") || eat(L"~") || eat(L"!"); }
    bool isAnd() { return eat(L"∧") || eat(L"/\\") || eat(L"&&") || eat(L"&") || eat(L"^") || eat(L"·"); }
    bool isOr() {
        if (eat(L"∨") || eat(L"\\/") || eat(L"||") || eat(L"|")) return true;
        skip();
        if (i > 0 && i + 1 < s.size() && s[i] == L'v' && s[i - 1] == L' ' && s[i + 1] == L' ') { ++i; return true; }
        return false;
    }
    bool isIff() { return eat(L"↔") || eat(L"≡") || eat(L"⇔") || eat(L"<->") || eat(L"<=>"); }
    bool isImp() { return eat(L"→") || eat(L"⊃") || eat(L"⇒") || eat(L"->") || eat(L"=>"); }
    int atom() {
        skip();
        if (i >= s.size()) { ok = false; return -1; }
        if (s[i] == L'(') {
            ++i;
            int r = iff();
            if (!eat(L")")) ok = false;
            return r;
        }
        if (s[i] >= L'A' && s[i] <= L'Z' && (i + 1 >= s.size() || !iswalnum(s[i + 1]))) {
            f.n.push_back(Node{0, s[i], -1, -1});
            ++i;
            return int(f.n.size()) - 1;
        }
        ok = false;
        return -1;
    }
    int neg() {
        if (isNot()) { int a = neg(); return add(1, a, -1); }
        return atom();
    }
    int conj() {
        int a = neg();
        while (ok && isAnd()) { int b = neg(); a = add(2, a, b); }
        return a;
    }
    int disj() {
        int a = conj();
        while (ok && isOr()) { int b = conj(); a = add(3, a, b); }
        return a;
    }
    int imp() {
        int a = disj();
        if (ok && isImp()) { int b = imp(); a = add(4, a, b); }
        return a;
    }
    int iff() {
        int a = imp();
        while (ok && isIff()) { int b = imp(); a = add(5, a, b); }
        return a;
    }
};

bool parseFormula(const std::wstring& text, Formula& out) {
    std::wstring s = trimW(text);
    while (!s.empty() && (s.back() == L'.' || s.back() == L' ')) s.pop_back();
    if (s.empty()) return false;
    Parser p(s);
    int root = p.iff();
    p.skip();
    if (!p.ok || p.i != s.size() || root < 0) return false;
    out = std::move(p.f);
    out.root = root;
    return true;
}

bool eval(const Formula& f, int i, const bool* val) {
    const Node& n = f.n[i];
    switch (n.op) {
        case 0: return val[n.var - L'A'];
        case 1: return !eval(f, n.a, val);
        case 2: return eval(f, n.a, val) && eval(f, n.b, val);
        case 3: return eval(f, n.a, val) || eval(f, n.b, val);
        case 4: return !eval(f, n.a, val) || eval(f, n.b, val);
        default: return eval(f, n.a, val) == eval(f, n.b, val);
    }
}

bool same(const Formula& f, int i, const Formula& g, int j) {
    const Node& a = f.n[i];
    const Node& b = g.n[j];
    if (a.op != b.op) return false;
    if (a.op == 0) return a.var == b.var;
    if (!same(f, a.a, g, b.a)) return false;
    return a.op == 1 || same(f, a.b, g, b.b);
}

bool negates(const Formula& f, int i, const Formula& g, int j) {
    if (f.n[i].op == 1 && same(f, f.n[i].a, g, j)) return true;
    return g.n[j].op == 1 && same(f, i, g, g.n[j].a);
}

}

bool isFormula(const std::wstring& text) {
    Formula f;
    return parseFormula(text, f);
}

Verdict checkArgument(const std::vector<std::wstring>& premises, const std::wstring& conclusion) {
    Verdict v;
    std::vector<Formula> ps(premises.size());
    Formula c;
    if (premises.empty() || !parseFormula(conclusion, c)) return v;
    for (size_t i = 0; i < premises.size(); ++i)
        if (!parseFormula(premises[i], ps[i])) return v;
    std::set<wchar_t> vars;
    for (const Formula& f : ps)
        for (const Node& n : f.n) if (n.op == 0) vars.insert(n.var);
    for (const Node& n : c.n) if (n.op == 0) vars.insert(n.var);
    if (vars.size() > 14) return v;
    std::vector<wchar_t> list(vars.begin(), vars.end());
    v.checked = true;
    v.valid = true;
    bool val[26] = {};
    for (uint32_t m = 0; m < (1u << list.size()); ++m) {
        for (size_t k = 0; k < list.size(); ++k) val[list[k] - L'A'] = !((m >> k) & 1);
        bool all = true;
        for (const Formula& f : ps) all = all && eval(f, f.root, val);
        if (all && !eval(c, c.root, val)) {
            v.valid = false;
            for (wchar_t ch : list) v.counter.push_back({ch, val[ch - L'A']});
            break;
        }
    }
    if (ps.size() == 2) {
        for (int k = 0; k < 2 && v.form == LogicForm::None; ++k) {
            const Formula& x = ps[k];
            const Formula& y = ps[1 - k];
            const Node& r = x.n[x.root];
            if (r.op == 4) {
                if (v.valid && same(y, y.root, x, r.a) && same(c, c.root, x, r.b)) v.form = LogicForm::ModusPonens;
                else if (v.valid && negates(y, y.root, x, r.b) && negates(c, c.root, x, r.a)) v.form = LogicForm::ModusTollens;
                else if (v.valid && y.n[y.root].op == 4 && c.n[c.root].op == 4 && same(y, y.n[y.root].a, x, r.b) && same(c, c.n[c.root].a, x, r.a) && same(c, c.n[c.root].b, y, y.n[y.root].b)) v.form = LogicForm::Hypothetical;
                else if (!v.valid && same(y, y.root, x, r.b) && same(c, c.root, x, r.a)) v.form = LogicForm::Affirming;
                else if (!v.valid && negates(y, y.root, x, r.a) && negates(c, c.root, x, r.b)) v.form = LogicForm::Denying;
            } else if (r.op == 3 && v.valid) {
                if ((negates(y, y.root, x, r.a) && same(c, c.root, x, r.b)) || (negates(y, y.root, x, r.b) && same(c, c.root, x, r.a))) v.form = LogicForm::Disjunctive;
            }
        }
    }
    return v;
}

bool logicSymbol(std::wstring& text, int& caret) {
    struct Rule {
        const wchar_t* from;
        const wchar_t* to;
        bool edge;
    };
    static const Rule rules[] = {
        {L"<->", L"↔", false}, {L"->", L"→", false}, {L"/\\", L"∧", false}, {L"\\/", L"∨", false},
        {L":.", L"∴", true}, {L"|-", L"⊢", false}, {L"\\A", L"∀", true}, {L"\\E", L"∃", true}, {L"!=", L"≠", false}};
    for (const Rule& r : rules) {
        int n = int(wcslen(r.from));
        if (caret < n || text.compare(size_t(caret - n), size_t(n), r.from) != 0) continue;
        if (r.edge && caret > n && text[caret - n - 1] != L' ' && text[caret - n - 1] != L'(') continue;
        text.replace(size_t(caret - n), size_t(n), r.to);
        caret -= n - 1;
        return true;
    }
    if (caret >= 2 && text[caret - 2] == L'~') {
        wchar_t c = text[caret - 1];
        bool edge = caret == 2 || text[caret - 3] == L' ' || text[caret - 3] == L'(' || text[caret - 3] == L'¬';
        if (edge && ((c >= L'A' && c <= L'Z') || c == L'(')) {
            text[caret - 2] = L'¬';
            return true;
        }
    }
    return false;
}

std::wstring Note::title() const {
    std::wstring t = lines.empty() ? std::wstring() : trimW(lines[0]);
    return t.empty() ? std::wstring(L"Untitled") : t;
}

static std::vector<std::wstring> splitLines(const std::string& raw) {
    std::string s = raw;
    if (s.size() >= 3 && uint8_t(s[0]) == 0xEF && uint8_t(s[1]) == 0xBB && uint8_t(s[2]) == 0xBF) s.erase(0, 3);
    std::vector<std::wstring> lines;
    size_t p = 0;
    while (p <= s.size()) {
        size_t e = s.find('\n', p);
        if (e == std::string::npos) e = s.size();
        std::string line = s.substr(p, e - p);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(widen(line));
        p = e + 1;
    }
    while (lines.size() > 1 && lines.back().empty()) lines.pop_back();
    if (lines.empty()) lines.emplace_back();
    return lines;
}

static const char* const kGuide =
    "How this notebook reads\n"
    "\n"
    "# Definitions\n"
    "A line that opens with a term and a colon is a definition. Skrif keeps each one as a card and asks you for it again after 1, 3, 7, 16 and 35 days. A line that opens with Example and a colon belongs to the definition above it.\n"
    "\n"
    "Intrinsic property: A property a thing has apart from its relations to other things.\n"
    "Example: Shape.\n"
    "Extrinsic property: A property a thing has through its relation to something else.\n"
    "Example: Being admired by another person.\n"
    "\n"
    "# Scripture\n"
    "A reference such as Rom 9:22 or John 1:1 links to the text. Put the caret on the line and the verses stand in the margin. Hold Ctrl and click the reference to open the passage. The verse pane in the reader then lists this note.\n"
    "A reference alone on a line brings the text into the note.\n"
    "Heb 11:1\n"
    "\n"
    "# Arguments\n"
    "Number the premises P1, P2 and mark the conclusion C. When each line is a formula, the margin says whether the argument is valid and names its form.\n"
    "P1. P \xE2\x86\x92 Q\n"
    "P2. \xC2\xACQ\n"
    "C. \xC2\xACP\n"
    "Type -> for \xE2\x86\x92, <-> for \xE2\x86\x94, /\\ for \xE2\x88\xA7, \\/ for \xE2\x88\xA8, ~ before a capital for \xC2\xAC and :. for \xE2\x88\xB4.\n"
    "\n"
    "# Questions\n"
    "Question: Which rule of inference does the argument above use?\n"
    "Answer: Modus tollens.\n"
    "\n"
    "# Links\n"
    "[[Covenants]] links to the note with that title. Hold Ctrl and click it to open the note, or to start it when it does not exist yet.\n"
    "A term defined in any note is underlined wherever another note uses it, as intrinsic property is here.\n"
    "\n"
    "# Keys\n"
    "- Ctrl N starts a note. Ctrl F finds a note by any word in it.\n"
    "- Ctrl R opens the review of every card that is due.\n"
    "- Tab and Shift Tab indent a line. An indented line belongs to the line above it.\n"
    "- Ctrl Shift Delete moves the note to the trash folder.\n";

void Notebook::open(const std::wstring& dir, const Canon& canon) {
    dir_ = dir;
    canon_ = &canon;
    makeDir(dir);
    notes_.clear();
    bool seeded = fileExists(dir + L"/review.txt");
    for (const std::wstring& name : listFiles(dir, L".md")) {
        Note n;
        n.file = name;
        n.lines = splitLines(readFile(dir + L"/" + name));
        n.parsed = parseNote(n.lines);
        notes_.push_back(std::move(n));
    }
    loadReview();
    if (notes_.empty() && !seeded) {
        Note n;
        n.lines = splitLines(kGuide);
        n.parsed = parseNote(n.lines);
        n.dirty = true;
        notes_.push_back(std::move(n));
        saveReview();
    }
    index();
    save();
}

int Notebook::find(const std::wstring& title) const {
    std::wstring key = keyOf(title);
    for (int i = 0; i < count(); ++i)
        if (keyOf(notes_[i].title()) == key) return i;
    return -1;
}

int Notebook::create(const std::wstring& title) {
    Note n;
    n.lines.push_back(title);
    n.parsed = parseNote(n.lines);
    n.dirty = !title.empty();
    notes_.push_back(std::move(n));
    index();
    return count() - 1;
}

bool Notebook::remove(int i) {
    if (i < 0 || i >= count()) return false;
    if (!notes_[i].file.empty()) {
        makeDir(dir_ + L"/trash");
        replaceFile(dir_ + L"/" + notes_[i].file, dir_ + L"/trash/" + notes_[i].file);
    }
    notes_.erase(notes_.begin() + i);
    index();
    return true;
}

void Notebook::changed(int i) {
    Note& n = notes_[i];
    n.parsed = parseNote(n.lines);
    n.dirty = true;
    index();
}

bool Notebook::unsaved() const {
    for (const Note& n : notes_) if (n.dirty) return true;
    return false;
}

std::wstring Notebook::fileFor(int i) const {
    std::wstring base;
    for (wchar_t c : notes_[i].title()) {
        if (c < 32 || wcschr(L"\\/:*?\"<>|", c)) continue;
        base += c;
    }
    base = trimW(base);
    while (!base.empty() && base.back() == L'.') base.pop_back();
    if (base.size() > 80) base = trimW(base.substr(0, 80));
    if (base.empty()) base = L"Untitled";
    for (int k = 1;; ++k) {
        std::wstring name = base + (k > 1 ? L" " + std::to_wstring(k) : L"") + L".md";
        bool taken = false;
        for (int j = 0; j < count(); ++j) taken = taken || (j != i && lowerW(notes_[j].file) == lowerW(name));
        if (!taken) return name;
    }
}

void Notebook::save() {
    for (int i = 0; i < count(); ++i) {
        Note& n = notes_[i];
        if (!n.dirty) continue;
        bool empty = n.lines.size() == 1 && trimW(n.lines[0]).empty();
        if (empty && n.file.empty()) { n.dirty = false; continue; }
        std::wstring name = fileFor(i);
        if (!n.file.empty() && n.file != name) replaceFile(dir_ + L"/" + n.file, dir_ + L"/" + name);
        std::string out;
        for (const std::wstring& line : n.lines) out += narrow(line) + "\n";
        std::wstring path = dir_ + L"/" + name, tmp = path + L".tmp";
        FILE* f = openFile(tmp, "wb");
        if (!f) continue;
        fwrite(out.data(), 1, out.size(), f);
        fclose(f);
        replaceFile(tmp, path);
        n.file = name;
        n.dirty = false;
    }
}

static std::wstring bodyOf(const Note& n, int line) {
    const NoteLine& p = n.parsed[line];
    std::wstring body = trimW(n.lines[line].substr(std::min(n.lines[line].size(), size_t(p.lead + p.head))));
    for (size_t k = size_t(line) + 1; k < n.lines.size(); ++k) {
        if (n.parsed[k].kind != LineKind::Cont || n.parsed[k].owner != line) break;
        std::wstring more = trimW(n.lines[k]);
        if (!body.empty() && !more.empty()) body += L' ';
        body += more;
    }
    return body;
}

void Notebook::index() {
    terms_.clear();
    cites_.clear();
    links_.clear();
    if (!canon_) return;
    ShiftGuard guard(*canon_);
    citedMask_.assign(size_t(canon_->verseCount()), 0);
    for (int ni = 0; ni < count(); ++ni) {
        const Note& n = notes_[ni];
        for (int li = 0; li < int(n.lines.size()); ++li) {
            const NoteLine& p = n.parsed[li];
            const std::wstring& text = n.lines[li];
            if (p.kind == LineKind::Define) {
                Term t;
                t.name = tidy(text.substr(size_t(p.lead), size_t(std::max(0, p.head - 1))));
                t.key = keyOf(t.name);
                t.body = bodyOf(n, li);
                t.note = ni;
                t.line = li;
                for (size_t k = size_t(li) + 1; k < n.lines.size(); ++k) {
                    LineKind kind = n.parsed[k].kind;
                    if (kind == LineKind::Example) { t.example = bodyOf(n, int(k)); break; }
                    if (kind != LineKind::Cont && kind != LineKind::Blank) break;
                }
                if (!t.body.empty() && !t.key.empty()) terms_.push_back(std::move(t));
            } else if (p.kind == LineKind::Question) {
                Term t;
                t.question = true;
                t.name = bodyOf(n, li);
                t.key = L"? " + keyOf(t.name);
                t.note = ni;
                t.line = li;
                for (size_t k = size_t(li) + 1; k < n.lines.size(); ++k) {
                    LineKind kind = n.parsed[k].kind;
                    if (kind == LineKind::Answer || kind == LineKind::Reply) { t.body = bodyOf(n, int(k)); break; }
                    if (kind != LineKind::Cont && kind != LineKind::Blank) break;
                }
                if (!t.body.empty() && !t.name.empty()) terms_.push_back(std::move(t));
            }
            if (p.kind == LineKind::Blank) continue;
            std::string utf = narrow(text);
            std::vector<uint32_t> wideAt(utf.size() + 1, 0);
            {
                size_t b = 0;
                for (size_t w = 0; w < text.size(); ++w) {
                    uint32_t cp = text[w];
                    size_t len = cp < 0x80 ? 1 : cp < 0x800 ? 2 : 3;
                    if (cp >= 0xD800 && cp <= 0xDBFF && w + 1 < text.size()) {
                        for (size_t k = 0; k < 4 && b + k < wideAt.size(); ++k) wideAt[b + k] = uint32_t(w);
                        b += 4;
                        ++w;
                        continue;
                    }
                    for (size_t k = 0; k < len && b + k < wideAt.size(); ++k) wideAt[b + k] = uint32_t(w);
                    b += len;
                }
                for (; b < wideAt.size(); ++b) wideAt[b] = uint32_t(text.size());
            }
            size_t first = size_t(p.lead), last = text.size();
            while (first < last && text[first] == L' ') ++first;
            while (last > first && (text[last - 1] == L' ' || text[last - 1] == L'.')) --last;
            scanRefs(*canon_, utf, [&](size_t at, size_t end, Span sp) {
                if (!sp.valid() || end > utf.size() || end <= at) return;
                Cite c;
                c.span = sp;
                c.note = ni;
                c.line = li;
                c.start = wideAt[at];
                c.len = wideAt[end] - wideAt[at];
                bool plain = p.kind == LineKind::Body || p.kind == LineKind::Quote || p.kind == LineKind::Bullet || p.kind == LineKind::Cont;
                c.alone = plain && c.start == first && c.start + c.len == last;
                int b = std::min(sp.b, sp.a + 400);
                for (int v = sp.a; v <= b && v < int(citedMask_.size()); ++v) citedMask_[v] = 1;
                cites_.push_back(c);
            });
            size_t at = 0;
            while ((at = text.find(L"[[", at)) != std::wstring::npos) {
                size_t end = text.find(L"]]", at + 2);
                if (end == std::wstring::npos) break;
                NoteLink l;
                l.target = trimW(text.substr(at + 2, end - at - 2));
                l.note = ni;
                l.line = li;
                l.start = uint32_t(at);
                l.len = uint32_t(end + 2 - at);
                if (!l.target.empty()) links_.push_back(std::move(l));
                at = end + 2;
            }
        }
    }
}

int Notebook::termAt(int note, int line) const {
    for (int i = 0; i < int(terms_.size()); ++i)
        if (terms_[i].note == note && terms_[i].line == line) return i;
    return -1;
}

int Notebook::termNamed(const std::wstring& key) const {
    for (int i = 0; i < int(terms_.size()); ++i)
        if (!terms_[i].question && terms_[i].key == key) return i;
    return -1;
}

int Notebook::sameWording(int term) const {
    const Term& t = terms_[term];
    if (t.question) return -1;
    std::vector<std::wstring> a = wordsOf(t.body);
    if (a.size() < 4) return -1;
    std::set<std::wstring> sa(a.begin(), a.end());
    for (int i = 0; i < int(terms_.size()); ++i) {
        const Term& o = terms_[i];
        if (i == term || o.question || o.key == t.key) continue;
        std::vector<std::wstring> b = wordsOf(o.body);
        if (b.size() < 4) continue;
        std::set<std::wstring> sb(b.begin(), b.end());
        int both = 0;
        for (const std::wstring& w : sa) both += sb.count(w) ? 1 : 0;
        float jaccard = float(both) / float(sa.size() + sb.size() - both);
        if (jaccard >= 0.8f) return i;
    }
    return -1;
}

int Notebook::otherDefinition(int term) const {
    const Term& t = terms_[term];
    if (t.question) return -1;
    for (int i = 0; i < int(terms_.size()); ++i) {
        const Term& o = terms_[i];
        if (i != term && !o.question && o.key == t.key && keyOf(o.body) != keyOf(t.body)) return i;
    }
    return -1;
}

std::vector<const Cite*> Notebook::citing(int vid) const {
    std::vector<const Cite*> out;
    if (!cited(vid)) return out;
    for (const Cite& c : cites_)
        if (vid >= c.span.a && vid <= c.span.b) out.push_back(&c);
    return out;
}

std::vector<int> Notebook::linkedFrom(int note) const {
    std::vector<int> out;
    std::wstring key = keyOf(notes_[note].title());
    for (const NoteLink& l : links_)
        if (l.note != note && keyOf(l.target) == key && std::find(out.begin(), out.end(), l.note) == out.end()) out.push_back(l.note);
    return out;
}

Verdict Notebook::verdict(int note, int line) const {
    const Note& n = notes_[note];
    if (line < 0 || line >= int(n.lines.size()) || n.parsed[line].kind != LineKind::Conclusion) return Verdict();
    std::vector<std::wstring> premises;
    for (int k = line - 1; k > 0; --k) {
        LineKind kind = n.parsed[k].kind;
        if (kind == LineKind::Cont) continue;
        if (kind != LineKind::Premise && kind != LineKind::Number) break;
        premises.insert(premises.begin(), n.lines[k].substr(size_t(n.parsed[k].lead)));
    }
    return checkArgument(premises, n.lines[line].substr(size_t(n.parsed[line].lead)));
}

static const int kNoteWait[] = {0, 1, 3, 7, 16, 35};

std::vector<int> Notebook::due(int day) const {
    std::vector<int> out;
    std::set<std::wstring> seen;
    for (int i = 0; i < int(terms_.size()); ++i) {
        if (!seen.insert(terms_[i].key).second) continue;
        auto it = review_.find(terms_[i].key);
        if (it == review_.end() || it->second.due <= day) out.push_back(i);
    }
    return out;
}

int Notebook::step(const Term& t) const {
    auto it = review_.find(t.key);
    return it == review_.end() ? 0 : it->second.step;
}

int Notebook::dueDay(const Term& t) const {
    auto it = review_.find(t.key);
    return it == review_.end() ? -1 : it->second.due;
}

void Notebook::answer(const Term& t, bool right, int day) {
    Sched& s = review_[t.key];
    s.step = right ? std::min(s.step + 1, 5) : 0;
    s.due = day + kNoteWait[s.step];
    saveReview();
}

void Notebook::loadReview() {
    review_.clear();
    std::string raw = readFile(dir_ + L"/review.txt");
    size_t p = 0;
    while (p < raw.size()) {
        size_t e = raw.find('\n', p);
        if (e == std::string::npos) e = raw.size();
        std::string line = raw.substr(p, e - p);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        p = e + 1;
        int step = 0, due = 0, used = 0;
        if (sscanf(line.c_str(), "%d %d %n", &step, &due, &used) >= 2 && used > 0 && size_t(used) < line.size())
            review_[widen(line.substr(size_t(used)))] = Sched{std::clamp(step, 0, 5), due};
    }
}

void Notebook::saveReview() const {
    std::string out;
    for (const auto& kv : review_) out += std::to_string(kv.second.step) + " " + std::to_string(kv.second.due) + " " + narrow(kv.first) + "\n";
    std::wstring path = dir_ + L"/review.txt", tmp = path + L".tmp";
    FILE* f = openFile(tmp, "wb");
    if (!f) return;
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
    replaceFile(tmp, path);
}

}
