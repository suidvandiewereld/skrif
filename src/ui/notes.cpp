#include "app.h"
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cwctype>

namespace skrif {

namespace {

constexpr int kHitClose = 1, kHitNew = 2, kHitReview = 3, kHitFind = 4, kHitHeld = 5, kHitMissed = 6, kHitBack = 7;
constexpr int kHitList = 1000, kHitLinked = 3000;
constexpr float kRowTop = 34.0f;

TextStyle style(float size, float leading = 1.4f, bool nowrap = false) {
    TextStyle s;
    s.size = size;
    s.leading = leading;
    s.nowrap = nowrap;
    return s;
}

std::wstring lowered(std::wstring s) {
    for (wchar_t& c : s) c = wchar_t(towlower(c));
    return s;
}

bool wordChar(wchar_t c) { return iswalnum(c) || c == L'\'' || c == L'’'; }

int wordCount(const std::vector<std::wstring>& lines) {
    int n = 0;
    for (const std::wstring& l : lines) {
        bool in = false;
        for (wchar_t c : l) {
            bool w = iswalnum(c) != 0;
            if (w && !in) ++n;
            in = w;
        }
    }
    return n;
}

}

void App::openNotes(int note, int line) {
    if (paletteOpen_) closePalette();
    if (set_.open) closeSettings();
    if (quiz_.open) closeQuiz();
    if (noteFocus_) { noteFocus_ = false; commitNote(); }
    wantPopover(Span(), 0, 0);
    NotesUI& u = notes_;
    u.open = true;
    u.t.target = 1;
    u.review = u.confirm = u.findFocus = u.drag = false;
    u.find.multiline = false;
    u.answer.multiline = true;
    notesFilter();
    if (note < 0 || note >= notebook_.count()) {
        note = u.cur >= 0 && u.cur < notebook_.count() ? u.cur : notebook_.find(widen(user_.get("notes.last", "")));
        if (note >= 0 && u.cur == note) { invalidate(); return; }
    }
    if (note < 0 && !u.shown.empty()) note = u.shown[0];
    if (note < 0) { notesNew(L""); return; }
    notesSelect(note, line);
}

void App::closeNotes() {
    NotesUI& u = notes_;
    notebook_.save();
    if (u.cur >= 0 && u.cur < notebook_.count()) user_.set("notes.last", narrow(notebook_.note(u.cur).title()));
    u.open = false;
    u.t.target = 0;
    u.review = u.confirm = u.findFocus = false;
    if (u.drag && host_) host_->capture(false);
    u.drag = false;
    if (u.touched) {
        builtZoom_ = 0;
        docDirty_ = true;
        u.touched = false;
    }
    wantPopover(Span(), 0, 0);
    invalidate();
}

void App::notesFilter() {
    NotesUI& u = notes_;
    u.shown.clear();
    std::vector<std::wstring> want;
    {
        std::wstring cur;
        for (wchar_t c : lowered(u.find.text)) {
            if (c == L' ') { if (!cur.empty()) want.push_back(cur); cur.clear(); }
            else cur += c;
        }
        if (!cur.empty()) want.push_back(cur);
    }
    for (int i = 0; i < notebook_.count(); ++i) {
        bool all = true;
        for (const std::wstring& w : want) {
            bool found = false;
            for (const std::wstring& l : notebook_.note(i).lines)
                if (lowered(l).find(w) != std::wstring::npos) { found = true; break; }
            all = all && found;
        }
        if (all) u.shown.push_back(i);
    }
    std::sort(u.shown.begin(), u.shown.end(), [&](int a, int b) { return lowered(notebook_.note(a).title()) < lowered(notebook_.note(b).title()); });
}

void App::notesSelect(int note, int line) {
    NotesUI& u = notes_;
    notebook_.save();
    u.changedAt = -1;
    u.cur = std::clamp(note, 0, notebook_.count() - 1);
    const Note& n = notebook_.note(u.cur);
    u.line = line >= 0 ? std::min(line, int(n.lines.size()) - 1) : 0;
    u.col = int(n.lines[u.line].size());
    u.aLine = u.line;
    u.aCol = u.col;
    u.undo.clear();
    u.redo.clear();
    u.editKind = 0;
    u.dirty = true;
    u.builtFor = -1;
    u.caretSet = false;
    u.contextRow = -1;
    u.wantX = -1;
    u.review = false;
    u.scroll.snap(0);
    u.follow = line > 0;
    u.caretAt = time_;
    invalidate();
}

void App::notesNew(const std::wstring& title) {
    NotesUI& u = notes_;
    int at = notebook_.create(title);
    u.find.set(L"");
    u.findFocus = false;
    notesFilter();
    notesSelect(at, 0);
}

void App::notesCite(Span sp) {
    NotesUI& u = notes_;
    if (!sp.valid() || u.cur < 0) return;
    Note& n = notebook_.note(u.cur);
    std::wstring ref;
    {
        ShiftGuard guard(lib_.canon);
        ref = widen(formatSpan(lib_.canon, sp, RefStyle::Abbrev));
    }
    notesSnap(0);
    u.line = int(n.lines.size()) - 1;
    if (!n.lines[u.line].empty() || u.line == 0) { n.lines.push_back(L""); ++u.line; }
    n.lines[u.line] = ref + L" ";
    u.col = int(n.lines[u.line].size());
    u.aLine = u.line;
    u.aCol = u.col;
    notesChanged();
}

bool App::notesStep(float dt) {
    NotesUI& u = notes_;
    bool moving = u.t.step(dt, 220);
    if (!u.open && u.t.v < 0.005f) return moving;
    moving |= u.scroll.step(dt, 190);
    moving |= u.listScroll.step(dt, 190);
    moving |= u.cx.step(dt, 900);
    moving |= u.cy.step(dt, 900);
    moving |= u.ch.step(dt, 900);
    moving |= u.card.step(dt, 160);
    if (prefs_.classic)
        for (Spring* s : {&u.t, &u.scroll, &u.listScroll, &u.cx, &u.cy, &u.ch, &u.card}) s->snap(s->target);
    if (u.open && u.changedAt >= 0 && time_ - u.changedAt > 1.2) {
        notebook_.save();
        u.changedAt = -1;
    }
    return moving || u.open;
}

void App::notesSnap(int kind) {
    NotesUI& u = notes_;
    if (u.cur < 0) return;
    if (kind == 0 || kind != u.editKind || time_ - u.editAt > 1.2 || u.undo.empty()) {
        u.undo.push_back(NoteSnap{notebook_.note(u.cur).lines, u.line, u.col});
        if (u.undo.size() > 300) u.undo.erase(u.undo.begin());
    }
    u.redo.clear();
    u.editKind = kind;
    u.editAt = time_;
}

void App::notesClamp() {
    NotesUI& u = notes_;
    const Note& n = notebook_.note(u.cur);
    int last = int(n.lines.size()) - 1;
    u.line = std::clamp(u.line, 0, last);
    u.aLine = std::clamp(u.aLine, 0, last);
    u.col = std::clamp(u.col, n.parsed[u.line].lead, std::max(n.parsed[u.line].lead, int(n.lines[u.line].size())));
    u.col = std::min(u.col, int(n.lines[u.line].size()));
    u.aCol = std::clamp(u.aCol, 0, int(n.lines[u.aLine].size()));
}

void App::notesChanged() {
    NotesUI& u = notes_;
    notebook_.changed(u.cur);
    notesClamp();
    u.dirty = true;
    u.touched = true;
    u.changedAt = time_;
    u.follow = true;
    u.caretAt = time_;
    u.contextRow = -1;
    u.wantX = -1;
    notesFilter();
    invalidate();
}

void App::notesMove(int line, int col, bool extend) {
    NotesUI& u = notes_;
    u.line = line;
    u.col = col;
    if (!extend) { u.aLine = line; u.aCol = col; }
    notesClamp();
    if (!extend) { u.aLine = u.line; u.aCol = u.col; }
    u.follow = true;
    u.caretAt = time_;
    u.editKind = 0;
    invalidate();
}

std::wstring App::notesSelection() {
    NotesUI& u = notes_;
    const Note& n = notebook_.note(u.cur);
    int l0 = u.line, c0 = u.col, l1 = u.aLine, c1 = u.aCol;
    if (l1 < l0 || (l1 == l0 && c1 < c0)) { std::swap(l0, l1); std::swap(c0, c1); }
    if (l0 == l1) return n.lines[l0].substr(size_t(c0), size_t(c1 - c0));
    std::wstring out = n.lines[l0].substr(size_t(c0));
    for (int l = l0 + 1; l < l1; ++l) out += L"\n" + n.lines[l];
    out += L"\n" + n.lines[l1].substr(0, size_t(c1));
    return out;
}

bool App::notesEraseSelection() {
    NotesUI& u = notes_;
    Note& n = notebook_.note(u.cur);
    int l0 = u.line, c0 = u.col, l1 = u.aLine, c1 = u.aCol;
    if (l0 == l1 && c0 == c1) return false;
    if (l1 < l0 || (l1 == l0 && c1 < c0)) { std::swap(l0, l1); std::swap(c0, c1); }
    n.lines[l0] = n.lines[l0].substr(0, size_t(c0)) + n.lines[l1].substr(size_t(c1));
    n.lines.erase(n.lines.begin() + l0 + 1, n.lines.begin() + l1 + 1);
    u.line = u.aLine = l0;
    u.col = u.aCol = c0;
    return true;
}

void App::notesInsert(const std::wstring& text) {
    NotesUI& u = notes_;
    Note& n = notebook_.note(u.cur);
    notesEraseSelection();
    std::vector<std::wstring> parts(1);
    for (wchar_t c : text) {
        if (c == L'\r') continue;
        if (c == L'\n') parts.emplace_back();
        else if (c == L'\t') parts.back() += L"  ";
        else if (c >= 32) parts.back() += c;
    }
    std::wstring tail = n.lines[u.line].substr(size_t(u.col));
    n.lines[u.line].erase(size_t(u.col));
    n.lines[u.line] += parts[0];
    for (size_t k = 1; k < parts.size(); ++k) n.lines.insert(n.lines.begin() + u.line + int(k), parts[k]);
    u.line += int(parts.size()) - 1;
    u.col = int(n.lines[u.line].size());
    n.lines[u.line] += tail;
    u.aLine = u.line;
    u.aCol = u.col;
}

void App::notesEnter() {
    NotesUI& u = notes_;
    Note& n = notebook_.note(u.cur);
    notesSnap(0);
    notesEraseSelection();
    const NoteLine p = n.parsed[u.line];
    std::wstring& cur = n.lines[u.line];
    size_t ws = 0;
    while (ws < cur.size() && cur[ws] == L' ') ++ws;
    bool listed = p.kind == LineKind::Bullet || p.kind == LineKind::Number || p.kind == LineKind::Premise;
    bool bare = int(cur.size()) <= p.lead;
    if (u.line > 0 && ws > 0 && ws == cur.size()) {
        cur.clear();
        u.col = u.aCol = 0;
        notesChanged();
        return;
    }
    if (u.line > 0 && bare && (listed || p.kind == LineKind::Conclusion || p.kind == LineKind::Quote)) {
        cur = listed || p.kind == LineKind::Quote || p.kind == LineKind::Conclusion ? cur.substr(0, ws) : std::wstring();
        if (listed && ws >= 2) cur = cur.substr(2);
        u.col = u.aCol = int(cur.size());
        notesChanged();
        return;
    }
    std::wstring prefix;
    if (u.line > 0 && u.col >= p.lead) {
        prefix = cur.substr(0, ws);
        if (p.kind == LineKind::Bullet) prefix += cur.substr(ws, 2);
        else if (p.kind == LineKind::Number) prefix += std::to_wstring(std::wcstol(p.marker.c_str(), nullptr, 10) + 1) + L". ";
        else if (p.kind == LineKind::Premise) prefix += p.marker.size() > 1 ? L"P" + std::to_wstring(std::wcstol(p.marker.c_str() + 1, nullptr, 10) + 1) + L". " : std::wstring(L"P. ");
        else if (p.kind == LineKind::Quote) prefix += L"> ";
    }
    std::wstring tail = cur.substr(size_t(u.col));
    cur.erase(size_t(u.col));
    n.lines.insert(n.lines.begin() + u.line + 1, prefix + tail);
    ++u.line;
    u.col = int(prefix.size());
    u.aLine = u.line;
    u.aCol = u.col;
    notesChanged();
}

void App::notesIndent(bool out) {
    NotesUI& u = notes_;
    Note& n = notebook_.note(u.cur);
    int l0 = std::max(1, std::min(u.line, u.aLine)), l1 = std::max(u.line, u.aLine);
    if (l1 < 1) return;
    notesSnap(0);
    for (int l = l0; l <= l1; ++l) {
        std::wstring& s = n.lines[l];
        int d = 0;
        if (out) {
            while (d < 2 && d < int(s.size()) && s[d] == L' ') ++d;
            s.erase(0, size_t(d));
            d = -d;
        } else {
            s.insert(0, L"  ");
            d = 2;
        }
        if (l == u.line) u.col = std::max(0, u.col + d);
        if (l == u.aLine) u.aCol = std::max(0, u.aCol + d);
    }
    notesChanged();
}

void App::notesBackspace(bool word) {
    NotesUI& u = notes_;
    Note& n = notebook_.note(u.cur);
    if (u.line != u.aLine || u.col != u.aCol) {
        notesSnap(0);
        notesEraseSelection();
        notesChanged();
        return;
    }
    const NoteLine& p = n.parsed[u.line];
    std::wstring& cur = n.lines[u.line];
    if (u.col <= p.lead && p.lead > 0) {
        notesSnap(0);
        size_t ws = 0;
        while (ws < cur.size() && cur[ws] == L' ') ++ws;
        if (int(ws) < p.lead) cur.erase(ws, size_t(p.lead) - ws);
        else cur.erase(0, std::min<size_t>(2, ws));
        u.col = u.aCol = std::min(int(ws), int(cur.size()));
        notesChanged();
        u.col = u.aCol = n.parsed[u.line].lead;
        return;
    }
    if (u.col == 0) {
        if (u.line == 0) return;
        notesSnap(0);
        int at = int(n.lines[u.line - 1].size());
        n.lines[u.line - 1] += cur;
        n.lines.erase(n.lines.begin() + u.line);
        --u.line;
        u.col = u.aCol = at;
        u.aLine = u.line;
        notesChanged();
        return;
    }
    notesSnap(2);
    int from = u.col - 1;
    if (word) {
        while (from > p.lead && cur[from] == L' ') --from;
        while (from > p.lead && wordChar(cur[from - 1])) --from;
    } else if (from > 0 && cur[from] >= 0xDC00 && cur[from] <= 0xDFFF) --from;
    cur.erase(size_t(from), size_t(u.col - from));
    u.col = u.aCol = from;
    notesChanged();
}

void App::notesVertical(int dir, bool extend, float distance) {
    NotesUI& u = notes_;
    if (u.rows.empty() || u.line >= int(u.rows.size())) return;
    const NoteRowUI& row = u.rows[u.line];
    Caret c = g_.caret(row.layout, uint32_t(std::max(0, u.col - row.lead)));
    float x = u.wantX >= 0 ? u.wantX : row.indent + c.x;
    int line = u.line, col = u.col;
    auto hitRow = [&](int l, float localY) {
        const NoteRowUI& r = u.rows[l];
        TextHit h = g_.hit(r.layout, x - r.indent, std::clamp(localY, 1.0f, std::max(1.0f, r.textH - 1.0f)));
        line = l;
        col = std::min(int(r.text.size()), r.lead + h.position + (h.trailing ? 1 : 0));
    };
    if (distance > 0) {
        float y = row.y + row.gap + c.y + c.h * 0.5f + dir * distance;
        int l = 0;
        while (l + 1 < int(u.rows.size()) && u.rows[l + 1].y <= y) ++l;
        hitRow(l, y - u.rows[l].y - u.rows[l].gap);
    } else {
        float ny = c.y + (dir < 0 ? -c.h * 0.5f : c.h * 1.5f);
        if (ny >= 0 && ny < row.textH) hitRow(u.line, ny);
        else if (dir < 0 && u.line > 0) hitRow(u.line - 1, u.rows[u.line - 1].textH - 2);
        else if (dir > 0 && u.line + 1 < int(u.rows.size())) hitRow(u.line + 1, 2);
        else col = dir < 0 ? 0 : int(row.text.size());
    }
    notesMove(line, col, extend);
    u.wantX = x;
}

void App::notesBuildRow(NoteRowUI& row, int line, float width, float size) {
    NotesUI& u = notes_;
    const Note& n = notebook_.note(u.cur);
    const NoteLine& p = n.parsed[line];
    row.text = n.lines[line];
    row.kind = p.kind;
    row.lead = p.lead;
    row.depth = p.depth;
    row.head = p.head;
    row.marker = p.marker;
    row.size = size;
    row.rule = -1;
    TextStyle st = style(size, 1.6f);
    float indent = float(p.depth) * 26.0f;
    row.gap = 0;
    Role base = Role::Ink;
    switch (p.kind) {
        case LineKind::Title: st.size = size * 2.1f; st.leading = 1.15f; break;
        case LineKind::Heading: st.size = size * 1.45f; st.leading = 1.25f; row.gap = size * 1.5f; break;
        case LineKind::Sub: st.size = size * 1.18f; st.leading = 1.3f; row.gap = size; base = Role::Soft; break;
        case LineKind::Define: row.gap = size * 0.45f; break;
        case LineKind::Question: row.gap = size * 0.45f; break;
        case LineKind::Example: base = Role::Soft; break;
        case LineKind::Bullet: indent += 22; break;
        case LineKind::Number: indent += 30; break;
        case LineKind::Premise: indent += 44; break;
        case LineKind::Conclusion: indent += 44; row.gap = size * 0.5f; break;
        case LineKind::Quote: indent += 22; row.rule = indent - 14; base = Role::Soft; break;
        case LineKind::Cont: {
            int od = p.owner >= 0 ? n.parsed[p.owner].depth : 0;
            indent = float(std::max(p.depth, od + 1)) * 26.0f;
            row.rule = indent - 14;
            if (p.owner >= 0 && n.parsed[p.owner].kind == LineKind::Example) base = Role::Soft;
            break;
        }
        default: break;
    }
    row.indent = indent;
    std::wstring body = row.text.substr(std::min(row.text.size(), size_t(p.lead)));
    float w = std::max(120.0f, width - indent);
    row.layout = g_.layout(body.empty() ? std::wstring(L" ") : body, st, w);
    if (base != Role::Ink) g_.tint(row.layout, 0, uint32_t(body.size()), base);
    if (p.head > 0) g_.tint(row.layout, 0, uint32_t(std::min<size_t>(body.size(), size_t(p.head))), p.kind == LineKind::Define ? Role::Rubric : Role::Faint);
    row.quoted = Span();
    for (const NoteSpanUI& sp : row.spans) {
        if (int(sp.start) < p.lead) continue;
        uint32_t s = sp.start - uint32_t(p.lead);
        if (sp.type == 0) {
            g_.tint(row.layout, s, sp.len, Role::Rubric);
            if (sp.target == 1) row.quoted = sp.span;
        } else if (sp.type == 1) {
            g_.tint(row.layout, s, 2, Role::Faint);
            g_.tint(row.layout, s + 2, sp.len - 4, Role::Rubric);
            g_.tint(row.layout, s + sp.len - 2, 2, Role::Faint);
        }
    }
    row.markerL.reset();
    if (!p.marker.empty()) {
        TextStyle ms = style(p.kind == LineKind::Number ? size : size * 0.82f, 1.6f, true);
        ms.right = true;
        row.markerL = g_.layout(p.marker, ms, 60);
    }
    row.textH = g_.layoutHeight(row.layout);
    row.quote.reset();
    row.quoteH = 0;
    if (row.quoted.valid() && spanShelved(row.quoted)) {
        std::wstring text;
        std::vector<std::pair<uint32_t, uint32_t>> nums;
        int t = primary() == kOriginal ? 0 : primary();
        for (int v = row.quoted.a; v <= row.quoted.b && v < row.quoted.a + 8; ++v) {
            std::wstring one = versePlain(t, v);
            if (one.size() == 1 && one[0] == wchar_t(mark::Joined)) continue;
            if (!text.empty()) text += L"  ";
            std::wstring num = std::to_wstring(lib_.canon.ref(v).verse);
            nums.push_back({uint32_t(text.size()), uint32_t(num.size())});
            text += num + L" " + one;
        }
        row.quote = g_.layout(text, style(size * 0.96f, 1.58f), w - 22);
        g_.tint(row.quote, 0, uint32_t(text.size()), Role::Soft);
        for (auto& nm : nums) {
            g_.tint(row.quote, nm.first, nm.second, Role::Faint);
            g_.size(row.quote, nm.first, nm.second, size * 0.72f);
        }
        row.quoteH = g_.layoutHeight(row.quote) + 10;
    }
    row.h = row.gap + row.textH + row.quoteH + (p.kind == LineKind::Heading ? size * 0.4f : p.kind == LineKind::Title ? size * 0.5f : 0.0f);
}

void App::notesBuild() {
    NotesUI& u = notes_;
    float size = std::round(zoom_ - 2.0f);
    bool all = u.builtFor != u.cur || std::fabs(u.builtW - u.colW) > 0.5f || u.builtSize != size;
    if (!u.dirty && !all) return;
    const Note& n = notebook_.note(u.cur);
    u.rows.resize(n.lines.size());
    std::vector<std::vector<NoteSpanUI>> spans(n.lines.size());
    for (const Cite& c : notebook_.cites())
        if (c.note == u.cur) spans[c.line].push_back(NoteSpanUI{c.start, c.len, 0, c.alone ? 1 : 0, c.span});
    for (const NoteLink& l : notebook_.links())
        if (l.note == u.cur && l.len > 4) spans[l.line].push_back(NoteSpanUI{l.start, l.len, 1, notebook_.find(l.target), Span()});
    std::vector<std::pair<std::wstring, int>> names;
    for (int i = 0; i < int(notebook_.terms().size()); ++i) {
        const Term& t = notebook_.terms()[i];
        if (!t.question && t.name.size() >= 3) names.push_back({lowered(t.name), i});
    }
    std::sort(names.begin(), names.end(), [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
    for (int li = 0; li < int(n.lines.size()) && !names.empty(); ++li) {
        if (n.parsed[li].kind == LineKind::Blank) continue;
        std::wstring low = lowered(n.lines[li]);
        for (const auto& nm : names) {
            const Term& t = notebook_.terms()[nm.second];
            if (t.note == u.cur && t.line == li) continue;
            size_t at = 0;
            while ((at = low.find(nm.first, at)) != std::wstring::npos) {
                size_t end = at + nm.first.size();
                bool edge = (at == 0 || !wordChar(low[at - 1])) && (end >= low.size() || !wordChar(low[end]));
                bool clash = int(at) < n.parsed[li].lead + (n.parsed[li].kind == LineKind::Define ? n.parsed[li].head : 0);
                for (const NoteSpanUI& sp : spans[li]) clash = clash || (at < sp.start + sp.len && end > sp.start);
                if (edge && !clash) spans[li].push_back(NoteSpanUI{uint32_t(at), uint32_t(nm.first.size()), 2, nm.second, Span()});
                at = end;
            }
        }
    }
    auto formName = [&](LogicForm f) -> std::wstring {
        switch (f) {
            case LogicForm::ModusPonens: return L"Modus ponens";
            case LogicForm::ModusTollens: return L"Modus tollens";
            case LogicForm::Hypothetical: return trw("Hypothetical syllogism", "Hipotetiese sillogisme");
            case LogicForm::Disjunctive: return trw("Disjunctive syllogism", "Disjunktiewe sillogisme");
            case LogicForm::Affirming: return trw("Affirming the consequent", "Bevestiging van die konsekwent");
            case LogicForm::Denying: return trw("Denying the antecedent", "Ontkenning van die antesedent");
            default: return L"";
        }
    };
    float y = 0;
    for (int li = 0; li < int(n.lines.size()); ++li) {
        NoteRowUI& row = u.rows[li];
        const NoteLine& p = n.parsed[li];
        std::wstring key = n.lines[li] + L"\x1f" + std::to_wstring(int(p.kind)) + L"," + std::to_wstring(p.lead) + L"," + std::to_wstring(p.depth) + L"," + std::to_wstring(p.head) + L"," + std::to_wstring(p.owner >= 0 ? n.parsed[p.owner].depth * 100 + int(n.parsed[p.owner].kind) : -1) + L"," + p.marker;
        for (const NoteSpanUI& sp : spans[li]) key += L";" + std::to_wstring(sp.start) + L"," + std::to_wstring(sp.len) + L"," + std::to_wstring(sp.type) + L"," + std::to_wstring(sp.type == 2 ? 0 : sp.target) + L"," + std::to_wstring(sp.span.a) + L"," + std::to_wstring(sp.span.b);
        bool rebuild = all || key != row.key || !row.layout;
        row.spans = std::move(spans[li]);
        if (rebuild) {
            row.key = key;
            notesBuildRow(row, li, u.colW, size);
        }
        std::wstring margin;
        int tone = 0;
        if (p.kind == LineKind::Conclusion) {
            Verdict v = notebook_.verdict(u.cur, li);
            if (v.checked && v.valid) {
                margin = trw("Valid.", "Geldig.");
                if (v.form != LogicForm::None) margin += L" " + formName(v.form) + L".";
            } else if (v.checked) {
                tone = 1;
                margin = trw("Invalid.", "Ongeldig.");
                if (v.form != LogicForm::None) margin += L" " + formName(v.form) + L".";
                margin += trw(" The premises are true and the conclusion is false when ", " Die premisse is waar en die gevolgtrekking is vals wanneer ");
                for (size_t k = 0; k < v.counter.size(); ++k) {
                    if (k) margin += k + 1 == v.counter.size() ? trw(" and ", " en ") : L", ";
                    margin += std::wstring(1, v.counter[k].first) + (v.counter[k].second ? trw(" is true", " waar is") : trw(" is false", " vals is"));
                }
                margin += L".";
            }
        } else if (p.kind == LineKind::Define) {
            int ti = notebook_.termAt(u.cur, li);
            int twin = ti >= 0 ? notebook_.sameWording(ti) : -1;
            int other = ti >= 0 ? notebook_.otherDefinition(ti) : -1;
            if (twin >= 0) {
                const Term& o = notebook_.terms()[twin];
                tone = 1;
                margin = trw("Same wording as ", "Dieselfde woorde as ") + o.name;
                if (o.note != u.cur) margin += trw(" in ", " in ") + notebook_.note(o.note).title();
                margin += L".";
            } else if (other >= 0) {
                const Term& o = notebook_.terms()[other];
                tone = 1;
                margin = (o.note != u.cur ? notebook_.note(o.note).title() + trw(" defines this term in other words: ", " definieer hierdie term in ander woorde: ") : trw("Defined again in this note in other words: ", "Weer in hierdie nota in ander woorde gedefinieer: ")) + o.body;
            }
        }
        if (margin != row.marginText || (all && !margin.empty())) {
            row.marginText = margin;
            row.marginTone = tone;
            row.margin = margin.empty() || u.marginW <= 0 ? nullptr : g_.layout(margin, style(13.5f, 1.5f), u.marginW);
        }
        row.y = y;
        y += row.h;
    }
    u.height = y;
    u.backlinks = notebook_.linkedFrom(u.cur);
    u.builtFor = u.cur;
    u.builtW = u.colW;
    u.builtSize = size;
    u.dirty = false;
    u.contextRow = -1;
}

void App::notesContext() {
    NotesUI& u = notes_;
    if (u.contextRow == u.line || u.marginW <= 0) return;
    u.contextRow = u.line;
    u.context.reset();
    u.contextText.clear();
    if (u.line >= int(u.rows.size())) return;
    const NoteRowUI& row = u.rows[u.line];
    std::wstring text;
    std::vector<std::pair<uint32_t, uint32_t>> heads;
    auto add = [&](const std::wstring& head, const std::wstring& body) {
        if (!text.empty()) text += L"\n\n";
        heads.push_back({uint32_t(text.size()), uint32_t(head.size())});
        text += head + L"\n" + body;
    };
    int t = primary() == kOriginal ? 0 : primary();
    for (const NoteSpanUI& sp : row.spans) {
        if (sp.type == 0 && sp.target != 1 && spanShelved(sp.span)) {
            std::wstring body;
            for (int v = sp.span.a; v <= sp.span.b && v < sp.span.a + 6; ++v) {
                std::wstring one = versePlain(t, v);
                if (one.size() == 1 && one[0] == wchar_t(mark::Joined)) continue;
                if (!body.empty()) body += L' ';
                body += one;
            }
            if (body.size() > 700) body = body.substr(0, 700) + L"…";
            std::wstring head;
            {
                ShiftGuard guard(lib_.canon);
                head = widen(formatSpan(lib_.canon, sp.span, RefStyle::Full, lang_));
            }
            add(head, body);
        } else if (sp.type == 2 && sp.target >= 0 && sp.target < int(notebook_.terms().size())) {
            const Term& term = notebook_.terms()[sp.target];
            add(term.name + (term.note != u.cur ? L"   " + notebook_.note(term.note).title() : L""), term.body);
        } else if (sp.type == 1 && sp.target < 0) {
            add(row.text.substr(sp.start + 2, sp.len - 4), trw("No note has this title yet. Ctrl and a click starts it.", "Geen nota het nog hierdie titel nie. Ctrl en 'n klik begin dit."));
        }
    }
    int ti = row.kind == LineKind::Define || row.kind == LineKind::Question ? notebook_.termAt(u.cur, u.line) : -1;
    if (ti >= 0) {
        const Term& term = notebook_.terms()[ti];
        int due = notebook_.dueDay(term), left = due - quizDay(), step = notebook_.step(term);
        std::wstring body;
        if (due < 0) body = trw("New. It comes up in the next review.", "Nuut. Dit kom in die volgende hersiening op.");
        else {
            body = step == 0 ? trw("Missed last time.", "Laas gemis.") : trw("Held ", "Gehou ") + std::to_wstring(step) + (step == 1 ? trw(" time running.", " keer na mekaar.") : trw(" times running.", " keer na mekaar."));
            body += left <= 0 ? trw(" Due today.", " Vandag aan die beurt.") : left == 1 ? trw(" Due tomorrow.", " Môre aan die beurt.") : trw(" Due in ", " Aan die beurt oor ") + std::to_wstring(left) + trw(" days.", " dae.");
        }
        add(trw("Card", "Kaart"), body);
    }
    if (text.empty()) return;
    u.contextText = text;
    u.context = g_.layout(text, style(14.5f, 1.5f), u.marginW);
    g_.tint(u.context, 0, uint32_t(text.size()), Role::Soft);
    for (auto& h : heads) {
        g_.tint(u.context, h.first, h.second, Role::Rubric);
        g_.size(u.context, h.first, h.second, 12.5f);
    }
}

bool App::notesPoint(float x, float y, int& line, int& col, int* span) {
    NotesUI& u = notes_;
    if (span) *span = -1;
    if (u.rows.empty()) return false;
    float cy = y - u.editor.y - kRowTop + u.scroll.v;
    int l = 0;
    while (l + 1 < int(u.rows.size()) && u.rows[l + 1].y <= cy) ++l;
    const NoteRowUI& r = u.rows[l];
    float ly = cy - r.y - r.gap;
    line = l;
    if (ly >= r.textH) { col = int(r.text.size()); return true; }
    TextHit h = g_.hit(r.layout, x - u.textX - r.indent, std::max(1.0f, ly));
    col = std::min(int(r.text.size()), r.lead + h.position + (h.trailing ? 1 : 0));
    if (span && h.inside)
        for (int k = 0; k < int(r.spans.size()); ++k)
            if (r.lead + h.position >= int(r.spans[k].start) && r.lead + h.position < int(r.spans[k].start + r.spans[k].len)) *span = k;
    return true;
}

void App::notesFollowSpan(const NoteRowUI& row, const NoteSpanUI& sp) {
    if (sp.type == 0) {
        Action a;
        a.kind = Action::Go;
        a.a = sp.span.a;
        a.b = sp.span.b;
        closeNotes();
        perform(a);
    } else if (sp.type == 1) {
        std::wstring title = row.text.substr(sp.start + 2, sp.len - 4);
        int at = notebook_.find(title);
        if (at >= 0) notesSelect(at, 0);
        else {
            notesNew(title);
            notes_.touched = true;
            notes_.changedAt = time_;
        }
    } else if (sp.target >= 0 && sp.target < int(notebook_.terms().size())) {
        const Term& t = notebook_.terms()[sp.target];
        notesSelect(t.note, t.line);
    }
}

void App::notesReview() {
    NotesUI& u = notes_;
    notebook_.save();
    u.queue = notebook_.due(quizDay());
    if (u.queue.empty()) {
        toast(notebook_.terms().empty() ? trw("No cards yet. A line of the form Term: definition makes one.", "Nog geen kaarte nie. 'n Reël soos Term: definisie maak een.") : trw("Nothing is due today.", "Niks is vandag aan die beurt nie."));
        return;
    }
    std::shuffle(u.queue.begin(), u.queue.end(), quiz_.rng);
    u.again.assign(u.queue.size(), 0);
    u.review = true;
    u.revealed = u.done = false;
    u.at = u.held = u.seen = 0;
    u.answer.set(L"");
    u.card.snap(0);
    u.card.target = 1;
    wantPopover(Span(), 0, 0);
    invalidate();
}

void App::notesReveal() {
    NotesUI& u = notes_;
    const Term& t = notebook_.terms()[u.queue[u.at]];
    u.mark = markRecall(t.body, u.answer.text);
    u.revealed = true;
    u.suggestHeld = !u.answer.text.empty() && u.mark.score >= 0.5f;
    invalidate();
}

void App::notesGrade(bool held) {
    NotesUI& u = notes_;
    const Term& t = notebook_.terms()[u.queue[u.at]];
    if (!u.again[u.at]) {
        notebook_.answer(t, held, quizDay());
        ++u.seen;
        if (held) ++u.held;
        else {
            u.queue.push_back(u.queue[u.at]);
            u.again.push_back(1);
        }
    } else if (!held) {
        u.queue.push_back(u.queue[u.at]);
        u.again.push_back(1);
    }
    ++u.at;
    u.revealed = false;
    u.done = u.at >= int(u.queue.size());
    u.answer.set(L"");
    u.card.snap(0);
    u.card.target = 1;
    u.contextRow = -1;
    invalidate();
}

void App::notesAct(int hit) {
    NotesUI& u = notes_;
    if (hit == kHitClose) {
        if (u.review) { u.review = false; invalidate(); }
        else closeNotes();
    } else if (hit == kHitNew) notesNew(L"");
    else if (hit == kHitReview) notesReview();
    else if (hit == kHitFind) { u.findFocus = true; invalidate(); }
    else if (hit == kHitHeld && u.revealed) notesGrade(true);
    else if (hit == kHitMissed && u.revealed) notesGrade(false);
    else if (hit == kHitBack) { u.review = false; invalidate(); }
    else if (hit >= kHitLinked && hit - kHitLinked < int(u.backlinks.size())) notesSelect(u.backlinks[hit - kHitLinked], 0);
    else if (hit >= kHitList && hit - kHitList < int(u.shown.size())) { u.findFocus = false; notesSelect(u.shown[hit - kHitList], -1); }
}

void App::notesKey(int vk, bool ctrl, bool shift) {
    NotesUI& u = notes_;
    if (u.cur < 0) return;
    if (u.confirm) {
        if (vk == key::Return) {
            int gone = u.cur;
            notebook_.remove(gone);
            u.confirm = false;
            u.touched = true;
            u.cur = -1;
            notesFilter();
            if (u.shown.empty()) notesNew(L"");
            else notesSelect(u.shown[0], -1);
        } else if (vk == key::Escape) u.confirm = false;
        invalidate();
        return;
    }
    if (u.review) {
        if (vk == key::Escape) u.review = false;
        else if (u.done) { if (vk == key::Return) u.review = false; }
        else if (u.revealed) {
            if (vk == key::Return) notesGrade(u.suggestHeld);
            else if (vk == '1') notesGrade(true);
            else if (vk == '2') notesGrade(false);
        } else if (vk == key::Return && !shift) notesReveal();
        else if (vk == key::Return) u.answer.insert(L"\n");
        else u.answer.press(vk, ctrl, shift, g_, host_);
        invalidate();
        return;
    }
    if (ctrl && vk == 'N' && !shift) { notesNew(L""); return; }
    if (ctrl && vk == 'F') { u.findFocus = true; u.find.anchor = 0; u.find.caret = int(u.find.text.size()); invalidate(); return; }
    if (ctrl && vk == 'R') { notesReview(); return; }
    if (ctrl && vk == 'S') { notebook_.save(); u.changedAt = -1; toast(trw("Saved", "Gestoor")); return; }
    if (ctrl && shift && vk == key::Delete) { u.confirm = true; invalidate(); return; }
    if (ctrl && (vk == key::PageUp || vk == key::PageDown) && !u.shown.empty()) {
        int at = int(std::find(u.shown.begin(), u.shown.end(), u.cur) - u.shown.begin());
        int count = int(u.shown.size());
        notesSelect(u.shown[(std::min(at, count - 1) + (vk == key::PageDown ? 1 : count - 1)) % count], -1);
        return;
    }
    if (ctrl && (vk == key::Plus || vk == key::Add)) { command("zoomin"); return; }
    if (ctrl && (vk == key::Minus || vk == key::Subtract)) { command("zoomout"); return; }
    if (ctrl && vk == '0') { command("zoomreset"); return; }
    if (u.findFocus) {
        if (vk == key::Escape) { u.find.set(L""); u.findFocus = false; notesFilter(); }
        else if (vk == key::Return || vk == key::Down) {
            u.findFocus = false;
            if (!u.shown.empty() && std::find(u.shown.begin(), u.shown.end(), u.cur) == u.shown.end()) notesSelect(u.shown[0], -1);
        } else {
            u.find.press(vk, ctrl, shift, g_, host_);
            notesFilter();
        }
        invalidate();
        return;
    }
    if (vk == key::Escape) { closeNotes(); return; }
    Note& n = notebook_.note(u.cur);
    const std::wstring& cur = n.lines[u.line];
    int lead = n.parsed[u.line].lead;
    bool selected = u.line != u.aLine || u.col != u.aCol;
    auto wordStep = [&](int dir) {
        int i = u.col;
        if (dir < 0) { while (i > lead && !wordChar(cur[i - 1])) --i; while (i > lead && wordChar(cur[i - 1])) --i; }
        else { while (i < int(cur.size()) && wordChar(cur[i])) ++i; while (i < int(cur.size()) && !wordChar(cur[i])) ++i; }
        return i;
    };
    switch (vk) {
        case key::Left:
            if (selected && !shift && !ctrl) {
                bool caretFirst = u.line < u.aLine || (u.line == u.aLine && u.col < u.aCol);
                notesMove(caretFirst ? u.line : u.aLine, caretFirst ? u.col : u.aCol, false);
            } else if (u.col <= lead) { if (u.line > 0) notesMove(u.line - 1, int(n.lines[u.line - 1].size()), shift); }
            else notesMove(u.line, ctrl ? wordStep(-1) : u.col - 1, shift);
            u.wantX = -1;
            return;
        case key::Right:
            if (selected && !shift && !ctrl) {
                bool caretLast = u.line > u.aLine || (u.line == u.aLine && u.col > u.aCol);
                notesMove(caretLast ? u.line : u.aLine, caretLast ? u.col : u.aCol, false);
            } else if (u.col >= int(cur.size())) { if (u.line + 1 < int(n.lines.size())) notesMove(u.line + 1, 0, shift); }
            else notesMove(u.line, ctrl ? wordStep(1) : u.col + 1, shift);
            u.wantX = -1;
            return;
        case key::Up: notesVertical(-1, shift, 0); return;
        case key::Down: notesVertical(1, shift, 0); return;
        case key::PageUp: notesVertical(-1, shift, u.editor.h * 0.8f); return;
        case key::PageDown: notesVertical(1, shift, u.editor.h * 0.8f); return;
        case key::Home:
            if (ctrl) notesMove(0, 0, shift);
            else if (u.line < int(u.rows.size()) && u.rows[u.line].layout) {
                const NoteRowUI& r = u.rows[u.line];
                Caret c = g_.caret(r.layout, uint32_t(std::max(0, u.col - r.lead)));
                TextHit h = g_.hit(r.layout, 0, c.y + c.h * 0.5f);
                notesMove(u.line, r.lead + h.position, shift);
            }
            u.wantX = -1;
            return;
        case key::End:
            if (ctrl) notesMove(int(n.lines.size()) - 1, int(n.lines.back().size()), shift);
            else if (u.line < int(u.rows.size()) && u.rows[u.line].layout) {
                const NoteRowUI& r = u.rows[u.line];
                Caret c = g_.caret(r.layout, uint32_t(std::max(0, u.col - r.lead)));
                TextHit h = g_.hit(r.layout, 100000.0f, c.y + c.h * 0.5f);
                int to = r.lead + h.position + (h.trailing ? 1 : 0);
                if (to < int(r.text.size()) && to > r.lead && r.text[to - 1] == L' ') --to;
                notesMove(u.line, to, shift);
            }
            u.wantX = -1;
            return;
        case key::Return: notesEnter(); return;
        case key::Tab: notesIndent(shift); return;
        case key::Back: notesBackspace(ctrl); return;
        case key::Delete:
            if (selected) { notesSnap(0); notesEraseSelection(); notesChanged(); return; }
            if (u.col >= int(cur.size())) {
                if (u.line + 1 >= int(n.lines.size())) return;
                notesSnap(0);
                n.lines[u.line] += n.lines[u.line + 1];
                n.lines.erase(n.lines.begin() + u.line + 1);
            } else {
                notesSnap(3);
                int to = ctrl ? wordStep(1) : u.col + ((cur[u.col] >= 0xD800 && cur[u.col] <= 0xDBFF && u.col + 1 < int(cur.size())) ? 2 : 1);
                n.lines[u.line].erase(size_t(u.col), size_t(to - u.col));
            }
            notesChanged();
            return;
        default: break;
    }
    if (!ctrl) return;
    if (vk == 'A') {
        u.aLine = 0;
        u.aCol = 0;
        u.line = int(n.lines.size()) - 1;
        u.col = int(n.lines.back().size());
        invalidate();
    } else if ((vk == 'C' || vk == 'X') && selected) {
        if (host_) host_->setClipboard(notesSelection());
        if (vk == 'X') { notesSnap(0); notesEraseSelection(); notesChanged(); }
    } else if (vk == 'V' && host_) {
        std::wstring clip = host_->clipboard();
        if (!clip.empty()) { notesSnap(0); notesInsert(clip); notesChanged(); }
    } else if ((vk == 'Z' && !shift && !u.undo.empty()) || ((vk == 'Y' || (vk == 'Z' && shift)) && !u.redo.empty())) {
        bool back = vk == 'Z' && !shift;
        std::vector<NoteSnap>& from = back ? u.undo : u.redo;
        std::vector<NoteSnap>& to = back ? u.redo : u.undo;
        to.push_back(NoteSnap{n.lines, u.line, u.col});
        NoteSnap s = std::move(from.back());
        from.pop_back();
        n.lines = std::move(s.lines);
        u.line = u.aLine = s.line;
        u.col = u.aCol = s.col;
        u.editKind = 0;
        notesChanged();
    }
}

void App::notesChar(wchar_t ch) {
    NotesUI& u = notes_;
    if (u.cur < 0 || u.confirm || ch < 32 || ch == 127) return;
    if (u.review) {
        if (!u.revealed && !u.done) { u.answer.insert(std::wstring(1, ch)); invalidate(); }
        return;
    }
    if (u.findFocus) {
        u.find.insert(std::wstring(1, ch));
        notesFilter();
        invalidate();
        return;
    }
    Note& n = notebook_.note(u.cur);
    bool selected = u.line != u.aLine || u.col != u.aCol;
    notesSnap(selected || ch == L' ' ? 0 : 1);
    notesInsert(std::wstring(1, ch));
    std::wstring probe = n.lines[u.line];
    int caret = u.col;
    if (u.line > 0 && logicSymbol(probe, caret)) {
        u.undo.push_back(NoteSnap{n.lines, u.line, u.col});
        u.editKind = 0;
        n.lines[u.line] = probe;
        u.col = u.aCol = caret;
    }
    notesChanged();
}

void App::notesWheel(float delta) {
    NotesUI& u = notes_;
    if (u.review) return;
    if (mx_ < u.listW) u.listScroll.target -= delta * 96.0f;
    else u.scroll.target -= delta * zoom_ * 1.5f * 3.2f;
    invalidate();
}

void App::notesMouse(float x, float y, bool click, bool dbl, bool shift, bool ctrl) {
    NotesUI& u = notes_;
    if (u.cur < 0) return;
    int hit = 0;
    for (const auto& h : u.hits)
        if (h.first.has(x, y)) hit = h.second;
    bool inEditor = !u.review && u.editor.has(x, y) && x >= u.textX - 60 && x < u.textX + u.colW + 30;
    if (!click) {
        if (u.drag) {
            int line = 0, col = 0;
            if (notesPoint(x, y, line, col)) notesMove(line, col, true);
            if (host_) host_->pointer(Pointer::Text);
            return;
        }
        if (u.hover != hit) { u.hover = hit; invalidate(); }
        Span preview;
        if (!hit && inEditor) {
            int line = 0, col = 0, span = -1;
            if (notesPoint(x, y, line, col, &span) && span >= 0) {
                const NoteSpanUI& sp = u.rows[line].spans[span];
                if (sp.type == 0) preview = sp.span;
            }
        }
        wantPopover(preview, x, y);
        if (host_) host_->pointer(hit ? Pointer::Hand : inEditor ? Pointer::Text : Pointer::Arrow);
        return;
    }
    wantPopover(Span(), 0, 0);
    if (u.confirm) { u.confirm = false; invalidate(); return; }
    if (hit) { notesAct(hit); return; }
    if (u.review) return;
    u.findFocus = false;
    if (!inEditor) { invalidate(); return; }
    int line = 0, col = 0, span = -1;
    if (!notesPoint(x, y, line, col, &span)) return;
    if (ctrl && span >= 0) {
        NoteRowUI row = u.rows[line];
        notesFollowSpan(row, row.spans[span]);
        return;
    }
    notesMove(line, col, shift);
    u.wantX = -1;
    if (dbl) {
        const std::wstring& s = notebook_.note(u.cur).lines[u.line];
        int a = u.col, b = u.col;
        while (a > 0 && wordChar(s[a - 1])) --a;
        while (b < int(s.size()) && wordChar(s[b])) ++b;
        u.aCol = a;
        u.col = b;
        return;
    }
    u.drag = true;
    if (host_) host_->capture(true);
}

void App::drawNotesList(float top, float a) {
    NotesUI& u = notes_;
    const Theme& t = theme_;
    float H = g_.height(), w = u.listW;
    if (w <= 0) return;
    (void)a;
    g_.fill(Rect{w - 0.5f, top, 1, H - top}, t.rule.with(0.7f));
    float x = 34;
    {
        TextStyle fs = style(14.5f, 1.4f, true);
        u.find.ensure(g_, fs, w - x - 24);
        float fy = top + 30;
        if (u.find.text.empty() && !u.findFocus) g_.label(trw("Find   Ctrl F", "Vind   Ctrl F"), fs, x, fy, w, u.hover == kHitFind ? t.soft : t.faint);
        else {
            g_.pushClip(Rect{x, fy - 2, w - x - 20, 26});
            u.find.draw(g_, x, fy, t, u.findFocus, time_);
            g_.popClip();
        }
        g_.fill(Rect{x, fy + 26, w - x - 24, 1}, u.findFocus ? t.rubric : t.rule);
        u.hits.push_back({Rect{x - 8, fy - 8, w - x - 8, 40}, kHitFind});
    }
    std::vector<int> dueIn(size_t(notebook_.count()), 0);
    int dueAll = 0;
    for (int ti : notebook_.due(quizDay())) { ++dueIn[notebook_.terms()[ti].note]; ++dueAll; }
    float listTop = top + 78, listBottom = H - 104, rowH = 32;
    float maxScroll = std::max(0.0f, float(u.shown.size()) * rowH - (listBottom - listTop));
    u.listScroll.target = std::clamp(u.listScroll.target, 0.0f, maxScroll);
    g_.pushClip(Rect{0, listTop, w - 1, listBottom - listTop});
    TextStyle ts = style(15, 1.4f, true), ns = style(12.5f, 1.4f, true);
    ns.right = true;
    for (int i = 0; i < int(u.shown.size()); ++i) {
        float y = listTop + i * rowH - u.listScroll.v;
        if (y + rowH < listTop || y > listBottom) continue;
        int note = u.shown[i];
        bool cur = note == u.cur, hot = u.hover == kHitList + i;
        if (cur) g_.fill(Rect{20, y + 5, 2, rowH - 12}, t.rubric);
        float room = w - x - 24 - (dueIn[note] ? 30 : 0);
        std::wstring title = notebook_.note(note).title();
        Layout tl = g_.layout(title, ts, 4000);
        while (title.size() > 4 && g_.layoutWidth(tl) > room) {
            size_t cut = title.size() - (title.back() == L'…' ? 2 : 1);
            while (cut > 3 && title[cut - 1] == L' ') --cut;
            title = title.substr(0, cut) + L"…";
            tl = g_.layout(title, ts, 4000);
        }
        g_.text(tl, x, y + 4, cur ? t.ink : hot ? t.soft : t.faint);
        if (dueIn[note]) g_.label(std::to_wstring(dueIn[note]), ns, w - 24 - 40, y + 6, 40, t.rubric.with(0.85f));
        if (y >= listTop - 4 && y + rowH <= listBottom + 4) u.hits.push_back({Rect{12, y, w - 24, rowH}, kHitList + i});
    }
    g_.popClip();
    if (u.shown.empty()) g_.label(trw("No note has these words.", "Geen nota het hierdie woorde nie."), style(14, 1.5f), x, listTop + 4, w - x - 24, t.faint);
    TextStyle ls = style(14.5f, 1.4f, true);
    auto link = [&](const std::wstring& label, const std::wstring& keys, float y, int id, const Color& col) {
        Layout l = g_.layout(label, ls, 400);
        float lw = g_.layoutWidth(l);
        g_.text(l, x, y, u.hover == id ? t.ink : col);
        g_.label(keys, style(12.5f, 1.4f, true), x + lw + 14, y + 2, 200, t.faint.with(0.8f));
        u.hits.push_back({Rect{x - 8, y - 6, w - x - 8, 32}, id});
    };
    link(trw("New note", "Nuwe nota"), L"Ctrl N", H - 86, kHitNew, t.soft);
    std::wstring review = trw("Review", "Hersien");
    if (dueAll) review += L"   " + std::to_wstring(dueAll) + trw(" due", " aan die beurt");
    link(review, L"Ctrl R", H - 52, kHitReview, dueAll ? t.rubric : t.faint);
}

void App::drawNotesEditor(float top) {
    NotesUI& u = notes_;
    const Theme& t = theme_;
    float W = g_.width(), H = g_.height();
    u.listW = W >= 980 ? 250.0f : 0.0f;
    float avail = W - u.listW;
    u.marginW = avail >= 1090 ? 290.0f : 0.0f;
    u.colW = std::floor(std::min(700.0f, avail - 110 - (u.marginW > 0 ? u.marginW + 56 : 0)));
    float block = u.colW + (u.marginW > 0 ? 56 + u.marginW : 0);
    u.textX = std::floor(u.listW + (avail - block) * 0.5f);
    u.marginX = u.textX + u.colW + 56;
    u.editor = Rect{u.listW + 1, top + 64, avail - 1, H - top - 64};
    notesBuild();
    notesContext();
    const Note& n = notebook_.note(u.cur);
    float foot = u.backlinks.empty() ? 0.0f : 70.0f + 30.0f * float(u.backlinks.size());
    float maxScroll = std::max(0.0f, kRowTop + u.height + foot - u.editor.h * 0.45f);
    if (u.line < int(u.rows.size())) {
        const NoteRowUI& row = u.rows[u.line];
        Caret c = g_.caret(row.layout, uint32_t(std::clamp(u.col - row.lead, 0, int(row.text.size()) - row.lead)));
        float cx = row.indent + (int(row.text.size()) <= row.lead ? 0.0f : c.x), cy = row.y + row.gap + c.y;
        u.cx.target = cx;
        u.cy.target = cy;
        u.ch.target = c.h;
        if (!u.caretSet || prefs_.classic) { u.cx.snap(cx); u.cy.snap(cy); u.ch.snap(c.h); u.caretSet = true; }
        if (u.follow) {
            float cTop = kRowTop + cy - 70, cBottom = kRowTop + cy + c.h + 110 - u.editor.h;
            if (u.scroll.target > cTop) u.scroll.target = cTop;
            if (u.scroll.target < cBottom) u.scroll.target = cBottom;
            u.follow = false;
        }
    }
    u.scroll.target = std::clamp(u.scroll.target, 0.0f, maxScroll);
    if (!u.scroll.moving()) u.scroll.v = u.scroll.target = std::round(u.scroll.v * g_.scale()) / g_.scale();
    float oy = u.editor.y + kRowTop - u.scroll.v;
    g_.pushClip(u.editor);
    int l0 = u.line, c0 = u.col, l1 = u.aLine, c1 = u.aCol;
    if (l1 < l0 || (l1 == l0 && c1 < c0)) { std::swap(l0, l1); std::swap(c0, c1); }
    bool selected = l0 != l1 || c0 != c1;
    float marginNext = -1e9f;
    for (int li = 0; li < int(u.rows.size()); ++li) {
        NoteRowUI& r = u.rows[li];
        float ry = oy + r.y;
        bool visible = ry + r.h >= u.editor.y - 40 && ry <= u.editor.b() + 40;
        float tx = u.textX + r.indent, ty = ry + r.gap;
        if (visible) {
            int bodyLen = int(r.text.size()) - r.lead;
            if (selected && li >= l0 && li <= l1) {
                int s = std::max(0, (li == l0 ? c0 : 0) - r.lead), e = std::max(0, (li == l1 ? c1 : int(r.text.size())) - r.lead);
                if (e > s && bodyLen > 0)
                    for (const Rect& q : g_.rangeRects(r.layout, uint32_t(s), uint32_t(e - s))) g_.fill(Rect{tx + q.x, ty + q.y, q.w, q.h}, t.wash);
                if (li < l1) {
                    Caret end = g_.caret(r.layout, uint32_t(std::max(0, bodyLen)));
                    g_.fill(Rect{tx + (bodyLen > 0 ? end.x : 0.0f), ty + end.y, 7, end.h}, t.wash);
                }
            }
            if (r.rule >= 0) g_.fill(Rect{u.textX + r.rule, ry, 1.5f, r.h}, t.rule);
            if (r.kind == LineKind::Conclusion) g_.fill(Rect{u.textX + r.indent - 44, ry + r.gap * 0.5f, std::min(u.colW - r.indent + 44, 230.0f), 1}, t.faint.with(0.7f));
            if (r.kind == LineKind::Bullet) g_.disc(tx - 13, ty + r.size * 0.82f, 2.2f, t.faint);
            else if (r.markerL) g_.text(r.markerL, tx - 72, ty + (r.kind == LineKind::Number ? 0.0f : r.size * 0.16f), r.kind == LineKind::Number ? t.faint : t.rubric);
            if (r.kind == LineKind::Title && bodyLen <= 0) g_.label(trw("Title", "Titel"), style(r.size * 2.1f, 1.15f, true), tx, ty, 600, t.faint.with(0.45f));
            else if (bodyLen > 0) g_.text(r.layout, tx, ty, t.ink);
            if (li == 1 && n.lines.size() == 2 && r.text.empty() && n.lines[0].empty())
                g_.label(trw("A line of the form Term: definition becomes a card. A reference such as Rom 9:22 links to the text.", "'n Reël soos Term: definisie word 'n kaart. 'n Verwysing soos Rom 9:22 skakel na die teks."), style(r.size, 1.6f), tx, ty, u.colW, t.faint.with(0.6f));
            for (int k = 0; k < int(r.spans.size()); ++k) {
                const NoteSpanUI& sp = r.spans[k];
                if (sp.type == 0 || int(sp.start) < r.lead) continue;
                uint32_t s = sp.start - uint32_t(r.lead) + (sp.type == 1 ? 2 : 0), len = sp.len - (sp.type == 1 ? 4 : 0);
                Color col = sp.type == 1 ? t.rubric.with(sp.target >= 0 ? 0.6f : 0.25f) : t.faint.with(0.55f);
                for (const Rect& q : g_.rangeRects(r.layout, s, len)) g_.fill(Rect{tx + q.x, std::round(ty + q.y + q.h - r.size * 0.3f) + 0.5f, q.w, 1}, col);
            }
            if (r.quote) {
                g_.fill(Rect{tx + 4, ty + r.textH + 4, 1.5f, r.quoteH - 12}, t.rubric.with(0.55f));
                g_.text(r.quote, tx + 22, ty + r.textH + 2, t.soft);
            }
        }
        if (u.marginW > 0) {
            float my = std::max(ty + 2, marginNext);
            if (r.margin) {
                if (visible) g_.text(r.margin, u.marginX, my, r.marginTone ? t.rubric : t.soft);
                my += g_.layoutHeight(r.margin) + 14;
                marginNext = my;
            }
            if (li == u.line && u.context) {
                if (visible) {
                    g_.fill(Rect{u.marginX - 18, my + 3, 1.5f, g_.layoutHeight(u.context) - 6}, t.rule);
                    g_.text(u.context, u.marginX, my, t.soft);
                }
                marginNext = my + g_.layoutHeight(u.context) + 18;
            }
        }
    }
    if (!u.backlinks.empty()) {
        float fy = oy + u.height + 46;
        g_.fill(Rect{u.textX, fy, 52, 1}, t.rubric);
        g_.label(trw("Linked from", "Geskakel vanaf"), style(13, 1.4f, true), u.textX, fy + 16, 400, t.faint);
        for (int k = 0; k < int(u.backlinks.size()); ++k) {
            float y = fy + 44 + 30.0f * k;
            Layout l = g_.layout(notebook_.note(u.backlinks[k]).title(), style(15.5f, 1.4f, true), u.colW);
            g_.text(l, u.textX, y, u.hover == kHitLinked + k ? t.ink : t.soft);
            u.hits.push_back({Rect{u.textX - 6, y - 4, g_.layoutWidth(l) + 12, 30}, kHitLinked + k});
        }
    }
    if (!u.findFocus && !u.confirm) {
        float phase = float(std::fmod(time_ - u.caretAt, 1.1));
        float blink = phase < 0.55f ? 1.0f : std::max(0.0f, 1.0f - (phase - 0.55f) * 5.0f) + std::max(0.0f, (phase - 0.9f) * 5.0f);
        g_.fill(Rect{u.textX + u.cx.v - 0.7f, oy + u.cy.v + u.ch.v * 0.12f, 1.6f, u.ch.v * 0.76f}, t.rubric.with(std::min(1.0f, blink)));
    }
    g_.popClip();
    for (int i = 0; i < 22; ++i) g_.fill(Rect{u.editor.x, u.editor.y + i, u.editor.w, 1}, t.paper.with((1 - i / 22.0f) * (1 - i / 22.0f)));
    int cards = 0;
    for (const Term& term : notebook_.terms()) cards += term.note == u.cur ? 1 : 0;
    int words = wordCount(n.lines);
    std::wstring facts = std::to_wstring(words) + (words == 1 ? trw(" word", " woord") : trw(" words", " woorde"));
    if (cards) facts += L",  " + std::to_wstring(cards) + (cards == 1 ? trw(" card", " kaart") : trw(" cards", " kaarte"));
    TextStyle fs = style(12.5f, 1.4f, true);
    fs.right = true;
    float cap = capWidth();
    if (avail > 760) g_.label(facts, fs, W - 470 - (cap > 0 ? cap - 28 : 0), cap > 0 ? 21 : top + 33, 300, t.faint.with(0.8f));
    (void)H;
    if (u.confirm) {
        std::wstring ask = trw("Move this note to the trash folder?   Enter moves it.   Esc keeps it.", "Skuif hierdie nota na die asblik?   Enter skuif dit.   Esc hou dit.");
        Layout l = g_.layout(ask, style(14.5f, 1.4f, true), 900);
        float lw = g_.layoutWidth(l) + 44;
        Rect box{std::floor(u.textX + (u.colW - lw) * 0.5f), H - 96, lw, 42};
        g_.fill(box, t.raised);
        g_.stroke(box, t.rubric.with(0.7f));
        g_.text(l, box.x + 22, box.y + 10, t.ink);
    }
}

void App::drawNotesReview(float top) {
    NotesUI& u = notes_;
    const Theme& t = theme_;
    float W = g_.width(), H = g_.height();
    float w = std::min(680.0f, W - 120), x = std::floor((W - w) * 0.5f);
    float in = std::clamp(u.card.v, 0.0f, 1.0f);
    float y = top + std::max(96.0f, H * 0.17f);
    int total = int(u.queue.size());
    if (u.done) {
        Layout big = g_.layout(std::to_wstring(u.held) + trw(" of ", " van ") + std::to_wstring(u.seen) + trw(" held", " gehou"), style(44, 1.15f), w);
        g_.text(big, x, y, t.ink);
        y += g_.layoutHeight(big) + 18;
        int missed = u.seen - u.held;
        std::wstring line = missed == 0 ? trw("Each card moves to its next interval.", "Elke kaart skuif na sy volgende interval.") : missed == 1 ? trw("The card you missed is due again today.", "Die kaart wat jy gemis het, is vandag weer aan die beurt.") : trw("The ", "Die ") + std::to_wstring(missed) + trw(" cards you missed are due again today.", " kaarte wat jy gemis het, is vandag weer aan die beurt.");
        Layout sub = g_.layout(line, style(17, 1.5f), w);
        g_.text(sub, x, y, t.soft);
        y += g_.layoutHeight(sub) + 40;
        Layout back = g_.layout(trw("Back to the note   Enter", "Terug na die nota   Enter"), style(15, 1.4f, true), w);
        g_.text(back, x, y, u.hover == kHitBack ? t.ink : t.rubric);
        u.hits.push_back({Rect{x - 8, y - 8, g_.layoutWidth(back) + 16, 38}, kHitBack});
        return;
    }
    const Term& term = notebook_.terms()[u.queue[u.at]];
    g_.label(trw("Review   ", "Hersien   ") + std::to_wstring(std::min(u.at + 1, total)) + trw(" of ", " van ") + std::to_wstring(total), style(13, 1.4f, true), x, y - 44, w, t.faint);
    g_.pushOpacity(in, Rect{x - 20, y - 10, w + 40, H - y});
    y += (1 - in) * 10;
    Layout name = g_.layout(term.name, style(term.question ? 27.0f : 42.0f, term.question ? 1.35f : 1.15f), w);
    g_.text(name, x, y, t.ink);
    y += g_.layoutHeight(name) + 10;
    g_.label(notebook_.note(term.note).title(), style(13.5f, 1.4f, true), x, y, w, t.faint);
    y += 46;
    TextStyle as = style(18, 1.6f);
    u.answer.ensure(g_, as, w);
    float ah = std::max(g_.layoutHeight(u.answer.layout), 18 * 1.6f * (u.revealed ? 1 : 3));
    if (u.answer.text.empty() && !u.revealed) g_.label(term.question ? trw("Answer from memory. Enter shows the note.", "Antwoord uit jou geheue. Enter wys die nota.") : trw("Define it from memory. Enter shows the note.", "Definieer dit uit jou geheue. Enter wys die nota."), as, x, y, w, t.faint.with(0.6f));
    if (!u.answer.text.empty() || !u.revealed) {
        if (u.revealed) { g_.tint(u.answer.layout, 0, uint32_t(u.answer.text.size()), Role::Faint); g_.text(u.answer.layout, x, y, t.faint); }
        else u.answer.draw(g_, x, y, t, true, time_);
        y += ah + 14;
    }
    g_.fill(Rect{x, y, w, 1}, u.revealed ? t.rule : t.rubric.with(0.6f));
    y += 26;
    if (u.revealed) {
        Layout body = g_.layout(term.body, style(20, 1.6f), w);
        if (!u.answer.text.empty())
            for (const RecallMark::Word& wd : u.mark.words)
                if (!wd.hit) g_.tint(body, wd.start, wd.len, Role::Rubric);
        g_.text(body, x, y, t.ink);
        y += g_.layoutHeight(body) + 12;
        if (!term.example.empty()) {
            Layout ex = g_.layout(trw("Example: ", "Voorbeeld: ") + term.example, style(15.5f, 1.55f), w);
            g_.text(ex, x, y, t.soft);
            y += g_.layoutHeight(ex) + 12;
        }
        if (!u.answer.text.empty() && u.mark.right < int(u.mark.words.size())) {
            g_.label(trw("The words in red are in the note and missing from what you wrote.", "Die woorde in rooi is in die nota en ontbreek in wat jy geskryf het."), style(13, 1.5f), x, y, w, t.faint);
            y += 30;
        }
        y += 22;
        float bx = x;
        auto choice = [&](const std::wstring& label, int id, bool suggested) {
            Layout l = g_.layout(label, style(16, 1.4f, true), 400);
            float lw = g_.layoutWidth(l);
            g_.text(l, bx, y, u.hover == id || suggested ? t.ink : t.faint);
            if (suggested) g_.fill(Rect{bx, y + 27, lw, 1.5f}, t.rubric);
            u.hits.push_back({Rect{bx - 10, y - 8, lw + 20, 44}, id});
            bx += lw + 44;
        };
        choice(trw("Held   1", "Gehou   1"), kHitHeld, u.suggestHeld);
        choice(trw("Missed   2", "Gemis   2"), kHitMissed, !u.suggestHeld);
        g_.label(trw("Enter takes the underlined one", "Enter neem die onderstreepte een"), style(12.5f, 1.4f, true), bx + 6, y + 4, 400, t.faint.with(0.7f));
    }
    g_.popOpacity();
}

void App::drawNotes() {
    NotesUI& u = notes_;
    float a = std::clamp(u.t.v, 0.0f, 1.0f);
    if (a < 0.005f || u.cur < 0 || u.cur >= notebook_.count()) return;
    const Theme& t = theme_;
    float W = g_.width(), H = g_.height();
    float top = prefs_.classic && ownTitle_ ? 22.0f : 0.0f;
    u.hits.clear();
    g_.fill(Rect{0, top, W, H - top}, t.paper.with(a));
    g_.pushOpacity(a, Rect{0, top, W, H - top});
    if (u.review) drawNotesReview(top);
    else {
        drawNotesEditor(top);
        drawNotesList(top, a);
    }
    std::wstring close = u.review ? trw("Notes   Esc", "Notas   Esc") : trw("Close   Esc", "Maak toe   Esc");
    TextStyle cs = style(15, 1.4f, true);
    Layout cl = g_.layout(close, cs, 400);
    float cw = g_.layoutWidth(cl);
    float cap = capWidth();
    float cx = W - (cap > 0 ? cap + 20 : 48) - cw, cy = cap > 0 ? 18 : top + 30;
    g_.text(cl, cx, cy, u.hover == kHitClose ? t.ink : t.faint);
    u.hits.push_back({Rect{cx - 8, cy - 10, cw + 16, 40}, kHitClose});
    g_.popOpacity();
}

void App::addNotebookBlock(int vid) {
    std::vector<const Cite*> cites = notebook_.citing(vid);
    if (cites.empty()) return;
    addSection(trw("In your notes", "In jou notas"));
    int shown = 0;
    std::pair<int, int> last{-1, -1};
    for (const Cite* c : cites) {
        if (std::make_pair(c->note, c->line) == last) continue;
        last = {c->note, c->line};
        if (++shown > 12) break;
        const Note& n = notebook_.note(c->note);
        std::wstring body = n.lines[c->line].substr(std::min(n.lines[c->line].size(), size_t(n.parsed[c->line].lead)));
        if (c->alone && c->line + 1 < int(n.lines.size()) && n.parsed[c->line + 1].kind != LineKind::Blank) body += L"  " + n.lines[c->line + 1];
        if (body.size() > 220) body = body.substr(0, 220) + L"…";
        Action a;
        a.kind = Action::Command;
        a.s = "note:" + std::to_string(c->note) + ":" + std::to_string(c->line);
        addEntry(n.title(), body, a);
    }
}

}
