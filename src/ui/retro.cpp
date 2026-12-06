#include "app.h"
#include <algorithm>
#include <cmath>

namespace skrif {

namespace {

constexpr float kHead = 20, kTitleH = 22, kMenuH = 20, kToolH = 30, kBar = 16, kItem = 16, kListW = 150, kDrop = 20;

struct Entry {
    const char *en, *af, *keys, *cmd;
};

struct Menu {
    const char *en, *af;
    std::vector<Entry> entries;
};

const std::vector<Menu>& menus() {
    static const std::vector<Menu> all = {
        {"File", "Lêer", {{"Copy verse", "Kopieer vers", "Ctrl+C", "copy"}, {"Copy as LaTeX", "Kopieer as LaTeX", "Ctrl+Shift+C", "latex"}, {"Exit", "Sluit", "Alt+F4", "exit"}}},
        {"Go", "Gaan", {{"Go to passage or search...", "Gaan na teks of soek...", "Ctrl+F", "search"}, {"Back", "Terug", "Alt+Left", "back"}, {"Forward", "Vorentoe", "Alt+Right", "forward"}, {"Today", "Vandag", "Ctrl+D", "today"}}},
        {"View", "Aansig", {{"Parallel accounts", "Parallelle verslae", "Ctrl+H", "parallels"}, {"Map", "Kaart", "Ctrl+Shift+M", "map"}, {"Larger type", "Groter letters", "Ctrl++", "zoomin"}, {"Smaller type", "Kleiner letters", "Ctrl+-", "zoomout"}, {"Day or night", "Dag of nag", "Ctrl+T", "theme"}, {"Afrikaans or English", "Afrikaans of Engels", "Ctrl+L", "language"}}},
        {"Study", "Studie", {{"Quiz", "Vasvra", "Ctrl+Q", "quiz"}, {"Book introduction", "Boekinleiding", "", "book"}, {"Confessions", "Belydenisse", "Ctrl+B", "conf"}, {"Disputed passages", "Betwiste gedeeltes", "Ctrl+E", "readings"}}},
        {"Options", "Opsies", {{"Settings...", "Instellings...", "Ctrl+,", "settings"}}},
        {"Help", "Hulp", {{"Keys and sources", "Sleutels en bronne", "F1", "help"}}},
    };
    return all;
}

const Color kFace = rgb(192, 192, 192), kNavy = rgb(0, 0, 128), kWhite = rgb(255, 255, 255), kBlack = rgb(0, 0, 0);

TextStyle ui(float size = 11.5f) {
    TextStyle s;
    s.face = Face::Ui;
    s.size = size;
    s.leading = 1.25f;
    s.nowrap = true;
    return s;
}

}

void App::bevel(const Rect& r, Bevel kind) {
    bool night = themeMix_.v > 0.5f;
    Color face = theme_.raised;
    Color light = night ? rgb(150, 150, 150) : kWhite, soft = night ? rgb(96, 96, 96) : rgb(223, 223, 223);
    Color shade = night ? rgb(32, 32, 32) : rgb(128, 128, 128), dark = kBlack;
    auto edge = [&](float inset, const Color& tl, const Color& br) {
        float x = r.x + inset, y = r.y + inset, w = r.w - 2 * inset, h = r.h - 2 * inset;
        g_.fill(Rect{x, y, w - 1, 1}, tl);
        g_.fill(Rect{x, y, 1, h - 1}, tl);
        g_.fill(Rect{x, y + h - 1, w, 1}, br);
        g_.fill(Rect{x + w - 1, y, 1, h}, br);
    };
    switch (kind) {
        case Bevel::Raised: g_.fill(r, face); edge(0, light, dark); edge(1, soft, shade); break;
        case Bevel::Pressed: g_.fill(r, face); edge(0, dark, light); edge(1, shade, soft); break;
        case Bevel::Sunken: edge(0, shade, light); edge(1, dark, soft); break;
        case Bevel::Field: g_.fill(r, theme_.paper); edge(0, shade, light); edge(1, dark, soft); break;
        case Bevel::Thin: edge(0, shade, light); break;
    }
}

void App::titleBar(const Rect& r, const std::wstring& text) {
    const int steps = 48;
    for (int i = 0; i < steps; ++i) {
        float a = std::floor(r.x + r.w * float(i) / steps), b = std::floor(r.x + r.w * float(i + 1) / steps);
        g_.fill(Rect{a, r.y, b - a, r.h}, mix(kNavy, rgb(16, 132, 208), float(i) / (steps - 1)));
    }
    g_.pushClip(r);
    g_.label(text, ui(12), r.x + 6, r.y + (r.h - 15) * 0.5f, 2000, kWhite);
    g_.popClip();
}

void App::window95(const Rect& r, const std::wstring& title) {
    bevel(Rect{r.x - 3, r.y - 23, r.w + 6, r.h + 26}, Bevel::Raised);
    titleBar(Rect{r.x, r.y - 20, r.w, 18}, title);
}

static void arrow(Gfx& g, float cx, float cy, int dir, const Color& c) {
    for (int i = 0; i < 4; ++i) {
        float len = 1.0f + 2.0f * i;
        if (dir == 0) g.fill(Rect{cx - i, cy - 2 + i, len, 1}, c);
        else g.fill(Rect{cx - i, cy + 1 - i, len, 1}, c);
    }
}

Rect App::scrollThumb(const Rect& bar, float at, float page) const {
    float track = bar.h - 2 * kBar;
    float h = std::clamp(std::round(track * page), 16.0f, std::max(16.0f, track));
    return Rect{bar.x, std::round(bar.y + kBar + (track - h) * std::clamp(at, 0.0f, 1.0f)), bar.w, h};
}

void App::scrollBar(const Rect& bar, float at, float page) {
    g_.fill(bar, mix(theme_.raised, themeMix_.v > 0.5f ? kBlack : kWhite, 0.5f));
    Rect up{bar.x, bar.y, bar.w, kBar}, down{bar.x, bar.b() - kBar, bar.w, kBar};
    bevel(up, Bevel::Raised);
    bevel(down, Bevel::Raised);
    arrow(g_, up.x + 7, up.y + 8, 0, theme_.ink);
    arrow(g_, down.x + 7, down.y + 7, 1, theme_.ink);
    bevel(scrollThumb(bar, at, page), Bevel::Raised);
}

static const char* const kIcons[8][12] = {
    {"............", ".....k......", "....kk......", "...kbk......", "..kbbkkkkkk.", ".kbbbbbbbbk.", "..kbbkkkkkk.", "...kbk......", "....kk......", ".....k......", "............", "............"},
    {"............", "......k.....", "......kk....", "......kbk...", ".kkkkkkbbk..", ".kbbbbbbbbk.", ".kkkkkkbbk..", "......kbk...", "......kk....", "......k.....", "............", "............"},
    {"...kkkk.....", "..kccccwk...", ".kccwwccck..", ".kcwcccccK..", ".kcwcccccK..", ".kcccccccK..", "..kcccccK...", "...KKKKkk...", "........kyk.", ".........kyk", "..........kk", "............"},
    {"kkkkk.kkkkk.", "kwwwk.kwwwk.", "kbbwk.kbbwk.", "kwwwk.kwwwk.", "kbbbk.krrrk.", "kwwwk.kwwwk.", "kbbwk.kbbwk.", "kwwwk.kwwwk.", "kbbbk.kbbbk.", "kwwwk.kwwwk.", "kkkkk.kkkkk.", "............"},
    {"....kkkk....", "..kkbbbbkk..", ".kbbggbbbbk.", ".kbgggbbgbk.", "kbbggbbgggbk", "kbbbbbbgggbk", "kbbbbbbbgbbk", "kbbbggbbbbbk", ".kbbgggbbbk.", ".kbbbgbbbbk.", "..kkbbbbkk..", "....kkkk...."},
    {".kkkkkkkkk..", ".krrrrrrrrk.", ".krrryyrrrk.", ".krryyyyrrk.", ".krrryyrrrk.", ".krrryyrrrk.", ".krrrrrrrrk.", ".krrrrrrrrk.", ".kkkkkkkkkk.", ".kwwwwwwwwk.", "..kkkkkkkkk.", "............"},
    {"..k.....k...", "kkkkkkkkkkk.", "krrrrrrrrrk.", "kkkkkkkkkkk.", "kwwwwwwwwwk.", "kwkwkwkwkwk.", "kwwwwwwwwwk.", "kwkwkwrrkwk.", "kwwwwwrrwwk.", "kwwwwwwwwwk.", "kkkkkkkkkkk.", "............"},
    {"..kkkkkkkk..", ".kyyyyyyyyk.", "..kwwwwwwk..", "..kwkkkkwk..", "..kwwwwwwk..", "..kwkkkkwk..", "..kwwwwwwk..", "..kwkkwrrk..", "..kwwwwrrk..", ".kyyyyyyyyk.", "..kkkkkkkk..", "............"},
};

void App::icon(int which, float x, float y) {
    for (int j = 0; j < 12; ++j)
        for (int i = 0; i < 12; ++i) {
            Color c;
            switch (kIcons[which][j][i]) {
                case 'k': c = kBlack; break;
                case 'K': c = rgb(64, 64, 64); break;
                case 'w': c = kWhite; break;
                case 'b': c = rgb(0, 72, 200); break;
                case 'c': c = rgb(140, 220, 240); break;
                case 'g': c = rgb(0, 150, 60); break;
                case 'r': c = rgb(168, 16, 16); break;
                case 'y': c = rgb(232, 192, 32); break;
                default: continue;
            }
            g_.fill(Rect{x + i, y + j, 1, 1}, c);
        }
}

float App::paneWidth() const { return std::clamp(g_.width() * 0.34f, 440.0f, 540.0f); }

Rect App::paneBar() const { return Rect{geo_.pane.r() - 6 - kBar, geo_.pane.y + 52, kBar, geo_.pane.h - 54}; }

void App::control(float x, float y, bool round, bool on) {
    x = std::round(x);
    y = std::round(y);
    if (round) {
        g_.disc(x + 6, y + 6, 6, theme_.rule);
        g_.disc(x + 6.5f, y + 6.5f, 5, theme_.paper);
        if (on) g_.disc(x + 6.5f, y + 6.5f, 2.5f, theme_.ink);
        return;
    }
    bevel(Rect{x, y, 13, 13}, Bevel::Field);
    if (on) {
        g_.line(x + 3, y + 6, x + 5.5f, y + 9, theme_.ink, 2);
        g_.line(x + 5.5f, y + 9, x + 10, y + 3, theme_.ink, 2);
    }
}

void App::drawColumnHeads() {
    if (view_ != View::Reader) return;
    Rect all{geo_.reader.x, geo_.reader.y - kHead, geo_.reader.w + kBar, kHead};
    auto head = [&](float x, float w, const std::wstring& text) {
        Rect r{std::round(x), all.y, std::round(w), kHead};
        r.w = std::min(r.w, all.r() - r.x);
        if (r.w < 8) return;
        bevel(r, Bevel::Raised);
        g_.pushClip(r);
        g_.label(text, ui(), r.x + 7, r.y + 3, 1000, theme_.ink);
        g_.popClip();
    };
    g_.fill(all, theme_.raised);
    float x = all.x;
    float first = geo_.gutterX;
    if (geo_.margins) head(x, first - x, trw("Cross references", "Kruisverwysings"));
    else head(x, first - x, L"");
    x = first;
    for (size_t i = 0; i < columns_.size(); ++i) {
        float end = geo_.textX + (i + 1) * geo_.colW + i * geo_.colGap + geo_.colGap * 0.5f;
        if (i + 1 == columns_.size()) end = geo_.margins ? geo_.rightX - 10 : all.r();
        head(x, end - x, columns_[i] == kOriginal ? trw("Hebrew and Greek", "Grondteks") : widen(lib_.translation(columns_[i]).name));
        x = end;
    }
    if (geo_.margins) head(x, all.r() - x, trw("Parallels, notes and confessions", "Parallelle, notas en belydenisse"));
}

float App::chromeTop() const { return (ownTitle_ ? kTitleH : 0.0f) + kMenuH + kToolH; }

Rect App::readerBar() const { return Rect{geo_.reader.r(), geo_.reader.y, kBar, geo_.reader.h}; }

Rect App::listBox() const {
    float gridH = std::min(std::floor(geo_.rail.h * 0.38f), 260.0f);
    return Rect{geo_.rail.x, geo_.rail.y, geo_.rail.w, geo_.rail.h - gridH - 6};
}

Rect App::gridBox() const {
    Rect l = listBox();
    return Rect{l.x, l.b() + 6, l.w, geo_.rail.b() - l.b() - 6};
}

float App::readerAt() {
    if (posChapter_.empty() || blocks_.empty()) return 0;
    int ci = lib_.canon.chapterOf(topVid());
    float frac = 0;
    for (const ChapterBlock& b : blocks_)
        if (b.chapter == ci && b.h > 0) frac = std::clamp((scroll_.v - b.y) / b.h, 0.0f, 1.0f);
    return (float(std::max(0, chapterPos_[ci])) + frac) / float(posChapter_.size());
}

void App::computeRetroGeo() {
    float W = g_.width(), H = g_.height();
    float top = chromeTop(), bottom = H - 24;
    float paneFull = paneWidth();
    bool reading = view_ == View::Reader;
    float head = reading ? kHead : 0.0f, side = reading ? kBar : 0.0f;
    float paneNow = std::round(paneFull * paneT_.v);
    geo_.top = Rect{0, top - kToolH, W, kToolH};
    geo_.rail = Rect{4, top + 2, kListW, bottom - top - 4};
    float rx = geo_.rail.r() + 6;
    geo_.reader = Rect{rx, top + 4 + head, W - rx - side - 6 - paneNow, bottom - top - 8 - head};
    geo_.pane = Rect{W - paneNow, top, paneFull, bottom - top};
    float readerTargetW = W - rx - kBar - 6 - (paneOpen_ ? paneFull : 0.0f);
    int ncol = std::max(1, int(columns_.size()));
    float gap = ncol > 1 ? 32.0f : 0.0f;
    float margin = 150, marginGap = 20;
    float avail = readerTargetW - 32 - 40 - (ncol - 1) * gap;
    float colMax = ncol == 1 ? zoom_ * 36.0f : zoom_ * 27.0f;
    float need = 2 * (margin + marginGap);
    float comfortable = ncol == 1 ? zoom_ * 24.0f : zoom_ * 17.0f;
    bool margins = (avail - need) / ncol >= comfortable;
    float colW = std::max(180.0f, std::floor(std::min(colMax, (avail - (margins ? need : 0)) / ncol)));
    float total = 40 + ncol * colW + (ncol - 1) * gap + (margins ? need : 0);
    float x0 = std::floor(rx + (readerTargetW - total) * 0.5f);
    geo_.ncol = ncol;
    geo_.margins = margins;
    geo_.colW = colW;
    geo_.colGap = gap;
    geo_.leftW = geo_.rightW = margin;
    float origin = x0 + (margins ? margin + marginGap : 0);
    originX_.snap(origin);
    marginA_.snap(margins ? 1.0f : 0.0f);
    originSet_ = true;
    geo_.gutterX = origin;
    geo_.gutterW = 40;
    geo_.textX = origin + 40;
    geo_.leftX = origin - marginGap - 176;
    geo_.rightX = geo_.textX + ncol * colW + (ncol - 1) * gap + marginGap;
}

static int iconFor(const std::string& cmd) {
    static const char* const names[] = {"back", "forward", "search", "parallels", "map", "book", "today", "conf"};
    for (int i = 0; i < 8; ++i)
        if (cmd == names[i]) return i;
    return -1;
}

std::vector<App::Button> App::toolButtons() {
    std::vector<Button> out;
    float y = geo_.top.y + 3, x = 6;
    auto add = [&](const std::wstring& label, const std::string& cmd, bool down) {
        float w = std::max(30.0f, std::ceil(g_.layoutWidth(g_.layout(label, ui(), 400))) + 14 + (iconFor(cmd) >= 0 ? 17 : 0));
        out.push_back(Button{Rect{x, y, w, 24}, label, cmd, down});
        x += w;
    };
    add(trw("Back", "Terug"), "back", false);
    add(trw("Forward", "Vorentoe"), "forward", false);
    x += 8;
    add(trw("Find", "Soek"), "search", paletteOpen_);
    add(trw("Parallels", "Parallelle"), "parallels", view_ == View::Parallels);
    add(trw("Map", "Kaart"), "map", view_ == View::Map);
    add(trw("Book", "Boek"), "book", paneOpen_ && mode_ == PaneMode::Book);
    add(trw("Today", "Vandag"), "today", paneOpen_ && mode_ == PaneMode::Today);
    add(trw("Creeds", "Belydenis"), "conf", paneOpen_ && mode_ == PaneMode::Conf);
    x += 8;
    for (int t = 0; t < lib_.translationCount() && view_ != View::Map; ++t) {
        if (!barShows(t)) continue;
        bool on = view_ == View::Parallels ? primary() == t : std::find(columns_.begin(), columns_.end(), t) != columns_.end();
        add(widen(lib_.translation(t).code), std::string("toggle:") + lib_.translation(t).code, on);
    }
    if (view_ == View::Reader) add(trw("Original", "Grondteks"), "toggle:ORIG", std::find(columns_.begin(), columns_.end(), kOriginal) != columns_.end());
    return out;
}

Rect App::menuTitle(int i) {
    float x = 4, y = geo_.top.y - kMenuH;
    for (int k = 0;; ++k) {
        const Menu& m = menus()[k];
        float w = std::ceil(g_.layoutWidth(g_.layout(tr(m.en, m.af), ui(), 400))) + 14;
        if (k == i) return Rect{x, y + 1, w, kMenuH - 2};
        x += w;
    }
}

Rect App::menuBox(int i) {
    Rect t = menuTitle(i);
    return Rect{t.x, geo_.top.y, 270, float(menus()[i].entries.size()) * kDrop + 6};
}

void App::runMenu(const std::string& cmd) {
    if (cmd == "copy") copyVerses(false);
    else if (cmd == "latex") copyVerses(true);
    else if (cmd == "exit") { if (host_) host_->windowButton(2); }
    else if (cmd == "back") { if (historyAt_ > 0) goTo(history_[--historyAt_], false, false); }
    else if (cmd == "forward") { if (historyAt_ + 1 < int(history_.size())) goTo(history_[++historyAt_], false, false); }
    else {
        Action a;
        a.kind = Action::Command;
        a.s = cmd;
        perform(a);
    }
    invalidate();
}

static Rect titleButton(float winW, int i) { return Rect{winW - 20 - (i == 2 ? 0.0f : i == 1 ? 18.0f : 34.0f), 4, 16, 14}; }

int App::retroFrameHit(float x, float y) {
    if (y >= kTitleH) return 0;
    for (int i = 0; i < 3; ++i)
        if (titleButton(g_.width(), i).has(x, y)) return 0;
    return 1;
}

void App::drawChrome() {
    float W = g_.width(), H = g_.height(), top = chromeTop();
    const Color face = theme_.raised, ink = theme_.ink;
    float head = view_ == View::Reader ? kHead : 0.0f, side = view_ == View::Reader ? kBar : 0.0f;
    g_.fill(Rect{0, 0, W, geo_.reader.y - head - 2}, face);
    g_.fill(Rect{0, geo_.reader.b() + 2, W, H - geo_.reader.b() - 2}, face);
    g_.fill(Rect{0, top, geo_.reader.x - 2, H - top}, face);
    g_.fill(Rect{geo_.reader.r() + side + 2, top, W - geo_.reader.r() - side - 2, H - top}, face);
    drawColumnHeads();
    bevel(Rect{geo_.reader.x - 2, geo_.reader.y - head - 2, geo_.reader.w + side + 4, geo_.reader.h + head + 4}, Bevel::Sunken);
    Ref r = lib_.canon.ref(topVid());
    std::wstring here = widen(bookName(r.book, lang_));
    if (lib_.canon.chaptersIn[r.book] > 1) here += L" " + std::to_wstring(r.chapter);
    if (ownTitle_) {
        titleBar(Rect{0, 0, W, kTitleH - 1}, L"Skrif - [" + here + L"]");
        for (int i = 0; i < 3; ++i) {
            Rect b = titleButton(W, i);
            bevel(b, Bevel::Raised);
            if (i == 0) g_.fill(Rect{b.x + 4, b.y + 9, 6, 2}, ink);
            else if (i == 1) {
                g_.stroke(Rect{b.x + 3.5f, b.y + 2.5f, 8, 8}, ink, 1);
                g_.fill(Rect{b.x + 3, b.y + 2, 9, 2}, ink);
            } else {
                g_.line(b.x + 4.5f, b.y + 3.5f, b.x + 11.5f, b.y + 10.5f, ink, 1.7f);
                g_.line(b.x + 11.5f, b.y + 3.5f, b.x + 4.5f, b.y + 10.5f, ink, 1.7f);
            }
        }
    }
    for (int i = 0; i < int(menus().size()); ++i) {
        Rect m = menuTitle(i);
        if (menu_ == i) g_.fill(m, kNavy);
        g_.label(tr(menus()[i].en, menus()[i].af), ui(), m.x + 7, m.y + 2, 400, menu_ == i ? kWhite : ink);
    }
    g_.fill(Rect{0, geo_.top.y - 1, W, 1}, theme_.rule);
    for (const Button& b : toolButtons()) {
        bool hot = b.r.has(mx_, my_);
        if (b.down) bevel(b.r, Bevel::Pressed);
        else if (hot) bevel(b.r, Bevel::Raised);
        else bevel(b.r, Bevel::Thin);
        float tw = g_.layoutWidth(g_.layout(b.label, ui(), 400));
        float push = b.down ? 1.0f : 0.0f;
        int pic = iconFor(b.cmd);
        float tx = std::round(b.r.x + (b.r.w - tw - (pic >= 0 ? 17 : 0)) * 0.5f) + push;
        if (pic >= 0) {
            icon(pic, tx, b.r.y + 6 + push);
            tx += 17;
        }
        g_.label(b.label, ui(), tx, b.r.y + 5 + push, 400, ink);
    }

    Rect sb = readerBar();
    if (view_ == View::Reader) scrollBar(sb, readerAt(), 0.04f);

    const Canon& c = lib_.canon;
    Rect list = listBox();
    bevel(list, Bevel::Field);
    int rows = int((list.h - 4) / kItem);
    int count = int(shelf_.books.size());
    int at = int(std::find(shelf_.books.begin(), shelf_.books.end(), int(r.book)) - shelf_.books.begin());
    if (int(r.book) != listBook_) {
        listBook_ = int(r.book);
        if (at < listFirst_ || at >= listFirst_ + rows) listFirst_ = at - rows / 3;
    }
    listFirst_ = std::clamp(listFirst_, 0, std::max(0, count - rows));
    for (int i = 0; i < rows && listFirst_ + i < count; ++i) {
        int book = shelf_.books[listFirst_ + i];
        Rect item{list.x + 2, list.y + 2 + i * kItem, list.w - 4 - kBar, kItem};
        bool on = book == int(r.book);
        if (on) g_.fill(item, kNavy);
        g_.pushClip(item);
        g_.label(widen(bookName(book, lang_)), ui(), item.x + 3, item.y + 1, 400, on ? kWhite : ink);
        g_.popClip();
    }
    scrollBar(Rect{list.r() - 2 - kBar, list.y + 2, kBar, list.h - 4}, count > rows ? float(listFirst_) / float(count - rows) : 0.0f, count > 0 ? std::min(1.0f, float(rows) / count) : 1.0f);

    Rect grid = gridBox();
    bevel(grid, Bevel::Field);
    int chapters = c.chaptersIn[r.book];
    const int across = 6;
    float cw = std::floor((grid.w - 4 - kBar) / across);
    int down = int((grid.h - 4) / kItem);
    int lines = (chapters + across - 1) / across;
    int first = std::clamp((int(r.chapter) - 1) / across - down / 2, 0, std::max(0, lines - down));
    gridFirst_ = first * across;
    for (int i = gridFirst_; i < chapters && i < gridFirst_ + down * across; ++i) {
        int k = i - gridFirst_;
        Rect cell{grid.x + 2 + (k % across) * cw, grid.y + 2 + (k / across) * kItem, cw, kItem};
        bool on = i + 1 == int(r.chapter);
        if (on) g_.fill(cell, kNavy);
        else bevel(cell, Bevel::Raised);
        TextStyle s = ui();
        s.center = true;
        g_.label(std::to_wstring(i + 1), s, cell.x, cell.y + 1, cell.w, on ? kWhite : ink);
    }

    float sy = H - 22;
    float second = std::max(240.0f, W * 0.5f);
    Rect a{3, sy, second - 6, 19}, b{second - 1, sy, W - second - 190, 19}, z{W - 188, sy, 185, 19};
    for (const Rect& q : {a, b, z}) bevel(q, Bevel::Thin);
    std::wstring left = toastT_.target > 0 ? toast_ : here;
    if (toastT_.target <= 0 && focus_ >= 0) left = widen(formatSpan(c, Span{focus_, std::max(focus_, focusEnd_)}, RefStyle::Full, lang_));
    g_.label(left, ui(), a.x + 5, a.y + 3, 1000, ink);
    g_.pushClip(b);
    g_.label(widen(lib_.translation(primary()).name), ui(), b.x + 5, b.y + 3, 1000, ink);
    g_.popClip();
    g_.label(trw("Type size ", "Lettergrootte ") + std::to_wstring(int(zoom_)), ui(), z.x + 5, z.y + 3, 200, ink);
}

void App::drawMenu() {
    if (!prefs_.classic || menu_ < 0) return;
    Rect box = menuBox(menu_);
    bevel(box, Bevel::Raised);
    const Menu& m = menus()[menu_];
    for (size_t i = 0; i < m.entries.size(); ++i) {
        Rect item{box.x + 3, box.y + 3 + i * kDrop, box.w - 6, kDrop};
        bool hot = item.has(mx_, my_);
        if (hot) g_.fill(item, kNavy);
        Color c = hot ? kWhite : theme_.ink;
        g_.label(tr(m.entries[i].en, m.entries[i].af), ui(), item.x + 18, item.y + 3, 400, c);
        TextStyle k = ui();
        k.right = true;
        g_.label(widen(m.entries[i].keys), k, item.r() - 120, item.y + 3, 108, c);
    }
}

bool App::retroMove(float x, float y) {
    if (!prefs_.classic) return false;
    if (thumbDrag_) {
        Rect bar = readerBar();
        Rect th = scrollThumb(bar, 0, 0.04f);
        float f = std::clamp((y - thumbGrab_ - bar.y - kBar) / std::max(1.0f, bar.h - 2 * kBar - th.h), 0.0f, 0.9999f);
        int ci = posChapter_[size_t(f * float(posChapter_.size()))];
        if (lib_.canon.chapterOf(topVid()) != ci) goTo(int(lib_.canon.verseStart[ci]), false, false);
        invalidate();
        return true;
    }
    if (menu_ >= 0) {
        for (int i = 0; i < int(menus().size()); ++i)
            if (menuTitle(i).has(x, y)) menu_ = i;
        invalidate();
        return true;
    }
    if (y < geo_.top.b() || geo_.rail.has(x, y) || (view_ == View::Reader && (readerBar().has(x, y) || (y < geo_.reader.y && x < geo_.reader.r()))) || y >= g_.height() - 24) {
        hover_ = Hover();
        wantPopover(Span(), 0, 0);
        invalidate();
        return true;
    }
    return false;
}

bool App::retroClick(float x, float y) {
    if (!prefs_.classic) return false;
    if (menu_ >= 0) {
        Rect box = menuBox(menu_);
        int open = menu_;
        menu_ = -1;
        invalidate();
        if (box.has(x, y)) {
            int i = int((y - box.y - 3) / kDrop);
            if (i >= 0 && i < int(menus()[open].entries.size())) runMenu(menus()[open].entries[i].cmd);
        }
        return true;
    }
    if (ownTitle_ && y < kTitleH) {
        for (int i = 0; i < 3; ++i)
            if (titleButton(g_.width(), i).has(x, y) && host_) host_->windowButton(i);
        return true;
    }
    if (paletteOpen_) return false;
    for (int i = 0; i < int(menus().size()); ++i)
        if (menuTitle(i).has(x, y)) { menu_ = i; invalidate(); return true; }
    if (geo_.top.has(x, y)) {
        for (const Button& b : toolButtons())
            if (b.r.has(x, y)) runMenu(b.cmd);
        return true;
    }
    if (y >= g_.height() - 24) return true;
    if (paneOpen_ && paneBar().has(x, y)) {
        Rect bar = paneBar();
        float step = y < bar.y + kBar ? -48.0f : y >= bar.b() - kBar ? 48.0f : (y < bar.y + bar.h * 0.5f ? -1.0f : 1.0f) * bar.h * 0.8f;
        doc_.scroll.target += step;
        invalidate();
        return true;
    }
    Rect sb = readerBar();
    if (view_ == View::Reader && sb.has(x, y)) {
        Rect th = scrollThumb(sb, readerAt(), 0.04f);
        if (y < sb.y + kBar) scrollBy(-zoom_ * 4.5f);
        else if (y >= sb.b() - kBar) scrollBy(zoom_ * 4.5f);
        else if (th.has(x, y)) {
            thumbDrag_ = true;
            thumbGrab_ = y - th.y;
            if (host_) host_->capture(true);
        } else scrollBy((y < th.y ? -1.0f : 1.0f) * geo_.reader.h * 0.86f);
        return true;
    }
    if (geo_.rail.has(x, y)) {
        const Canon& c = lib_.canon;
        Rect list = listBox(), grid = gridBox();
        int rows = int((list.h - 4) / kItem);
        if (list.has(x, y)) {
            if (x >= list.r() - 2 - kBar) {
                if (y < list.y + 2 + kBar) --listFirst_;
                else if (y >= list.b() - 2 - kBar) ++listFirst_;
                else listFirst_ += y < list.y + list.h * 0.5f ? -rows : rows;
            } else {
                int i = listFirst_ + int((y - list.y - 2) / kItem);
                if (i >= 0 && i < int(shelf_.books.size())) {
                    if (view_ == View::Parallels) setView(View::Reader);
                    goTo(int(c.verseStart[c.chapterStart[shelf_.books[i]]]), true, false);
                }
            }
        } else if (grid.has(x, y)) {
            const int across = 6;
            float cw = std::floor((grid.w - 4 - kBar) / across);
            int col = int((x - grid.x - 2) / cw), row = int((y - grid.y - 2) / kItem);
            int book = c.ref(topVid()).book;
            int i = gridFirst_ + row * across + col;
            if (col >= 0 && col < across && row >= 0 && i < c.chaptersIn[book]) {
                if (view_ == View::Parallels) setView(View::Reader);
                goTo(int(c.verseStart[c.chapterStart[book] + i]), true, false);
            }
        }
        invalidate();
        return true;
    }
    return false;
}

}
