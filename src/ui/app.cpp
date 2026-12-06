#include "app.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwctype>

namespace skrif {

static Color withAlpha(const Color& c, float a) { return Color{c.r, c.g, c.b, c.a * a}; }

const wchar_t* App::tr(const char* en, const char* af) {
    const char* s = lang_ == Lang::Afrikaans ? af : en;
    static std::map<const char*, std::wstring> cache;
    auto it = cache.find(s);
    if (it == cache.end()) it = cache.emplace(s, widen(s)).first;
    return it->second.c_str();
}

std::wstring App::trw(const char* en, const char* af) { return tr(en, af); }

bool App::init(const std::wstring& base, std::string& error) {
    base_ = base;
    if (!lib_.open(base + L"/skrif.pack", error)) return false;
    searcher_ = std::make_unique<Searcher>(lib_);
    if (!g_.init(base + L"/fonts", error)) return false;
    user_.open(userDataDir(base), lib_.canon);
    columns_.clear();
    intros_.load(base + L"/content/books", lib_.canon);
    parallels_.load(base + L"/content/parallels.md", lib_.canon);
    readings_.load(base + L"/content/readings.md", lib_.canon);
    quizBank_.load(base + L"/content/quiz.md", lib_.canon);
    quizBank_.loadKeys(base + L"/content/keyverses.md", lib_.canon);
    quizBank_.loadObjections(base + L"/content/objections.md", lib_.canon);
    quizDeck_.load(userDataDir(base) + L"/quiz.txt");
    notebook_.open(userDataDir(base) + L"/notebook", lib_.canon);
    calendar_.load(lib_);
    tradition_ = traditionFromKey(user_.get("tradition", ""));
    loadPrefs();
    setClassicPalette(prefs_.classic);
    g_.classic(prefs_.classic);
    rebuildShelf();
    {
        std::string mapError;
        if (atlas_.open(base + L"/skrif.map", mapError)) loadJourneys(base + L"/content/journeys.md");
    }
    std::string cols = user_.get("columns", "KJV");
    if (user_.get("language", "").empty() && cols == "AFR") cols = "KJV";
    lang_ = user_.get("language", "en") == "af" ? Lang::Afrikaans : Lang::English;
    size_t p = 0;
    while (p <= cols.size()) {
        size_t e = cols.find(',', p);
        if (e == std::string::npos) e = cols.size();
        std::string code = cols.substr(p, e - p);
        int t = code == "ORIG" ? kOriginal : lib_.findTranslation(code);
        if (code == "ORIG" || t >= 0) columns_.push_back(t);
        p = e + 1;
    }
    if (columns_.empty() || columns_[0] == kOriginal) columns_.insert(columns_.begin(), std::max(0, lib_.taggedTranslation()));
    zoom_ = std::clamp(float(atof(user_.get("zoom", "19").c_str())), 14.0f, 30.0f);
    dark_ = prefs_.theme == 2 ? systemPrefersDark() : prefs_.theme == 1;
    themeMix_.snap(dark_ ? 1.0f : 0.0f);
    redLetter_ = user_.get("redletter", "0") == "1";
    greekTR_ = user_.get("greek", "NA") == "TR";
    applyNumbering();
    theme_ = dark_ ? darkTheme() : lightTheme();
    fade_.snap(1);
    return true;
}

void App::saveState() {
    std::string cols;
    for (int c : columns_) {
        if (!cols.empty()) cols += ',';
        cols += c == kOriginal ? "ORIG" : lib_.translation(c).code;
    }
    user_.set("columns", cols);
    char buf[32];
    snprintf(buf, sizeof(buf), "%.1f", zoom_);
    user_.set("zoom", buf);
    savePrefs();
    user_.set("redletter", redLetter_ ? "1" : "0");
    user_.set("greek", greekTR_ ? "TR" : "NA");
    user_.set("language", lang_ == Lang::Afrikaans ? "af" : "en");
    if (!blocks_.empty()) user_.set("verse", std::to_string(topVid()));
    if (host_) {
        std::string placement = host_->placement();
        if (!placement.empty()) user_.set("window", placement);
    }
    commitNote();
    notebook_.save();
    user_.save();
}

void App::attach(Host* host) {
    host_ = host;
    if (host_) ownTitle_ = host_->ownsTitle();
    syncChrome();
}

void App::invalidate() {
    animating_ = true;
    if (host_) host_->invalidate();
}

void App::syncChrome() {
    if (host_) host_->chrome(theme_, themeMix_.v > 0.5f);
}

void App::rescaled() {
    builtColW_ = -1;
    invalidate();
}

void App::startInteractive() {
    interactive_ = true;
    if (tradition_ == Tradition::Unset) {
        openOnboarding(true);
        onboard_.t.snap(1);
    }
}

void App::pointerMove(float x, float y) {
    if (capDown_ && captionAt(x, y) != capDown_) capDown_ = 0;
    onMouseMove(x, y);
}

void App::pointerDown(float x, float y, bool dbl, bool shift, bool ctrl) { onClick(x, y, dbl, shift, ctrl); }

void App::pointerUp(float x, float y) {
    if (thumbDrag_) {
        thumbDrag_ = false;
        if (host_) host_->capture(false);
    }
    if (set_.drag) {
        set_.drag = false;
        if (host_) host_->capture(false);
    }
    if (railDrag_) {
        railDrag_ = false;
        if (host_) host_->capture(false);
    }
    if (map_.drag) mapMouseUp(x, y);
    if (quiz_.open) quizUp(x, y);
    if (notes_.drag) {
        notes_.drag = false;
        if (host_) host_->capture(false);
    }
}

void App::pointerLeave() {
    mx_ = my_ = -1;
    capDown_ = 0;
    hover_ = Hover();
    railHoverY_ = -1;
    railLabel_.target = 0;
    wantPopover(Span(), 0, 0);
    invalidate();
}

void App::setTheme(bool dark, bool animate) {
    dark_ = dark;
    themeMix_.target = dark ? 1.0f : 0.0f;
    if (!animate) themeMix_.snap(themeMix_.target);
    invalidate();
}

void App::applyStyle() {
    setClassicPalette(prefs_.classic);
    g_.classic(prefs_.classic);
    theme_ = mixTheme(lightTheme(), darkTheme(), std::clamp(themeMix_.v, 0.0f, 1.0f));
    g_.setRoles(theme_);
    menu_ = -1;
    originSet_ = false;
    railCum_.clear();
    builtZoom_ = 0;
    docDirty_ = true;
    rowCache_.clear();
    syn_.dirty = true;
    set_.dirty = true;
    set_.builtW = -1;
    set_.sampleZoom = 0;
    set_.shelfKey = -1;
    noteEdit_.dirty = true;
    notes_.builtFor = -1;
    notes_.find.dirty = true;
    notes_.answer.dirty = true;
    input_.dirty = true;
    suggestedFor_ = L"\x01";
    map_.labels.clear();
    map_.sprites.clear();
    pop_ = Popover();
    onboard_.sprites = {};
    onboard_.fitLang = -1;
    syncChrome();
    invalidate();
}

void App::toast(const std::wstring& text) {
    toast_ = text;
    toastT_.target = 1;
    toastUntil_ = time_ + 1.6;
    invalidate();
}

void App::frame(float dt) {
    time_ += dt;
    bool moving = false;
    moving |= paneT_.step(dt, 230);
    bool themeMoving = themeMix_.step(dt, 120);
    moving |= themeMoving;
    moving |= paletteT_.step(dt, 520);
    moving |= fade_.step(dt, 260);
    moving |= railLabel_.step(dt, 500);
    moving |= helpT_.step(dt, 420);
    moving |= toastT_.step(dt, 300);
    moving |= pop_.alpha.step(dt, 520);
    moving |= doc_.scroll.step(dt, 260);
    moving |= parMix_.step(dt, 260);
    moving |= mapMix_.step(dt, 260);
    moving |= syn_.fade.step(dt, 260);
    moving |= syn_.originX.step(dt, 230);
    moving |= stepOnboarding(dt);
    moving |= stepSettings(dt);
    moving |= quizStep(dt);
    moving |= notesStep(dt);
    {
        int at = captionAt(mx_, my_);
        for (int i = 0; i < 3; ++i) {
            capHot_[i].target = at == i + 1 ? 1.0f : 0.0f;
            moving |= capHot_[i].step(dt, 420);
        }
        moving |= capActive_.step(dt, 200);
    }
    if (syn_.section >= 0 && !syn_.dirty) {
        float maxScroll = std::max(0.0f, syn_.height - geo_.reader.h * 0.75f);
        syn_.scroll.target = std::clamp(syn_.scroll.target, 0.0f, maxScroll);
    }
    moving |= syn_.scroll.step(dt, 190);
    if (!syn_.scroll.moving()) {
        float snapped = std::round(syn_.scroll.v * g_.scale()) / g_.scale();
        syn_.scroll.v = syn_.scroll.target = snapped;
    }
    if (prefs_.classic) {
        for (Spring* s : {&paneT_, &themeMix_, &paletteT_, &fade_, &helpT_, &toastT_, &pop_.alpha, &parMix_, &mapMix_, &syn_.fade, &set_.t}) s->snap(s->target);
    }
    theme_ = mixTheme(lightTheme(), darkTheme(), std::clamp(themeMix_.v, 0.0f, 1.0f));
    g_.setRoles(theme_);
    if (themeMoving || time_ < 0.5) syncChrome();
    computeGeo();
    moving |= originX_.step(dt, 230);
    moving |= marginA_.step(dt, 200);
    focusMix_.target = focus_ >= 0 ? 1.0f : 0.0f;
    moving |= focusMix_.step(dt, 260);
    computeGeo();
    mapStep(dt, moving);
    if (blocks_.empty()) {
        int v = atoi(user_.get("verse", "0").c_str());
        rebuild(v, lib_.canon.ref(v).verse == 1 ? -2e9f : geo_.reader.h * 0.2f);
        if (lib_.canon.ref(std::clamp(v, 0, lib_.canon.verseCount() - 1)).verse == 1)
            for (ChapterBlock& b : blocks_)
                if (b.chapter == lib_.canon.chapterOf(v)) scroll_.snap(b.y);
    } else if (geo_.colW != builtColW_ || zoom_ != builtZoom_ || columns_ != builtColumns_) {
        float off = 0;
        int v = topVid(&off);
        rebuild(v, off);
    }
    moving |= scroll_.step(dt, 190);
    {
        if (std::fabs(scroll_.target - lastScroll_) > 1.0f) reading_ = time_ > 0.5;
        lastScroll_ = scroll_.target;
        bool nearTop = my_ >= 0 && my_ < 96;
        if (nearTop) reading_ = false;
        chromeA_.target = reading_ && view_ == View::Reader && !paletteOpen_ ? 0.0f : 1.0f;
        bool inMargin = mx_ > geo_.rail.r() && geo_.margins && (mx_ < geo_.gutterX || mx_ > geo_.rightX - 20) && mx_ < geo_.reader.r();
        marginShow_.target = inMargin ? 1.0f : 0.0f;
        moving |= chromeA_.step(dt, 110);
        moving |= marginShow_.step(dt, 140);
    }
    if (!scroll_.moving()) {
        float snapped = std::round(scroll_.v * g_.scale()) / g_.scale();
        scroll_.v = scroll_.target = snapped;
    }
    bool rowsMoving = false;
    for (ChapterBlock& b : blocks_)
        for (Row& r : b.rows) {
            if (r.open.step(dt, 300)) rowsMoving = true;
            if (r.lead.step(dt, 260)) rowsMoving = true;
            else if (r.lead.v == 0 && r.marginsOpen) buildMargins(r, false);
        }
    if (rowsMoving) moving = true;
    ensureBlocks();
    if (view_ == View::Map && atlas_.ready() && !map_.drag) {
        int ci = lib_.canon.chapterOf(topVid());
        if (ci != map_.chapter && !railDrag_) mapChapter(ci, true);
    }
    {
        int rb = lib_.canon.ref(topVid()).book;
        if (rb != readerBook_) {
            readerBook_ = rb;
            if (paneOpen_ && mode_ == PaneMode::Book && paneBook_ != rb) { paneBook_ = rb; docDirty_ = true; doc_.scroll.snap(0); }
        }
    }
    if (pop_.wanted && time_ - pop_.since > 0.32) { if (pop_.alpha.target != 1) { pop_.alpha.target = 1; moving = true; } }
    if (pop_.wanted && pop_.alpha.target != 1) moving = true;
    if (toastT_.target > 0 && time_ > toastUntil_) { toastT_.target = 0; moving = true; }
    if (toastT_.target > 0) moving = true;
    if (paletteOpen_ || noteFocus_) moving = true;
    draw();
    animating_ = moving;
}

void App::draw() {
    g_.begin(theme_.paper);
    float other = std::clamp(std::max(parMix_.v, mapMix_.v), 0.0f, 1.0f);
    if (other < 0.99f) {
        bool layer = other > 0.01f;
        if (layer) g_.pushOpacity(1.0f - other, geo_.reader);
        drawReader();
        if (layer) g_.popOpacity();
    }
    drawSynopsis(std::clamp(parMix_.v, 0.0f, 1.0f));
    drawMap(std::clamp(mapMix_.v, 0.0f, 1.0f));
    if (prefs_.classic) drawChrome();
    else {
        drawTop();
        drawRail();
    }
    drawPane();
    drawNotes();
    drawPalette();
    drawPopover();
    drawHelp();
    drawSettings();
    drawMenu();
    drawQuiz();
    drawOnboarding();
    drawCaption();
    if (toastT_.v > 0.01f && !prefs_.classic) {
        TextStyle s;
        s.size = 14;
        s.nowrap = true;
        auto l = g_.layout(toast_, s, 600);
        float w = g_.layoutWidth(l) + 36, h = 38;
        float x = geo_.reader.x + (geo_.reader.w - w) * 0.5f, y = g_.height() - 70 + (1 - toastT_.v) * 10;
        g_.fill(Rect{x, y, w, h}, withAlpha(theme_.ink, 0.94f * toastT_.v));
        g_.text(l, x + 18, y + 8.5f, withAlpha(theme_.paper, toastT_.v));
    }
    g_.end();
}

static const float kCapW = 46, kCapH = 56, kCapDrag = 32;

float App::capWidth() const { return ownTitle_ && !prefs_.classic ? 3 * kCapW : 0.0f; }

int App::captionAt(float x, float y) const {
    float cap = capWidth(), W = g_.width();
    if (cap <= 0 || y < 0 || y >= kCapH || x < W - cap || x >= W) return 0;
    return 1 + std::min(2, int((x - (W - cap)) / kCapW));
}

bool App::coverOpen() const { return onboard_.open || set_.open || quiz_.open || notes_.open || helpOpen_ || paletteOpen_; }

void App::framePress(int button) {
    capDown_ = button;
    invalidate();
}

void App::windowActive(bool on) {
    capActive_.target = on ? 1.0f : 0.0f;
    invalidate();
}

int App::frameHit(float x, float y) {
    if (!ownTitle_) return 0;
    if (prefs_.classic) return retroFrameHit(x, y);
    if (int button = captionAt(x, y)) return 1 + button;
    if (coverOpen()) {
        if (y >= kCapDrag) return 0;
        auto taken = [&](const std::vector<std::pair<Rect, int>>& hits) {
            for (const auto& hit : hits)
                if (hit.first.has(x, y)) return true;
            return false;
        };
        if (quiz_.open && (taken(quiz_.hits) || (quiz_.stage >= kStageDebateSetup && taken(debate_.hits)))) return 0;
        if (notes_.open && taken(notes_.hits)) return 0;
        return 1;
    }
    if (!geo_.top.has(x, y)) return 0;
    TopBar bar = topBar();
    for (const TopItem& it : bar.items)
        if (it.r.has(x, y)) return 0;
    if (bar.head && bar.headR.has(x, y)) return 0;
    return 1;
}

void App::drawCaption() {
    float cap = capWidth();
    if (cap <= 0) return;
    const Theme& t = theme_;
    float cover = std::max({quiz_.t.v, notes_.t.v, set_.t.v, onboard_.t.v, helpT_.v, paletteT_.v});
    float shown = std::clamp(std::max(chromeA_.v, cover), 0.0f, 1.0f);
    float live = 0.5f + 0.5f * std::clamp(capActive_.v, 0.0f, 1.0f);
    float s = g_.scale();
    auto snap = [&](float v) { return std::round(v * s) / s; };
    float w = std::max(1.0f, std::round(s)) / s, side = snap(10), step = snap(2);
    bool zoomed = host_ && host_->zoomed();
    for (int i = 0; i < 3; ++i) {
        float hot = std::clamp(capHot_[i].v, 0.0f, 1.0f);
        float seen = std::max(shown, hot);
        if (seen < 0.01f) continue;
        Color c = mix(t.faint, i == 2 ? t.rubric : t.ink, hot);
        if (capDown_ == i + 1) c = mix(c, t.paper, 0.4f);
        c = c.with(seen * (live + (1 - live) * hot));
        float x = snap(g_.width() - cap + i * kCapW + (kCapW - 10) * 0.5f), y = snap((kCapH - 10) * 0.5f - (1 - seen) * 8);
        auto box = [&](float bx, float by, float bs) {
            g_.fill(Rect{bx, by, bs, w}, c);
            g_.fill(Rect{bx, by + bs - w, bs, w}, c);
            g_.fill(Rect{bx, by + w, w, bs - 2 * w}, c);
            g_.fill(Rect{bx + bs - w, by + w, w, bs - 2 * w}, c);
        };
        if (i == 0) g_.fill(Rect{x, y + snap((10 - w) * 0.5f), side, w}, c);
        else if (i == 1 && !zoomed) box(x, y, side);
        else if (i == 1) {
            float inner = side - step;
            box(x, y + step, inner);
            g_.fill(Rect{x + step, y, inner, w}, c);
            g_.fill(Rect{x + side - w, y + w, w, inner - w}, c);
            g_.fill(Rect{x + step, y + w, w, step - w}, c);
            g_.fill(Rect{x + inner, y + inner - w, step - w, w}, c);
        } else {
            g_.line(x, y, x + side, y + side, c, w * 1.2f);
            g_.line(x + side, y, x, y + side, c, w * 1.2f);
        }
    }
}

App::TopBar App::topBar() {
    TopBar bar;
    Rect top = geo_.top;
    TextStyle s;
    s.size = 12.5f;
    s.nowrap = true;
    s.tracking = 0.5f;
    auto command = [](const std::string& name) {
        Action a;
        a.kind = Action::Command;
        a.s = name;
        return a;
    };
    float x = top.x + 30;
    auto left = [&](const std::wstring& label, const std::string& cmd, bool on) {
        float w = g_.layoutWidth(g_.layout(label, s, 300));
        bar.items.push_back(TopItem{Rect{x - 8, 12, w + 16, 32}, label, command(cmd), on});
        x += w + 22;
    };
    for (int t = 0; t < lib_.translationCount() && view_ != View::Map; ++t) {
        if (!barShows(t)) continue;
        bool on = view_ == View::Parallels ? primary() == t : std::find(columns_.begin(), columns_.end(), t) != columns_.end();
        left(widen(lib_.translation(t).code), std::string("toggle:") + lib_.translation(t).code, on);
    }
    if (view_ == View::Reader) left(trw("Hebrew and Greek", "Grondteks"), "toggle:ORIG", std::find(columns_.begin(), columns_.end(), kOriginal) != columns_.end());
    float leftEnd = bar.items.empty() ? top.x : bar.items.back().r.r();

    struct Entry {
        std::wstring label;
        const char* cmd;
        bool on;
        int keep;
        float w;
    };
    std::vector<Entry> right = {
        {trw("Search", "Soek"), "search", false, 9, 0},
        {trw("Parallels", "Parallelle"), "parallels", view_ == View::Parallels, 4, 0},
        {trw("Map", "Kaart"), "map", view_ == View::Map, 5, 0},
        {trw("Book", "Boek"), "book", false, 2, 0},
        {trw("Today", "Vandag"), "today", false, 1, 0},
        {trw("Confessions", "Belydenis"), "conf", false, 3, 0},
        {trw("Notes", "Notas"), "notes", false, 7, 0},
        {trw("Quiz", "Vasvra"), "quiz", false, 6, 0},
        {trw("Settings", "Instellings"), "settings", set_.open, 8, 0}};
    for (Entry& e : right) e.w = g_.layoutWidth(g_.layout(e.label, s, 300));
    float cap = capWidth();
    float rightEdge = top.r() - (cap > 0 ? cap + 14 : 30);
    auto span = [&] {
        float total = -24;
        for (const Entry& e : right) total += e.w + 24;
        return total;
    };
    while (right.size() > 2 && rightEdge - span() - 8 < leftEnd + 20)
        right.erase(std::min_element(right.begin(), right.end(), [](const Entry& a, const Entry& b) { return a.keep < b.keep; }));
    float rx = rightEdge - span();
    float rightStart = rx - 8;
    for (const Entry& e : right) {
        bar.items.push_back(TopItem{Rect{rx - 8, 12, e.w + 16, 32}, e.label, command(e.cmd), e.on});
        rx += e.w + 24;
    }
    bar.leftEnd = leftEnd;
    bar.rightStart = rightStart;

    Ref r = lib_.canon.ref(topVid());
    std::wstring head = widen(bookName(r.book, lang_));
    if (r.book == 18) head = L"Psalm";
    head = upper(head);
    if (lib_.canon.chaptersIn[r.book] > 1) head += L"  " + std::to_wstring(r.chapter);
    if (view_ == View::Parallels && syn_.section >= 0) head = upper(widen(parallels_.groups()[parallels_.section(syn_.section).group].title));
    else if (view_ == View::Map && map_.journey >= 0) head = upper(widen(journeys_[map_.journey].title));
    TextStyle hs;
    hs.size = 11.5f;
    hs.tracking = 2.0f;
    hs.nowrap = true;
    Layout hl = g_.layout(head, hs, 600);
    float hw = g_.layoutWidth(hl);
    float fullW = geo_.ncol * geo_.colW + (geo_.ncol - 1) * geo_.colGap;
    float hx = geo_.textX + (fullW - hw) * 0.5f;
    if (view_ == View::Parallels && syn_.section >= 0) hx = std::round(syn_.originX.v + (syn_.total - hw) * 0.5f);
    else if (view_ == View::Map) hx = std::round(geo_.reader.x + (geo_.reader.w - hw) * 0.5f);
    if (rightStart - leftEnd - 32 >= hw) {
        hx = std::clamp(hx, leftEnd + 16, rightStart - hw - 16);
        bar.head = hl;
        bar.headR = Rect{hx - 14, 10, hw + 28, 36};
    }
    return bar;
}

void App::drawTop() {
    const Theme& t = theme_;
    Rect top = geo_.top;
    for (int i = 0; i < 28; ++i) g_.fill(Rect{top.x, top.h + i, top.w, 1}, t.paper.with((1 - i / 28.0f) * (1 - i / 28.0f)));
    g_.fill(Rect{top.x, 0, top.w, top.h}, t.paper);
    TopBar bar = topBar();
    TextStyle s;
    s.size = 12.5f;
    s.nowrap = true;
    s.tracking = 0.5f;
    float shown = std::clamp(chromeA_.v, 0.0f, 1.0f);
    std::string main = std::string("toggle:") + lib_.translation(primary()).code;
    for (const TopItem& it : bar.items) {
        if (shown < 0.01f) break;
        bool hot = it.r.has(mx_, my_);
        g_.label(it.label, s, it.r.x + 8, it.r.y + 8 - (1 - shown) * 8, 300, (it.on ? t.ink : (hot ? t.soft : t.faint)).with(shown));
        if (it.act.s == main) g_.fill(Rect{it.r.x + 8, it.r.y + 28 - (1 - shown) * 8, it.r.w - 16, 2}, t.rubric.with(shown));
    }
    if (bar.head) g_.text(bar.head, bar.headR.x + 14, 20.5f, bar.headR.has(mx_, my_) ? t.ink : t.rubric);
}

Action App::topHit(float x, float y, bool* any) {
    Action none;
    if (any) *any = false;
    if (!geo_.top.has(x, y)) return none;
    if (any) *any = true;
    if (captionAt(x, y)) return none;
    TopBar bar = topBar();
    for (const TopItem& it : bar.items)
        if (it.r.has(x, y)) return it.act;
    Action a;
    a.kind = Action::Command;
    a.s = "search";
    if (bar.head && bar.headR.has(x, y)) return a;
    if (!ownTitle_ && x > bar.leftEnd && x < bar.rightStart) return a;
    return none;
}

static Rect paletteBox(const Geo& geo, float winW) {
    float w = std::min(640.0f, geo.reader.w - 60);
    float cx = geo.reader.x + geo.reader.w * 0.5f;
    (void)winW;
    return Rect{std::floor(cx - w * 0.5f), 84, w, 0};
}

void App::openPalette(const std::wstring& seed) {
    paletteOpen_ = true;
    paletteT_.target = 1;
    input_.multiline = false;
    input_.set(seed);
    suggestedFor_ = L"\x01";
    updateSuggestions();
    noteFocus_ = false;
    invalidate();
}

void App::closePalette() {
    paletteOpen_ = false;
    paletteT_.target = 0;
    invalidate();
}

void App::updateSuggestions() {
    if (input_.text == suggestedFor_) return;
    suggestedFor_ = input_.text;
    suggestions_.clear();
    suggestionAt_ = 0;
    std::string q = narrow(input_.text);
    while (!q.empty() && q.back() == ' ') q.pop_back();
    size_t lead = 0;
    while (lead < q.size() && q[lead] == ' ') ++lead;
    q.erase(0, lead);
    if (q.empty()) return;
    const Canon& c = lib_.canon;
    Ref cur = c.ref(topVid());
    Span sp;
    bool parsed = parseRef(c, q, sp, cur.book, cur.chapter);
    if (parsed && !spanShelved(sp)) {
        Suggestion s;
        s.title = widen(formatSpan(c, sp, RefStyle::Full, lang_));
        s.detail = widen(bookName(c.ref(sp.a).book, lang_)) + trw(" is off your shelf. Settings, Books adds the Apocrypha.", " is van jou rak af. Instellings, Boeke voeg die Apokriewe by.");
        s.act.kind = Action::Command;
        s.act.s = "settings";
        suggestions_.push_back(std::move(s));
    } else if (parsed) {
        Suggestion s;
        s.title = widen(formatSpan(c, sp, RefStyle::Full, lang_));
        std::wstring text = versePlain(primary(), sp.a);
        if (text.size() == 1 && text[0] == wchar_t(mark::Joined)) text.clear();
        s.detail = text;
        s.act.kind = Action::Go;
        s.act.a = sp.a;
        s.act.b = sp.b;
        suggestions_.push_back(std::move(s));
    }
    {
        int bk = findBookName(q);
        char lastCh = q.back();
        if (bk >= 0 && shelved(bk) && !(lastCh >= '0' && lastCh <= '9') && intros_.book(bk).present) {
            Suggestion s;
            s.title = widen(bookName(bk, lang_)) + L"   " + trw("Introduction", "Inleiding");
            s.detail = widen(intros_.book(bk).theme);
            s.act.kind = Action::Mode;
            s.act.a = int(PaneMode::Book);
            s.act.c = bk;
            suggestions_.push_back(std::move(s));
        }
    }
    {
        std::string low;
        for (char ch : q) low += char(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
        size_t spc = low.find_first_of(" .");
        std::string word = low.substr(0, spc);
        static const struct { const char* key; int doc; } names[] = {
            {"ngb", 0}, {"bc", 0}, {"belgic", 0}, {"hk", 1}, {"hc", 1}, {"heid", 1}, {"heidelberg", 1}, {"kategismus", 1}, {"dl", 2}, {"dort", 2}, {"dordt", 2}, {"canons", 2}, {"cd", 2},
            {"wcf", 3}, {"wgb", 3}, {"wlc", 4}, {"wsc", 5}, {"orange", 9}, {"apostles", 6}, {"nicene", 7}, {"athanasian", 8}, {"chalcedon", 10}, {"1689", 11}, {"lbcf", 11},
            {"keach", 12}, {"trent", 13}, {"trente", 13}, {"augsburg", 14}, {"ac", 14}, {"ca", 14}, {"sc", 15}, {"small", 15}, {"lc", 16}, {"large", 16},
            {"smalcald", 17}, {"sa", 17}, {"fc", 18}, {"concord", 18}};
        int doc = -1;
        for (auto& n : names) if (word == n.key) doc = n.doc;
        if (doc >= 10 && doc < int(lib_.docs.n)) {
            int n1 = 0, n2 = 0;
            size_t i = spc == std::string::npos ? low.size() : spc;
            auto num = [&](int& out) { while (i < low.size() && !(low[i] >= '0' && low[i] <= '9')) ++i; while (i < low.size() && low[i] >= '0' && low[i] <= '9') out = out * 10 + (low[i++] - '0'); };
            num(n1);
            num(n2);
            const ConfDoc& d = lib_.docs[doc];
            std::vector<std::string> wants = {"Art. " + std::to_string(n1), "Q. " + std::to_string(n1), "Art. " + roman(n1), roman(n1) + "." + std::to_string(std::max(1, n2)),
                                              roman(n1) + ", can. " + std::to_string(std::max(1, n2)), roman(n1) + ", decr.", roman(n1) + ", decr. 1"};
            int found = -1;
            for (const std::string& want : wants) {
                for (uint32_t si = d.secStart; si < d.secStart + d.secCount && n1 > 0 && found < 0; ++si)
                    if (want == lib_.str(lib_.secs[si].label)) found = int(si);
                if (found >= 0) break;
            }
            Suggestion s;
            s.title = widen(lib_.str(d.title)) + (found >= 0 ? L"   " + widen(lib_.str(lib_.secs[found].label)) : L"");
            s.detail = found >= 0 ? widen(*lib_.str(lib_.secs[found].question) ? lib_.str(lib_.secs[found].question) : lib_.str(lib_.secs[found].text)) : widen(lib_.str(d.year));
            s.act.kind = Action::Conf;
            s.act.a = found >= 0 ? found : int(d.secStart);
            s.act.b = found >= 0 ? 0 : 1;
            suggestions_.push_back(std::move(s));
            doc = -1;
        }
        if (doc >= 0 && doc < int(lib_.docs.n)) {
            int n1 = 0, n2 = 0;
            size_t i = spc == std::string::npos ? low.size() : spc;
            auto num = [&](int& out) { while (i < low.size() && !(low[i] >= '0' && low[i] <= '9')) ++i; while (i < low.size() && low[i] >= '0' && low[i] <= '9') out = out * 10 + (low[i++] - '0'); };
            num(n1);
            num(n2);
            const ConfDoc& d = lib_.docs[doc];
            std::string want;
            if (d.kind == 2) want = "Q. " + std::to_string(n1);
            else if (doc == 0) want = "Art. " + std::to_string(n1);
            else if (doc == 2) { static const char* heads[] = {"", "I", "II", "III/IV", "III/IV", "V"}; if (n1 >= 1 && n1 <= 5) want = std::string(heads[n1]) + "." + std::to_string(std::max(1, n2)); }
            else if (doc == 3) want = roman(n1) + "." + std::to_string(std::max(1, n2));
            else if (doc == 9) want = "Canon " + std::to_string(n1);
            int found = -1;
            for (uint32_t si = d.secStart; si < d.secStart + d.secCount && n1 > 0; ++si)
                if (want == lib_.str(lib_.secs[si].label)) { found = int(si); break; }
            Suggestion s;
            s.title = widen(lib_.str(d.title)) + (found >= 0 ? L"   " + widen(want) : L"");
            if (found >= 0) {
                const ConfSection& sec = lib_.secs[found];
                s.detail = widen(*lib_.str(sec.question) ? lib_.str(sec.question) : lib_.str(sec.text));
            } else s.detail = widen(lib_.str(d.year));
            s.act.kind = Action::Conf;
            s.act.a = found >= 0 ? found : int(d.secStart);
            s.act.b = found >= 0 ? 0 : 1;
            suggestions_.push_back(std::move(s));
        }
    }
    {
        std::string low;
        for (char ch : q) low += char(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
        auto lower = [](std::string s) { for (char& ch : s) if (ch >= 'A' && ch <= 'Z') ch = char(ch + 32); return s; };
        if (atlas_.ready() && low.size() >= 3 && !(low[0] >= '0' && low[0] <= '9')) {
            std::vector<int> hits;
            for (int i = 0; i < atlas_.placeCount(); ++i) {
                const PlaceRec& p = atlas_.place(i);
                if (p.flags & pflag::NoPosition) continue;
                if (lower(atlas_.str(p.name)).rfind(low, 0) == 0) hits.push_back(i);
            }
            std::sort(hits.begin(), hits.end(), [&](int a, int b) { return atlas_.place(a).kjvCount > atlas_.place(b).kjvCount; });
            for (size_t k = 0; k < hits.size() && k < 3; ++k) {
                const PlaceRec& p = atlas_.place(hits[k]);
                Suggestion s;
                s.title = placeName(hits[k]) + L"   " + trw("on the map", "op die kaart");
                std::wstring modern = widen(atlas_.str(p.modern));
                s.detail = widen(atlas_.str(p.kinds)) + (modern.empty() || modern == placeName(hits[k]) ? L"" : L", " + modern) + L", " + trw("named in ", "genoem in ") + std::to_wstring(p.kjvCount ? p.kjvCount : p.verseCount) + L" " + trw("verses", "verse");
                s.act.kind = Action::Place;
                s.act.a = hits[k];
                suggestions_.push_back(std::move(s));
            }
        }
        if (low == "memorise" || low == "memorize" || low == "memory" || low == "memoriseer" || low == "geheue") {
            ShiftGuard guard(lib_.canon);
            Suggestion s;
            s.title = trw("Memorise ", "Memoriseer ") + widen(formatSpan(lib_.canon, readingSpan(), RefStyle::Full, lang_));
            s.detail = trw("Adds it to your memory verses in the quiz. Ctrl J does the same.", "Voeg dit by jou geheueverse in die vasvra. Ctrl J doen dieselfde.");
            s.act.kind = Action::Command;
            s.act.s = "memorise";
            suggestions_.insert(suggestions_.begin(), std::move(s));
        }
        if (low == "notes" || low == "notas" || low == "notebook" || low == "aantekeninge" || low == "study") {
            Suggestion s;
            s.title = trw("Notes", "Notas");
            s.detail = trw("Your notebook: definitions, arguments and texts, with a review of what is due", "Jou notaboek: definisies, argumente en tekste, met 'n hersiening van wat aan die beurt is");
            s.act.kind = Action::Command;
            s.act.s = "notes";
            suggestions_.insert(suggestions_.begin(), std::move(s));
        }
        if (low.size() >= 3) {
            int added = 0;
            std::wstring wlow = widen(low);
            for (int i = 0; i < notebook_.count() && added < 3; ++i) {
                std::wstring title = notebook_.note(i).title(), tl = title;
                for (wchar_t& ch : tl) ch = wchar_t(towlower(ch));
                if (tl.find(wlow) == std::wstring::npos) continue;
                Suggestion s;
                s.title = title;
                s.detail = trw("Note", "Nota");
                s.act.kind = Action::Command;
                s.act.s = "note:" + std::to_string(i) + ":0";
                suggestions_.push_back(std::move(s));
                ++added;
            }
        }
        if (low == "quiz" || low == "vasvra" || low == "test") {
            Suggestion s;
            s.title = trw("Quiz", "Vasvra");
            s.detail = trw("Questions on the text, the languages, the land and the Catechism, and your memory verses", "Vrae oor die teks, die tale, die land en die Kategismus, en jou geheueverse");
            s.act.kind = Action::Command;
            s.act.s = "quiz";
            suggestions_.insert(suggestions_.begin(), std::move(s));
        }
        if (low == "church" || low == "kerk" || low == "tradition" || low == "tradisie" || low == "denomination") {
            Suggestion s;
            s.title = trw("Choose your church", "Kies jou kerk");
            s.detail = tradition_ == Tradition::Unset ? trw("No church chosen", "Geen kerk gekies nie") : widen(traditionName(tradition_, lang_));
            s.act.kind = Action::Command;
            s.act.s = "church";
            suggestions_.push_back(std::move(s));
        }
        if (low == "settings" || low == "instellings" || low == "preferences" || low == "options" || low == "opsies" || low == "apocrypha" || low == "apokriewe") {
            Suggestion s;
            s.title = trw("Settings", "Instellings");
            s.detail = trw("Church, books, text, margins and appearance", "Kerk, boeke, teks, kantlyne en voorkoms");
            s.act.kind = Action::Command;
            s.act.s = "settings";
            suggestions_.push_back(std::move(s));
        }
        if (low == "today" || low == "vandag" || low == "lectionary" || low == "lesrooster") {
            Suggestion s;
            Today td = calendar_.day(prefs_.lectionary, today(), lang_);
            s.title = trw("Today", "Vandag") + L"   " + widen(td.title);
            s.detail = widen(td.subtitle);
            s.act.kind = Action::Command;
            s.act.s = "today";
            suggestions_.push_back(std::move(s));
        }
        if (low.size() >= 3) {
            int added = 0;
            for (int i = 0; i < readings_.count() && added < 3; ++i) {
                const Locus& l = readings_.locus(i);
                if (lower(l.title).find(low) == std::string::npos) continue;
                Suggestion s;
                s.title = widen(l.title) + L"   " + trw("Disputed passage", "Betwiste gedeelte");
                ShiftGuard guard(c);
                for (const Span& sp : l.refs) {
                    if (!s.detail.empty()) s.detail += L", ";
                    s.detail += widen(formatSpan(c, sp, RefStyle::Full, lang_));
                }
                s.act.kind = Action::Reading;
                s.act.a = i;
                suggestions_.push_back(std::move(s));
                ++added;
            }
        }
        if (low.size() >= 4) {
            int added = 0;
            for (int i = 0; i < parallels_.count() && added < 3; ++i) {
                const ParallelSection& sec = parallels_.section(i);
                if (sec.filled() < 2 || lower(sec.title).find(low) == std::string::npos) continue;
                Suggestion s;
                s.title = widen(sec.title) + L"   " + trw("Parallels", "Parallelle");
                for (const auto& col : sec.cols) {
                    if (col.empty()) continue;
                    if (!s.detail.empty()) s.detail += L", ";
                    s.detail += widen(formatSpan(c, col.front(), RefStyle::Full, lang_));
                }
                s.act.kind = Action::Parallel;
                s.act.a = i;
                suggestions_.push_back(std::move(s));
                ++added;
            }
            for (int i = 0; i < int(journeys_.size()); ++i) {
                if (lower(journeys_[i].title).find(low) == std::string::npos) continue;
                Suggestion s;
                s.title = widen(journeys_[i].title) + L"   " + trw("on the map", "op die kaart");
                s.detail = widen(journeys_[i].about);
                s.act.kind = Action::Journey;
                s.act.a = i;
                suggestions_.push_back(std::move(s));
            }
        }
    }
    auto addLex = [&](int e, int limit) {
        if (int(suggestions_.size()) >= limit) return;
        for (auto& sg : suggestions_) if (sg.act.kind == Action::Word && sg.act.a == e) return;
        const LexEntry& le = lib_.lexicon()[e];
        Suggestion s;
        std::wstring key = widen(le.key);
        while (key.size() > 2 && key[1] == L'0') key.erase(1, 1);
        s.title = widen(lib_.str(le.lemma)) + L"   " + widen(lib_.str(le.translit));
        s.detail = key + L"   " + widen(lib_.str(le.gloss)) + L"   " + std::to_wstring(le.occCount) + L" " + trw("occurrences", "voorkomste");
        s.act.kind = Action::Word;
        s.act.a = e;
        suggestions_.push_back(std::move(s));
    };
    if (q.size() >= 2 && (q[0] == 'G' || q[0] == 'g' || q[0] == 'H' || q[0] == 'h') && q[1] >= '0' && q[1] <= '9') {
        auto range = lib_.lexRange(char(q[0] & ~32), atoi(q.c_str() + 1));
        for (int e = range.first; e < range.second; ++e) addLex(e, 6);
    }
    std::string folded;
    {
        size_t i = 0;
        std::string_view qv = q;
        while (i < qv.size()) foldCodepoint(decodeUtf8(qv, i), folded);
    }
    bool script = false;
    for (unsigned char ch : folded) if (ch >= 0xCE) script = true;
    if (script) for (int e : searcher_->lexByLemma(folded)) addLex(e, 6);
    SearchResult r = searcher_->run(q, primary());
    if (r.count() > 0) {
        Suggestion s;
        s.title = trw("Search", "Soek") + L"  “" + widen(q) + L"”";
        s.detail = std::to_wstring(r.total) + L" " + trw("occurrences in", "voorkomste in") + L" " + std::to_wstring(r.count()) + L" " + trw("verses", "verse") + L", " + (r.original ? trw("original text", "grondteks") : widen(lib_.translation(primary()).name));
        s.act.kind = Action::Query;
        s.act.s = q;
        s.act.a = primary();
        suggestions_.push_back(std::move(s));
    }
    if (!script && !r.original) {
        for (int t = 0; t < lib_.translationCount() && suggestions_.size() < 5; ++t) {
            if (t == primary() || std::find(columns_.begin(), columns_.end(), t) == columns_.end()) continue;
            SearchResult o = searcher_->run(q, t);
            if (!o.count()) continue;
            Suggestion s;
            s.title = trw("Search", "Soek") + L"  “" + widen(q) + L"”  " + widen(lib_.translation(t).code);
            s.detail = std::to_wstring(o.total) + L" " + trw("occurrences in", "voorkomste in") + L" " + std::to_wstring(o.count()) + L" " + trw("verses", "verse");
            s.act.kind = Action::Query;
            s.act.s = q;
            s.act.a = t;
            suggestions_.push_back(std::move(s));
        }
        if (folded.size() >= 3) for (int e : searcher_->lexByText(folded, 4)) addLex(e, 8);
    }
}

void App::drawPalette() {
    float a = std::clamp(paletteT_.v, 0.0f, 1.0f);
    if (a < 0.01f) return;
    const Theme& t = theme_;
    if (paletteOpen_) updateSuggestions();
    if (!prefs_.classic) g_.fill(Rect{geo_.reader.x, 0, geo_.reader.w, g_.height()}, withAlpha(t.paper, 0.72f * a));
    Rect box = paletteBox(geo_, g_.width());
    float rowH = 58;
    float inputH = 62;
    box.h = inputH + (suggestions_.empty() ? 0 : suggestions_.size() * rowH + 10);
    box.y += (1 - a) * -8;
    g_.pushOpacity(a, Rect{box.x - 6, box.y - 28, box.w + 12, box.h + 34});
    if (prefs_.classic) {
        window95(box, trw("Find", "Soek"));
        bevel(Rect{box.x + 10, box.y + 10, box.w - 20, 42}, Bevel::Field);
        if (!suggestions_.empty()) bevel(Rect{box.x, box.y + inputH, box.w, box.h - inputH}, Bevel::Field);
    } else {
        g_.fill(box, t.raised);
        g_.stroke(box, t.rule);
    }
    TextStyle is;
    is.size = 21;
    is.leading = 1.3f;
    input_.ensure(g_, is, box.w - 56);
    if (input_.text.empty()) g_.label(trw("Go to a passage or search", "Gaan na 'n teks of soek"), is, box.x + 28, box.y + 16, box.w - 56, withAlpha(t.faint, 0.75f));
    g_.pushClip(Rect{box.x + 20, box.y, box.w - 40, inputH});
    input_.draw(g_, box.x + 28, box.y + 16, t, paletteOpen_, time_);
    g_.popClip();
    if (!suggestions_.empty()) g_.line(box.x, box.y + inputH - 0.5f, box.r(), box.y + inputH - 0.5f, t.rule, 1);
    TextStyle ts;
    ts.size = 16.5f;
    ts.nowrap = true;
    TextStyle ds;
    ds.size = 13;
    ds.nowrap = true;
    for (size_t i = 0; i < suggestions_.size(); ++i) {
        float ry = box.y + inputH + 5 + i * rowH;
        bool sel = int(i) == suggestionAt_;
        if (sel) {
            g_.fill(Rect{box.x + 1, ry, box.w - 2, rowH}, t.wash);
            g_.fill(Rect{box.x + 1, ry, 2, rowH}, t.rubric);
        }
        g_.pushClip(Rect{box.x + 20, ry, box.w - 40, rowH});
        g_.label(suggestions_[i].title, ts, box.x + 28, ry + 8, 4000, t.ink);
        std::wstring d = suggestions_[i].detail;
        for (auto& ch : d) if (ch == L'\n') ch = L' ';
        if (d.size() > 160) d = d.substr(0, 160);
        g_.label(d, ds, box.x + 28, ry + 32, 4000, t.faint);
        g_.popClip();
    }
    g_.popOpacity();
}

void App::wantPopover(Span sp, float x, float y) {
    if (!sp.valid() || !spanShelved(sp)) {
        if (pop_.wanted) { pop_.wanted = false; pop_.alpha.target = 0; invalidate(); }
        return;
    }
    if (!pop_.wanted || pop_.span.a != sp.a || pop_.span.b != sp.b) {
        pop_.span = sp;
        pop_.since = time_;
        pop_.wanted = true;
        if (pop_.alpha.v < 0.05f) pop_.alpha.target = 0;
        const Canon& c = lib_.canon;
        TextStyle hs;
        hs.size = 12.5f;
        hs.tracking = 0.6f;
        hs.nowrap = true;
        pop_.w = 400;
        pop_.head = g_.layout(widen(formatSpan(c, sp, RefStyle::Full, lang_)), hs, pop_.w - 36);
        std::wstring text;
        for (int v = sp.a; v <= sp.b && v < sp.a + 6; ++v) {
            std::wstring one = versePlain(primary(), v);
            if (one.size() == 1 && one[0] == wchar_t(mark::Joined)) continue;
            if (!text.empty()) text += L' ';
            text += one;
        }
        if (text.size() > 620) text = text.substr(0, 620) + L"…";
        TextStyle bs;
        bs.size = 15;
        bs.leading = 1.5f;
        pop_.body = g_.layout(text, bs, pop_.w - 36);
        pop_.h = 16 + 22 + g_.layoutHeight(pop_.body) + 18;
    }
    float px = x + 18, py = y + 20;
    if (px + pop_.w > g_.width() - 12) px = x - pop_.w - 18;
    if (px < 8) px = 8;
    if (py + pop_.h > g_.height() - 12) py = y - pop_.h - 14;
    if (py < 8) py = 8;
    pop_.x = std::round(px);
    pop_.y = std::round(py);
    invalidate();
}

void App::drawPopover() {
    float a = std::clamp(pop_.alpha.v, 0.0f, 1.0f);
    if (a < 0.01f || !pop_.body) return;
    const Theme& t = theme_;
    Rect box{pop_.x, pop_.y + (1 - a) * 6, pop_.w, pop_.h};
    g_.pushOpacity(a, Rect{box.x - 2, box.y - 2, box.w + 4, box.h + 4});
    if (prefs_.classic) {
        g_.fill(box, themeMix_.v > 0.5f ? rgb(32, 32, 32) : rgb(255, 255, 225));
        g_.stroke(box, t.ink);
    } else {
        g_.fill(box, t.raised);
        g_.stroke(box, t.rule);
        g_.fill(Rect{box.x, box.y, 2, box.h}, t.rubric);
    }
    g_.text(pop_.head, box.x + 18, box.y + 14, t.rubric);
    g_.text(pop_.body, box.x + 18, box.y + 38, t.ink);
    g_.popOpacity();
}

void App::drawHelp() {
    float a = std::clamp(helpT_.v, 0.0f, 1.0f);
    if (a < 0.01f) return;
    const Theme& t = theme_;
    if (!prefs_.classic) g_.fill(Rect{0, 0, g_.width(), g_.height()}, withAlpha(t.paper, 0.86f * a));
    static const char* const rows[][3] = {
        {"Type anything", "Tik enigiets", "Go to a passage, search, open a confession or a Strong's number|Gaan na 'n teks, soek, open 'n belydenis of 'n Strong-nommer"},
        {"Click a verse", "Klik op 'n vers", "Open its cross references and confessions in the margins|Maak sy kruisverwysings en belydenisse in die kantlyn oop"},
        {"Click a verse number", "Klik op 'n versnommer", "Open the verse in the study pane|Maak die vers in die studiepaneel oop"},
        {"Click a KJV, Hebrew or Greek word", "Klik op 'n KJV-, Hebreeuse of Griekse woord", "Word study with definition and every occurrence|Woordstudie met betekenis en elke voorkoms"},
        {"Double click a word", "Dubbelklik op 'n woord", "Concordance of that word in its translation|Konkordansie van daardie woord in sy vertaling"},
        {"Ctrl P    Ctrl O", "Ctrl P    Ctrl O", "Add the KJV beside the Afrikaans; add the Hebrew or Greek|Voeg die KJV langs die Afrikaans; voeg die Hebreeus of Grieks by"},
        {"Ctrl click a translation", "Ctrl klik op 'n vertaling", "Make it the main text|Maak dit die hoofteks"},
        {"Enter    Tab    Esc", "Enter    Tab    Esc", "Open the study pane, change its view, close|Open die studiepaneel, verander die aansig, maak toe"},
        {"Ctrl Up    Ctrl Down", "Ctrl Op    Ctrl Af", "Move to the verse before or after|Skuif na die vorige of volgende vers"},
        {"Alt Left    Alt Right", "Alt Links    Alt Regs", "Back and forward through where you have been|Terug en vorentoe deur waar jy was"},
        {"Ctrl N    Ctrl M", "Ctrl N    Ctrl M", "Write a note on the verse; mark the verse|Skryf 'n aantekening by die vers; merk die vers"},
        {"Ctrl Shift N", "Ctrl Shift N", "Open your notebook; with a verse in focus, start a line on that verse|Maak jou notaboek oop; met 'n vers in fokus, begin 'n reël oor daardie vers"},
        {"Ctrl Q    Ctrl J", "Ctrl Q    Ctrl J", "Open the quiz; make the verse a memory verse|Maak die vasvra oop; maak die vers 'n geheuevers"},
        {"Ctrl C    Ctrl Shift C", "Ctrl C    Ctrl Shift C", "Copy the verse with its reference; copy it as LaTeX for the thesis|Kopieer die vers met sy verwysing; kopieer dit as LaTeX vir die tesis"},
        {"Ctrl T    Ctrl plus    Ctrl minus", "Ctrl T    Ctrl plus    Ctrl minus", "Day or night; larger or smaller type|Dag of nag; groter of kleiner letters"},
        {"Click the line under a book title", "Klik op die reël onder 'n boektitel", "Open the introduction to the book: author, date, theme, purpose, outline and synopsis|Maak die inleiding tot die boek oop: skrywer, datum, tema, doel, indeling en oorsig"},
        {"Ctrl L", "Ctrl L", "English or Afrikaans for the interface and the book names|Engels of Afrikaans vir die koppelvlak en die boekname"},
        {"Ctrl G    Ctrl R", "Ctrl G    Ctrl R", "Greek text of the Textus Receptus or Nestle-Aland; words of Christ in red|Griekse teks van die Textus Receptus of Nestle-Aland; woorde van Christus in rooi"},
        {"Ctrl H", "Ctrl H", "Parallel accounts side by side; Left and Right step through the sections|Parallelle verslae langs mekaar; Links en Regs stap deur die afdelings"},
        {"Ctrl Shift M", "Ctrl Shift M", "Relief map of the places in the chapter; click one for every verse naming it|Reliëfkaart van die plekke in die hoofstuk; klik op een vir elke vers wat dit noem"},
        {"Ctrl D    Ctrl E", "Ctrl D    Ctrl E", "The day in your church's calendar; passages the churches read differently|Die dag in jou kerk se kalender; gedeeltes wat die kerke verskillend lees"},
        {"Ctrl comma    Type church", "Ctrl komma    Tik kerk", "Settings for the church, its books, the text and the margins; the church screen|Instellings vir die kerk, sy boeke, die teks en die kantlyne; die kerkskerm"},
    };
    int n = int(sizeof(rows) / sizeof(rows[0]));
    float w = std::min(900.0f, g_.width() - 80), rowH = 34;
    static const char* const credits[] = {
        "Afrikaans 1933/1953: copyright Bybelgenootskap van Suid-Afrika, for non-commercial use. King James Version: CrossWire Bible Society.",
        "Hebrew, Greek, lexicons and parsing: STEP Bible, Tyndale House Cambridge (CC BY 4.0), www.STEPBible.org.",
        "Cross references: OpenBible.info (CC BY). Confessions: Creeds.json. Geneva 1599, Young's Literal, Douay-Rheims 1899 and the KJV Apocrypha (eBible.org): public domain.",
        "Trent: Waterworth (1848), Hanover Historical Texts. Book of Concord: Triglot Concordia (1921) and Robert E. Smith, Project Wittenberg. Versification: United Bible Societies.",
        "Lectionaries: Felix Just, catholic-resources.org; Evangelical Lutheran Hymnary, The Wartburg Project. M'Cheyne's calendar (1842) and Spurgeon's Morning and Evening (CCEL): public domain.",
        "Places: OpenBible.info Bible geocoding data (CC BY 4.0). Terrain: Mapzen terrain tiles from SRTM, GMTED2010, ETOPO1 and Copernicus EU-DEM.",
        "Type: Geist Serif by Vercel and EB Garamond by Georg Duffner (SIL Open Font License)."};
    int nc = int(sizeof(credits) / sizeof(credits[0]));
    TextStyle cs;
    cs.size = 11.5f;
    cs.leading = 1.45f;
    std::vector<Layout> creditL;
    float creditH = 0;
    for (int i = 0; i < nc; ++i) {
        creditL.push_back(g_.layout(widen(credits[i]), cs, w - 80));
        creditH += g_.layoutHeight(creditL.back()) + 2;
    }
    float cap = capWidth();
    float edge = cap > 0 && (g_.width() + w) * 0.5f > g_.width() - cap - 12 ? kCapH + 8 : 24.0f;
    rowH = std::clamp(std::floor((g_.height() - 2 * edge - (96 + 30 + creditH + 14)) / float(n)), 26.0f, 34.0f);
    float h = 96 + n * rowH + 30 + creditH + 14;
    Rect box{std::floor((g_.width() - w) * 0.5f), std::max(edge, std::floor((g_.height() - h) * 0.5f)) + (1 - a) * 8, w, h};
    g_.pushOpacity(a, Rect{box.x - 2, box.y - 2, box.w + 4, box.h + 4});
    if (prefs_.classic) window95(Rect{box.x, box.y + 20, box.w, box.h - 20}, trw("Help", "Hulp"));
    else {
        g_.fill(box, t.raised);
        g_.stroke(box, t.rule);
    }
    TextStyle hs;
    hs.size = 26;
    g_.label(L"Skrif", hs, box.x + 40, box.y + 30, 300, t.ink);
    g_.line(box.x + 40, box.y + 76.5f, box.x + 92, box.y + 76.5f, t.rubric, 1);
    TextStyle ks;
    ks.size = 13.5f;
    ks.nowrap = true;
    TextStyle ds;
    ds.size = 13.5f;
    ds.nowrap = true;
    bool af = lang_ == Lang::Afrikaans;
    for (int i = 0; i < n; ++i) {
        float y = box.y + 96 + i * rowH;
        g_.label(widen(rows[i][af ? 1 : 0]), ks, box.x + 40, y, 300, t.ink);
        std::string both = rows[i][2];
        size_t bar = both.find('|');
        g_.pushClip(Rect{box.x + 330, y - 2, box.w - 360, rowH});
        g_.label(widen(af ? both.substr(bar + 1) : both.substr(0, bar)), ds, box.x + 330, y, 2000, t.soft);
        g_.popClip();
    }
    g_.line(box.x + 40, box.y + 96 + n * rowH + 10.5f, box.r() - 40, box.y + 96 + n * rowH + 10.5f, t.rule, 1);
    float cy = box.y + 96 + n * rowH + 22;
    for (const Layout& l : creditL) {
        g_.text(l, box.x + 40, cy, t.faint);
        cy += g_.layoutHeight(l) + 2;
    }
    g_.popOpacity();
}

void App::copyText(const std::wstring& text) { if (host_) host_->setClipboard(text); }

void App::copyVerses(bool latex) {
    const Canon& c = lib_.canon;
    int a = focus_ >= 0 ? focus_ : topVid();
    int b = focus_ >= 0 ? std::max(focus_, focusEnd_) : a;
    int t = primary();
    std::wstring text;
    for (int v = a; v <= b; ++v) {
        std::wstring one = versePlain(t, v);
        if (one.size() == 1 && one[0] == wchar_t(mark::Joined)) continue;
        if (!text.empty()) text += L' ';
        text += one;
    }
    Lang refLang = langOf(t);
    std::wstring ref = widen(formatSpan(c, Span{a, b}, RefStyle::Abbrev, refLang));
    if (!latex) {
        copyText(text + L" (" + ref + L", " + widen(lib_.translation(t).code) + L")");
        toast(trw("Copied", "Gekopieer"));
        return;
    }
    std::wstring out;
    bool open = true;
    for (wchar_t ch : text) {
        switch (ch) {
            case L'&': out += L"\\&"; break;
            case L'%': out += L"\\%"; break;
            case L'$': out += L"\\$"; break;
            case L'#': out += L"\\#"; break;
            case L'_': out += L"\\_"; break;
            case L'{': out += L"\\{"; break;
            case L'}': out += L"\\}"; break;
            case L'~': out += L"\\textasciitilde{}"; break;
            case L'^': out += L"\\textasciicircum{}"; break;
            case L'\\': out += L"\\textbackslash{}"; break;
            case 0x201C: out += L"``"; break;
            case 0x201D: out += L"''"; break;
            case 0x2018: out += L"`"; break;
            case 0x2019: out += L"'"; break;
            case 0x2013: case 0x2014: out += L"-"; break;
            case 0x2026: out += L"\\ldots{}"; break;
            case L'"': out += open ? L"``" : L"''"; open = !open; break;
            default: out += ch;
        }
    }
    copyText(L"\\begin{cited}{" + ref + L"}\r\n" + out + L"\r\n\\end{cited}\r\n");
    toast(trw("Copied as LaTeX", "Gekopieer as LaTeX"));
}

void App::command(const std::string& name) {
    auto toggle = [&](int src) {
        auto it = std::find(columns_.begin(), columns_.end(), src);
        if (it != columns_.end()) {
            if (columns_.size() == 1) return;
            columns_.erase(it);
            if (columns_[0] == kOriginal) {
                auto tr2 = std::find_if(columns_.begin(), columns_.end(), [](int s) { return s != kOriginal; });
                if (tr2 == columns_.end()) columns_.insert(columns_.begin(), src == kOriginal ? 0 : src);
                else std::rotate(columns_.begin(), tr2, tr2 + 1);
            }
        } else if (columns_.size() < 4) columns_.push_back(src);
        else toast(trw("Four columns at most", "Hoogstens vier kolomme"));
        applyNumbering();
        docDirty_ = true;
        suggestedFor_ = L"\x01";
    };
    if (name == "closepane") closePane();
    else if (name == "parallels") {
        if (view_ == View::Parallels) setView(View::Reader);
        else parallelFor(focus_ >= 0 ? focus_ : topVid());
    } else if (name == "map") {
        if (view_ == View::Map) setView(View::Reader);
        else openMap();
    } else if (name == "synmode") {
        syn_.original = !syn_.original;
        syn_.dirty = true;
    } else if (name == "sections") {
        if (paneOpen_ && mode_ == PaneMode::Sections) closePane();
        else { scrollToBlockY_ = -1.0f; openPane(PaneMode::Sections); }
    } else if (name == "theme") {
        setTheme(!dark_, true);
        prefs_.theme = dark_ ? 1 : 0;
    } else if (name == "memorise") {
        memorise(readingSpan());
    } else if (name == "notes") {
        openNotes();
    } else if (name.rfind("note:", 0) == 0) {
        int note = -1, line = 0;
        sscanf(name.c_str() + 5, "%d:%d", &note, &line);
        if (note >= 0 && note < notebook_.count()) openNotes(note, line);
    } else if (name == "quiz") {
        if (notes_.open) closeNotes();
        openQuiz();
    } else if (name == "settings") {
        if (set_.open) closeSettings();
        else openSettings();
    }
    else if (name == "search") openPalette(L"");
    else if (name == "book") {
        if (paneOpen_ && mode_ == PaneMode::Book) closePane();
        else { paneBook_ = lib_.canon.ref(topVid()).book; openPane(PaneMode::Book); }
    } else if (name == "language") {
        lang_ = lang_ == Lang::English ? Lang::Afrikaans : Lang::English;
        builtZoom_ = 0;
        docDirty_ = true;
        suggestedFor_ = L"\x01";
        toast(lang_ == Lang::English ? L"English" : L"Afrikaans");
    } else if (name == "conf") {
        if (paneOpen_ && mode_ == PaneMode::Conf) closePane();
        else openPane(PaneMode::Conf);
    } else if (name == "today") {
        if (paneOpen_ && mode_ == PaneMode::Today) closePane();
        else { if (view_ != View::Reader) setView(View::Reader); openPane(PaneMode::Today); }
    } else if (name.rfind("today:", 0) == 0) {
        int step = atoi(name.c_str() + 6);
        if (step == 0) todayFixed_ = false;
        else {
            todayDate_ = fromDayNumber(dayNumber(today()) + step);
            todayFixed_ = true;
        }
        docDirty_ = true;
        doc_.scroll.snap(0);
    } else if (name == "readings") {
        if (paneOpen_ && mode_ == PaneMode::Readings && readingLocus_ < 0) closePane();
        else { if (view_ != View::Reader) setView(View::Reader); readingLocus_ = -1; openPane(PaneMode::Readings); }
    } else if (name == "church") openOnboarding(false);
    else if (name == "help") { helpOpen_ = !helpOpen_; helpT_.target = helpOpen_ ? 1.0f : 0.0f; }
    else if (name.rfind("toggle:", 0) == 0) {
        std::string code = name.substr(7);
        toggle(code == "ORIG" ? kOriginal : lib_.findTranslation(code));
    } else if (name.rfind("primary:", 0) == 0) {
        int t = lib_.findTranslation(name.substr(8));
        if (t >= 0) {
            auto it = std::find(columns_.begin(), columns_.end(), t);
            if (it != columns_.end()) columns_.erase(it);
            columns_.insert(columns_.begin(), t);
            if (columns_.size() > 4) columns_.pop_back();
            applyNumbering();
            docDirty_ = true;
            suggestedFor_ = L"\x01";
        }
    } else if (name == "zoomin") zoom_ = std::min(30.0f, zoom_ + 1);
    else if (name == "zoomout") zoom_ = std::max(14.0f, zoom_ - 1);
    else if (name == "zoomreset") zoom_ = 19;
    else if (name == "redletter") { redLetter_ = !redLetter_; builtZoom_ = 0; }
    else if (name == "greek") {
        greekTR_ = !greekTR_;
        builtZoom_ = 0;
        docDirty_ = true;
        toast(greekTR_ ? trw("Greek: Textus Receptus", "Grieks: Textus Receptus") : trw("Greek: Nestle-Aland 28", "Grieks: Nestle-Aland 28"));
    }
    invalidate();
}

void App::perform(const Action& a) {
    switch (a.kind) {
        case Action::Go:
            if (a.a >= 0 && !spanShelved(Span{a.a, std::max(a.a, a.b)})) {
                toast(widen(bookName(lib_.canon.ref(a.a).book, lang_)) + trw(" is off your shelf. Settings, Books adds it.", " is van jou rak af. Instellings, Boeke voeg dit by."));
                break;
            }
            if (a.a >= 0) {
                setView(View::Reader);
                goSpan(Span{a.a, std::max(a.a, a.b)}, true);
            }
            break;
        case Action::Word:
            if (a.a >= 0) showWord(a.a, a.b, a.c);
            break;
        case Action::Strong: showStrong(a.b != 0, a.a, a.c); break;
        case Action::WordSearch:
        case Action::Query: runQuery(a.s, a.a); break;
        case Action::Conf: {
            int newDoc = a.a < 0 ? -1 : int(lib_.secs[a.a].doc);
            bool same = paneOpen_ && mode_ == PaneMode::Conf && newDoc == confDoc_ && newDoc >= 0;
            confDoc_ = newDoc;
            confSection_ = (a.a < 0 || a.b == 1) ? -1 : a.a;
            scrollToBlockY_ = same ? -2.0f : -1.0f;
            if (!same) openPane(PaneMode::Conf);
            docDirty_ = true;
            break;
        }
        case Action::Mode:
            if (a.a == int(PaneMode::Book)) paneBook_ = a.c >= 0 ? a.c : lib_.canon.ref(topVid()).book;
            if (a.b >= 0) { paneVid_ = a.b; }
            else if (a.a == int(PaneMode::Verse)) paneVid_ = focus_ >= 0 ? focus_ : topVid();
            openPane(PaneMode(a.a));
            break;
        case Action::Book:
            bookFilter_ = bookFilter_ == a.a ? -1 : a.a;
            docDirty_ = true;
            break;
        case Action::Command: command(a.s); break;
        case Action::Parallel: openParallel(a.a); break;
        case Action::Place:
            if (a.a >= 0) {
                if (a.b >= 0 && a.a == map_.sel) {
                    map_.focusAlt = a.b;
                    const AltRec& al = atlas_.alts(a.a)[a.b];
                    flyTo(al.x, al.y, al.x, al.y, std::min(double(mapScale()), 900.0));
                } else selectPlace(a.a, true);
            }
            break;
        case Action::Journey: selectJourney(a.a); break;
        case Action::Reading: {
            if (view_ != View::Reader) setView(View::Reader);
            bool same = paneOpen_ && mode_ == PaneMode::Readings;
            readingLocus_ = a.a;
            if (same) { docDirty_ = true; doc_.scroll.snap(0); }
            else openPane(PaneMode::Readings);
            break;
        }
        case Action::Expand:
            if (!openReadings_.erase(a.s)) openReadings_.insert(a.s);
            docDirty_ = true;
            doc_.width = -1;
            break;
        default: break;
    }
    invalidate();
}

std::vector<PaneMode> App::paneTabs() const {
    switch (view_) {
        case View::Parallels: return {PaneMode::Sections, PaneMode::Verse, PaneMode::Word, PaneMode::Search};
        case View::Map: return {PaneMode::Place, PaneMode::Journeys, PaneMode::Verse, PaneMode::Search};
        default: return {PaneMode::Verse, PaneMode::Word, PaneMode::Search, PaneMode::Conf, PaneMode::Readings, PaneMode::Book, PaneMode::Today};
    }
}

const wchar_t* App::paneTabName(PaneMode m) {
    switch (m) {
        case PaneMode::Verse: return tr("Verse", "Vers");
        case PaneMode::Word: return tr("Word", "Woord");
        case PaneMode::Search: return tr("Search", "Soek");
        case PaneMode::Conf: return tr("Confessions", "Belydenis");
        case PaneMode::Book: return tr("Book", "Boek");
        case PaneMode::Sections: return tr("Sections", "Afdelings");
        case PaneMode::Place: return tr("Place", "Plek");
        case PaneMode::Journeys: return tr("Journeys", "Reise");
        case PaneMode::Readings: return tr("Disputes", "Geskille");
        case PaneMode::Today: return tr("Today", "Vandag");
    }
    return L"";
}

void App::setView(View v) {
    if (v == view_) return;
    view_ = v;
    parMix_.target = v == View::Parallels ? 1.0f : 0.0f;
    mapMix_.target = v == View::Map ? 1.0f : 0.0f;
    wantPopover(Span(), 0, 0);
    if (paneOpen_) {
        std::vector<PaneMode> tabs = paneTabs();
        if (std::find(tabs.begin(), tabs.end(), mode_) == tabs.end()) {
            mode_ = tabs.front();
            docDirty_ = true;
            doc_.scroll.snap(0);
            scrollToBlockY_ = -1.0f;
        } else if (mode_ == PaneMode::Sections) { docDirty_ = true; scrollToBlockY_ = -2.0f; }
    }
    invalidate();
}

void App::onMouseMove(float x, float y) {
    mx_ = x;
    my_ = y;
    if (onboard_.open) { onboardingMouse(x, y, false, false); return; }
    if (set_.open) { settingsMouse(x, y, false); return; }
    if (quiz_.open) { quizMouse(x, y, false); return; }
    if (notes_.open) { notesMouse(x, y, false, false, false, false); return; }
    if (!paletteOpen_ && !map_.drag && retroMove(x, y)) return;
    if (railDrag_) {
        railHoverY_ = y;
        int ci = railChapterAt(y);
        if (blocks_.empty() || lib_.canon.chapterOf(topVid()) != ci) goTo(int(lib_.canon.verseStart[ci]), false, false);
        invalidate();
        return;
    }
    bool hand = false;
    Span preview;
    if (map_.drag) {
        mapMouseMove(x, y);
        return;
    }
    if (paletteOpen_) {
        Rect box = paletteBox(geo_, g_.width());
        float ry = box.y + 62 + 5;
        if (x >= box.x && x < box.r() && y >= ry) {
            int i = int((y - ry) / 58);
            if (i >= 0 && i < int(suggestions_.size())) { suggestionAt_ = i; hand = true; }
        }
    } else if (!prefs_.classic && geo_.rail.has(x, y)) {
        railHoverY_ = y;
        railLabel_.target = 1;
        hand = true;
        hover_ = Hover();
    } else {
        railHoverY_ = -1;
        railLabel_.target = 0;
        if (paneOpen_ && x >= geo_.pane.x && y >= geo_.pane.y) {
            hover_ = Hover();
            synopsisHit(-1, -1, false);
            Action a = paneHit(x, y, false);
            hand = a.kind != Action::None && !(a.kind == Action::Command && a.s == "note");
            if (a.kind == Action::Command && a.s == "note") { if (host_) host_->pointer(Pointer::Text); }
            if (a.kind == Action::Go && (mode_ == PaneMode::Conf || mode_ == PaneMode::Book)) preview = Span{a.a, std::max(a.a, a.b)};
        } else if (geo_.top.has(x, y)) {
            hover_ = Hover();
            synopsisHit(-1, -1, false);
            Action a = topHit(x, y);
            hand = a.kind != Action::None;
        } else if (view_ == View::Parallels) {
            hover_ = Hover();
            paneHoverBlock_ = paneHoverLink_ = paneHoverRow_ = paneHoverInter_ = paneHoverBar_ = paneHoverTab_ = -1;
            Action a = synopsisHit(x, y, false);
            hand = a.kind != Action::None;
            if (a.kind == Action::Go) preview = Span{a.a, std::max(a.a, a.b)};
        } else if (view_ == View::Map) {
            hover_ = Hover();
            paneHoverBlock_ = paneHoverLink_ = paneHoverRow_ = paneHoverInter_ = paneHoverBar_ = paneHoverTab_ = -1;
            mapMouseMove(x, y);
            hand = map_.hover >= 0;
        } else {
            paneHoverBlock_ = paneHoverLink_ = paneHoverRow_ = paneHoverInter_ = paneHoverBar_ = paneHoverTab_ = -1;
            Hover h;
            readerHit(x, y, h);
            hover_ = h;
            if (h.bookLink) hand = true;
            else if (h.side && h.item >= 0) {
                hand = true;
                for (ChapterBlock& b : blocks_)
                    for (Row& r : b.rows)
                        if (r.slot == h.slot && h.side == 1 && h.item < int(r.left.size())) preview = r.left[h.item].target;
            } else if (h.number) hand = true;
            else if (h.word >= 0) {
                for (ChapterBlock& b : blocks_)
                    for (Row& r : b.rows)
                        if (r.slot == h.slot && h.cell < int(r.cells.size())) {
                            const Cell& cell = r.cells[h.cell];
                            if (cell.source == kOriginal || cell.words[h.word].strong[0]) hand = true;
                        }
            }
        }
    }
    wantPopover(preview, x, y);
    if (hand && host_) host_->pointer(Pointer::Hand);
    invalidate();
}

void App::onClick(float x, float y, bool dbl, bool shift, bool ctrl) {
    if (onboard_.open) { onboardingMouse(x, y, true, dbl); return; }
    if (helpOpen_) { command("help"); return; }
    if (set_.open) { settingsMouse(x, y, true); return; }
    if (quiz_.open && !(prefs_.classic && ownTitle_ && y < 22)) { quizMouse(x, y, true); return; }
    if (notes_.open && !(prefs_.classic && ownTitle_ && y < 22)) { notesMouse(x, y, true, dbl, shift, ctrl); return; }
    wantPopover(Span(), 0, 0);
    if (retroClick(x, y)) return;
    if (paletteOpen_) {
        Rect box = paletteBox(geo_, g_.width());
        float ry = box.y + 62 + 5;
        float h = 72.0f + float(suggestions_.size()) * 58.0f;
        if (x >= box.x && x < box.r() && y >= box.y && y < box.y + h) {
            int i = int((y - ry) / 58);
            if (y >= ry && i >= 0 && i < int(suggestions_.size())) {
                Action a = suggestions_[i].act;
                closePalette();
                perform(a);
            } else if (y < box.y + 62) input_.click(g_, x - box.x - 28, y - box.y - 16, shift);
        } else closePalette();
        return;
    }
    if (!prefs_.classic && geo_.rail.has(x, y)) {
        if (view_ == View::Parallels) setView(View::Reader);
        railDrag_ = true;
        if (host_) host_->capture(true);
        int from = topVid();
        if (history_.empty() || history_.back() != from) { history_.push_back(from); historyAt_ = int(history_.size()) - 1; }
        goTo(int(lib_.canon.verseStart[railChapterAt(y)]), false, false);
        return;
    }
    if (paneOpen_ && x >= geo_.pane.x && y >= geo_.pane.y) {
        bool wasNote = noteFocus_;
        noteFocus_ = false;
        Action a = paneHit(x, y, true);
        if (wasNote && !noteFocus_) commitNote();
        if (a.kind == Action::Command && a.s == "note") { invalidate(); return; }
        perform(a);
        return;
    }
    if (noteFocus_) { noteFocus_ = false; commitNote(); }
    bool any = false;
    Action ta = topHit(x, y, &any);
    if (any) {
        if ((ctrl || view_ == View::Parallels) && ta.kind == Action::Command && ta.s.rfind("toggle:", 0) == 0 && ta.s != "toggle:ORIG") ta.s = "primary:" + ta.s.substr(7);
        perform(ta);
        return;
    }
    if (view_ == View::Parallels) {
        Action a = synopsisHit(x, y, true);
        if (a.kind == Action::Strong && dbl) a.kind = Action::None;
        perform(a);
        return;
    }
    if (view_ == View::Map) {
        if (geo_.reader.has(x, y)) mapMouseDown(x, y, dbl);
        return;
    }
    Hover h;
    bool hit = readerHit(x, y, h);
    if (hit && h.bookLink) {
        Action a;
        a.kind = Action::Mode;
        a.a = int(PaneMode::Book);
        a.c = h.book;
        perform(a);
        return;
    }
    if (!hit || h.slot < 0) { setFocus(-1, false); return; }
    Row* row = nullptr;
    for (ChapterBlock& b : blocks_)
        for (Row& r : b.rows)
            if (r.slot == h.slot) row = &r;
    if (!row) return;
    if (h.side && h.item >= 0) {
        std::vector<MarginItem>& items = h.side == 1 ? row->left : row->right;
        if (h.item < int(items.size())) {
            Action a = items[h.item].act;
            if (a.kind == Action::Mode && a.b >= 0) setFocus(a.b, false);
            perform(a);
        }
        return;
    }
    int vid = row->vid;
    if (vid >= 0) setFocus(vid, shift);
    if (h.number && vid >= 0) {
        Action a;
        a.kind = Action::Mode;
        a.a = int(PaneMode::Verse);
        a.b = vid;
        perform(a);
        return;
    }
    if (h.word >= 0 && h.cell >= 0 && h.cell < int(row->cells.size())) {
        const Cell& cell = row->cells[h.cell];
        const Cell::Word& w = cell.words[h.word];
        if (cell.source == kOriginal) {
            Arr<OrigWord> ws = lib_.words(row->slot);
            if (w.orig >= 0 && size_t(w.orig) < ws.n && ws[w.orig].lex != kNone) showWord(int(ws[w.orig].lex), row->slot, w.orig);
        } else if (w.strong[0] && !dbl) {
            showStrong(lib_.slotIsOT(row->slot), w.strong[0], row->slot);
        } else if (dbl) {
            std::string_view stored = lib_.text(cell.source, row->slot);
            std::string token;
            int idx = 0;
            tokenize(stored, [&](std::string_view tok, uint32_t, uint32_t) { if (idx++ == w.token) token = std::string(tok); });
            if (!token.empty()) runQuery(token, cell.source);
        }
    }
}

void App::onWheel(float delta, bool ctrl) {
    wantPopover(Span(), 0, 0);
    if (set_.open) { settingsWheel(delta); return; }
    if (quiz_.open) { quizWheel(delta); return; }
    if (notes_.open) { notesWheel(delta); return; }
    if (ctrl) { command(delta > 0 ? "zoomin" : "zoomout"); return; }
    if (prefs_.classic && !paletteOpen_ && geo_.rail.has(mx_, my_)) {
        listFirst_ -= int(delta * 3.0f);
        invalidate();
        return;
    }
    if (paletteOpen_) {
        if (!suggestions_.empty()) suggestionAt_ = std::clamp(suggestionAt_ + (delta > 0 ? -1 : 1), 0, int(suggestions_.size()) - 1);
        invalidate();
        return;
    }
    if (paneOpen_ && mx_ >= geo_.pane.x && my_ >= geo_.pane.y) { doc_.scroll.target -= delta * 96.0f; invalidate(); return; }
    if (view_ == View::Parallels) { syn_.scroll.target -= delta * syn_.fontSize * 1.55f * 3.2f; invalidate(); return; }
    if (view_ == View::Map) { mapWheel(delta); return; }
    scrollBy(-delta * zoom_ * 1.5f * 3.2f);
}

void App::onKey(int vk, bool ctrl, bool shift, bool alt) {
    wantPopover(Span(), 0, 0);
    if (onboard_.open) { onboardingKey(vk); return; }
    if (menu_ >= 0) { menu_ = -1; invalidate(); if (vk == key::Escape) return; }
    if (vk == key::F1) { command("help"); return; }
    if (helpOpen_) { if (vk == key::Escape) command("help"); return; }
    if (set_.open) { settingsKey(vk, ctrl); return; }
    if (quiz_.open) { quizKey(vk, ctrl, shift); return; }
    if (notes_.open) { notesKey(vk, ctrl, shift); return; }
    if (ctrl && shift && vk == 'N') {
        Span cite = focus_ >= 0 ? readingSpan() : Span();
        if (paletteOpen_) closePalette();
        openNotes();
        notesCite(cite);
        return;
    }
    if (ctrl && vk == 'Q') { openQuiz(); return; }
    if (ctrl && vk == key::Comma) { if (paletteOpen_) closePalette(); command("settings"); return; }
    if (paletteOpen_) {
        if (vk == key::Escape) closePalette();
        else if (vk == key::Return) {
            updateSuggestions();
            if (suggestionAt_ >= 0 && suggestionAt_ < int(suggestions_.size())) {
                Action a = suggestions_[suggestionAt_].act;
                closePalette();
                perform(a);
            }
        } else if (vk == key::Down || (vk == key::Tab && !shift)) { if (!suggestions_.empty()) suggestionAt_ = (suggestionAt_ + 1) % int(suggestions_.size()); }
        else if (vk == key::Up || (vk == key::Tab && shift)) { if (!suggestions_.empty()) suggestionAt_ = (suggestionAt_ + int(suggestions_.size()) - 1) % int(suggestions_.size()); }
        else input_.press(vk, ctrl, shift, g_, host_);
        invalidate();
        return;
    }
    if (noteFocus_) {
        if (vk == key::Escape) { noteFocus_ = false; commitNote(); }
        else noteEdit_.press(vk, ctrl, shift, g_, host_);
        noteEdit_.dirty = true;
        doc_.width = -1;
        invalidate();
        return;
    }
    float line = zoom_ * 1.5f;
    const Canon& c = lib_.canon;
    if (alt) {
        if (vk == key::Left && historyAt_ > 0) goTo(history_[--historyAt_], false, false);
        else if (vk == key::Right && historyAt_ + 1 < int(history_.size())) goTo(history_[++historyAt_], false, false);
        return;
    }
    if (ctrl && shift && vk == 'M') { command("map"); return; }
    if (view_ == View::Map && !ctrl && mapKey(vk, ctrl, shift)) return;
    if (ctrl) {
        if (view_ == View::Parallels && vk == 'O') { command("synmode"); return; }
        switch (vk) {
            case 'H': command("parallels"); return;
            case 'D': command("today"); return;
            case 'E': command("readings"); return;
            case 'K': case 'F': openPalette(L""); return;
            case 'L': command("language"); return;
            case 'T': command("theme"); return;
            case 'P': {
                int other = lib_.taggedTranslation();
                if (primary() == other) other = lib_.findTranslation("AFR");
                if (other >= 0) command(std::string("toggle:") + lib_.translation(other).code);
                return;
            }
            case 'O': command("toggle:ORIG"); return;
            case 'B': command("conf"); return;
            case 'G': command("greek"); return;
            case 'R': command("redletter"); return;
            case 'J': memorise(readingSpan()); return;
            case 'M':
                if (focus_ >= 0) { for (int v = focus_; v <= std::max(focus_, focusEnd_); ++v) user_.toggleMark(v); user_.save(); invalidate(); }
                return;
            case 'N':
                if (focus_ < 0) setFocus(topVid(), false);
                paneVid_ = focus_;
                openPane(PaneMode::Verse);
                noteFocus_ = true;
                doc_.scroll.target = 1e7f;
                return;
            case 'C': copyVerses(shift); return;
            case key::Plus: case key::Add: command("zoomin"); return;
            case key::Minus: case key::Subtract: command("zoomout"); return;
            case '0': command("zoomreset"); return;
            case key::Up:
            case key::Down: {
                int v = focus_ >= 0 ? focus_ : topVid();
                Row* r = findRow(v);
                int step = vk == key::Down ? (r ? r->span : 1) : -1;
                if (focus_ >= 0) v = std::clamp(v + step, 0, c.verseCount() - 1);
                if (vk == key::Up) { Row* p = findRow(v); if (p) v = p->vid; }
                if (!findRow(v)) goTo(v, false, true);
                else { setFocus(v, false); scrollIntoView(v); }
                return;
            }
            case key::Home: goTo(int(c.verseStart[c.chapterStart[c.ref(topVid()).book]]), true, false); return;
        }
        return;
    }
    if (view_ == View::Parallels) {
        float page = geo_.reader.h * 0.86f, step = syn_.fontSize * 1.55f * 3;
        switch (vk) {
            case key::Escape: if (paneOpen_) closePane(); else setView(View::Reader); return;
            case key::Left: if (syn_.section > 0) openParallel(syn_.section - 1); return;
            case key::Right: if (syn_.section + 1 < parallels_.count()) openParallel(syn_.section + 1); return;
            case key::Up: syn_.scroll.target -= step; invalidate(); return;
            case key::Down: syn_.scroll.target += step; invalidate(); return;
            case key::PageUp: syn_.scroll.target -= page; invalidate(); return;
            case key::PageDown: case key::Space: syn_.scroll.target += shift ? -page : page; invalidate(); return;
            case key::Home: syn_.scroll.target = 0; invalidate(); return;
            case key::End: syn_.scroll.target = 1e7f; invalidate(); return;
            default: break;
        }
    }
    switch (vk) {
        case key::Escape:
            if (paneOpen_) closePane();
            else if (view_ != View::Reader) setView(View::Reader);
            else setFocus(-1, false);
            break;
        case key::Up: scrollBy(-line * 3); break;
        case key::Down: scrollBy(line * 3); break;
        case key::PageUp: scrollBy(-geo_.reader.h * 0.86f); break;
        case key::PageDown: case key::Space: scrollBy((shift ? -1.0f : 1.0f) * geo_.reader.h * 0.86f); break;
        case key::Home: goTo(int(c.verseStart[c.chapterOf(topVid())]), false, false); break;
        case key::End: {
            int ci = std::min(c.chapterOf(topVid()) + 1, c.chapterCount() - 1);
            goTo(int(c.verseStart[ci]), false, false);
            break;
        }
        case key::Return:
            if (paneOpen_ && mode_ == PaneMode::Verse) closePane();
            else { paneVid_ = focus_ >= 0 ? focus_ : topVid(); if (focus_ < 0) setFocus(paneVid_, false); openPane(PaneMode::Verse); }
            break;
        case key::Tab:
            if (paneOpen_) {
                std::vector<PaneMode> tabs = paneTabs();
                int at = int(std::find(tabs.begin(), tabs.end(), mode_) - tabs.begin());
                int n = int(tabs.size());
                Action a;
                a.kind = Action::Mode;
                a.a = int(tabs[(at + (shift ? n - 1 : 1)) % n]);
                perform(a);
            }
            break;
    }
}

void App::onChar(wchar_t ch) {
    if (quiz_.open && !helpOpen_ && !onboard_.open && !set_.open) { quizChar(ch); return; }
    if (notes_.open && !helpOpen_ && !onboard_.open && !set_.open) { notesChar(ch); return; }
    if (helpOpen_ || onboard_.open || set_.open) return;
    if (paletteOpen_) {
        if (ch >= 32 && ch != 127) { input_.insert(std::wstring(1, ch)); invalidate(); }
        return;
    }
    if (noteFocus_) {
        if (ch == L'\r') noteEdit_.insert(L"\n");
        else if (ch >= 32 && ch != 127) noteEdit_.insert(std::wstring(1, ch));
        doc_.width = -1;
        invalidate();
        return;
    }
    if (ch > 32 && ch != 127) openPalette(std::wstring(1, ch));
}

void App::script(const std::wstring& lineW) {
    std::string line = narrow(lineW);
    while (!line.empty() && line.front() == ' ') line.erase(0, 1);
    size_t sp = line.find(' ');
    std::string cmd = line.substr(0, sp), arg = sp == std::string::npos ? "" : line.substr(sp + 1);
    Span s;
    if (cmd == "goto" && parseRef(lib_.canon, arg, s)) goTo(s.a, true, false);
    else if (cmd == "focus" && parseRef(lib_.canon, arg, s)) goSpan(s, true);
    else if (cmd == "cols") {
        columns_.clear();
        size_t p = 0;
        while (p <= arg.size()) {
            size_t e = arg.find(',', p);
            if (e == std::string::npos) e = arg.size();
            std::string code = arg.substr(p, e - p);
            int t = code == "ORIG" ? kOriginal : lib_.findTranslation(code);
            if (code == "ORIG" || t >= 0) columns_.push_back(t);
            p = e + 1;
        }
        if (columns_.empty() || columns_[0] == kOriginal) columns_.insert(columns_.begin(), std::max(0, lib_.taggedTranslation()));
        applyNumbering();
    } else if (cmd == "style") {
        prefs_.classic = arg != "modern";
        applyStyle();
    } else if (cmd == "menu") {
        menu_ = atoi(arg.c_str());
    } else if (cmd == "theme") {
        setTheme(arg == "dark", false);
        prefs_.theme = dark_ ? 1 : 0;
    }
    else if (cmd == "query") runQuery(arg, primary());
    else if (cmd == "word") { int e = lib_.findLex(arg); if (e < 0) { auto r = lib_.lexRange(arg[0], atoi(arg.c_str() + 1)); e = r.first < r.second ? r.first : -1; } showWord(e, -1, -1); }
    else if (cmd == "pane") {
        Action a;
        a.kind = Action::Mode;
        static const char* const names[] = {"verse", "word", "search", "conf", "book", "sections", "place", "journeys", "readings", "today"};
        a.a = 0;
        for (int i = 0; i < 10; ++i) if (arg == names[i]) a.a = i;
        if (a.a == int(PaneMode::Readings)) readingLocus_ = -1;
        if (a.a == int(PaneMode::Sections)) scrollToBlockY_ = -1.0f;
        perform(a);
    } else if (cmd == "parallel" && parseRef(lib_.canon, arg, s)) parallelFor(s.a);
    else if (cmd == "section") openParallel(atoi(arg.c_str()));
    else if (cmd == "synmode") command("synmode");
    else if (cmd == "view") setView(arg == "map" ? View::Map : arg == "parallels" ? View::Parallels : View::Reader);
    else if (cmd == "synscroll") syn_.scroll.target += float(atof(arg.c_str()));
    else if (cmd == "map") openMap();
    else if (cmd == "place") { int id = atlas_.find(arg); if (id >= 0) selectPlace(id, true); }
    else if (cmd == "journey") selectJourney(atoi(arg.c_str()));
    else if (cmd == "mapzoom") { map_.logS.snap(std::log2(float(atof(arg.c_str())))); map_.flying = false; }
    else if (cmd == "mapat") {
        double lon = 0, lat = 0, sc = 0;
        if (sscanf(arg.c_str(), "%lf %lf %lf", &lon, &lat, &sc) >= 2) {
            atlas_.lcc().forward(lon, lat, map_.cx, map_.cy);
            map_.flying = false;
            map_.anchor = false;
            if (sc > 0) map_.logS.snap(float(std::log2(sc)));
        }
    } else if (cmd == "conf") { Action a; a.kind = Action::Conf; a.a = atoi(arg.c_str()); perform(a); }
    else if (cmd == "palette") openPalette(widen(arg));
    else if (cmd == "zoom") zoom_ = float(atof(arg.c_str()));
    else if (cmd == "scroll") scroll_.target += float(atof(arg.c_str()));
    else if (cmd == "panescroll") doc_.scroll.target += float(atof(arg.c_str()));
    else if (cmd == "help") command("help");
    else if (cmd == "settings") openSettings();
    else if (cmd == "notes") { if (arg.empty()) openNotes(); else { int at = notebook_.find(widen(arg)); if (at >= 0) openNotes(at, 0); else { openNotes(); notesNew(widen(arg)); } } }
    else if (cmd == "notestype") { for (wchar_t ch : widen(arg)) { if (ch == L'|') notesKey(key::Return, false, false); else notesChar(ch); } }
    else if (cmd == "noteskey") notesKey(atoi(arg.c_str()), false, false);
    else if (cmd == "notesshift") notesKey(atoi(arg.c_str()), false, true);
    else if (cmd == "notesctrl") notesKey(arg.empty() ? 0 : arg[0], true, false);
    else if (cmd == "notescaret") { int l = 0, c = 0; sscanf(arg.c_str(), "%d %d", &l, &c); notesMove(l, c, false); }
    else if (cmd == "notesfind") { notes_.findFocus = true; for (wchar_t ch : widen(arg)) notesChar(ch); }
    else if (cmd == "notesreview") notesReview();
    else if (cmd == "notesgrade") notesGrade(arg != "0");
    else if (cmd == "quiz") {
        quiz_.rng.seed(7);
        openQuiz();
        if (!arg.empty()) {
            int scope = 0, book = -1;
            sscanf(arg.c_str(), "%d %d", &scope, &book);
            quiz_.scope = scope;
            if (book >= 0) quiz_.book = book;
            quizStart({});
        }
    } else if (cmd == "quizpick") quizPick(atoi(arg.c_str()));
    else if (cmd == "quizenter") quizKey(key::Return, false, false);
    else if (cmd == "quizkey") quizKey(atoi(arg.c_str()), false, false);
    else if (cmd == "quiztype") { for (wchar_t ch : widen(arg)) quizChar(ch); }
    else if (cmd == "quizseed") quiz_.rng.seed(unsigned(atoi(arg.c_str())));
    else if (cmd == "quizlength") quiz_.length = atoi(arg.c_str());
    else if (cmd == "quizmode") {
        int mode = atoi(arg.c_str());
        for (int k = 0; k < 400 && quiz_.stage == 1 && int(quiz_.questions[quiz_.at].mode) != mode; ++k) {
            if (quiz_.at + 1 >= int(quiz_.questions.size())) break;
            ++quiz_.at;
            quizTurn();
        }
    } else if (cmd == "quizskip") {
        for (int k = atoi(arg.c_str()); k > 0 && quiz_.stage == 1 && quiz_.at + 1 < int(quiz_.questions.size()); --k) { ++quiz_.at; quizTurn(); }
    } else if (cmd == "quizhit") quizAct(atoi(arg.c_str()));
    else if (cmd == "quizdump") quizDump(widen(arg));
    else if (cmd == "debate") { quiz_.rng.seed(7); openQuiz(); openDebate(); if (!arg.empty()) debate_.locus = atoi(arg.c_str()); }
    else if (cmd == "debatedemo") { openQuiz(); debateDemo(atoi(arg.c_str())); }
    else if (cmd == "debatehit") debateAct(atoi(arg.c_str()));
    else if (cmd == "debatefeed") { std::string sse = readFile(widen(arg)); ClaudeStream st; std::vector<ClaudeEvent> ev; for (size_t i = 0; i < sse.size(); i += 7) st.feed(sse.data() + i, std::min<size_t>(7, sse.size() - i), ev); debate_.streaming.clear(); for (ClaudeEvent& e : ev) { if (e.kind == ClaudeEvent::Text) debate_.streaming += e.text; else if (e.kind == ClaudeEvent::Done) debate_.wire.push_back(ClaudeTurn{false, debate_.streaming + " [" + e.text + "]"}); else debate_.error = widen(e.text); } debate_.streaming.clear(); }
    else if (cmd == "debatewait") { for (int k = 0; k < 400 && debate_.waiting; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(50)); debateStep(0.05f); } }
    else if (cmd == "debatescroll") { debate_.stick = false; debate_.scroll += float(atof(arg.c_str())); }
    else if (cmd == "debatetype") { for (wchar_t ch : widen(arg)) debateChar(ch); }
    else if (cmd == "debatebody") { ClaudeRequest r; r.system = debateSystem(); r.turns = {ClaudeTurn{true, "x"}}; if (FILE* f = openFile(widen(arg), "wb")) { std::string b = claudeBody(r); fwrite(b.data(), 1, b.size(), f); fclose(f); } }
    else if (cmd == "memorise") { Span sp; if (parseRef(lib_.canon, arg, sp)) memorise(sp); }
    else if (cmd == "quizfinish") {
        while (quiz_.stage == 1) {
            if (!quiz_.graded) {
                const Question& q = quiz_.questions[quiz_.at];
                bool wrong = quiz_.at % 3 == 1;
                if (q.mode == QuizMode::Choice) {
                    for (size_t i = 0; i < q.options.size() && i < quiz_.picked.size(); ++i) quiz_.picked[i] = wrong ? i == 0 : bool(q.correct[i]);
                } else if (q.mode == QuizMode::Order) {
                    quiz_.seq.clear();
                    for (int i = 0; i < int(q.options.size()); ++i) quiz_.seq.push_back(wrong ? int(q.options.size()) - 1 - i : i);
                } else if (q.mode == QuizMode::Recall) quiz_.edit.set(wrong ? L"nothing" : firstAnswer(q.answer));
                else if (q.mode == QuizMode::Argue) {
                    quiz_.edit.set(L"reply");
                    quizGrade();
                    for (size_t i = 0; i < q.options.size() && i < quiz_.picked.size(); ++i) quiz_.picked[i] = !wrong || i == 0;
                } else if (q.place >= 0) {
                    quiz_.pinSet = true;
                    quiz_.pinX = atlas_.place(q.place).x + (wrong ? 90000.0 : 2000.0);
                    quiz_.pinY = atlas_.place(q.place).y;
                }
                quizGrade();
            }
            quizNext();
        }
    }
    else if (cmd == "setscroll") { set_.scroll.target += float(atof(arg.c_str())); }
    else if (cmd == "setpick") {
        int row = -1, opt = -1;
        sscanf(arg.c_str(), "%d %d", &row, &opt);
        buildSettings();
        if (row >= 0 && row < int(set_.rows.size()) && opt >= 0 && opt < int(set_.rows[row].opts.size())) settingPick(set_.rows[row].id, set_.rows[row].opts[opt]);
    }
    else if (cmd == "tradition") { Tradition t = traditionFromKey(arg); if (t != Tradition::Unset) setTradition(t); }
    else if (cmd == "onboarding") openOnboarding(arg != "change");
    else if (cmd == "onboardpick") onboard_.sel = std::clamp(atoi(arg.c_str()), 0, 5);
    else if (cmd == "onboardsel") {
        int s = std::clamp(atoi(arg.c_str()), 0, 5);
        onboard_.sel = onboard_.shown = s;
        onboard_.detail.snap(1);
        for (int i = 0; i < 6; ++i) {
            onboard_.lit[i].snap(i == s ? 1.0f : 0.0f);
            onboard_.sealOp[i].snap(i == s ? 1.0f : 0.0f);
            onboard_.sealAng[i].snap(0);
        }
    }
    else if (cmd == "today") {
        int y = 0, m = 0, d = 0;
        if (sscanf(arg.c_str(), "%d-%d-%d", &y, &m, &d) == 3) { todayDate_ = Date{y, m, d}; todayFixed_ = true; }
        Action a;
        a.kind = Action::Mode;
        a.a = int(PaneMode::Today);
        perform(a);
    } else if (cmd == "reading") { Action a; a.kind = Action::Reading; a.a = atoi(arg.c_str()); perform(a); }
    else if (cmd == "expand") { Action a; a.kind = Action::Expand; a.s = arg; perform(a); }
    else if (cmd == "greek") command("greek");
    else if (cmd == "lang") { lang_ = arg == "af" ? Lang::Afrikaans : Lang::English; builtZoom_ = 0; docDirty_ = true; }
    else if (cmd == "book") { Action a; a.kind = Action::Mode; a.a = int(PaneMode::Book); a.c = findBookName(arg); perform(a); }
    else if (cmd == "move") { float x = 0, y = 0; sscanf(arg.c_str(), "%f %f", &x, &y); onMouseMove(x, y); }
    else if (cmd == "click") { float x = 0, y = 0; sscanf(arg.c_str(), "%f %f", &x, &y); onMouseMove(x, y); onClick(x, y, false, false, false); }
    else if (cmd == "dblclick") { float x = 0, y = 0; sscanf(arg.c_str(), "%f %f", &x, &y); onMouseMove(x, y); onClick(x, y, true, false, false); }
    else if (cmd == "key") onKey(atoi(arg.c_str()), false, false, false);
    else if (cmd == "ctrl") onKey(arg.empty() ? 0 : arg[0], true, false, false);
    else if (cmd == "wait") {
        int n = std::max(1, atoi(arg.c_str()));
        for (int i = 0; i < n; ++i) frame(1.0f / 60.0f);
    }
}

bool App::shot(const std::wstring& path, int w, int h, float scale, const std::vector<std::wstring>& commands, int settle) {
    if (!g_.attachOffscreen(w, h, scale)) return false;
    user_.set("verse", "0");
    for (int i = 0; i < 4; ++i) frame(1.0f / 60.0f);
    for (size_t k = 0; k < commands.size(); ++k) {
        script(commands[k]);
        int n = k + 1 < commands.size() ? 6 : 0;
        for (int i = 0; i < n; ++i) frame(1.0f / 60.0f);
    }
    for (int i = 0; i < settle; ++i) frame(1.0f / 60.0f);
    return g_.savePng(path);
}

int App::bench(const std::wstring& outPath, const std::vector<std::wstring>& commands) {
    auto now = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    struct Run { std::string name; std::vector<double> total, cpu; };
    std::vector<Run> runs;
    auto go = [&](const char* name, int n, const std::function<void(int)>& step) {
        Run r;
        r.name = name;
        double prev = now();
        for (int i = 0; i < n; ++i) {
            host_->pump();
            step(i);
            double t0 = now();
            frame(float(std::clamp(t0 - prev, 0.001, 0.05)));
            double t1 = now();
            r.total.push_back((t1 - prev) * 1000.0);
            r.cpu.push_back((t1 - t0 - g_.presentSeconds()) * 1000.0);
            prev = t1;
        }
        runs.push_back(std::move(r));
    };
    auto none = [](int) {};
    for (const std::wstring& c : commands) {
        script(c);
        go("setup", 20, none);
    }
    go("settle", 120, none);
    go("idle", 30, none);
    go("pan", 150, [&](int) {
        map_.flying = false;
        map_.anchor = false;
        map_.vx = map_.vy = 0;
        map_.cx += mapScale() * 6.0;
        map_.cy += mapScale() * 1.5;
        invalidate();
    });
    float base = map_.logS.v;
    go("zoom", 150, [&](int i) {
        map_.flying = false;
        map_.anchor = false;
        map_.logS.target = base + 1.6f * std::sin(float(i) * 0.07f);
        invalidate();
    });
    go("after", 30, none);
    if (onboard_.open) {
        go("church", 360, [&](int i) {
            if (i % 45 == 0) onboard_.sel = (onboard_.sel + 1) % 6;
            onboard_.hover = (i / 9) % 6;
            invalidate();
        });
    }
    FILE* f = openFile(outPath, "wb");
    if (f) {
        for (Run& r : runs) {
            if (r.name == "setup" || r.name == "settle") continue;
            auto stats = [](std::vector<double> v, double& avg, double& p95, double& mx) {
                avg = 0;
                for (double x : v) avg += x;
                avg /= std::max<size_t>(1, v.size());
                std::sort(v.begin(), v.end());
                p95 = v.empty() ? 0 : v[size_t(v.size() * 0.95)];
                mx = v.empty() ? 0 : v.back();
            };
            double ta, tp, tm, ca, cp, cm;
            stats(r.total, ta, tp, tm);
            stats(r.cpu, ca, cp, cm);
            fprintf(f, "%-6s frames %3zu  interval avg %6.2f ms  p95 %6.2f  max %6.2f  |  work avg %6.2f ms  p95 %6.2f  max %6.2f  |  fps %5.1f\n", r.name.c_str(), r.total.size(), ta, tp, tm, ca, cp, cm, 1000.0 / ta);
        }
        fprintf(f, "tiles cached %zu, scale %.1f m per dip, window %.0f x %.0f dip at %.2f\n", map_.tiles.size(), mapScale(), g_.width(), g_.height(), g_.scale());
        fclose(f);
    }
    return 0;
}

}
