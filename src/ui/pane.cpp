#include "app.h"
#include <algorithm>
#include <cmath>
#include <cwctype>

namespace skrif {

static const float kPad = 30, kRefW = 104;
static float kPaneTop = 62;

static Color withAlpha(const Color& c, float a) { return Color{c.r, c.g, c.b, c.a * a}; }

void TextEdit::insert(const std::wstring& s) {
    if (hasSelection()) erase(true);
    std::wstring clean;
    for (wchar_t ch : s) {
        if (ch == L'\r') continue;
        if (ch == L'\n' && !multiline) { clean += L' '; continue; }
        if (ch < 0x20 && ch != L'\n') continue;
        clean += ch;
    }
    text.insert(size_t(caret), clean);
    caret += int(clean.size());
    anchor = caret;
    dirty = true;
}

void TextEdit::erase(bool forward) {
    if (hasSelection()) {
        int a = std::min(caret, anchor), b = std::max(caret, anchor);
        text.erase(size_t(a), size_t(b - a));
        caret = anchor = a;
    } else if (forward) {
        if (caret >= int(text.size())) return;
        int n = (caret + 1 < int(text.size()) && text[caret] >= 0xD800 && text[caret] <= 0xDBFF) ? 2 : 1;
        text.erase(size_t(caret), size_t(n));
    } else {
        if (caret <= 0) return;
        int n = (caret >= 2 && text[caret - 1] >= 0xDC00 && text[caret - 1] <= 0xDFFF) ? 2 : 1;
        caret -= n;
        text.erase(size_t(caret), size_t(n));
        anchor = caret;
    }
    dirty = true;
}

std::wstring TextEdit::selection() const {
    int a = std::min(caret, anchor), b = std::max(caret, anchor);
    return text.substr(size_t(a), size_t(b - a));
}

bool TextEdit::press(int vk, bool ctrl, bool shift, Gfx& g, Host* host) {
    auto move = [&](int to) {
        caret = std::clamp(to, 0, int(text.size()));
        if (!shift) anchor = caret;
    };
    auto wordStep = [&](int dir) {
        int i = caret;
        if (dir < 0) { while (i > 0 && text[i - 1] == L' ') --i; while (i > 0 && text[i - 1] != L' ' && text[i - 1] != L'\n') --i; }
        else { while (i < int(text.size()) && text[i] != L' ' && text[i] != L'\n') ++i; while (i < int(text.size()) && text[i] == L' ') ++i; }
        return i;
    };
    switch (vk) {
        case key::Left: move(ctrl ? wordStep(-1) : (!shift && hasSelection() ? std::min(caret, anchor) : caret - 1)); return true;
        case key::Right: move(ctrl ? wordStep(1) : (!shift && hasSelection() ? std::max(caret, anchor) : caret + 1)); return true;
        case key::Home: {
            int i = caret;
            while (i > 0 && text[i - 1] != L'\n') --i;
            move(ctrl ? 0 : i);
            return true;
        }
        case key::End: {
            int i = caret;
            while (i < int(text.size()) && text[i] != L'\n') ++i;
            move(ctrl ? int(text.size()) : i);
            return true;
        }
        case key::Up:
        case key::Down: {
            if (!multiline || !layout) return false;
            Caret at = g.caret(layout, uint32_t(caret));
            float ny = at.y + (vk == key::Up ? -at.h * 0.5f : at.h * 1.5f);
            if (ny < 0) { move(0); return true; }
            TextHit under = g.hit(layout, at.x, ny);
            move(under.position + (under.trailing ? 1 : 0));
            return true;
        }
        case key::Back:
            if (ctrl && !hasSelection()) anchor = wordStep(-1);
            erase(false);
            return true;
        case key::Delete:
            if (ctrl && !hasSelection()) anchor = wordStep(1);
            erase(true);
            return true;
        case 'A':
            if (!ctrl) return false;
            anchor = 0;
            caret = int(text.size());
            return true;
        case 'C':
        case 'X':
            if (!ctrl) return false;
            if (hasSelection() && host) { host->setClipboard(selection()); if (vk == 'X') erase(true); }
            return true;
        case 'V':
            if (!ctrl) return false;
            if (host) insert(host->clipboard());
            return true;
    }
    return false;
}

void TextEdit::ensure(Gfx& g, const TextStyle& st, float w) {
    if (!dirty && layout && std::fabs(w - width) < 0.5f) return;
    TextStyle s = st;
    s.nowrap = !multiline;
    layout = g.layout(text.empty() ? std::wstring(L" ") : text, s, multiline ? w : 100000.0f);
    width = w;
    dirty = false;
}

void TextEdit::draw(Gfx& g, float x, float y, const Theme& t, bool focused, double time) {
    if (!layout) return;
    if (focused && hasSelection()) {
        int a = std::min(caret, anchor), b = std::max(caret, anchor);
        for (const Rect& r : g.rangeRects(layout, uint32_t(a), uint32_t(b - a))) g.fill(Rect{x + r.x, y + r.y, r.w, r.h}, t.wash);
    }
    if (!text.empty()) g.text(layout, x, y, t.ink);
    if (focused) {
        Caret at = g.caret(layout, uint32_t(std::min(caret, int(text.size()))));
        float cx = at.x;
        if (text.empty()) cx = 0;
        float phase = float(std::fmod(time, 1.1));
        float a = phase < 0.55f ? 1.0f : std::max(0.0f, 1.0f - (phase - 0.55f) * 5.0f) + std::max(0.0f, (phase - 0.9f) * 5.0f);
        g.fill(Rect{x + cx - 0.5f, y + at.y + at.h * 0.14f, 1.4f, at.h * 0.72f}, Color{t.rubric.r, t.rubric.g, t.rubric.b, std::min(1.0f, a)});
    }
}

void TextEdit::click(Gfx& g, float x, float y, bool extend) {
    if (!layout) return;
    TextHit under = g.hit(layout, x, y);
    caret = std::clamp(under.position + (under.trailing ? 1 : 0), 0, int(text.size()));
    if (!extend) anchor = caret;
}

Block& App::addText(const std::wstring& text, float size, Role role, float leading) {
    Block b;
    b.type = Block::Text;
    b.text = text;
    b.style.size = size;
    b.style.leading = leading;
    b.role = role;
    doc_.blocks.push_back(std::move(b));
    return doc_.blocks.back();
}

void App::addSpace(float h) {
    Block b;
    b.type = Block::Space;
    b.h = h;
    doc_.blocks.push_back(std::move(b));
}

void App::addRule() {
    Block b;
    b.type = Block::Rule;
    b.h = 1;
    doc_.blocks.push_back(std::move(b));
}

void App::addSection(const std::wstring& title) {
    addSpace(26);
    addRule();
    addSpace(18);
    addText(upper(title), 11.5f, Role::Rubric).style.tracking = 2.2f;
    addSpace(12);
}

static void linkRange(Block& b, size_t start, size_t len, Action act, Role role = Role::Rubric) {
    b.links.push_back(Block::Link{uint32_t(start), uint32_t(len), std::move(act)});
    b.tints.push_back(Block::Tint{uint32_t(start), uint32_t(len), role, Face::Body, 0});
}

static std::wstring clip(const std::wstring& s, size_t n) {
    if (s.size() <= n) return s;
    size_t cut = s.rfind(L' ', n);
    if (cut == std::wstring::npos || cut < n / 2) cut = n;
    return s.substr(0, cut) + L"…";
}

static std::wstring cleanGloss(const char* s) {
    std::string out;
    for (const char* p = s; *p; ++p) {
        if (*p == '<' || *p == '>') continue;
        if (*p == '/') { if (!out.empty() && out.back() != ' ') out += ' '; continue; }
        if (*p == ' ' && !out.empty() && out.back() == ' ') continue;
        out += *p;
    }
    return widen(out);
}

std::wstring App::versePlain(int translation, int slot) {
    if (translation == kOriginal) {
        bool ot = lib_.slotIsOT(slot);
        std::wstring text;
        for (const OrigWord& w : lib_.words(slot)) {
            if (!ot && !(w.flags & (greekTR_ ? wflag::TR : wflag::NA))) continue;
            std::string s;
            for (const char* p = lib_.str(w.text); *p; ++p) if (*p != '/') s += *p;
            if (!text.empty() && text.back() != 0x05BE) text += L' ';
            text += widen(s);
        }
        return text;
    }
    return decodeMarked(lib_.text(translation, slot), false).text;
}

void App::openPane(PaneMode mode) {
    commitNote();
    mode_ = mode;
    paneOpen_ = true;
    paneT_.target = 1;
    docDirty_ = true;
    doc_.scroll.snap(0);
    rowCache_.clear();
    bookFilter_ = -1;
    if (mode == PaneMode::Verse && paneVid_ < 0) paneVid_ = focus_ >= 0 ? focus_ : topVid();
    if (mode == PaneMode::Book && paneBook_ < 0) paneBook_ = lib_.canon.ref(topVid()).book;
    invalidate();
}

void App::closePane() {
    commitNote();
    paneOpen_ = false;
    paneT_.target = 0;
    noteFocus_ = false;
    invalidate();
}

void App::commitNote() {
    if (noteVid_ >= 0) {
        std::string before = user_.note(noteVid_);
        std::string now = narrow(noteEdit_.text);
        while (!now.empty() && (now.back() == '\n' || now.back() == ' ')) now.pop_back();
        if (now != before) {
            user_.setNote(noteVid_, now);
            user_.save();
            if (Row* r = findRow(noteVid_)) { ChapterBlock* b = nullptr; findRow(noteVid_, &b); buildRow(*r, b->chapter, r->slot); }
        }
    }
}

static void fillRailHits(const Canon& c, const SearchResult& r, std::vector<uint16_t>& hits, int& maxHit) {
    hits.assign(c.chapterCount(), 0);
    maxHit = 0;
    int V = c.verseCount();
    for (int i = 0; i < r.count(); ++i) {
        int slot = int(r.slots[i]);
        int ci = slot < V ? c.chapterOf(slot) : slot - V;
        int n = int(r.positions(i).size());
        hits[ci] = uint16_t(std::min(65535, hits[ci] + std::max(1, n)));
        maxHit = std::max(maxHit, int(hits[ci]));
    }
}

void App::runQuery(const std::string& q, int translation) {
    queryTranslation_ = translation < 0 ? primary() : translation;
    result_ = searcher_->run(q, queryTranslation_);
    if (result_.translation == kOriginal) result_.translation = lib_.taggedTranslation();
    resultRows_.resize(result_.count());
    for (int i = 0; i < result_.count(); ++i) resultRows_[i] = i;
    fillRailHits(lib_.canon, result_, railHits_, railHitMax_);
    openPane(PaneMode::Search);
}

void App::rerunSearches() {
    if (!result_.query.empty()) {
        result_ = searcher_->run(result_.query, queryTranslation_);
        if (result_.translation == kOriginal) result_.translation = lib_.taggedTranslation();
        resultRows_.resize(result_.count());
        for (int i = 0; i < result_.count(); ++i) resultRows_[i] = i;
    }
    if (wordLex_ >= 0) {
        wordOcc_ = searcher_->lemma({wordLex_}, lib_.lexicon()[wordLex_].key);
        wordRows_.resize(wordOcc_.count());
        for (int i = 0; i < wordOcc_.count(); ++i) wordRows_[i] = i;
    }
    if (map_.occPlace >= 0) buildPlaceOcc(map_.occPlace);
    if (mode_ == PaneMode::Search) fillRailHits(lib_.canon, result_, railHits_, railHitMax_);
    else if (mode_ == PaneMode::Word) fillRailHits(lib_.canon, wordOcc_, railHits_, railHitMax_);
}

void App::showWord(int lex, int slot, int index) {
    if (lex < 0) return;
    wordLex_ = lex;
    wordSlot_ = slot;
    wordIndex_ = index;
    const LexEntry& e = lib_.lexicon()[lex];
    wordOcc_ = searcher_->lemma({lex}, e.key);
    wordRows_.resize(wordOcc_.count());
    for (int i = 0; i < wordOcc_.count(); ++i) wordRows_[i] = i;
    fillRailHits(lib_.canon, wordOcc_, railHits_, railHitMax_);
    renderings_.clear();
    int tagged = lib_.taggedTranslation();
    if (tagged >= 0) {
        uint16_t num = uint16_t(atoi(e.key + 1));
        std::map<std::wstring, int> counts;
        for (int i = 0; i < wordOcc_.count(); ++i) {
            int s = int(wordOcc_.slots[i]);
            if (s >= lib_.canon.verseCount()) continue;
            std::string_view text = lib_.text(tagged, s);
            for (const TagSpan& sp : lib_.tags(s)) {
                bool has = false;
                for (uint16_t n : lib_.tagNums(sp)) has = has || n == num;
                if (!has) continue;
                std::wstring w = decodeMarked(text.substr(sp.start, sp.len), false).text;
                for (auto& ch : w) ch = wchar_t(towlower(ch));
                while (!w.empty() && (iswpunct(w.back()) || w.back() == L' ')) w.pop_back();
                if (!w.empty()) counts[w]++;
            }
        }
        for (auto& kv : counts) renderings_.push_back({kv.first, kv.second});
        std::sort(renderings_.begin(), renderings_.end(), [](auto& a, auto& b) { return a.second > b.second; });
        if (renderings_.size() > 14) renderings_.resize(14);
    }
    openPane(PaneMode::Word);
}

void App::showStrong(bool ot, int number, int slot) {
    int lex = -1, index = -1;
    Arr<OrigWord> ws = lib_.words(slot);
    for (size_t i = 0; i < ws.n; ++i)
        if (ws[i].strong == number && ws[i].lex != kNone) { lex = int(ws[i].lex); index = int(i); break; }
    if (lex < 0) {
        auto range = lib_.lexRange(ot ? 'H' : 'G', number);
        int best = -1;
        for (int e = range.first; e < range.second; ++e)
            if (best < 0 || lib_.lexicon()[e].occCount > lib_.lexicon()[best].occCount) best = e;
        lex = best;
    }
    if (lex >= 0) showWord(lex, index >= 0 ? slot : -1, index);
}

void App::addEntry(const std::wstring& ref, const std::wstring& body, const Action& act) {
    Block& head = addText(ref, 13.0f, Role::Rubric, 1.4f);
    linkRange(head, 0, ref.size(), act);
    addSpace(3);
    Block& text = addText(body, 15.0f, Role::Soft, 1.55f);
    text.links.push_back(Block::Link{0, uint32_t(body.size()), act});
    addSpace(16);
}

void App::buildVerseDoc() {
    const Canon& c = lib_.canon;
    int vid = std::clamp(paneVid_, 0, c.verseCount() - 1);
    int last = (focus_ == vid && focusEnd_ > focus_) ? focusEnd_ : vid;
    Ref r = c.ref(vid);
    {
        std::wstring full = widen(formatSpan(c, Span{vid, last}, RefStyle::Full, lang_));
        size_t cut = full.rfind(L' ');
        if (cut == std::wstring::npos) addText(full, 34, Role::Ink, 1.3f);
        else {
            addText(upper(full.substr(0, cut)), 12.0f, Role::Rubric).style.tracking = 3.0f;
            addText(full.substr(cut + 1), 52, Role::Ink, 1.25f);
        }
    }
    addSpace(10);
    {
        std::wstring main = versePlain(primary(), vid);
        if (!main.empty() && main[0] != wchar_t(mark::Joined)) addText(main, 21, Role::Ink, 1.55f);
    }
    addSpace(22);
    for (int t = 0; t < lib_.translationCount(); ++t) {
        if (std::find(columns_.begin(), columns_.end(), t) != columns_.end()) continue;
        std::wstring text = versePlain(t, vid);
        if (text.empty() || text[0] == wchar_t(mark::Joined)) continue;
        std::wstring code = widen(lib_.translation(t).code);
        Block& b = addText(text, 15.0f, Role::Soft, 1.55f);
        b.label = code;
        b.indent = 54;
        b.act.kind = Action::Command;
        b.act.s = "primary:" + std::string(lib_.translation(t).code);
        addSpace(12);
    }
    bool ot = lib_.slotIsOT(vid);
    if (!lib_.words(vid).empty()) {
        addSection(trw(ot ? "Hebrew" : "Greek", ot ? "Hebreeus" : "Grieks"));
    }
    doc_.inter.clear();
    interRtl_ = ot;
    Arr<OrigWord> ws = lib_.words(vid);
    for (size_t i = 0; i < ws.n; ++i) {
        const OrigWord& w = ws[i];
        InterWord iw;
        iw.index = int(i);
        iw.shown = ot || (w.flags & (greekTR_ ? wflag::TR : wflag::NA));
        if (!iw.shown) continue;
        std::string surf;
        for (const char* p = lib_.str(w.text); *p; ++p) if (*p != '/') surf += *p;
        TextStyle s1;
        s1.face = ot ? Face::Hebrew : Face::Greek;
        s1.size = ot ? 23.0f : 22.0f;
        s1.leading = 1.35f;
        s1.nowrap = true;
        iw.word = g_.layout(widen(surf), s1, 400);
        TextStyle s2;
        s2.size = 10.5f;
        s2.nowrap = true;
        iw.translit = g_.layout(widen(lib_.str(w.translit)), s2, 400);
        TextStyle s3;
        s3.size = 12.5f;
        s3.nowrap = true;
        iw.gloss = g_.layout(cleanGloss(lib_.str(w.gloss)), s3, 400);
        iw.morph = g_.layout(widen(lib_.str(w.morph)), s2, 400);
        iw.w = std::max({g_.layoutWidth(iw.word), g_.layoutWidth(iw.translit), g_.layoutWidth(iw.gloss), g_.layoutWidth(iw.morph)}) + 16;
        iw.w += 8;
        iw.h = 94;
        doc_.inter.push_back(std::move(iw));
    }
    {
        Block b;
        b.type = Block::Interlinear;
        b.slot = vid;
        doc_.blocks.push_back(std::move(b));
    }
    std::string_view note = lib_.note(vid);
    if (!note.empty()) {
        addSection(trw("Translators' note", "Vertalers se kantnota"));
        Marked m = decodeMarked(note, false);
        Block& b = addText(m.text, 14.5f, Role::Soft);
        for (const Marked::Run& run : m.runs) b.tints.push_back(Block::Tint{run.start, run.len, Role::Ink, Face::Body, 0});
    }
    addReadingsBlock(vid);
    addParallelBlock(vid);
    addPlacesBlock(vid);
    std::vector<XRef> xr;
    for (const XRef& x : lib_.xrefs(vid))
        if (spanShelved(Span{x.a, x.b})) xr.push_back(x);
    if (!xr.empty()) {
        addSection(trw("Cross references", "Kruisverwysings") + L"   " + std::to_wstring(xr.size()));
        size_t shown = std::min<size_t>(xr.size(), 16);
        for (size_t i = 0; i < shown; ++i) {
            Span sp{xr[i].a, xr[i].b};
            std::wstring ref = widen(formatSpanShort(c, sp, r.book, -1, lang_));
            std::wstring text;
            for (int v = sp.a; v <= sp.b && v < sp.a + 3; ++v) {
                std::wstring one = versePlain(primary(), v);
                if (one.size() == 1 && one[0] == wchar_t(mark::Joined)) continue;
                if (!text.empty()) text += L' ';
                text += one;
            }
            Action a;
            a.kind = Action::Go;
            a.a = sp.a;
            a.b = sp.b;
            addEntry(ref, clip(text, 150), a);
        }
    }
    std::vector<uint32_t> cites = orderedCiting(vid);
    if (!cites.empty()) {
        addSection(trw("Confessions", "Belydenisskrifte"));
        int lastRank = -1;
        for (uint32_t si : cites) {
            const ConfSection& s = lib_.secs[si];
            int rank = confRank(s.doc);
            if (rank == 2 && lastRank >= 0 && lastRank < 2) {
                addSpace(8);
                addText(trw("Other churches", "Ander kerke"), 13.0f, Role::Faint);
                addSpace(6);
            }
            lastRank = rank;
            std::wstring ref = widen(std::string(lib_.str(lib_.docs[s.doc].code)) + " " + lib_.str(s.label));
            std::wstring body = widen(*lib_.str(s.question) ? lib_.str(s.question) : lib_.str(s.text));
            std::wstring flat;
            for (size_t i = 0; i < body.size(); ++i) {
                if (body[i] == L'[') { size_t e = body.find(L']', i); if (e != std::wstring::npos && e - i < 5) { i = e; continue; } }
                flat += body[i] == L'\n' ? L' ' : body[i];
            }
            Action a;
            a.kind = Action::Conf;
            a.a = int(si);
            addEntry(ref, clip(flat, 150), a);
        }
    }
    addNotebookBlock(vid);
    addSection(trw("Your note", "Jou aantekening"));
    if (noteVid_ != vid) {
        noteVid_ = vid;
        noteEdit_.multiline = true;
        noteEdit_.set(widen(user_.note(vid)));
    }
    {
        Block b;
        b.type = Block::Editor;
        doc_.blocks.push_back(std::move(b));
    }
    addSpace(40);
}

static void dimCitations(Block& b) {
    const std::wstring& t = b.text;
    for (size_t i = 0; i < t.size();) {
        if (t[i] != L':' || i == 0 || !iswdigit(t[i - 1]) || i + 1 >= t.size() || !iswdigit(t[i + 1])) { ++i; continue; }
        size_t from = i, to = i + 1;
        while (from > 0 && iswdigit(t[from - 1])) --from;
        if (from > 0 && (t[from - 1] == L'.' || t[from - 1] == L' ')) {
            size_t k = from - 1;
            while (k > 0 && t[k - 1] < 128 && iswalpha(t[k - 1])) --k;
            if (k < from - 1 && iswupper(t[k])) {
                from = k;
                if (from > 0 && iswdigit(t[from - 1])) --from;
            }
        }
        while (to < t.size() && (iswdigit(t[to]) || ((t[to] == L'-' || t[to] == L':') && to + 1 < t.size() && iswdigit(t[to + 1])))) ++to;
        b.tints.push_back(Block::Tint{uint32_t(from), uint32_t(to - from), Role::Faint, Face::Body, 13.0f});
        i = to;
    }
}

void App::buildWordDoc() {
    const Canon& c = lib_.canon;
    if (wordLex_ < 0) { addText(trw("Select a word in the original text.", "Kies 'n woord in die grondteks."), 15, Role::Faint); return; }
    const LexEntry& e = lib_.lexicon()[wordLex_];
    bool heb = e.key[0] == 'H';
    auto section = [&](const std::wstring& title) {
        addSpace(26);
        addRule();
        addSpace(18);
        addText(upper(title), 11.5f, Role::Rubric).style.tracking = 2.2f;
        addSpace(10);
    };
    {
        Block& b = addText(widen(lib_.str(e.lemma)), heb ? 62.0f : 56.0f, Role::Ink, 1.5f);
        b.style.face = heb ? Face::Hebrew : Face::Greek;
    }
    std::wstring key = widen(e.key);
    while (key.size() > 2 && key[1] == L'0') key.erase(1, 1);
    addText(widen(lib_.str(e.translit)) + L"     " + key, 14.0f, Role::Faint);
    addSpace(10);
    addText(widen(lib_.str(e.gloss)), 26, Role::Ink, 1.25f);

    if (wordSlot_ >= 0 && wordIndex_ >= 0) {
        Arr<OrigWord> ws = lib_.words(wordSlot_);
        if (size_t(wordIndex_) < ws.n) {
            const OrigWord& w = ws[wordIndex_];
            std::wstring where = wordSlot_ < c.verseCount() ? widen(formatRef(c, c.ref(wordSlot_), RefStyle::Abbrev, lang_)) : std::wstring();
            section(trw("Here in ", "Hier in ") + where);
            std::string surf;
            for (const char* q = lib_.str(w.text); *q; ++q) if (*q != '/') surf += *q;
            std::wstring form = widen(surf);
            Block& b = addText(form + L"     " + cleanGloss(lib_.str(w.gloss)), 16.0f, Role::Soft, 1.9f);
            b.tints.push_back(Block::Tint{0, uint32_t(form.size()), Role::Ink, heb ? Face::Hebrew : Face::Greek, heb ? 27.0f : 25.0f});
            std::string morph = lib_.str(w.morph);
            char langLetter = morph.empty() ? 'H' : morph[0];
            std::wstring parsing;
            size_t at = 0;
            int part = 0;
            while (at <= morph.size() && !morph.empty()) {
                size_t q = morph.find('/', at);
                if (q == std::string::npos) q = morph.size();
                std::string code = morph.substr(at, q - at);
                if (heb && part > 0) code = std::string(1, langLetter) + code;
                const MorphEntry* m = lib_.morph(heb ? 0 : 1, code);
                std::wstring piece = m ? widen(lib_.str(m->desc)) : widen(code);
                if (!piece.empty()) parsing += (parsing.empty() ? L"" : L"\n") + piece;
                at = q + 1;
                ++part;
            }
            if (!parsing.empty()) addText(parsing, 13.5f, Role::Faint, 1.5f);
        }
    }

    if (!renderings_.empty()) {
        section(trw("In the King James Version", "In die King James Version"));
        Block b;
        b.type = Block::Renderings;
        b.rowH = 26;
        b.rowCount = int(std::min<size_t>(renderings_.size(), 6));
        b.h = b.rowCount * b.rowH;
        doc_.blocks.push_back(std::move(b));
        if (renderings_.size() > 6) {
            std::wstring rest;
            for (size_t i = 6; i < renderings_.size(); ++i) rest += (rest.empty() ? L"" : L",   ") + renderings_[i].first + L" " + std::to_wstring(renderings_[i].second);
            addSpace(8);
            addText(rest, 13.0f, Role::Faint, 1.6f);
        }
    }

    section(trw("Definition", "Betekenis"));
    {
        Marked m = decodeMarked(lib_.str(e.def), false);
        size_t from = 0;
        while (from <= m.text.size()) {
            size_t to = m.text.find(L'\n', from);
            if (to == std::wstring::npos) to = m.text.size();
            size_t start = from;
            while (start < to && m.text[start] == L' ') ++start;
            std::wstring label;
            float indent = 0;
            size_t d = start;
            while (d < to && iswdigit(m.text[d])) ++d;
            if (d > start && d - start < 3 && d + 1 < to && m.text[d] == L'.' && m.text[d + 1] == L' ') {
                label = m.text.substr(start, d - start);
                indent = 28;
                start = d + 2;
            } else if (start + 3 < to && m.text[start] == L'(' && m.text[start + 2] == L')' && iswlower(m.text[start + 1])) {
                label = m.text.substr(start + 1, 1);
                indent = 48;
                start += m.text[start + 3] == L' ' ? 4 : 3;
            }
            if (start < to) {
                if (indent == 28) addSpace(12);
                else addSpace(5);
                Block& b = addText(m.text.substr(start, to - start), 15.0f, Role::Soft, 1.62f);
                b.indent = indent;
                if (!label.empty()) {
                    b.label = indent == 48 ? L"     " + label : label;
                }
                dimCitations(b);
                for (const Marked::Run& run : m.runs) {
                    size_t lo = std::max<size_t>(run.start, start), hi = std::min<size_t>(run.start + run.len, to);
                    if (lo < hi) b.tints.push_back(Block::Tint{uint32_t(lo - start), uint32_t(hi - lo), run.kind == mark::BoldOn ? Role::Ink : Role::Faint, Face::Body, 0});
                }
            }
            from = to + 1;
        }
    }

    auto range = lib_.lexRange(e.key[0], atoi(e.key + 1));
    if (range.second - range.first > 1) {
        section(trw("Related senses", "Verwante betekenisse"));
        Block& b = addText(L"", 15, Role::Soft, 1.8f);
        for (int k = range.first; k < range.second; ++k) {
            if (k == wordLex_) continue;
            const LexEntry& o = lib_.lexicon()[k];
            std::wstring item = widen(std::string(o.key) + "  " + lib_.str(o.gloss)) + L"  (" + std::to_wstring(o.occCount) + L")\n";
            Action act;
            act.kind = Action::Word;
            act.a = k;
            size_t start = b.text.size();
            b.text += item;
            linkRange(b, start, wcslen(widen(o.key).c_str()), act);
        }
        while (!b.text.empty() && b.text.back() == L'\n') b.text.pop_back();
    }

    section(trw("Every occurrence", "Elke voorkoms"));
    {
        std::wstring count = std::to_wstring(wordOcc_.total);
        std::wstring tail = L"   " + trw("times in", "keer in") + L" " + std::to_wstring(wordOcc_.count()) + L" " + trw("verses", "verse");
        Block& b = addText(count + tail, 15, Role::Faint, 1.2f);
        b.style.size = 15;
        b.style.leading = 3.0f;
        b.tints.push_back(Block::Tint{0, uint32_t(count.size()), Role::Ink, Face::Body, 40.0f});
    }
    addSpace(8);
    {
        Block b;
        b.type = Block::Bars;
        b.h = 92;
        doc_.blocks.push_back(std::move(b));
    }
    addSpace(14);
    wordRows_.clear();
    for (int i = 0; i < wordOcc_.count(); ++i) {
        int slot = int(wordOcc_.slots[i]);
        int ci = slot < c.verseCount() ? c.chapterOf(slot) : slot - c.verseCount();
        if (bookFilter_ >= 0 && c.bookOfChapter[ci] != bookFilter_) continue;
        wordRows_.push_back(i);
    }
    {
        Block b;
        b.type = Block::Rows;
        b.rowCount = int(wordRows_.size());
        b.rowH = 62;
        doc_.blocks.push_back(std::move(b));
    }
    addSpace(40);
}

void App::buildSearchDoc() {
    const Canon& c = lib_.canon;
    if (result_.query.empty()) { addText(trw("Type to search. Use \"quotes\" for a phrase, * for word endings, G1589 or H977 for a Strong's number.", "Tik om te soek. Gebruik \"aanhalings\" vir 'n frase, * vir woordeindes, G1589 of H977 vir 'n Strong-nommer."), 15, Role::Faint, 1.55f); return; }
    addText(widen(result_.query), 22, Role::Ink, 1.3f);
    addSpace(4);
    std::wstring where = result_.original ? trw("the original text", "die grondteks") : widen(lib_.translation(result_.translation).name);
    std::wstring line = result_.count() ? std::to_wstring(result_.total) + L" " + trw("occurrences in", "voorkomste in") + L" " + std::to_wstring(result_.count()) + L" " + trw("verses", "verse") + L", " + where : trw("Nothing found in ", "Niks gevind nie in ") + where;
    addText(line, 13.5f, Role::Faint);
    if (!result_.count()) return;
    addSpace(14);
    {
        Block b;
        b.type = Block::Bars;
        b.h = 70;
        doc_.blocks.push_back(std::move(b));
    }
    addSpace(8);
    resultRows_.clear();
    for (int i = 0; i < result_.count(); ++i) {
        int slot = int(result_.slots[i]);
        int ci = slot < c.verseCount() ? c.chapterOf(slot) : slot - c.verseCount();
        if (bookFilter_ >= 0 && c.bookOfChapter[ci] != bookFilter_) continue;
        resultRows_.push_back(i);
    }
    {
        Block b;
        b.type = Block::Rows;
        b.rowCount = int(resultRows_.size());
        b.rowH = 30;
        doc_.blocks.push_back(std::move(b));
    }
    addSpace(40);
}

void App::buildConfDoc() {
    const Canon& c = lib_.canon;
    const uint8_t* keep = lib_.canon.shift;
    if (confDoc_ < 0) {
        addText(trw("Confessions and creeds", "Belydenisskrifte"), 23, Role::Ink, 1.25f);
        addSpace(16);
        bool mine = tradition_ != Tradition::Unset && tradition_ != Tradition::Other;
        const std::wstring titles[3] = {
            mine ? trw("The standards of the ", "Die standaarde van die ") + widen(traditionName(tradition_, lang_)) + trw(" church", " kerk") : std::wstring(),
            trw("The creeds of the early church", "Die belydenisse van die vroeë kerk"),
            trw("Other churches", "Ander kerke")};
        for (int g = 0; g < 3; ++g) {
            bool any = false;
            for (size_t d = 0; d < lib_.docs.n; ++d) {
                if (!confShown(uint32_t(d))) continue;
                int r = confRank(uint32_t(d));
                if (!mine) r = lib_.docs[d].family == family::All ? 1 : 2;
                if (r != g) continue;
                if (!any) {
                    addText(titles[g], 13.0f, Role::Rubric).style.tracking = 0.4f;
                    addSpace(8);
                    any = true;
                }
                const ConfDoc& doc = lib_.docs[d];
                std::wstring title = widen(lib_.str(doc.title));
                Block& b = addText(title + L"    " + widen(lib_.str(doc.year)), 17, Role::Faint, 1.5f);
                Action a;
                a.kind = Action::Conf;
                a.a = int(doc.secStart);
                a.b = 1;
                linkRange(b, 0, title.size(), a, g == 2 ? Role::Soft : Role::Ink);
                addSpace(8);
            }
            if (any) addSpace(16);
        }
        return;
    }
    const ConfDoc& doc = lib_.docs[confDoc_];
    {
        std::wstring back = trw("All confessions", "Alle belydenisskrifte");
        Block& b = addText(back, 12.5f, Role::Faint);
        Action a;
        a.kind = Action::Conf;
        a.a = -1;
        linkRange(b, 0, back.size(), a, Role::Faint);
    }
    addSpace(8);
    addText(widen(lib_.str(doc.title)), 23, Role::Ink, 1.25f);
    addText(widen(lib_.str(doc.year)), 13, Role::Faint);
    addSpace(18);
    uint32_t lastGroup = 0;
    for (uint32_t si = doc.secStart; si < doc.secStart + doc.secCount; ++si) {
        const ConfSection& s = lib_.secs[si];
        if (s.group && s.group != lastGroup) {
            lastGroup = s.group;
            addSpace(10);
            addText(widen(lib_.str(s.group)), 18, Role::Ink, 1.35f);
            addSpace(8);
        }
        bool selected = int(si) == confSection_;
        std::wstring label = widen(lib_.str(s.label));
        std::wstring title = widen(lib_.str(s.title));
        if (!label.empty() || !title.empty()) {
            std::wstring head = label + (title.empty() ? L"" : (label.empty() ? L"" : L"   ") + title);
            Block& b = addText(head, 13.5f, Role::Faint);
            b.slot = selected ? -2 : -1;
            Action a;
            a.kind = Action::Conf;
            a.a = int(si);
            linkRange(b, 0, label.empty() ? head.size() : label.size(), a);
            addSpace(3);
        }
        if (*lib_.str(s.question)) { addText(widen(lib_.str(s.question)), 15.5f, Role::Ink, 1.5f); addSpace(3); }
        std::wstring body = widen(lib_.str(s.text));
        Block& tb = addText(body, 15.5f, Role::Soft, 1.55f);
        for (size_t i = 0; i < body.size(); ++i) {
            if (body[i] != L'[') continue;
            size_t e = body.find(L']', i);
            if (e == std::wstring::npos || e - i > 4) continue;
            tb.tints.push_back(Block::Tint{uint32_t(i), uint32_t(e - i + 1), Role::Rubric, Face::Body, 10.5f});
            i = e;
        }
        if (selected && s.proofCount) {
            addSpace(6);
            lib_.canon.shift = lib_.shift(primary());
            Block& pb = addText(L"", 13.5f, Role::Faint, 1.6f);
            std::wstring text;
            for (uint32_t pi = s.proofStart; pi < s.proofStart + s.proofCount; ++pi) {
                const ConfProof& p = lib_.proofs[pi];
                if (!text.empty()) text += L"\n";
                if (p.id) {
                    size_t st = text.size();
                    text += std::to_wstring(p.id) + L"  ";
                    pb.tints.push_back(Block::Tint{uint32_t(st), uint32_t(text.size() - st), Role::Rubric, Face::Body, 0});
                }
                for (uint32_t ri = p.refStart; ri < p.refStart + p.refCount; ++ri) {
                    Span sp{lib_.refs[ri].a, lib_.refs[ri].b};
                    std::wstring ref = widen(formatSpan(c, sp, RefStyle::Abbrev, lang_));
                    if (ri > p.refStart) text += L";  ";
                    Action a;
                    a.kind = Action::Go;
                    a.a = sp.a;
                    a.b = sp.b;
                    pb.links.push_back(Block::Link{uint32_t(text.size()), uint32_t(ref.size()), a});
                    pb.tints.push_back(Block::Tint{uint32_t(text.size()), uint32_t(ref.size()), Role::Soft, Face::Body, 0});
                    text += ref;
                }
            }
            pb.text = text;
            lib_.canon.shift = keep;
        }
        addSpace(16);
    }
    addSpace(40);
}

Block& App::addProse(const std::string& text, float size, Role role, int book) {
    Block& b = addText(widen(text), size, role, 1.55f);
    std::string_view view = text;
    for (const TextRef& r : findRefs(lib_.canon, text, book)) {
        Action a;
        a.kind = Action::Go;
        a.a = r.span.a;
        a.b = r.span.b;
        size_t start = widen(view.substr(0, r.start)).size();
        size_t len = widen(view.substr(r.start, r.length)).size();
        b.links.push_back(Block::Link{uint32_t(start), uint32_t(len), a});
        b.tints.push_back(Block::Tint{uint32_t(start), uint32_t(len), Role::Rubric, Face::Body, 0});
    }
    return b;
}

void App::buildBookDoc() {
    const Canon& c = lib_.canon;
    int book = std::clamp(paneBook_, 0, kBooks - 1);
    const BookIntro& bi = intros_.book(book);
    addText(widen(bookName(book, lang_)), 26, Role::Ink, 1.2f);
    addSpace(16);
    if (!bi.present) {
        addText(trw("No introduction has been written for this book.", "Daar is nog geen inleiding vir hierdie boek nie."), 15, Role::Faint);
        return;
    }
    auto field = [&](const wchar_t* label, const std::string& text) {
        addText(label, 12.5f, Role::Rubric).style.tracking = 0.6f;
        addSpace(4);
        addProse(text, 15.0f, Role::Soft, book);
        addSpace(16);
    };
    field(tr("Author", "Skrywer"), bi.author);
    field(tr("Date", "Datum"), bi.date);
    field(tr("Theme", "Tema"), bi.theme);
    field(tr("Purpose", "Doel"), bi.purpose);
    addText(trw("Outline", "Indeling"), 12.5f, Role::Rubric).style.tracking = 0.6f;
    addSpace(6);
    const uint8_t* keep = lib_.canon.shift;
    lib_.canon.shift = nullptr;
    for (const BookIntro::Part& part : bi.outline) {
        Block& b = addText(widen(part.title), 15.0f, Role::Soft, 1.5f);
        b.label = widen(formatSpanShort(c, part.span, book, -1, lang_));
        if (b.label.empty()) b.label = L"1";
        b.indent = 128;
        b.act.kind = Action::Go;
        b.act.a = part.span.a;
        b.act.b = part.span.a;
        addSpace(5);
    }
    lib_.canon.shift = keep;
    addSpace(14);
    addText(trw("Synopsis", "Oorsig"), 12.5f, Role::Rubric).style.tracking = 0.6f;
    addSpace(6);
    for (const std::string& para : bi.synopsis) {
        addProse(para, 15.5f, Role::Soft, book);
        addSpace(12);
    }
    addSpace(40);
}

void App::buildDoc() {
    doc_.blocks.clear();
    doc_.inter.clear();
    rowCache_.clear();
    switch (mode_) {
        case PaneMode::Verse: buildVerseDoc(); break;
        case PaneMode::Word: buildWordDoc(); break;
        case PaneMode::Search: buildSearchDoc(); break;
        case PaneMode::Conf: buildConfDoc(); break;
        case PaneMode::Book: buildBookDoc(); break;
        case PaneMode::Sections: buildSectionsDoc(); break;
        case PaneMode::Place: buildPlaceDoc(); break;
        case PaneMode::Journeys: buildJourneysDoc(); break;
        case PaneMode::Readings: buildReadingsDoc(); break;
        case PaneMode::Today: buildTodayDoc(); break;
    }
    docDirty_ = false;
    doc_.width = -1;
}

void App::layoutDoc() {
    float w = geo_.pane.w - 2 * kPad;
    if (std::fabs(w - doc_.width) < 0.5f && !noteEdit_.dirty) return;
    doc_.width = w;
    float y = 0;
    float target = -1;
    for (Block& b : doc_.blocks) {
        b.y = y;
        switch (b.type) {
            case Block::Text: {
                b.layout = g_.layout(b.text, b.style, w - b.indent);
                if (!b.label.empty()) {
                    TextStyle ls = b.style;
                    ls.nowrap = true;
                    b.labelLayout = g_.layout(b.label, ls, std::max(10.0f, b.indent - 8));
                }
                for (const Block::Tint& t : b.tints) {
                    g_.tint(b.layout, t.start, t.len, t.role);
                    if (t.face != Face::Body) g_.face(b.layout, t.start, t.len, t.face);
                    if (t.size > 0) g_.size(b.layout, t.start, t.len, t.size);
                }
                b.h = g_.layoutHeight(b.layout);
                if (b.slot == -2) target = y;
                break;
            }
            case Block::Interlinear: {
                float x = 0, yy = 0, rowH = 0;
                for (InterWord& iw : doc_.inter) {
                    if (x + iw.w > w && x > 0) { x = 0; yy += rowH + 8; rowH = 0; }
                    iw.x = interRtl_ ? w - x - iw.w : x;
                    iw.y = yy;
                    x += iw.w;
                    rowH = std::max(rowH, iw.h);
                }
                b.h = yy + rowH;
                break;
            }
            case Block::Rows: b.h = b.rowCount * b.rowH; break;
            case Block::Editor: {
                TextStyle es;
                es.size = 15.0f;
                es.leading = 1.5f;
                noteEdit_.ensure(g_, es, w - 24);
                b.h = std::max(g_.layoutHeight(noteEdit_.layout), 15.0f * 1.5f * 3) + 20;
                break;
            }
            default: break;
        }
        y += b.h;
    }
    doc_.height = y;
    if (target >= 0 && scrollToBlockY_ < 0) {
        if (scrollToBlockY_ < -1.5f) doc_.scroll.target = std::max(0.0f, target - 40);
        else doc_.scroll.snap(std::max(0.0f, target - 40));
        scrollToBlockY_ = target;
    }
}

void App::drawInterlinear(Block& b, float x, float y) {
    const Theme& t = theme_;
    for (size_t i = 0; i < doc_.inter.size(); ++i) {
        InterWord& iw = doc_.inter[i];
        float wx = x + iw.x, wy = y + iw.y;
        bool hot = paneHoverInter_ == int(i);
        if (hot) g_.fillRound(Rect{wx, wy, iw.w - 4, iw.h}, 3, t.wash);
        float cx = wx + 6;
        float inner = iw.w - 16;
        auto put = [&](const Layout& l, float dy, const Color& col) {
            float lw = g_.layoutWidth(l);
            g_.text(l, interRtl_ ? cx + inner - lw : cx, wy + dy, col);
        };
        put(iw.word, 2, t.ink);
        g_.fill(Rect{wx + 6, wy + 36, iw.w - 16, 1}, hot ? t.rubric : t.rule);
        put(iw.translit, 43, t.faint);
        put(iw.gloss, 58, t.ink);
        put(iw.morph, 77, withAlpha(t.faint, 0.8f));
    }
    (void)b;
}

struct BarSlot {
    int book;
    float x, w;
};

static std::vector<BarSlot> barSlots(const Shelf& shelf, const SearchResult& r, float w) {
    bool old = false, young = false;
    for (int k = 0; k < kBooks; ++k)
        if (r.perBook[k]) {
            if (k < 39) old = true;
            else if (k < 66) young = true;
            else old = young = true;
        }
    bool narrow = r.original && old != young;
    std::vector<std::pair<int, int>> order;
    int groups = 0;
    for (size_t g = 0; g < shelf.groups.size(); ++g) {
        bool any = false;
        for (int k = 0; k < shelf.groups[g].count; ++k) {
            int book = shelf.books[shelf.groups[g].first + k];
            if (narrow && (book >= 66 || (book < 39) != old)) continue;
            order.push_back({book, groups});
            any = true;
        }
        if (any) ++groups;
    }
    groups = std::max(1, groups);
    const float gap = 12;
    float slotW = (w - gap * float(groups - 1)) / float(std::max<size_t>(1, order.size()));
    std::vector<BarSlot> out;
    for (size_t i = 0; i < order.size(); ++i) out.push_back(BarSlot{order[i].first, float(i) * slotW + float(order[i].second) * gap, slotW});
    return out;
}

void App::drawBars(Block& b, float x, float y, float w) {
    const Theme& t = theme_;
    const SearchResult& r = mode_ == PaneMode::Word ? wordOcc_ : mode_ == PaneMode::Place ? map_.occ : result_;
    int maxC = 1;
    for (int k = 0; k < kBooks; ++k) maxC = std::max(maxC, r.perBook[k]);
    float base = y + (b.h > 80 ? 68.0f : 46.0f), tall = b.h > 80 ? 62.0f : 40.0f;
    std::vector<BarSlot> slots = barSlots(shelf_, r, w);
    for (const BarSlot& bs : slots) {
        int k = bs.book;
        float bx = x + bs.x, slotW = bs.w;
        int n = r.perBook[k];
        bool hot = paneHoverBar_ == k, sel = bookFilter_ == k;
        if (n) {
            float h = 3 + tall * std::sqrt(float(n) / float(maxC));
            g_.fill(Rect{bx + 0.5f, base - h, std::max(1.5f, slotW - 1.5f), h}, (hot || sel) ? t.rubric : (bookFilter_ >= 0 ? withAlpha(t.faint, 0.45f) : t.faint));
        } else g_.fill(Rect{bx + 0.5f, base - 1, std::max(1.5f, slotW - 1.5f), 1}, t.rule);
    }
    int show = paneHoverBar_ >= 0 ? paneHoverBar_ : bookFilter_;
    TextStyle s;
    s.size = 12;
    s.nowrap = true;
    if (show >= 0) {
        std::wstring label = widen(bookName(show, lang_)) + L"   " + std::to_wstring(r.perBook[show]);
        g_.label(label, s, x, base + 6, w, t.soft);
    } else {
        g_.label(widen(bookName(slots.empty() ? 0 : slots.front().book, lang_)), s, x, base + 6, 140, withAlpha(t.faint, 0.8f));
        TextStyle rs = s;
        rs.right = true;
        g_.label(widen(bookName(slots.empty() ? 65 : slots.back().book, lang_)), rs, x + w - 140, base + 6, 140, withAlpha(t.faint, 0.8f));
    }
}

void App::drawRowsBlock(Block& b, float x, float y, float w, float clipTop, float clipBottom) {
    const Theme& t = theme_;
    const Canon& c = lib_.canon;
    bool placeMode = mode_ == PaneMode::Place;
    const SearchResult& r = mode_ == PaneMode::Word ? wordOcc_ : placeMode ? map_.occ : result_;
    const std::vector<int>& rows = mode_ == PaneMode::Word ? wordRows_ : placeMode ? map_.occRows : resultRows_;
    int first = std::max(0, int(std::floor((clipTop - y) / b.rowH)));
    int last = std::min(b.rowCount - 1, int(std::floor((clipBottom - y) / b.rowH)));
    TextStyle rs;
    rs.size = 13.0f;
    rs.nowrap = true;
    TextStyle ts;
    ts.size = 14.5f;
    ts.nowrap = true;
    TextStyle ls = ts;
    ls.right = true;
    float textX = x + kRefW;
    float textW = w - kRefW;
    for (int i = first; i <= last; ++i) {
        if (i < 0 || i >= int(rows.size())) continue;
        int ri = rows[i];
        int slot = int(r.slots[ri]);
        float ry = y + i * b.rowH;
        auto& cache = rowCache_[i];
        float keyX = textX + textW * 0.40f;
        if (mode_ == PaneMode::Word) {
            if (!cache[0]) {
                int V = c.verseCount();
                std::wstring ref = slot < V ? widen(formatRef(c, c.ref(slot), RefStyle::Abbrev, lang_)) : widen(formatRef(c, c.chapterRef(slot - V), RefStyle::Abbrev, lang_)) + L" " + trw("title", "opskrif");
                cache[0] = g_.layout(ref, rs, 200);
                Arr<uint8_t> ps = r.positions(ri);
                Arr<OrigWord> ws = lib_.words(slot);
                std::string surf;
                if (!ps.empty() && ps[0] < ws.n)
                    for (const char* q = lib_.str(ws[ps[0]].text); *q; ++q) if (*q != '/') surf += *q;
                TextStyle os = ts;
                os.size = lib_.slotIsOT(slot) ? 19.0f : 18.0f;
                os.right = true;
                cache[1] = g_.layout(widen(surf), os, 200);
                int tagged = lib_.taggedTranslation();
                int source = tagged >= 0 ? tagged : primary();
                std::string_view stored = lib_.text(source, slot);
                Marked m = decodeMarked(stored, true);
                uint32_t ks = 0, ke = 0;
                if (tagged >= 0 && slot < V && wordLex_ >= 0) {
                    uint16_t num = uint16_t(atoi(lib_.lexicon()[wordLex_].key + 1));
                    for (const TagSpan& sp : lib_.tags(slot)) {
                        bool has = false;
                        for (uint16_t n : lib_.tagNums(sp)) has = has || n == num;
                        if (!has) continue;
                        ks = m.at[sp.start];
                        ke = m.at[std::min<size_t>(sp.start + sp.len, stored.size())];
                        break;
                    }
                }
                std::wstring text = m.text;
                size_t room = size_t(std::max(20.0f, w / 7.2f));
                size_t from = 0;
                if (ke > ks && ke > room * 2 / 3) {
                    size_t want = ks > room / 3 ? ks - room / 3 : 0;
                    size_t spc = want ? text.find(L' ', want) : std::wstring::npos;
                    from = spc != std::wstring::npos && spc < ks ? spc + 1 : want;
                }
                std::wstring shown = text.substr(from);
                if (shown.size() > room) {
                    size_t spc = shown.rfind(L' ', room);
                    shown = shown.substr(0, spc == std::wstring::npos ? room : spc) + L"\x2026";
                }
                size_t lead = 0;
                if (from) { shown = L"\x2026 " + shown; lead = 2; }
                TextStyle es = ts;
                es.size = 14.5f;
                cache[2] = g_.layout(shown, es, 4000);
                if (ke > ks && ks >= from) {
                    size_t at = ks - from + lead;
                    if (at < shown.size()) g_.tint(cache[2], uint32_t(at), uint32_t(std::min<size_t>(ke - ks, shown.size() - at)), Role::Ink);
                }
            }
            bool over = paneHoverRow_ == i;
            if (over) {
                g_.fill(Rect{x - 12, ry, w + 24, b.rowH - 2}, withAlpha(t.wash, 0.7f));
                g_.fill(Rect{x - 12, ry, 3, b.rowH - 2}, t.rubric);
            }
            g_.text(cache[0], x, ry + 8, t.rubric);
            g_.text(cache[1], x + w - 200, ry + 4, t.ink);
            g_.pushClip(Rect{x, ry, w, b.rowH});
            g_.text(cache[2], x, ry + 32, t.faint);
            g_.popClip();
            g_.fill(Rect{x, ry + b.rowH - 1, w, 1}, withAlpha(t.rule, 0.7f));
            continue;
        }
        if (!cache[0]) {
            int V = c.verseCount();
            std::wstring ref = slot < V ? widen(formatRef(c, c.ref(slot), RefStyle::Abbrev, lang_)) : widen(formatRef(c, c.chapterRef(slot - V), RefStyle::Abbrev, lang_)) + L" " + trw("title", "opskrif");
            cache[0] = g_.layout(ref, rs, kRefW - 8);
            Arr<uint8_t> ps = r.positions(ri);
            if (r.original) {
                Arr<OrigWord> ws = lib_.words(slot);
                std::string surf;
                if (!ps.empty() && ps[0] < ws.n)
                    for (const char* p = lib_.str(ws[ps[0]].text); *p; ++p) if (*p != '/') surf += *p;
                TextStyle os = ts;
                os.size = lib_.slotIsOT(slot) ? 17.0f : 16.5f;
                cache[1] = g_.layout(widen(surf), os, 200);
                std::wstring verse = versePlain(primary() == kOriginal ? lib_.taggedTranslation() : primary(), slot);
                if (verse.size() == 1 && verse[0] == wchar_t(mark::Joined)) verse.clear();
                float formW = std::max(96.0f, g_.layoutWidth(cache[1]) + 14);
                size_t room = size_t(std::max(2.0f, (textW - formW - 4) / 7.3f));
                if (verse.size() > room) {
                    size_t spc = verse.rfind(L' ', room);
                    verse = spc == std::wstring::npos ? std::wstring() : verse.substr(0, spc);
                }
                cache[2] = g_.layout(verse, ts, 4000);
            } else {
                std::string_view stored = lib_.text(r.translation, slot);
                Marked m = decodeMarked(stored, true);
                uint32_t ks = 0, ke = 0;
                int want = ps.empty() ? -1 : int(ps[0]);
                int lastWant = want;
                for (size_t q = 1; q < ps.n; ++q) { if (int(ps[q]) == lastWant + 1) lastWant = int(ps[q]); else break; }
                int idx = 0;
                tokenize(stored, [&](std::string_view, uint32_t bs, uint32_t be) {
                    if (idx == want) ks = m.at[bs];
                    if (idx >= want && idx <= lastWant) ke = m.at[be];
                    ++idx;
                });
                std::wstring left = m.text.substr(0, ks), key = m.text.substr(ks, ke - ks), right = m.text.substr(ke);
                const float charW = 7.3f;
                size_t maxLeft = size_t(std::max(4.0f, (keyX - textX - 8) / charW));
                if (left.size() > maxLeft) {
                    size_t cut = left.size() - maxLeft;
                    size_t spc = left.find(L' ', cut);
                    left = spc == std::wstring::npos ? std::wstring() : left.substr(spc + 1);
                }
                cache[1] = g_.layout(left, ls, keyX - textX - 2);
                cache[2] = g_.layout(key, ts, 600);
                float kw0 = g_.layoutWidth(cache[2]);
                size_t maxRight = size_t(std::max(2.0f, (textX + textW - keyX - kw0 - 4) / charW));
                if (right.size() > maxRight) {
                    size_t spc = right.rfind(L' ', maxRight);
                    right = spc == std::wstring::npos ? std::wstring() : right.substr(0, spc);
                }
                cache[3] = g_.layout(right, ts, 4000);
            }
        }
        bool hot = paneHoverRow_ == i;
        if (hot) g_.fill(Rect{x - 8, ry, w + 16, b.rowH}, withAlpha(t.wash, 0.7f));
        g_.text(cache[0], x, ry + 6, hot ? t.rubric : mix(t.rubric, t.raised, 0.25f));
        if (r.original) {
            g_.text(cache[1], textX, ry + 2, t.ink);
            float fw = std::max(96.0f, g_.layoutWidth(cache[1]) + 14);
            g_.pushClip(Rect{textX + fw, ry, textW - fw, b.rowH});
            g_.text(cache[2], textX + fw, ry + 4, t.faint);
            g_.popClip();
        } else {
            g_.pushClip(Rect{textX, ry, keyX - textX, b.rowH});
            g_.text(cache[1], textX, ry + 4, t.faint);
            g_.popClip();
            float kw = g_.layoutWidth(cache[2]);
            g_.text(cache[2], keyX, ry + 4, t.ink);
            g_.pushClip(Rect{keyX + kw, ry, textX + textW - keyX - kw, b.rowH});
            g_.text(cache[3], keyX + kw, ry + 4, t.faint);
            g_.popClip();
        }
    }
}

void App::drawPane() {
    if (paneT_.v < 0.004f) return;
    const Theme& t = theme_;
    if (docDirty_) buildDoc();
    Rect p = geo_.pane;
    float top = p.y;
    float lead = prefs_.classic ? 0.0f : -12.0f;
    kPaneTop = top + (prefs_.classic ? 60.0f : 50.0f);
    if (prefs_.classic) {
        g_.fill(Rect{p.x, top, p.w + 4, p.h}, t.raised);
        bevel(Rect{p.x + 4, top + 50, p.w - 8, p.h - 50}, Bevel::Field);
        titleBar(Rect{p.x + 4, top + 2, p.w - 8, 18}, trw("Study", "Studie"));
        Rect close{p.r() - 22, top + 4, 16, 14};
        bevel(close, Bevel::Raised);
        g_.line(close.x + 4.5f, close.y + 3.5f, close.x + 11.5f, close.y + 10.5f, t.ink, 1.7f);
        g_.line(close.x + 11.5f, close.y + 3.5f, close.x + 4.5f, close.y + 10.5f, t.ink, 1.7f);
    } else {
        g_.fill(Rect{p.x, top, p.w + 4, p.h}, t.raised);
        g_.line(p.x + 0.5f, top, p.x + 0.5f, p.b(), t.rule, 1);
    }
    layoutDoc();
    float x = p.x + kPad, w = p.w - 2 * kPad;
    std::vector<PaneMode> tabs = paneTabs();
    TextStyle tabS;
    tabS.size = prefs_.classic ? 11.5f : 13.5f;
    tabS.nowrap = true;
    float tx = prefs_.classic ? p.x + 14 : x;
    for (PaneMode pm : tabs) {
        int i = int(pm);
        auto l = g_.layout(paneTabName(pm), tabS, 200);
        float tw = g_.layoutWidth(l);
        bool on = mode_ == pm;
        if (prefs_.classic) bevel(Rect{tx - 8, top + (on ? 24.0f : 27.0f), tw + 16, on ? 27.0f : 23.0f}, Bevel::Raised);
        g_.text(l, tx, top + (prefs_.classic ? 31.0f : 22.0f + lead), on || prefs_.classic ? t.ink : (paneHoverTab_ == i ? t.soft : t.faint));
        if (on && !prefs_.classic) g_.fill(Rect{tx, top + 44 + lead, tw, 1.5f}, t.rubric);
        tx += tw + (prefs_.classic ? 16.0f : 22.0f);
    }
    if (!prefs_.classic) {
        TextStyle cs;
        cs.size = 20;
        cs.nowrap = true;
        g_.label(L"×", cs, p.x + p.w - kPad - 12, top + 15 + lead, 30, paneHoverTab_ == 99 ? t.ink : t.faint);
    }
    if (!prefs_.classic) g_.line(x, kPaneTop - 6.5f, x + w, kPaneTop - 6.5f, t.rule, 1);
    Rect clipR{p.x + 6, kPaneTop - (prefs_.classic ? 8.0f : 0.0f), p.w - 12 - (prefs_.classic ? 16.0f : 0.0f), p.b() - kPaneTop + (prefs_.classic ? 6.0f : 0.0f)};
    float viewH = clipR.h;
    float maxScroll = std::max(0.0f, doc_.height - viewH + 30);
    doc_.scroll.target = std::clamp(doc_.scroll.target, 0.0f, maxScroll);
    doc_.scroll.v = std::clamp(doc_.scroll.v, -40.0f, maxScroll + 40);
    g_.pushClip(clipR);
    float oy = kPaneTop + 20 - doc_.scroll.v;
    for (size_t bi = 0; bi < doc_.blocks.size(); ++bi) {
        Block& b = doc_.blocks[bi];
        float by = oy + b.y;
        if (by + b.h < kPaneTop - 20 || by > p.b() + 20) continue;
        switch (b.type) {
            case Block::Text: {
                if (b.slot == -2) g_.fill(Rect{x - 12, by + 3, 1.5f, b.h - 4}, t.rubric);
                if (b.labelLayout) {
                    bool hot = paneHoverBlock_ == int(bi) && paneHoverLink_ == -2;
                    g_.text(b.labelLayout, x, by, t.rubric);
                    if (hot) g_.fill(Rect{x, by + b.style.size * b.style.leading - 3.5f, g_.layoutWidth(b.labelLayout), 1}, t.rubric);
                }
                if (paneHoverBlock_ == int(bi) && paneHoverLink_ >= 0 && paneHoverLink_ < int(b.links.size())) {
                    const Block::Link& lk = b.links[paneHoverLink_];
                    for (const Rect& q : g_.rangeRects(b.layout, lk.start, lk.len)) g_.fill(Rect{x + b.indent + q.x, by + q.y + q.h - 3.5f, q.w, 1}, t.rubric);
                }
                g_.text(b.layout, x + b.indent, by, g_.role(b.role));
                break;
            }
            case Block::Rule: g_.line(x, by + 0.5f, x + w, by + 0.5f, t.rule, 1); break;
            case Block::Swatch: g_.fill(Rect{x, by, 34, 3}, b.color); break;
            case Block::Interlinear: drawInterlinear(b, x, by); break;
            case Block::Bars: drawBars(b, x, by, w); break;
            case Block::Renderings: {
                TextStyle ls;
                ls.size = 15;
                ls.nowrap = true;
                TextStyle ns = ls;
                ns.size = 13;
                ns.right = true;
                float most = renderings_.empty() ? 1.0f : float(std::max(1, renderings_.front().second));
                float nameW = std::min(180.0f, w * 0.45f), barW = w - nameW - 52;
                for (int i = 0; i < b.rowCount && i < int(renderings_.size()); ++i) {
                    float ry = by + i * b.rowH;
                    g_.pushClip(Rect{x, ry, nameW - 8, b.rowH});
                    g_.label(renderings_[i].first, ls, x, ry + 2, 600, i == 0 ? t.ink : t.soft);
                    g_.popClip();
                    float len = std::max(3.0f, barW * float(renderings_[i].second) / most);
                    PathData bar;
                    bar.begin(x + nameW, ry + 9, true);
                    bar.line(x + nameW + len, ry + 9);
                    bar.line(x + nameW + std::max(0.0f, len - 4), ry + 16);
                    bar.line(x + nameW, ry + 16);
                    bar.end(true);
                    g_.fillGeometry(g_.geometry(bar), i == 0 ? t.rubric : withAlpha(t.faint, 0.6f));
                    g_.label(std::to_wstring(renderings_[i].second), ns, x + w - 60, ry + 4, 60, t.faint);
                }
                break;
            }
            case Block::Rows: drawRowsBlock(b, x, by, w, kPaneTop, p.b()); break;
            case Block::Editor: {
                Rect box{x, by, w, b.h - 6};
                g_.fill(box, withAlpha(t.paper, 0.75f));
                g_.stroke(box, noteFocus_ ? withAlpha(t.rubric, 0.7f) : t.rule);
                if (noteEdit_.text.empty() && !noteFocus_) {
                    TextStyle hs;
                    hs.size = 15;
                    g_.label(trw("Write a note on this verse", "Skryf 'n aantekening by hierdie vers"), hs, x + 12, by + 10, w - 24, withAlpha(t.faint, 0.8f));
                }
                noteEdit_.draw(g_, x + 12, by + 10, t, noteFocus_, time_);
                break;
            }
            default: break;
        }
    }
    g_.popClip();
    if (prefs_.classic) scrollBar(paneBar(), maxScroll > 1 ? doc_.scroll.v / maxScroll : 0.0f, std::min(1.0f, viewH / (doc_.height + 30)));
    else if (maxScroll > 1) {
        float trackH = viewH - 16;
        float thumbH = std::max(28.0f, trackH * viewH / (doc_.height + 30));
        float ty = kPaneTop + 8 + (trackH - thumbH) * (doc_.scroll.v / maxScroll);
        g_.fill(Rect{p.x + p.w - 7, ty, 2, thumbH}, withAlpha(t.faint, 0.45f));
    }
}

Action App::paneHit(float x, float y, bool click) {
    Action none;
    Rect p = geo_.pane;
    paneHoverBlock_ = paneHoverLink_ = paneHoverRow_ = paneHoverInter_ = paneHoverBar_ = -1;
    paneHoverTab_ = -1;
    if (!paneOpen_ || x < p.x) return none;
    float px = p.x + kPad, w = p.w - 2 * kPad;
    if (y < kPaneTop) {
        std::vector<PaneMode> tabs = paneTabs();
        TextStyle tabS;
        tabS.size = prefs_.classic ? 11.5f : 13.5f;
        tabS.nowrap = true;
        float tx = prefs_.classic ? p.x + 14 : px;
        if (prefs_.classic && x >= p.r() - 24 && y >= p.y && y < p.y + 22) {
            paneHoverTab_ = 99;
            Action a;
            a.kind = Action::Command;
            a.s = "closepane";
            return a;
        }
        for (PaneMode pm : tabs) {
            int i = int(pm);
            float tw = g_.layoutWidth(g_.layout(paneTabName(pm), tabS, 200));
            if (x >= tx - 8 && x < tx + tw + 12 && y > p.y + (prefs_.classic ? 22 : 0) && y < p.y + (prefs_.classic ? 52 : 40)) {
                paneHoverTab_ = i;
                Action a;
                a.kind = Action::Mode;
                a.a = i;
                return a;
            }
            tx += tw + (prefs_.classic ? 16.0f : 22.0f);
        }
        if (!prefs_.classic && x > p.x + p.w - kPad - 24 && y > p.y && y < p.y + 40) {
            paneHoverTab_ = 99;
            Action a;
            a.kind = Action::Command;
            a.s = "closepane";
            return a;
        }
        return none;
    }
    float oy = kPaneTop + 20 - doc_.scroll.v;
    for (size_t bi = 0; bi < doc_.blocks.size(); ++bi) {
        Block& b = doc_.blocks[bi];
        float by = oy + b.y;
        if (y < by || y >= by + b.h) continue;
        switch (b.type) {
            case Block::Text: {
                if (!b.label.empty() && x >= px && x < px + b.indent - 8 && y < by + b.style.size * b.style.leading) {
                    paneHoverBlock_ = int(bi);
                    paneHoverLink_ = -2;
                    return b.act;
                }
                if (!b.layout || b.links.empty()) return none;
                bool inside = false;
                int pos = g_.hitTest(b.layout, x - px - b.indent, y - by, &inside);
                if (!inside) return none;
                for (size_t li = 0; li < b.links.size(); ++li)
                    if (uint32_t(pos) >= b.links[li].start && uint32_t(pos) < b.links[li].start + b.links[li].len) {
                        paneHoverBlock_ = int(bi);
                        paneHoverLink_ = int(li);
                        return b.links[li].act;
                    }
                return none;
            }
            case Block::Interlinear: {
                for (size_t i = 0; i < doc_.inter.size(); ++i) {
                    InterWord& iw = doc_.inter[i];
                    if (x >= px + iw.x && x < px + iw.x + iw.w && y >= by + iw.y && y < by + iw.y + iw.h) {
                        paneHoverInter_ = int(i);
                        Arr<OrigWord> ws = lib_.words(b.slot);
                        Action a;
                        a.kind = Action::Word;
                        a.a = (size_t(iw.index) < ws.n && ws[iw.index].lex != kNone) ? int(ws[iw.index].lex) : -1;
                        a.b = b.slot;
                        a.c = iw.index;
                        return a;
                    }
                }
                return none;
            }
            case Block::Bars: {
                const SearchResult& r = mode_ == PaneMode::Word ? wordOcc_ : mode_ == PaneMode::Place ? map_.occ : result_;
                float rx = x - px;
                for (const BarSlot& bs : barSlots(shelf_, r, w)) {
                    if (rx < bs.x || rx >= bs.x + bs.w) continue;
                    paneHoverBar_ = bs.book;
                    Action a;
                    a.kind = Action::Book;
                    a.a = bs.book;
                    return a;
                }
                return none;
            }
            case Block::Rows: {
                int i = int((y - by) / b.rowH);
                bool placeMode = mode_ == PaneMode::Place;
                const std::vector<int>& rows = mode_ == PaneMode::Word ? wordRows_ : placeMode ? map_.occRows : resultRows_;
                const SearchResult& r = mode_ == PaneMode::Word ? wordOcc_ : placeMode ? map_.occ : result_;
                if (i >= 0 && i < int(rows.size())) {
                    paneHoverRow_ = i;
                    int slot = int(r.slots[rows[i]]);
                    int V = lib_.canon.verseCount();
                    Action a;
                    a.kind = Action::Go;
                    a.a = a.b = slot < V ? slot : int(lib_.canon.verseStart[slot - V]);
                    return a;
                }
                return none;
            }
            case Block::Editor: {
                if (click) {
                    noteFocus_ = true;
                    noteEdit_.click(g_, x - px - 12, y - by - 10, false);
                }
                Action a;
                a.kind = Action::Command;
                a.s = "note";
                return a;
            }
            default: return none;
        }
    }
    return none;
}

}
