#include "app.h"
#include <algorithm>
#include <cmath>

namespace skrif {

static Color withAlpha(const Color& c, float a) { return Color{c.r, c.g, c.b, c.a * a}; }
static const float kSynPad = 44, kSynRail = 88;

static std::wstring stripSlash(const char* s) {
    std::string out;
    for (const char* p = s; *p; ++p)
        if (*p != '/') out += *p;
    return widen(out);
}

void App::openParallel(int section) {
    if (section < 0 || section >= parallels_.count()) return;
    if (syn_.section != section) {
        syn_.section = section;
        syn_.dirty = true;
        syn_.scroll.snap(0);
        syn_.fade.v = 0;
        syn_.fade.vel = 0;
        syn_.fade.target = 1;
    }
    setView(View::Parallels);
    if (paneOpen_ && mode_ == PaneMode::Sections) { docDirty_ = true; scrollToBlockY_ = -2.0f; }
    invalidate();
}

void App::parallelFor(int vid) {
    int s = parallels_.bestFor(vid);
    if (s < 0) {
        toast(widen(formatRef(lib_.canon, lib_.canon.ref(vid), RefStyle::Full, lang_)) + L"  " + trw("has no parallel passage", "het geen parallelle gedeelte nie"));
        return;
    }
    openParallel(s);
}

void App::buildSynopsis() {
    syn_.dirty = false;
    syn_.builtW = -1;
    syn_.cols.clear();
    syn_.slots.clear();
    syn_.data.clear();
    syn_.sources.clear();
    if (syn_.section < 0) return;
    const ParallelSection& s = parallels_.section(syn_.section);
    syn_.translation = primary();
    ShiftGuard guard(lib_.canon);
    for (int c = 0; c < int(s.cols.size()); ++c) {
        if (s.cols[c].empty()) continue;
        syn_.cols.push_back(c);
        syn_.slots.push_back(sectionSlots(lib_.canon, s.cols[c]));
    }
    syn_.sources.resize(syn_.cols.size());
    for (size_t i = 0; i < syn_.cols.size(); ++i)
        syn_.data.push_back(buildColumn(lib_, syn_.original ? -1 : syn_.translation, syn_.slots[i], greekTR_, &syn_.sources[i]));
    syn_.syn = alignColumns(syn_.data);
}

void App::layoutSynopsis() {
    const Canon& c = lib_.canon;
    const ParallelSection& s = parallels_.section(syn_.section);
    float W = g_.width();
    float paneFull = std::clamp(W * 0.36f, 440.0f, 560.0f);
    float viewW = W - kSynRail - (paneOpen_ ? paneFull : 0.0f);
    int n = std::max(1, int(syn_.cols.size()));
    float gap = n > 1 ? 36.0f : 0.0f;
    float avail = viewW - 2 * kSynPad;
    float colW = std::floor((avail - (n - 1) * gap) / n);
    colW = std::min(colW, zoom_ * (n <= 2 ? 27.0f : 24.0f));
    colW = std::max(colW, 150.0f);
    float total = n * colW + (n - 1) * gap;
    syn_.colW = colW;
    syn_.gap = gap;
    syn_.total = total;
    float x0 = std::floor(kSynRail + (viewW - total) * 0.5f);
    if (!syn_.originSet) { syn_.originX.snap(x0); syn_.originSet = true; }
    syn_.originX.target = x0;
    syn_.fontSize = std::round(std::clamp(colW / 20.0f, 13.5f, zoom_ * 0.9f) * 2.0f) / 2.0f;
    syn_.builtW = viewW;
    syn_.builtZoom = zoom_;

    float y = 34;
    const ParallelHeading& head = parallels_.headings()[std::max(0, s.heading)];
    const ParallelGroup& grp = parallels_.groups()[s.group];
    std::wstring kick = widen(head.title);
    CharUpperBuffW(kick.data(), DWORD(kick.size()));
    TextStyle ks;
    ks.size = 11.5f;
    ks.tracking = 1.6f;
    ks.nowrap = true;
    syn_.kicker = g_.layout(kick + L"     " + std::to_wstring(syn_.section - grp.first + 1) + L" / " + std::to_wstring(grp.count), ks, total);
    y += 24;
    TextStyle ts;
    ts.size = std::round(zoom_ * 1.45f);
    ts.leading = 1.18f;
    syn_.titleY = y;
    syn_.title = g_.layout(widen(s.title), ts, std::max(200.0f, total - 190));
    y += g_.layoutHeight(syn_.title.Get()) + 12;
    TextStyle ms;
    ms.size = 13;
    ms.nowrap = true;
    ms.tracking = 0.4f;
    syn_.modeA = g_.layout(widen(lib_.translation(syn_.translation).code), ms, 200);
    bool ot = !syn_.slots.empty() && !syn_.slots[0].empty() && c.isOT(syn_.slots[0][0]);
    syn_.modeB = g_.layout(ot ? trw("Hebrew", "Hebreeus") : trw("Greek", "Grieks"), ms, 200);
    TextStyle ls;
    ls.size = 13;
    ls.leading = 1.5f;
    std::wstring legend;
    if (n < 2) legend = trw("This passage has no parallel account in the other Gospels.", "Hierdie gedeelte het geen parallelle verslag in die ander Evangelies nie.");
    else if (n == 2) legend = syn_.original ? trw("Red marks wording found in this account alone. Grey marks words that share a root with the other account but differ in form, and the commonest small words.", "Rooi merk bewoording wat net in hierdie verslag voorkom. Grys merk woorde wat 'n stam met die ander verslag deel maar in vorm verskil, en die algemeenste klein woordjies.")
                                            : trw("Red marks wording found in this account alone; the commonest small words are left grey.", "Rooi merk bewoording wat net in hierdie verslag voorkom; die algemeenste klein woordjies bly grys.");
    else legend = syn_.original ? trw("Red marks wording found in this account alone. Grey marks words shared with only some of the others or differing in form, and the commonest small words.", "Rooi merk bewoording wat net in hierdie verslag voorkom. Grys merk woorde wat net met sommige van die ander gedeel word of in vorm verskil, en die algemeenste klein woordjies.")
                                : trw("Red marks wording found in this account alone. Grey marks words shared with only some of the others, and the commonest small words; black words stand in every account.", "Rooi merk bewoording wat net in hierdie verslag voorkom. Grys merk woorde wat net met sommige van die ander gedeel word, en die algemeenste klein woordjies; swart woorde staan in elke verslag.");
    syn_.legendY = y;
    syn_.legend = g_.layout(legend, ls, total);
    y += g_.layoutHeight(syn_.legend.Get()) + 6;
    syn_.notes.clear();
    int ctxBook = syn_.slots.empty() ? -1 : c.ref(syn_.slots[0][0]).book;
    for (const std::string& note : s.notes) {
        SynNote sn;
        TextStyle ns;
        ns.size = 14.5f;
        ns.leading = 1.5f;
        sn.layout = g_.layout(widen(note), ns, total);
        std::string_view view = note;
        for (const TextRef& r : findRefs(c, note, ctxBook)) {
            uint32_t st = uint32_t(widen(view.substr(0, r.start)).size());
            uint32_t ln = uint32_t(widen(view.substr(r.start, r.length)).size());
            sn.links.push_back(SynNote::Link{st, ln, r.span});
            g_.tint(sn.layout.Get(), st, ln, Role::Rubric);
        }
        sn.y = y + 4;
        sn.h = g_.layoutHeight(sn.layout.Get());
        y = sn.y + sn.h;
        syn_.notes.push_back(std::move(sn));
    }
    y += 26;
    syn_.headY = y;
    syn_.heads.clear();
    syn_.headSpans.clear();
    TextStyle hs;
    hs.size = 12.5f;
    hs.tracking = 0.9f;
    hs.nowrap = true;
    for (size_t i = 0; i < syn_.cols.size(); ++i) {
        const std::vector<Span>& spans = s.cols[syn_.cols[i]];
        std::wstring label;
        int lastBook = -1;
        for (const Span& sp : spans) {
            if (!label.empty()) label += L"; ";
            Ref a = c.ref(sp.a);
            label += widen(a.book == lastBook ? formatSpanShort(c, sp, a.book, -1, lang_) : formatSpan(c, sp, RefStyle::Full, lang_));
            lastBook = a.book;
        }
        syn_.heads.push_back(g_.layout(label, hs, colW));
        syn_.headSpans.push_back(Span{spans.front().a, spans.back().b});
    }
    y += 30;
    syn_.rowsY = y;

    int nc = int(syn_.cols.size());
    syn_.where.assign(nc, {});
    std::vector<std::vector<int>> firstTok(nc);
    for (int ci = 0; ci < nc; ++ci) {
        syn_.where[ci].assign(syn_.data[ci].keys.size(), {-1, -1});
        firstTok[ci].assign(syn_.slots[ci].size() + 1, int(syn_.data[ci].keys.size()));
        for (int t = int(syn_.data[ci].keys.size()) - 1; t >= 0; --t) firstTok[ci][syn_.data[ci].verse[t]] = t;
        for (int v = int(syn_.slots[ci].size()) - 1; v >= 0; --v) firstTok[ci][v] = std::min(firstTok[ci][v], firstTok[ci][v + 1]);
    }
    uint8_t present = 0;
    for (int ci = 0; ci < nc; ++ci)
        if (!syn_.data[ci].keys.empty()) present |= uint8_t(1u << ci);
    auto roleFor = [&](int ci, int t) -> Role {
        uint8_t all = uint8_t(present & ~(1u << ci));
        if (!all) return Role::Ink;
        uint8_t m = syn_.syn.matched[ci][t];
        if (m == 0) return syn_.data[ci].weights[t] < 0.47f ? Role::Dim : Role::Rubric;
        if (syn_.original) return syn_.syn.exact[ci][t] == all ? Role::Ink : Role::Dim;
        return m == all ? Role::Ink : Role::Dim;
    };
    syn_.rows.clear();
    float fs = syn_.fontSize;
    for (const Synopsis::Row& r : syn_.syn.rows) {
        SynRowUI row;
        row.cells.resize(nc);
        int ri = int(syn_.rows.size());
        for (int ci = 0; ci < nc; ++ci) {
            if (r.a[ci] < 0) continue;
            SynCellUI& cell = row.cells[ci];
            std::wstring text;
            std::vector<std::pair<uint32_t, Role>> roles;
            bool cellOT = c.isOT(syn_.slots[ci][r.a[ci]]);
            bool rtl = syn_.original && cellOT;
            for (int vi = r.a[ci]; vi <= r.b[ci]; ++vi) {
                int slot = syn_.slots[ci][vi];
                Ref vr = c.ref(slot);
                int chapterIdx = c.chapterIndex(vr.book, vr.chapter);
                std::wstring verseText;
                std::vector<SynWordUI> words;
                if (!syn_.original) {
                    std::string_view stored = lib_.text(syn_.translation, slot);
                    Marked m = decodeMarked(stored, true);
                    if (m.joined || m.text.empty()) continue;
                    verseText = m.text;
                    for (int t = firstTok[ci][vi]; t < firstTok[ci][vi + 1]; ++t) {
                        uint32_t bs = syn_.sources[ci].start[t], be = bs + syn_.sources[ci].len[t];
                        words.push_back(SynWordUI{m.at[bs], m.at[be] - m.at[bs], t});
                    }
                } else {
                    Arr<OrigWord> ws = lib_.words(slot);
                    for (int t = firstTok[ci][vi]; t < firstTok[ci][vi + 1]; ++t) {
                        int oi = syn_.sources[ci].orig[t];
                        if (oi < 0 || size_t(oi) >= ws.n) continue;
                        std::wstring surf = stripSlash(lib_.str(ws[oi].text));
                        if (!verseText.empty() && verseText.back() != 0x05BE) verseText += L' ';
                        words.push_back(SynWordUI{uint32_t(verseText.size()), uint32_t(surf.size()), t});
                        verseText += surf;
                    }
                    if (verseText.empty()) continue;
                }
                if (!text.empty()) text += L"  ";
                std::wstring num = std::to_wstring(c.shown(chapterIdx, vr.verse));
                if (vi == r.a[ci] && (vi == 0 || c.ref(syn_.slots[ci][vi - 1]).chapter != vr.chapter || c.ref(syn_.slots[ci][vi - 1]).book != vr.book) && c.chaptersIn[vr.book] > 1)
                    num = std::to_wstring(vr.chapter) + L":" + num;
                cell.nums.push_back(SynNumUI{uint32_t(text.size()), uint32_t(num.size()), slot});
                text += num + L" ";
                uint32_t base = uint32_t(text.size());
                text += verseText;
                for (SynWordUI w : words) {
                    w.start += base;
                    roles.push_back({uint32_t(cell.words.size()), roleFor(ci, w.token)});
                    syn_.where[ci][w.token] = {ri, int(cell.words.size())};
                    cell.words.push_back(w);
                }
            }
            if (text.empty()) continue;
            TextStyle st;
            st.size = rtl ? fs * 1.12f : fs;
            st.leading = rtl ? 1.62f : 1.55f;
            st.rtl = rtl;
            cell.rtl = rtl;
            cell.layout = g_.layout(text, st, colW);
            for (const SynNumUI& nu : cell.nums) {
                g_.size(cell.layout.Get(), nu.start, nu.len, fs * 0.64f);
                g_.tint(cell.layout.Get(), nu.start, nu.len, Role::Rubric);
                g_.face(cell.layout.Get(), nu.start, nu.len, Face::Body);
            }
            for (auto& [wi, role] : roles)
                if (role != Role::Ink) g_.tint(cell.layout.Get(), cell.words[wi].start, cell.words[wi].len, role);
            cell.h = g_.layoutHeight(cell.layout.Get());
        }
        for (const SynCellUI& cell : row.cells) row.h = std::max(row.h, cell.h);
        if (row.h <= 0) continue;
        row.y = y;
        y += row.h + fs * 0.95f;
        syn_.rows.push_back(std::move(row));
    }
    for (int ci = 0; ci < nc; ++ci)
        for (auto& w : syn_.where[ci])
            if (w.first >= int(syn_.rows.size())) w = {-1, -1};
    syn_.navY = y + 26;
    TextStyle vs;
    vs.size = 14;
    vs.nowrap = true;
    syn_.prev.Reset();
    syn_.next.Reset();
    if (syn_.section > 0) syn_.prev = g_.layout(widen(parallels_.section(syn_.section - 1).title), vs, total * 0.45f);
    if (syn_.section + 1 < parallels_.count()) {
        TextStyle rs = vs;
        rs.right = true;
        syn_.next = g_.layout(widen(parallels_.section(syn_.section + 1).title), rs, total * 0.45f);
    }
    syn_.height = syn_.navY + 64;
}

void App::drawSynopsis(float alpha) {
    if (syn_.section < 0 || alpha < 0.01f) return;
    if (!syn_.original && syn_.translation != primary()) syn_.dirty = true;
    if (syn_.dirty) buildSynopsis();
    float W = g_.width();
    float paneFull = std::clamp(W * 0.36f, 440.0f, 560.0f);
    float viewW = W - kSynRail - (paneOpen_ ? paneFull : 0.0f);
    if (std::fabs(viewW - syn_.builtW) > 0.5f || syn_.builtZoom != zoom_) layoutSynopsis();
    const Theme& t = theme_;
    Rect area = geo_.reader;
    float fade = std::clamp(syn_.fade.v, 0.0f, 1.0f);
    float a = alpha * fade;
    g_.pushClip(area);
    g_.pushOpacity(a, area);
    float lift = (1.0f - fade) * 10.0f + (1.0f - alpha) * 14.0f;
    float oy = area.y - syn_.scroll.v + lift;
    float x0 = std::round(syn_.originX.v);
    float total = syn_.total;
    TextStyle sub;
    g_.text(syn_.kicker.Get(), x0, oy + 34, t.rubric);
    g_.text(syn_.title.Get(), x0, oy + syn_.titleY, t.ink);
    {
        float bw = g_.layoutWidth(syn_.modeB.Get()), aw = g_.layoutWidth(syn_.modeA.Get());
        float bx = x0 + total - bw, ax = bx - 22 - aw;
        float my = oy + syn_.titleY + 10;
        bool hotA = syn_.hoverMode == 1, hotB = syn_.hoverMode == 2;
        g_.text(syn_.modeA.Get(), ax, my, !syn_.original ? t.ink : (hotA ? t.soft : t.faint));
        g_.text(syn_.modeB.Get(), bx, my, syn_.original ? t.ink : (hotB ? t.soft : t.faint));
        float ux = syn_.original ? bx : ax, uw = syn_.original ? bw : aw;
        g_.fill(Rect{ux, my + 20, uw, 1.2f}, t.rubric);
    }
    g_.text(syn_.legend.Get(), x0, oy + syn_.legendY, t.faint);
    for (size_t ni = 0; ni < syn_.notes.size(); ++ni) {
        SynNote& sn = syn_.notes[ni];
        if (syn_.hoverNote == int(ni) && syn_.hoverLink >= 0 && syn_.hoverLink < int(sn.links.size())) {
            const SynNote::Link& lk = sn.links[syn_.hoverLink];
            for (const Rect& q : g_.rangeRects(sn.layout.Get(), lk.start, lk.len)) g_.fill(Rect{x0 + q.x, oy + sn.y + q.y + q.h - 3.5f, q.w, 1}, t.rubric);
        }
        g_.text(sn.layout.Get(), x0, oy + sn.y, t.soft);
    }
    float colStep = syn_.colW + syn_.gap;
    int nc = int(syn_.cols.size());
    float hy = oy + syn_.headY;
    for (int ci = 0; ci < nc; ++ci) {
        float cx = x0 + ci * colStep;
        bool hot = syn_.hoverHead == ci;
        g_.text(syn_.heads[ci].Get(), cx, hy, hot ? t.ink : t.rubric);
        float ry = std::round(hy + 25) + 0.5f;
        g_.line(cx, ry, cx + syn_.colW, ry, t.rule, 1);
        g_.line(cx, ry, cx + 40, ry, t.rubric, 1);
    }
    float fs = syn_.fontSize;
    std::vector<std::pair<int, int>> lit;
    if (syn_.hoverCol >= 0 && syn_.hoverToken >= 0 && syn_.hoverCol < nc && syn_.hoverToken < int(syn_.where[syn_.hoverCol].size())) {
        lit.push_back({syn_.hoverCol, syn_.hoverToken});
        const auto& partners = syn_.syn.partner[syn_.hoverCol][syn_.hoverToken];
        for (int d = 0; d < nc; ++d)
            if (d != syn_.hoverCol && partners[d] >= 0) lit.push_back({d, partners[d]});
    }
    for (size_t ri = 0; ri < syn_.rows.size(); ++ri) {
        SynRowUI& row = syn_.rows[ri];
        float ry = oy + row.y;
        if (ry + row.h < area.y - 40 || ry > area.b() + 40) continue;
        for (int ci = 0; ci < nc; ++ci) {
            SynCellUI& cell = row.cells[ci];
            if (!cell.layout) continue;
            float cx = x0 + ci * colStep;
            float lh = cell.rtl ? fs * 1.12f * 1.62f : fs * 1.55f;
            for (auto [lc, lt] : lit) {
                if (lc != ci) continue;
                auto w = syn_.where[lc][lt];
                if (w.first != int(ri) || w.second < 0) continue;
                const SynWordUI& sw = cell.words[w.second];
                for (const Rect& q : g_.rangeRects(cell.layout.Get(), sw.start, sw.len)) {
                    float inset = (q.h - lh * 0.84f) * 0.5f;
                    g_.fillRound(Rect{cx + q.x - 2, ry + q.y + inset, q.w + 4, q.h - 2 * inset}, 2.5f, lc == syn_.hoverCol ? t.wash : t.mark);
                }
            }
            if (syn_.hoverNumCol == ci && syn_.hoverNum >= 0 && syn_.hoverNum < int(cell.nums.size()) && syn_.hoverNum >= 0) {
                const SynNumUI& nu = cell.nums[syn_.hoverNum];
                for (const Rect& q : g_.rangeRects(cell.layout.Get(), nu.start, nu.len)) g_.fill(Rect{cx + q.x, ry + q.y + q.h - 4.0f, q.w, 1}, t.rubric);
            }
            g_.text(cell.layout.Get(), cx, ry, t.ink);
        }
    }
    float ny = oy + syn_.navY;
    TextStyle cap;
    cap.size = 11;
    cap.tracking = 1.4f;
    cap.nowrap = true;
    g_.line(x0, std::round(ny - 14) + 0.5f, x0 + total, std::round(ny - 14) + 0.5f, t.rule, 1);
    if (syn_.prev) {
        g_.label(trw("PREVIOUS", "VORIGE"), cap, x0, ny, 200, t.faint);
        g_.text(syn_.prev.Get(), x0, ny + 18, syn_.hoverNav == -1 ? t.ink : t.soft);
    }
    if (syn_.next) {
        TextStyle rc = cap;
        rc.right = true;
        g_.label(trw("NEXT", "VOLGENDE"), rc, x0 + total - 200, ny, 200, t.faint);
        g_.text(syn_.next.Get(), x0 + total - total * 0.45f, ny + 18, syn_.hoverNav == 1 ? t.ink : t.soft);
    }
    g_.popOpacity();
    float viewH = area.h;
    float maxScroll = std::max(0.0f, syn_.height - viewH * 0.75f);
    if (maxScroll > 1) {
        float trackH = viewH - 24;
        float thumbH = std::max(30.0f, trackH * viewH / (syn_.height + viewH * 0.25f));
        float ty = area.y + 12 + (trackH - thumbH) * std::clamp(syn_.scroll.v / maxScroll, 0.0f, 1.0f);
        g_.fill(Rect{area.r() - 8, ty, 2, thumbH}, withAlpha(t.faint, 0.4f * a));
    }
    g_.popClip();
    (void)sub;
}

Action App::synopsisHit(float x, float y, bool click) {
    Action none;
    syn_.hoverCol = syn_.hoverToken = syn_.hoverHead = syn_.hoverNum = syn_.hoverNumCol = syn_.hoverNote = syn_.hoverLink = -1;
    syn_.hoverNav = syn_.hoverMode = 0;
    if (syn_.section < 0 || syn_.dirty || !geo_.reader.has(x, y)) return none;
    const Canon& c = lib_.canon;
    float oy = geo_.reader.y - syn_.scroll.v;
    float x0 = std::round(syn_.originX.v);
    float total = syn_.total;
    {
        float bw = g_.layoutWidth(syn_.modeB.Get()), aw = g_.layoutWidth(syn_.modeA.Get());
        float bx = x0 + total - bw, ax = bx - 22 - aw;
        float my = oy + syn_.titleY + 10;
        if (y >= my - 8 && y < my + 26) {
            Action a;
            a.kind = Action::Command;
            if (x >= ax - 8 && x < ax + aw + 8) { syn_.hoverMode = 1; if (syn_.original) { a.s = "synmode"; return a; } return none; }
            if (x >= bx - 8 && x < bx + bw + 8) { syn_.hoverMode = 2; if (!syn_.original) { a.s = "synmode"; return a; } return none; }
        }
    }
    for (size_t ni = 0; ni < syn_.notes.size(); ++ni) {
        SynNote& sn = syn_.notes[ni];
        float ny = oy + sn.y;
        if (y < ny || y >= ny + sn.h) continue;
        bool inside = false;
        int pos = g_.hitTest(sn.layout.Get(), x - x0, y - ny, &inside);
        if (!inside) return none;
        for (size_t li = 0; li < sn.links.size(); ++li)
            if (uint32_t(pos) >= sn.links[li].start && uint32_t(pos) < sn.links[li].start + sn.links[li].len) {
                syn_.hoverNote = int(ni);
                syn_.hoverLink = int(li);
                Action a;
                a.kind = Action::Go;
                a.a = sn.links[li].span.a;
                a.b = sn.links[li].span.b;
                return a;
            }
        return none;
    }
    float colStep = syn_.colW + syn_.gap;
    int nc = int(syn_.cols.size());
    int ci = int(std::floor((x - x0) / colStep));
    bool inCol = ci >= 0 && ci < nc && x - x0 - ci * colStep <= syn_.colW + 4;
    float hy = oy + syn_.headY;
    if (inCol && y >= hy - 4 && y < hy + 26) {
        syn_.hoverHead = ci;
        Action a;
        a.kind = Action::Go;
        a.a = syn_.headSpans[ci].a;
        a.b = syn_.headSpans[ci].b;
        return a;
    }
    float ny = oy + syn_.navY;
    if (y >= ny - 4 && y < ny + 42) {
        if (syn_.prev && x >= x0 && x < x0 + total * 0.45f) {
            syn_.hoverNav = -1;
            Action a;
            a.kind = Action::Parallel;
            a.a = syn_.section - 1;
            return a;
        }
        if (syn_.next && x >= x0 + total * 0.55f && x < x0 + total) {
            syn_.hoverNav = 1;
            Action a;
            a.kind = Action::Parallel;
            a.a = syn_.section + 1;
            return a;
        }
        return none;
    }
    if (!inCol) return none;
    float cx = x0 + ci * colStep;
    for (size_t ri = 0; ri < syn_.rows.size(); ++ri) {
        SynRowUI& row = syn_.rows[ri];
        float ry = oy + row.y;
        if (y < ry - 2 || y >= ry + row.h + syn_.fontSize * 0.95f) continue;
        SynCellUI& cell = row.cells[ci];
        if (!cell.layout) return none;
        bool inside = false;
        int pos = g_.hitTest(cell.layout.Get(), x - cx, y - ry, &inside);
        if (!inside) return none;
        for (size_t k = 0; k < cell.nums.size(); ++k)
            if (uint32_t(pos) >= cell.nums[k].start && uint32_t(pos) < cell.nums[k].start + cell.nums[k].len + 1) {
                syn_.hoverNumCol = ci;
                syn_.hoverNum = int(k);
                Action a;
                a.kind = Action::Mode;
                a.a = int(PaneMode::Verse);
                a.b = cell.nums[k].slot;
                return a;
            }
        for (const SynWordUI& w : cell.words) {
            if (uint32_t(pos) < w.start || uint32_t(pos) >= w.start + w.len) continue;
            syn_.hoverCol = ci;
            syn_.hoverToken = w.token;
            int vi = syn_.data[ci].verse[w.token];
            int slot = syn_.slots[ci][vi];
            Action a;
            if (syn_.original) {
                Arr<OrigWord> ws = lib_.words(slot);
                int oi = syn_.sources[ci].orig[w.token];
                if (oi >= 0 && size_t(oi) < ws.n && ws[oi].lex != kNone) {
                    a.kind = Action::Word;
                    a.a = int(ws[oi].lex);
                    a.b = slot;
                    a.c = oi;
                }
            } else if (syn_.translation == lib_.taggedTranslation()) {
                uint32_t bs = syn_.sources[ci].start[w.token];
                for (const TagSpan& sp : lib_.tags(slot))
                    if (sp.start <= bs && bs < uint32_t(sp.start) + sp.len) {
                        Arr<uint16_t> nums = lib_.tagNums(sp);
                        if (nums.n) {
                            a.kind = Action::Strong;
                            a.a = nums[nums.n - 1];
                            a.b = c.isOT(slot) ? 1 : 0;
                            a.c = slot;
                        }
                        break;
                    }
            }
            (void)click;
            return a;
        }
        return none;
    }
    return none;
}

void App::buildSectionsDoc() {
    addText(trw("Parallel passages", "Parallelle gedeeltes"), 23, Role::Ink, 1.25f);
    addSpace(18);
    int lastHeading = -1, lastGroup = -1;
    for (int i = 0; i < parallels_.count(); ++i) {
        const ParallelSection& s = parallels_.section(i);
        if (s.group != lastGroup) {
            lastGroup = s.group;
            if (i > 0) addSpace(22);
            addText(widen(parallels_.groups()[s.group].title), 18, Role::Ink, 1.3f);
            addSpace(10);
        }
        if (s.heading != lastHeading) {
            lastHeading = s.heading;
            addSpace(8);
            addText(widen(parallels_.headings()[s.heading].title), 12.5f, Role::Rubric).style.tracking = 0.6f;
            addSpace(6);
        }
        const ParallelGroup& g = parallels_.groups()[s.group];
        Block& b = addText(widen(s.title), 14.5f, i == syn_.section ? Role::Ink : Role::Soft, 1.45f);
        b.label = std::to_wstring(i - g.first + 1);
        b.indent = 44;
        b.act.kind = Action::Parallel;
        b.act.a = i;
        if (i == syn_.section && view_ == View::Parallels) b.slot = -2;
        addSpace(4);
    }
    addSpace(40);
}

void App::addParallelBlock(int vid) {
    const Canon& c = lib_.canon;
    std::vector<int> found;
    for (int s : parallels_.containing(vid))
        if (parallels_.section(s).filled() >= 2) found.push_back(s);
    if (found.empty()) return;
    addSpace(22);
    addText(trw("Parallel passages", "Parallelle gedeeltes"), 12.5f, Role::Rubric).style.tracking = 0.6f;
    addSpace(8);
    Ref here = c.ref(vid);
    for (int s : found) {
        const ParallelSection& sec = parallels_.section(s);
        std::wstring refs;
        for (const auto& col : sec.cols) {
            if (col.empty()) continue;
            Ref a = c.ref(col.front().a);
            if (a.book == here.book && vid >= col.front().a && vid <= col.back().b) continue;
            if (!refs.empty()) refs += L", ";
            refs += widen(formatSpan(c, col.front(), RefStyle::Full, lang_));
        }
        std::wstring title = widen(sec.title);
        Block& b = addText(title + L"\n" + refs, 14.5f, Role::Faint, 1.5f);
        Action a;
        a.kind = Action::Parallel;
        a.a = s;
        b.links.push_back(Block::Link{0, uint32_t(title.size()), a});
        b.tints.push_back(Block::Tint{0, uint32_t(title.size()), Role::Rubric, Face::Body, 0});
        addSpace(8);
    }
}

}
