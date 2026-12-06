#include "app.h"
#include <algorithm>
#include <cmath>

namespace skrif {

bool Spring::step(float dt, float k) {
    if (!moving()) return false;
    float c = 2.0f * std::sqrt(k);
    int n = std::max(1, int(std::ceil(dt / 0.004f)));
    float h = dt / float(n);
    for (int i = 0; i < n; ++i) {
        float a = -k * (v - target) - c * vel;
        vel += a * h;
        v += vel * h;
    }
    if (std::fabs(v - target) < 0.0008f && std::fabs(vel) < 0.01f) { v = target; vel = 0; }
    return true;
}

Marked decodeMarked(std::string_view s, bool wantMap) {
    Marked m;
    if (wantMap) m.at.resize(s.size() + 1);
    struct Open { char kind; uint32_t start; };
    std::vector<Open> stack;
    std::string head;
    bool inHead = false;
    size_t i = 0;
    while (i < s.size()) {
        char c = s[i];
        if (wantMap) m.at[i] = uint32_t(m.text.size());
        if (uint8_t(c) < 0x20 && c != '\n') {
            switch (c) {
                case mark::Para: m.para = true; break;
                case mark::Joined: m.joined = true; break;
                case mark::HeadOn: inHead = true; break;
                case mark::HeadOff: inHead = false; break;
                case mark::AddOn: case mark::RedOn: case mark::NameOn: case mark::BoldOn:
                    stack.push_back(Open{c, uint32_t(m.text.size())});
                    break;
                case mark::AddOff: case mark::RedOff: case mark::NameOff: case mark::BoldOff:
                    for (size_t k = stack.size(); k-- > 0;)
                        if (stack[k].kind == char(c - 1)) {
                            m.runs.push_back(Marked::Run{stack[k].start, uint32_t(m.text.size()) - stack[k].start, stack[k].kind});
                            stack.erase(stack.begin() + k);
                            break;
                        }
                    break;
            }
            ++i;
            continue;
        }
        if (inHead) { head += c; ++i; continue; }
        size_t j = i;
        uint32_t cp = decodeUtf8(s, j);
        if (wantMap)
            for (size_t k = i + 1; k < j; ++k) m.at[k] = uint32_t(m.text.size());
        if (cp >= 0x10000) {
            cp -= 0x10000;
            m.text += wchar_t(0xD800 + (cp >> 10));
            m.text += wchar_t(0xDC00 + (cp & 0x3FF));
        } else m.text += wchar_t(cp);
        i = j;
    }
    if (wantMap) m.at[s.size()] = uint32_t(m.text.size());
    for (const Open& o : stack) m.runs.push_back(Marked::Run{o.start, uint32_t(m.text.size()) - o.start, o.kind});
    m.head = widen(head);
    return m;
}

static const float kTopH = 56, kRailW = 88, kGutterW = 44, kMarginW = 176, kMarginGap = 30, kSidePad = 36;

void App::computeGeo() {
    if (prefs_.classic) { computeRetroGeo(); return; }
    float W = g_.width(), H = g_.height();
    float paneFull = std::clamp(W * 0.36f, 440.0f, 560.0f);
    float paneNow = paneFull * paneT_.v;
    float paneTarget = paneOpen_ ? paneFull : 0.0f;
    geo_.rail = Rect{0, 0, kRailW, H};
    geo_.pane = Rect{W - paneNow, kTopH, paneFull, H - kTopH};
    geo_.top = Rect{kRailW, 0, W - kRailW, kTopH};
    geo_.reader = Rect{kRailW, kTopH, W - kRailW - paneNow, H - kTopH};
    float readerTargetW = W - kRailW - paneTarget;
    int ncol = std::max(1, int(columns_.size()));
    float gap = ncol > 1 ? 44.0f : 0.0f;
    float avail = readerTargetW - 2 * kSidePad - kGutterW - (ncol - 1) * gap;
    float colMax = ncol == 1 ? zoom_ * 33.0f : zoom_ * 25.0f;
    float needMargins = 2 * (kMarginW + kMarginGap);
    float comfortable = ncol == 1 ? zoom_ * 24.0f : zoom_ * 17.0f;
    bool margins = (avail - needMargins) / ncol >= comfortable;
    float colW = std::floor(std::min(colMax, (avail - (margins ? needMargins : 0)) / ncol));
    colW = std::max(colW, 180.0f);
    float total = kGutterW + ncol * colW + (ncol - 1) * gap + (margins ? needMargins : 0);
    float x0 = std::floor(kRailW + (readerTargetW - total) * 0.5f);
    geo_.ncol = ncol;
    geo_.margins = margins;
    geo_.colW = colW;
    geo_.colGap = gap;
    geo_.leftW = geo_.rightW = kMarginW;
    float textOrigin = x0 + (margins ? kMarginW + kMarginGap : 0);
    if (!originSet_) { originX_.snap(textOrigin); marginA_.snap(margins ? 1.0f : 0.0f); originSet_ = true; }
    originX_.target = textOrigin;
    marginA_.target = margins ? 1.0f : 0.0f;
    float ox = std::round(originX_.v);
    geo_.gutterX = ox;
    geo_.gutterW = kGutterW;
    geo_.textX = ox + kGutterW;
    geo_.leftX = ox - kMarginGap - kMarginW;
    geo_.rightX = geo_.textX + ncol * colW + (ncol - 1) * gap + kMarginGap;
}

Lang App::langOf(int translation) const {
    if (translation < 0) return lang_;
    std::string_view l = lib_.translation(translation).lang;
    return l == "af" ? Lang::Afrikaans : l == "nl" ? Lang::Dutch : Lang::English;
}

void App::applyNumbering() {
    lib_.canon.shift = lib_.shift(primary());
}

static std::wstring stripSlashes(const char* s) {
    std::string out;
    for (const char* p = s; *p; ++p)
        if (*p != '/') out += *p;
    return widen(out);
}

static std::wstring shortBook(int book, Lang lang) {
    if (lang != Lang::Dutch) {
        std::string a = lang == Lang::Afrikaans ? kBookInfo[book].afAbbr : kBookInfo[book].abbr;
        if (!a.empty() && a.back() == '.') a.pop_back();
        return widen(a);
    }
    std::wstring n = widen(bookName(book, lang));
    size_t keep = (n.size() > 2 && n[1] == L' ') ? 5 : 3;
    if (n.size() > keep + 1) n = n.substr(0, keep);
    return n;
}
void App::buildRow(Row& row, int ci, int slot) {
    const Canon& c = lib_.canon;
    const int V = c.verseCount();
    bool isTitle = slot >= V;
    row.slot = slot;
    row.vid = isTitle ? -1 : slot;
    row.cells.clear();
    row.textH = 0;
    TextStyle st;
    st.size = isTitle ? zoom_ * 0.88f : zoom_;
    st.leading = prefs_.classic ? 1.4f : 1.5f;
    int tagged = lib_.taggedTranslation();
    for (int src : columns_) {
        Cell cell;
        cell.source = src;
        if (src == kOriginal) {
            bool ot = lib_.slotIsOT(slot);
            Arr<OrigWord> words = lib_.words(slot);
            std::wstring text;
            for (size_t i = 0; i < words.n; ++i) {
                const OrigWord& w = words[i];
                if (!ot && !(w.flags & (greekTR_ ? wflag::TR : wflag::NA))) continue;
                std::wstring surf = stripSlashes(lib_.str(w.text));
                if (surf.empty()) continue;
                if (!text.empty() && text.back() != 0x05BE) text += L' ';
                Cell::Word wd;
                wd.start = uint32_t(text.size());
                wd.len = uint32_t(surf.size());
                wd.strong[0] = w.strong;
                wd.orig = int(i);
                cell.words.push_back(wd);
                text += surf;
            }
            TextStyle os = st;
            os.rtl = ot;
            os.size = st.size * (ot ? 1.13f : 1.0f);
            os.leading = prefs_.classic && !ot ? 1.4f : 1.55f;
            cell.rtl = ot;
            cell.layout = g_.layout(text, os, geo_.colW);
            if (isTitle) g_.tint(cell.layout, 0, uint32_t(text.size()), Role::Soft);
        } else {
            std::string_view stored = lib_.text(src, slot);
            Marked m = decodeMarked(stored, true);
            if (!m.joined && !m.text.empty()) {
                uint32_t off = 0;
                std::wstring text;
                if (m.para && !isTitle && prefs_.pilcrow) { text = L"¶ "; off = 2; }
                text += m.text;
                cell.layout = g_.layout(text, st, geo_.colW);
                if (isTitle) g_.tint(cell.layout, 0, uint32_t(text.size()), Role::Soft);
                if (off) g_.tint(cell.layout, 0, 1, Role::Rubric);
                for (const Marked::Run& r : m.runs) {
                    if (r.kind == mark::AddOn && prefs_.dimSupplied) g_.tint(cell.layout, r.start + off, r.len, Role::Dim);
                    else if (r.kind == mark::RedOn && redLetter_) g_.tint(cell.layout, r.start + off, r.len, Role::Rubric);
                }
                Arr<TagSpan> spans = (src == tagged && !isTitle) ? lib_.tags(slot) : Arr<TagSpan>{};
                size_t si = 0;
                int tokenIndex = 0;
                tokenize(stored, [&](std::string_view, uint32_t bs, uint32_t be) {
                    Cell::Word wd;
                    wd.start = m.at[bs] + off;
                    wd.len = m.at[be] - m.at[bs];
                    wd.token = tokenIndex++;
                    while (si < spans.n && uint32_t(spans[si].start) + spans[si].len <= bs) ++si;
                    if (si < spans.n && spans[si].start <= bs) {
                        Arr<uint16_t> nums = lib_.tagNums(spans[si]);
                        int k = 0;
                        for (size_t q = nums.n; q-- > 0 && k < 3;) wd.strong[k++] = nums[q];
                    }
                    cell.words.push_back(wd);
                });
                if (src == primary()) {
                    row.para = m.para;
                    if (!m.head.empty() && prefs_.headings) row.head = m.head;
                }
            }
        }
        cell.h = cell.layout ? g_.layoutHeight(cell.layout) : 0;
        row.textH = std::max(row.textH, cell.h);
        row.cells.push_back(std::move(cell));
    }
    row.number.reset();
    if (!isTitle) {
        Ref r = c.ref(slot);
        std::wstring num;
        for (int k = 0; k < row.span; ++k) {
            if (k) num += L"\n";
            num += std::to_wstring(c.shown(ci, r.verse + k));
        }
        TextStyle ns;
        ns.size = zoom_ * (prefs_.classic ? 0.7f : 0.62f);
        ns.leading = zoom_ * (prefs_.classic ? 1.4f : 1.5f) / ns.size;
        ns.right = true;
        ns.nowrap = true;
        row.number = g_.layout(num, ns, kGutterW - 14);
    }
    row.left.clear();
    row.right.clear();
    if (!isTitle) {
        Ref r = c.ref(slot);
        for (const XRef& x : lib_.xrefs(slot)) {
            if (!prefs_.xrefs) break;
            if (!spanShelved(Span{x.a, x.b})) continue;
            MarginItem it;
            it.target = Span{x.a, x.b};
            it.label = widen(formatSpanShort(c, it.target, r.book, r.chapter, lang_));
            it.act.kind = Action::Go;
            it.act.a = x.a;
            it.act.b = x.b;
            row.left.push_back(std::move(it));
            if (row.left.size() >= 40) break;
        }
        for (const Commandment& cm : commandmentsAt(c, slot, prefs_.decalogue)) {
            if (!prefs_.commandments) break;
            MarginItem it;
            it.label = trw("Commandment ", "Gebod ") + widen(cm.label);
            int si = catechismOn(cm.number);
            if (si >= 0) { it.act.kind = Action::Conf; it.act.a = si; }
            row.right.push_back(std::move(it));
        }
        for (int li : readings_.at(slot)) {
            if (!prefs_.disputed) break;
            const Locus& l = readings_.locus(li);
            bool starts = false;
            for (const Span& sp : l.refs) starts = starts || sp.a == slot;
            if (!starts) continue;
            MarginItem it;
            it.label = widen(l.title);
            it.act.kind = Action::Reading;
            it.act.a = li;
            row.right.push_back(std::move(it));
        }
        for (int ps : parallels_.containing(slot)) {
            if (!prefs_.parallels) break;
            const ParallelSection& sec = parallels_.section(ps);
            if (sec.filled() < 2) continue;
            bool starts = false;
            for (const auto& col : sec.cols)
                for (const Span& sp : col) starts = starts || sp.a == slot;
            if (!starts) continue;
            std::wstring label = L"par.";
            int added = 0;
            for (const auto& col : sec.cols) {
                if (col.empty()) continue;
                bool mine = false;
                for (const Span& sp : col) mine = mine || (slot >= sp.a && slot <= sp.b);
                if (mine) continue;
                Ref o = c.ref(col.front().a);
                label += (added++ ? L", " : L" ") + shortBook(o.book, lang_) + (c.chaptersIn[o.book] > 1 ? L" " + std::to_wstring(o.chapter) : L"");
            }
            if (!added) continue;
            MarginItem it;
            it.label = label;
            it.act.kind = Action::Parallel;
            it.act.a = ps;
            row.right.push_back(std::move(it));
        }
        if (prefs_.notes && user_.hasNote(slot)) {
            MarginItem it;
            std::string n = user_.note(slot);
            size_t nl = n.find('\n');
            std::wstring w = widen(n.substr(0, nl));
            if (w.size() > 26) w = w.substr(0, 25) + L"…";
            it.label = w;
            it.act.kind = Action::Mode;
            it.act.a = int(PaneMode::Verse);
            it.act.b = slot;
            row.right.push_back(std::move(it));
        }
        if (prefs_.notes && notebook_.cited(slot)) {
            int lastNote = -1;
            for (const Cite* c : notebook_.citing(slot)) {
                if (c->note == lastNote) continue;
                lastNote = c->note;
                MarginItem it;
                std::wstring w = notebook_.note(c->note).title();
                if (w.size() > 26) w = w.substr(0, 25) + L"…";
                it.label = w;
                it.act.kind = Action::Command;
                it.act.s = "note:" + std::to_string(c->note) + ":" + std::to_string(c->line);
                row.right.push_back(std::move(it));
            }
        }
        for (uint32_t si : orderedCiting(slot)) {
            if (!prefs_.confessions) break;
            const ConfSection& s = lib_.secs[si];
            MarginItem it;
            it.label = widen(std::string(lib_.str(lib_.docs[s.doc].code)) + " " + lib_.str(s.label));
            it.act.kind = Action::Conf;
            it.act.a = int(si);
            row.right.push_back(std::move(it));
            if (row.right.size() >= 40) break;
        }
    }
    row.gapBefore = isTitle ? 0.0f : (row.para ? zoom_ * 0.55f : 0.0f) + (row.head.empty() ? 0.0f : zoom_ * 2.0f);
    buildMargins(row, row.lead.target > 0.5f);
}

void App::buildMargins(Row& row, bool open) {
    TextStyle ms;
    ms.size = 12.5f;
    ms.leading = 1.5f;
    ms.nowrap = true;
    float lineH = ms.size * ms.leading;
    int fit = std::max(1, int(std::floor((row.textH + 2.0f) / lineH)));
    auto make = [&](std::vector<MarginItem>& items, bool rightAlign, int shown, bool all) -> Layout {
        if (!shown) return nullptr;
        std::wstring text;
        for (int i = 0; i < shown; ++i) {
            if (i) text += L"\n";
            text += items[i].label;
            if (!all && i == shown - 1 && int(items.size()) > shown) text += L"   +" + std::to_wstring(items.size() - shown);
        }
        TextStyle s = ms;
        s.right = rightAlign;
        return g_.layout(text, s, kMarginW);
    };
    row.leftShown = std::min(fit, int(row.left.size()));
    row.rightShown = std::min(fit, int(row.right.size()));
    row.leftL = make(row.left, true, row.leftShown, false);
    row.rightL = make(row.right, false, row.rightShown, false);
    if (open) {
        row.leftAll = make(row.left, true, int(row.left.size()), true);
        row.rightAll = make(row.right, false, int(row.right.size()), true);
    } else {
        row.leftAll.reset();
        row.rightAll.reset();
    }
    row.marginsOpen = open;
}

ChapterBlock App::buildChapter(int ci) {
    const Canon& c = lib_.canon;
    ChapterBlock b;
    b.chapter = ci;
    Ref cr = c.chapterRef(ci);
    std::string name = bookName(cr.book, lang_);
    if (cr.book == 18) name = "Psalm";
    std::wstring title = widen(name);
    if (c.chaptersIn[cr.book] > 1) title += L" " + std::to_wstring(cr.chapter);
    uint32_t vulgateAt = 0, vulgateLen = 0;
    if (cr.book == 18 && prefs_.vulgate) {
        std::string v = vulgatePsalm(cr.chapter);
        if (v != std::to_string(cr.chapter)) {
            vulgateAt = uint32_t(title.size());
            title += L"  (" + widen(v) + L")";
            vulgateLen = uint32_t(title.size()) - vulgateAt;
        }
    }
    TextStyle hs;
    hs.size = zoom_ * (prefs_.classic ? 1.25f : 1.9f);
    hs.leading = 1.15f;
    uint32_t nameLen = 0;
    if (!prefs_.classic) {
        std::wstring book = upper(widen(name));
        nameLen = uint32_t(book.size());
        title = book;
        vulgateLen = 0;
        hs.size = zoom_ * 0.8f;
        hs.leading = 2.0f;
    }
    float above = zoom_ * (prefs_.classic ? 0.7f : 3.4f);
    float fullW = geo_.ncol * geo_.colW + (geo_.ncol - 1) * geo_.colGap;
    b.heading = g_.layout(title, hs, fullW);
    if (nameLen) {
        g_.spacing(b.heading, 0, nameLen, zoom_ * 0.32f);
        g_.tint(b.heading, 0, nameLen, Role::Rubric);
        if (c.chaptersIn[cr.book] > 1) {
            TextStyle big;
            big.size = zoom_ * 5.6f;
            big.leading = 1.0f;
            big.nowrap = true;
            b.numeral = g_.layout(std::to_wstring(cr.chapter), big, fullW);
        } else g_.size(b.heading, 0, nameLen, zoom_ * 1.8f);
    }
    if (vulgateLen) {
        g_.tint(b.heading, vulgateAt, vulgateLen, Role::Faint);
        g_.size(b.heading, vulgateAt, vulgateLen, hs.size * 0.62f);
    }
    float headingH = g_.layoutHeight(b.heading) + (b.numeral ? zoom_ * 5.8f : 0.0f);
    b.headH = above + headingH + zoom_ * (prefs_.classic ? 1.0f : 1.5f);
    if (cr.chapter == 1 && intros_.book(cr.book).present && prefs_.bookTheme) {
        TextStyle ts;
        ts.size = zoom_ * 0.86f;
        ts.leading = 1.5f;
        b.bookLine = g_.layout(widen(intros_.book(cr.book).theme), ts, fullW);
        b.bookLineH = g_.layoutHeight(b.bookLine);
        b.bookLineY = above + headingH + zoom_ * (prefs_.classic ? 1.0f : 1.25f);
        b.headH = b.bookLineY + b.bookLineH + zoom_ * 0.9f;
    }
    int V = c.verseCount();
    int titleSlot = c.titleSlot(ci);
    bool hasTitle = false;
    for (int src : columns_) {
        if (src == kOriginal) hasTitle = hasTitle || !lib_.words(titleSlot).empty();
        else hasTitle = hasTitle || !lib_.text(src, titleSlot).empty();
    }
    if (hasTitle) {
        Row row;
        buildRow(row, ci, titleSlot);
        if (row.textH > 0) b.rows.push_back(std::move(row));
    }
    int base = int(c.verseStart[ci]), N = c.versesIn[ci];
    int p = primary();
    auto joined = [&](int slot) {
        if (p == kOriginal) return false;
        std::string_view t = lib_.text(p, slot);
        return t.size() == 1 && t[0] == mark::Joined;
    };
    for (int v = 0; v < N; ++v) {
        int slot = base + v;
        if (joined(slot)) continue;
        Row row;
        row.span = 1;
        while (v + row.span < N && joined(slot + row.span)) ++row.span;
        if (focus_ >= 0 && slot + row.span - 1 >= focus_ && slot <= std::max(focus_, focusEnd_)) row.open.snap(1.0f);
        if (focus_ >= slot && focus_ < slot + row.span) row.lead.snap(1.0f);
        buildRow(row, ci, slot);
        if (row.textH <= 0) continue;
        b.rows.push_back(std::move(row));
    }
    (void)V;
    float y = b.headH;
    for (Row& r : b.rows) {
        y += r.gapBefore;
        r.y = y;
        r.h = r.textH + zoom_ * 0.42f;
        y += r.h;
    }
    b.h = y + zoom_ * 1.2f;
    return b;
}

void App::placeRows() {
    float by = 0;
    for (ChapterBlock& b : blocks_) {
        b.y = by;
        float y = b.headH;
        for (Row& r : b.rows) {
            y += r.gapBefore;
            r.y = y;
            r.h = r.textH + zoom_ * 0.42f;
            y += r.h;
        }
        b.h = y + zoom_ * 1.2f;
        by += b.h;
    }
}

void App::rebuild(int anchorVid, float anchorOffset) {
    const Canon& c = lib_.canon;
    anchorVid = std::clamp(anchorVid, 0, c.verseCount() - 1);
    blocks_.clear();
    rowCache_.clear();
    int ci = c.chapterOf(anchorVid);
    blocks_.push_back(buildChapter(ci));
    placeRows();
    float y = 0;
    bool found = false;
    for (Row& r : blocks_.front().rows)
        if (r.vid >= 0 && anchorVid >= r.vid && anchorVid < r.vid + r.span) { y = r.y; found = true; break; }
    if (!found) y = blocks_.front().headH;
    if (anchorOffset < -1e8f) scroll_.snap(0);
    else scroll_.snap(y - anchorOffset);
    builtColW_ = geo_.colW;
    builtZoom_ = zoom_;
    builtColumns_ = columns_;
    ensureBlocks();
}

void App::ensureBlocks() {
    if (blocks_.empty()) return;
    const Canon& c = lib_.canon;
    float viewH = geo_.reader.h;
    for (int guard = 0; guard < 12; ++guard) {
        float lo = std::min(scroll_.v, scroll_.target), hi = std::max(scroll_.v, scroll_.target);
        ChapterBlock& last = blocks_.back();
        int after = nextChapter(last.chapter), before = prevChapter(blocks_.front().chapter);
        if (last.y + last.h < hi + viewH + 900 && after >= 0) {
            blocks_.push_back(buildChapter(after));
            placeRows();
            continue;
        }
        if (lo < 900 && before >= 0) {
            blocks_.push_front(buildChapter(before));
            placeRows();
            float h = blocks_.front().h;
            scroll_.v += h;
            scroll_.target += h;
            continue;
        }
        break;
    }
    while (blocks_.size() > 3) {
        float lo = std::min(scroll_.v, scroll_.target);
        ChapterBlock& f = blocks_.front();
        if (f.y + f.h < lo - 3000) {
            float h = f.h;
            blocks_.pop_front();
            scroll_.v -= h;
            scroll_.target -= h;
            placeRows();
        } else break;
    }
    while (blocks_.size() > 3) {
        float hi = std::max(scroll_.v, scroll_.target);
        if (blocks_.back().y > hi + viewH + 3000) blocks_.pop_back();
        else break;
    }
    (void)c;
    float minScroll = prevChapter(blocks_.front().chapter) < 0 ? 0.0f : -1e9f;
    float maxScroll = nextChapter(blocks_.back().chapter) < 0 ? std::max(0.0f, blocks_.back().y + blocks_.back().h - viewH * 0.6f) : 1e9f;
    scroll_.target = std::clamp(scroll_.target, minScroll, maxScroll);
    if (scroll_.v < minScroll) { scroll_.v = minScroll; scroll_.vel = 0; }
    if (scroll_.v > maxScroll) { scroll_.v = maxScroll; scroll_.vel = 0; }
}

int App::topVid(float* offset) {
    float top = scroll_.v + zoom_ * 1.5f;
    for (ChapterBlock& b : blocks_) {
        if (b.y + b.h < top) continue;
        for (Row& r : b.rows) {
            if (r.vid < 0) continue;
            if (b.y + r.y + r.h > top) {
                if (offset) *offset = b.y + r.y - scroll_.v;
                return r.vid;
            }
        }
        int next = int(lib_.canon.verseStart[b.chapter + 1]);
        if (next < lib_.canon.verseCount()) continue;
    }
    if (offset) *offset = 0;
    return blocks_.empty() ? 0 : int(lib_.canon.verseStart[blocks_.back().chapter]);
}

Row* App::findRow(int vid, ChapterBlock** block) {
    for (ChapterBlock& b : blocks_)
        for (Row& r : b.rows)
            if (r.vid >= 0 && vid >= r.vid && vid < r.vid + r.span) {
                if (block) *block = &b;
                return &r;
            }
    return nullptr;
}

void App::scrollBy(float dy) {
    scroll_.target += dy;
    invalidate();
}

void App::scrollIntoView(int vid) {
    ChapterBlock* b = nullptr;
    Row* r = findRow(vid, &b);
    if (!r) { goTo(vid, false, false); return; }
    float top = b->y + r->y - scroll_.target, viewH = geo_.reader.h;
    if (top < viewH * 0.12f) scroll_.target += top - viewH * 0.25f;
    else if (top + r->h > viewH * 0.82f) scroll_.target += top + r->h - viewH * 0.7f;
}

void App::setFocus(int vid, bool extend) {
    if (extend && focus_ >= 0 && vid >= 0) {
        int a = std::min(focus_, vid), b = std::max(std::max(focus_, focusEnd_), vid);
        if (vid < focus_) { focus_ = a; focusEnd_ = b; }
        else focusEnd_ = vid;
    } else {
        focus_ = vid;
        focusEnd_ = vid;
    }
    for (ChapterBlock& b : blocks_)
        for (Row& r : b.rows) {
            bool on = r.vid >= 0 && focus_ >= 0 && r.vid + r.span - 1 >= focus_ && r.vid <= focusEnd_;
            bool lead = r.vid >= 0 && focus_ >= r.vid && focus_ < r.vid + r.span;
            r.open.target = on ? 1.0f : 0.0f;
            r.lead.target = lead ? 1.0f : 0.0f;
            if (lead && !r.marginsOpen) buildMargins(r, true);
        }
    if (paneOpen_ && mode_ == PaneMode::Verse && vid >= 0) { commitNote(); paneVid_ = vid; docDirty_ = true; doc_.scroll.snap(0); }
    invalidate();
}

void App::goTo(int vid, bool record, bool focusIt) {
    const Canon& c = lib_.canon;
    vid = std::clamp(vid, 0, c.verseCount() - 1);
    if (record) {
        int from = topVid();
        if (historyAt_ + 1 < int(history_.size())) history_.resize(historyAt_ + 1);
        if (history_.empty() || history_.back() != from) history_.push_back(from);
        history_.push_back(vid);
        historyAt_ = int(history_.size()) - 1;
    }
    if (focusIt) { focus_ = vid; focusEnd_ = vid; }
    Ref r = c.ref(vid);
    float offset = r.verse == 1 ? -2e9f : geo_.reader.h * 0.26f;
    ChapterBlock* b = nullptr;
    Row* row = findRow(vid, &b);
    float current = row ? b->y + row->y - scroll_.v : 1e9f;
    if (row && std::fabs(current - geo_.reader.h * 0.26f) < geo_.reader.h * 1.6f && r.verse != 1) {
        scroll_.target = b->y + row->y - geo_.reader.h * 0.26f;
        if (focusIt) setFocus(vid, false);
    } else {
        rebuild(vid, offset);
        if (r.verse == 1) {
            for (ChapterBlock& bl : blocks_)
                if (bl.chapter == c.chapterOf(vid)) scroll_.snap(bl.y);
            ensureBlocks();
        }
        fade_.v = 0;
        fade_.vel = 0;
        fade_.target = 1;
        if (focusIt) setFocus(vid, false);
    }
    if (paneOpen_ && mode_ == PaneMode::Verse && focusIt) { paneVid_ = vid; docDirty_ = true; }
    invalidate();
}

void App::goSpan(Span sp, bool record) {
    goTo(sp.a, record, true);
    if (sp.b > sp.a && sp.b - sp.a < 200) setFocus(sp.b, true);
}

static Color withAlpha(const Color& c, float a) { return Color{c.r, c.g, c.b, c.a * a}; }

void App::drawRow(ChapterBlock& b, Row& r, float top) {
    const Theme& t = theme_;
    float y = top;
    float fullW = geo_.ncol * geo_.colW + (geo_.ncol - 1) * geo_.colGap;
    float bodyLead = zoom_ * 1.5f;
    if (!r.head.empty()) {
        TextStyle hs;
        hs.size = zoom_ * 0.7f;
        hs.tracking = 1.4f;
        hs.nowrap = true;
        g_.label(r.head, hs, geo_.textX, y - zoom_ * 1.55f, fullW, t.rubric);
    }
    bool focused = r.vid >= 0 && focus_ >= 0 && r.vid + r.span - 1 >= focus_ && r.vid <= focusEnd_;
    if (r.vid >= 0 && user_.marked(r.vid)) g_.fill(Rect{geo_.textX - 8, y - 2, fullW + 16, r.textH + 4}, t.mark);
    bool night = themeMix_.v > 0.5f;
    if (prefs_.classic && r.open.v > 0.5f) {
        Rect sel{std::round(geo_.gutterX), std::round(y - 3), std::round(geo_.textX + fullW + 6 - geo_.gutterX), std::round(r.textH + 6)};
        g_.fill(sel, night ? rgb(52, 62, 100) : rgb(214, 224, 244));
        for (float x = sel.x; x < sel.r(); x += 2) {
            g_.fill(Rect{x, sel.y, 1, 1}, t.ink);
            g_.fill(Rect{x, sel.b() - 1, 1, 1}, t.ink);
        }
        for (float v = sel.y; v < sel.b(); v += 2) {
            g_.fill(Rect{sel.x, v, 1, 1}, t.ink);
            g_.fill(Rect{sel.r() - 1, v, 1, 1}, t.ink);
        }
    }
    if (!prefs_.classic && r.open.v > 0.01f) {
        float h = (r.textH - 4) * std::min(1.0f, r.open.v * 1.15f), x0 = geo_.gutterX + kGutterW - 12;
        PathData blade;
        blade.begin(x0, y + 2, true);
        blade.line(x0 + 4, y + 7);
        blade.line(x0 + 4, y + 2 + h);
        blade.line(x0, y + 2 + h);
        blade.end(true);
        g_.fillGeometry(g_.geometry(blade), withAlpha(t.rubric, r.open.v));
    }
    float lit = prefs_.classic || focused ? 1.0f : 1.0f - 0.58f * std::clamp(focusMix_.v, 0.0f, 1.0f);
    if (r.number) {
        float numSize = zoom_ * (prefs_.classic ? 0.7f : 0.62f);
        float numLead = bodyLead;
        float dy = (bodyLead * 0.5f + zoom_ * 0.34f) - (numLead * 0.5f + numSize * 0.34f);
        bool hot = hover_.slot == r.slot && hover_.number;
        g_.text(r.number, geo_.gutterX, y + dy, (focused || hot || prefs_.classic) ? t.rubric : mix(t.rubric, t.paper, 0.18f));
    }
    if (prefs_.classic && !focused) {
        float line = std::round(y + r.textH + zoom_ * 0.2f);
        for (float x = std::round(geo_.textX); x < geo_.textX + fullW; x += 3) g_.fill(Rect{x, line, 1, 1}, t.rule.with(0.45f));
    }
    uint16_t hlStrong = 0;
    bool hlOT = false;
    if (paneOpen_ && mode_ == PaneMode::Word && wordLex_ >= 0) {
        const LexEntry& e = lib_.lexicon()[wordLex_];
        hlOT = e.key[0] == 'H';
        hlStrong = uint16_t(atoi(e.key + 1));
    }
    bool rowOT = lib_.slotIsOT(r.slot);
    int ri = (paneOpen_ && mode_ == PaneMode::Search && result_.count()) ? result_.find(uint32_t(r.slot)) : -1;
    std::vector<uint16_t> hitStrong;
    if (ri >= 0 && result_.original) {
        Arr<OrigWord> ws = lib_.words(r.slot);
        for (uint8_t p : result_.positions(ri))
            if (p < ws.n) hitStrong.push_back(ws[p].strong);
    }
    float x = geo_.textX;
    for (size_t ci = 0; ci < r.cells.size(); ++ci) {
        Cell& cell = r.cells[ci];
        if (cell.layout) {
            auto wash = [&](const Cell::Word& w, const Color& col) {
                for (const Rect& q : g_.rangeRects(cell.layout, w.start, w.len)) {
                    float lh = cell.rtl ? zoom_ * 1.13f * 1.55f : bodyLead;
                    float inset = (q.h - lh * 0.86f) * 0.5f;
                    g_.fillRound(Rect{x + q.x - 2, y + q.y + inset, q.w + 4, q.h - 2 * inset}, 2.5f, col);
                }
            };
            for (size_t wi = 0; wi < cell.words.size(); ++wi) {
                const Cell::Word& w = cell.words[wi];
                bool strongHit = false, markHit = false;
                for (uint16_t s : w.strong) {
                    if (!s) continue;
                    if (hlStrong && s == hlStrong && hlOT == rowOT) markHit = true;
                    if (hover_.strong && s == hover_.strong && hover_.ot == rowOT && hover_.slot == r.slot) strongHit = true;
                    for (uint16_t hs : hitStrong) if (hs == s) markHit = true;
                }
                if (ri >= 0) {
                    Arr<uint8_t> ps = result_.positions(ri);
                    if (result_.original && cell.source == kOriginal) { for (uint8_t p : ps) if (int(p) == w.orig) markHit = true; }
                    else if (!result_.original && cell.source == result_.translation) { for (uint8_t p : ps) if (int(p) == w.token) markHit = true; }
                }
                if (markHit) wash(w, t.mark);
                bool direct = hover_.slot == r.slot && hover_.cell == int(ci) && hover_.word == int(wi);
                if (direct || strongHit) wash(w, t.wash);
            }
            if (lit < 0.995f) g_.pushOpacity(lit, Rect{x - 4, y - 4, geo_.colW + 8, cell.h + 8});
            g_.text(cell.layout, x, y, t.ink);
            if (lit < 0.995f) g_.popOpacity();
        }
        x += geo_.colW + geo_.colGap;
    }
    float ma = marginA_.v;
    Color link = !prefs_.classic ? t.faint : night ? rgb(150, 184, 255) : rgb(0, 0, 160);
    if (ma > 0.01f && (r.leftL || r.rightL || r.leftAll || r.rightAll)) {
        float lineH = 12.5f * 1.5f;
        float dy = (bodyLead * 0.5f + zoom_ * 0.34f) - (lineH * 0.5f + 12.5f * 0.34f);
        float lead = std::clamp(r.lead.v, 0.0f, 1.0f);
        float aAll = ma * lead;
        float aFew = ma * (1.0f - std::max(std::clamp(focusMix_.v, 0.0f, 1.0f), lead)) * (prefs_.classic ? 1.0f : std::clamp(marginShow_.v, 0.0f, 1.0f));
        bool hotRow = hover_.slot == r.slot && hover_.item >= 0;
        auto side = [&](const Layout& few, const Layout& all, float mx, int which, bool rightAlign) {
            if (hotRow && hover_.side == which) {
                const Layout& l = (all && lead > 0.5f) ? all : few;
                float lw = 0;
                if (l) {
                    std::vector<LineRange> ranges = g_.lines(l);
                    if (hover_.item >= 0 && hover_.item < int(ranges.size()))
                        for (const Rect& q : g_.rangeRects(l, ranges[hover_.item].start, ranges[hover_.item].length)) lw = std::max(lw, q.w);
                }
                if (lw <= 0) lw = kMarginW;
                float ux = rightAlign ? mx + kMarginW - lw : mx;
                g_.fill(Rect{ux, y + dy + hover_.item * lineH + lineH - 3.5f, lw, 1}, withAlpha(prefs_.classic ? link : t.rubric, ma));
            }
            if (few && aFew > 0.01f) g_.text(few, mx, y + dy, withAlpha(prefs_.classic ? link : mix(t.faint, t.paper, 0.22f), aFew));
            if (all && aAll > 0.01f) g_.text(all, mx, y + dy, withAlpha(link, aAll));
        };
        side(r.leftL, r.leftAll, geo_.leftX, 1, true);
        side(r.rightL, r.rightAll, geo_.rightX, 2, false);
    }
    (void)b;
    (void)focused;
}

void App::drawReader() {
    const Theme& t = theme_;
    Rect area = geo_.reader;
    g_.pushClip(area);
    float fade = std::clamp(fade_.v, 0.0f, 1.0f);
    bool layered = fade < 0.995f;
    if (layered) g_.pushOpacity(fade, area);
    float lift = (1.0f - fade) * 10.0f;
    float fullW = geo_.ncol * geo_.colW + (geo_.ncol - 1) * geo_.colGap;
    bool night = themeMix_.v > 0.5f;
    if (prefs_.classic) {
        Color side = night ? rgb(42, 44, 52) : rgb(238, 236, 228);
        auto divider = [&](float x) {
            g_.fill(Rect{std::round(x), area.y, 1, area.h}, t.rule.with(0.55f));
        };
        if (geo_.margins) {
            float left = std::round(geo_.gutterX) - 1, right = std::round(geo_.rightX - 10);
            g_.fill(Rect{area.x, area.y, left - area.x, area.h}, side);
            g_.fill(Rect{right, area.y, area.r() - right, area.h}, side);
            divider(left);
            divider(right);
        }
        for (int c = 1; c < geo_.ncol; ++c) divider(geo_.textX + c * (geo_.colW + geo_.colGap) - geo_.colGap * 0.5f);
        float strip = std::round(geo_.gutterX);
        g_.fill(Rect{strip, area.y, std::round(geo_.textX - 8) - strip, area.h}, night ? rgb(48, 50, 60) : rgb(228, 226, 218));
        divider(geo_.textX - 8);
    }
    for (ChapterBlock& b : blocks_) {
        float by = area.y + b.y - scroll_.v + lift;
        if (by + b.h < area.y - 50 || by > area.b() + 50) continue;
        float hy = by + zoom_ * (prefs_.classic ? 0.7f : 3.4f);
        if (prefs_.classic) {
            float hh = std::round(g_.layoutHeight(b.heading));
            Rect band{std::round(geo_.gutterX), std::round(hy - 5), std::round(geo_.textX + fullW + 6 - geo_.gutterX), hh + 10};
            titleBar(Rect{band.x, band.y, band.w, band.h}, L"");
            g_.text(b.heading, geo_.textX, hy, rgb(255, 255, 255));
            if (b.bookLine) {
                Rect note{band.x, std::round(by + b.bookLineY - 7), band.w, std::round(b.bookLineH + 14)};
                g_.fill(note, night ? rgb(58, 56, 40) : rgb(255, 255, 225));
                g_.stroke(Rect{note.x + 0.5f, note.y + 0.5f, note.w - 1, note.h - 1}, t.rule, 1);
                g_.text(b.bookLine, geo_.textX, by + b.bookLineY, t.ink);
            }
            for (Row& r : b.rows) {
                float ry = by + r.y;
                if (ry + r.h < area.y - 60 || ry > area.b() + 60) continue;
                drawRow(b, r, ry);
            }
            continue;
        }
        g_.text(b.heading, geo_.textX, hy, t.ink);
        if (b.numeral) g_.text(b.numeral, geo_.textX - zoom_ * 0.3f, hy + zoom_ * 1.7f, t.ink);
        float ruleY = std::round(by + b.headH - (b.bookLine ? b.bookLineH + zoom_ * 1.6f : zoom_ * 0.8f));
        PathData blade;
        blade.begin(geo_.textX, ruleY, true);
        blade.line(geo_.textX + 120, ruleY);
        blade.line(geo_.textX + 112, ruleY + 4);
        blade.line(geo_.textX, ruleY + 4);
        blade.end(true);
        g_.fillGeometry(g_.geometry(blade), t.rubric);
        g_.fill(Rect{geo_.textX + 120, ruleY, fullW - 120, 1}, t.rule);
        if (b.bookLine) {
            bool hot = hover_.bookLink && hover_.book == int(lib_.canon.bookOfChapter[b.chapter]);
            g_.text(b.bookLine, geo_.textX, by + b.bookLineY, hot ? t.ink : t.soft);
        }
        for (Row& r : b.rows) {
            float ry = by + r.y;
            if (ry + r.h < area.y - 60 || ry > area.b() + 60) continue;
            drawRow(b, r, ry);
        }
    }
    if (layered) g_.popOpacity();
    g_.popClip();
}

bool App::readerHit(float x, float y, Hover& out) {
    out = Hover();
    Rect area = geo_.reader;
    if (!area.has(x, y)) return false;
    for (ChapterBlock& b : blocks_) {
        if (!b.bookLine) continue;
        float ly = area.y + b.y - scroll_.v + b.bookLineY;
        float lw = geo_.ncol * geo_.colW + (geo_.ncol - 1) * geo_.colGap;
        if (y >= ly && y < ly + b.bookLineH && x >= geo_.textX && x < geo_.textX + lw) {
            out.bookLink = true;
            out.book = lib_.canon.bookOfChapter[b.chapter];
            return true;
        }
    }
    float lineH = 12.5f * 1.5f;
    float bodyLead = zoom_ * 1.5f;
    float mdy = (bodyLead * 0.5f + zoom_ * 0.34f) - (lineH * 0.5f + 12.5f * 0.34f);
    bool marginsLive = geo_.margins && marginA_.v > 0.5f;
    if (marginsLive && focus_ >= 0) {
        ChapterBlock* lb = nullptr;
        Row* lr = findRow(focus_, &lb);
        if (lr && lr->lead.target > 0.5f) {
            float ry = area.y + lb->y + lr->y - scroll_.v;
            float my = y - (ry + mdy);
            int line = my >= 0 ? int(my / lineH) : -1;
            if (line >= 0 && x >= geo_.leftX && x < geo_.leftX + kMarginW && line < int(lr->left.size())) { out.slot = lr->slot; out.side = 1; out.item = line; return true; }
            if (line >= 0 && x >= geo_.rightX && x < geo_.rightX + kMarginW && line < int(lr->right.size())) { out.slot = lr->slot; out.side = 2; out.item = line; return true; }
        }
    }
    for (ChapterBlock& b : blocks_) {
        float by = area.y + b.y - scroll_.v;
        if (y < by || y >= by + b.h) continue;
        for (Row& r : b.rows) {
            float ry = by + r.y;
            if (y < ry - 2 || y >= ry + r.h) continue;
            out.slot = r.slot;
            if (x >= geo_.gutterX && x < geo_.textX && r.number) { out.number = true; return true; }
            float cx = geo_.textX;
            for (size_t ci = 0; ci < r.cells.size(); ++ci) {
                Cell& cell = r.cells[ci];
                if (x >= cx - 4 && x < cx + geo_.colW + 4 && cell.layout) {
                    out.cell = int(ci);
                    bool inside = false;
                    int pos = g_.hitTest(cell.layout, x - cx, y - ry, &inside);
                    if (inside) {
                        for (size_t wi = 0; wi < cell.words.size(); ++wi) {
                            const Cell::Word& w = cell.words[wi];
                            if (uint32_t(pos) >= w.start && uint32_t(pos) < w.start + w.len) {
                                out.word = int(wi);
                                out.strong = w.strong[0];
                                out.ot = lib_.slotIsOT(r.slot);
                                break;
                            }
                        }
                    }
                    return true;
                }
                cx += geo_.colW + geo_.colGap;
            }
            if (marginsLive && focus_ < 0) {
                float my = y - (ry + mdy);
                int line = my >= 0 ? int(my / lineH) : -1;
                if (x >= geo_.leftX && x < geo_.leftX + kMarginW && line >= 0 && line < r.leftShown) {
                    out.side = 1;
                    out.item = line;
                } else if (x >= geo_.rightX && x < geo_.rightX + kMarginW && line >= 0 && line < r.rightShown) {
                    out.side = 2;
                    out.item = line;
                }
            }
            return true;
        }
    }
    return false;
}


float App::railYOf(int chapter, float frac) {
    float top = 26, bottom = geo_.rail.h - 26;
    if (chapter < 0 || chapter >= int(chapterPos_.size()) || chapterPos_[chapter] < 0 || railCum_.size() < 2) return -1;
    int pos = chapterPos_[chapter];
    float a = railCum_[pos], b = railCum_[pos + 1];
    return top + (a + (b - a) * frac) * (bottom - top);
}

int App::railChapterAt(float y) {
    float top = 26, bottom = geo_.rail.h - 26;
    float f = std::clamp((y - top) / (bottom - top), 0.0f, 0.99999f);
    auto it = std::upper_bound(railCum_.begin(), railCum_.end(), f);
    int pos = std::clamp(int(it - railCum_.begin()) - 1, 0, int(posChapter_.size()) - 1);
    return posChapter_.empty() ? 0 : posChapter_[pos];
}

void App::drawRail() {
    const Theme& t = theme_;
    const Canon& c = lib_.canon;
    if (railCum_.empty() && !posChapter_.empty()) {
        std::vector<float> bookW(kBooks, 0.0f);
        float total = 0;
        for (int b : shelf_.books) {
            float verses = float(c.verseStart[c.chapterStart[b + 1]] - c.verseStart[c.chapterStart[b]]);
            bookW[b] = std::max(std::pow(verses, 0.72f), 24.0f);
            total += bookW[b];
        }
        float gap = total * 0.012f;
        total += gap * float(shelf_.groups.size() - 1);
        railCum_.assign(posChapter_.size() + 1, 0.0f);
        float acc = 0;
        int lastBook = -1;
        for (size_t pos = 0; pos < posChapter_.size(); ++pos) {
            int ci = posChapter_[pos];
            int b = c.bookOfChapter[ci];
            if (b != lastBook) {
                int at = int(std::find(shelf_.books.begin(), shelf_.books.end(), b) - shelf_.books.begin());
                for (size_t g = 1; g < shelf_.groups.size(); ++g)
                    if (shelf_.groups[g].first == at) acc += gap;
                lastBook = b;
            }
            float verses = float(c.verseStart[c.chapterStart[b + 1]] - c.verseStart[c.chapterStart[b]]);
            railCum_[pos] = acc / total;
            acc += bookW[b] * float(c.versesIn[ci]) / verses;
        }
        railCum_[posChapter_.size()] = 1.0f;
    }
    float lx = geo_.rail.x + 30;
    g_.line(geo_.rail.r() - 0.5f, 0, geo_.rail.r() - 0.5f, geo_.rail.h, withAlpha(t.rule, 0.6f), 1);
    TextStyle ls;
    ls.size = 10.5f;
    ls.nowrap = true;
    float lastLabel = -100;
    float tv = 0;
    int cur = c.chapterOf(topVid(&tv));
    int curBook = c.bookOfChapter[cur];
    int hoverBook = railHoverY_ >= 0 ? c.bookOfChapter[railChapterAt(railHoverY_)] : -1;
    auto bookSpan = [&](int b, float& y0, float& y1) {
        y0 = 1e9f;
        y1 = -1e9f;
        for (int ci = c.chapterStart[b]; ci < c.chapterStart[b + 1]; ++ci) {
            float a = railYOf(ci, 0), z = railYOf(ci, 1);
            if (a < 0) continue;
            y0 = std::min(y0, a);
            y1 = std::max(y1, z);
        }
        return y1 >= y0;
    };
    float cb0 = 0, cb1 = 0;
    bool curOnShelf = bookSpan(curBook, cb0, cb1);
    float curMid = (cb0 + cb1) * 0.5f;
    for (int b : shelf_.books) {
        float y0, y1;
        if (!bookSpan(b, y0, y1)) continue;
        bool here = b == curBook;
        g_.fill(Rect{lx - 1, y0 + 1, 2, std::max(1.5f, y1 - y0 - 2)}, here ? t.soft : (b == hoverBook ? t.faint : t.rule));
        float mid = (y0 + y1) * 0.5f;
        if (here) continue;
        if ((y1 - y0) >= 13.5f && mid - lastLabel >= 14.0f && (!curOnShelf || std::fabs(mid - curMid) >= 14.0f)) {
            g_.label(shortBook(b, lang_), ls, lx + 12, mid - 7.5f, 46, withAlpha(t.faint, 0.85f * std::clamp(railLabel_.v, 0.0f, 1.0f)));
            lastLabel = mid;
        }
    }
    if (curOnShelf) g_.label(shortBook(curBook, lang_), ls, lx + 12, curMid - 7.5f, 46, t.ink);
    if (!railHits_.empty() && railHitMax_ > 0 && paneOpen_ && (mode_ == PaneMode::Search || mode_ == PaneMode::Word || (mode_ == PaneMode::Place && map_.sel >= 0))) {
        for (int ci = 0; ci < c.chapterCount(); ++ci) {
            if (!railHits_[ci]) continue;
            float y = railYOf(ci, 0.5f);
            if (y < 0) continue;
            float len = 3.0f + 13.0f * std::sqrt(float(railHits_[ci]) / float(railHitMax_));
            g_.fill(Rect{lx - 3 - len, y - 0.6f, len, 1.2f}, withAlpha(t.rubric, 0.85f));
        }
    }
    float cy0 = railYOf(cur, 0), cy1 = railYOf(cur, 1);
    if (cy0 >= 0) {
        g_.fill(Rect{lx - 2, cy0, 4, std::max(3.0f, cy1 - cy0)}, t.rubric);
        g_.fill(Rect{lx - 9, cy0, 18, 1.2f}, t.rubric);
    }
    if (railHoverY_ >= 0 || railLabel_.v > 0.01f) {
        float a = railLabel_.v;
        int hc = railChapterAt(railHoverY_ >= 0 ? railHoverY_ : 0);
        Ref r = c.chapterRef(hc);
        std::wstring text = widen(bookName(r.book, lang_));
        if (c.chaptersIn[r.book] > 1) text += L" " + std::to_wstring(r.chapter);
        TextStyle hs;
        hs.size = 14.5f;
        hs.nowrap = true;
        auto l = g_.layout(text, hs, 400);
        float w = g_.layoutWidth(l) + 22, h = 30;
        float yy = std::clamp(railHoverY_ - h * 0.5f, 6.0f, geo_.rail.h - h - 6);
        Rect box{geo_.rail.r() + 6, yy, w, h};
        g_.fill(box, withAlpha(t.raised, a));
        g_.stroke(box, withAlpha(t.rule, a));
        g_.text(l, box.x + 11, box.y + 4.5f, withAlpha(t.ink, a));
        g_.fill(Rect{lx - 9, railHoverY_ - 0.5f, 18, 1}, withAlpha(t.faint, a));
    }
}

}
