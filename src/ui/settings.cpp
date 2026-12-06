#include "app.h"
#include <algorithm>
#include <cmath>

namespace skrif {

namespace {

struct DialogFont {
    Gfx& g;
    explicit DialogFont(Gfx& gfx) : g(gfx) { g.dialog(true); }
    ~DialogFont() { g.dialog(false); }
};

enum Id {
    RChurch, RCalendar, RConfs, RDisputes, RDecalogue,
    RApocrypha, RNtOrder, RPsalms,
    RMain, RBeside, RBar, RGreek, RRed, RSupplied, RPilcrow, RHeadings,
    RXref, RPar, RDispute, RLaw, RNote, RConf,
    RSize, RTheme, RLanguage, RBookTheme, RStyle
};

enum Kind { Single, Multi, Slider, Churches };

using Pair = std::array<const char*, 2>;

struct Spec {
    int id, section, kind;
    Pair label, help;
    std::vector<Pair> opts;
};

const Pair kShownHidden[] = {{"Shown", "Gewys"}, {"Hidden", "Versteek"}};

std::vector<Pair> shownHidden() { return {kShownHidden[0], kShownHidden[1]}; }

const Pair kSections[] = {{"Church", "Kerk"}, {"Books", "Boeke"}, {"Text", "Teks"}, {"Margins", "Kantlyne"}, {"Appearance", "Voorkoms"}};

const std::vector<Spec>& specs() {
    static const std::vector<Spec> all = {
        {RChurch, 0, Churches, {"Your church", "Jou kerk"},
         {"Choosing a church sets the rest of this section and the Books section to its practice.", "Die keuse van 'n kerk stel die res van hierdie afdeling en die afdeling Boeke na sy gebruik."}, {}},
        {RCalendar, 0, Single, {"Today", "Vandag"}, {"The calendar the Today pane opens on.", "Die kalender waarop die Vandag-paneel oopmaak."},
         {{"Heidelberg Lord's Day", "Heidelbergse Sondag"}, {"M'Cheyne", "M'Cheyne"}, {"Spurgeon", "Spurgeon"}, {"Roman lectionary", "Romeinse lesrooster"}, {"Lutheran church year", "Lutherse kerkjaar"}}},
        {RConfs, 0, Single, {"Confessions", "Belydenisse"},
         {"Which churches' confessions stand in the margins, the verse pane and the Confessions pane. The creeds of the early church always stand.",
          "Watter kerke se belydenisse in die kantlyne, die verspaneel en die Belydenis-paneel staan. Die belydenisse van die vroeë kerk staan altyd."},
         {{"My church", "My kerk"}, {"Reformed churches", "Gereformeerde kerke"}, {"Every church", "Elke kerk"}}},
        {RDisputes, 0, Single, {"Disputed passages", "Betwiste gedeeltes"},
         {"How the readings of other churches show where the churches read a passage differently.", "Hoe ander kerke se lesings wys waar die kerke 'n gedeelte verskillend lees."},
         {{"Folded", "Opgevou"}, {"Open", "Oop"}, {"Hidden", "Versteek"}}},
        {RDecalogue, 0, Single, {"Ten Commandments", "Tien Gebooie"}, {"The numbering in Exodus 20 and Deuteronomy 5.", "Die nommering in Eksodus 20 en Deuteronomium 5."},
         {{"Reformed", "Gereformeerd"}, {"Augustine", "Augustinus"}, {"Luther", "Luther"}}},

        {RApocrypha, 1, Single, {"Apocrypha", "Apokriewe"},
         {"Where the books outside the Hebrew canon stand. Left out takes them off the book strip, out of search and out of the search bar.",
          "Waar die boeke buite die Hebreeuse kanon staan. Weggelaat haal hulle van die boekstrook af, uit die soektog en uit die soekbalk."},
         {{"Left out", "Weggelaat"}, {"After Revelation", "Ná Openbaring"}, {"Between the Testaments", "Tussen die Testamente"}, {"In the Old Testament", "In die Ou Testament"}}},
        {RNtOrder, 1, Single, {"New Testament order", "Orde van die Nuwe Testament"},
         {"Luther's Bible of 1534 puts Hebrews, James, Jude and Revelation last.", "Luther se Bybel van 1534 plaas Hebreërs, Jakobus, Judas en Openbaring laaste."},
         {{"Usual", "Gewoon"}, {"Luther's", "Luther s'n"}}},
        {RPsalms, 1, Single, {"Psalm numbers", "Psalmnommers"},
         {"The Greek and Latin Bibles join Psalms 9 and 10 and number most psalms one lower.", "Die Griekse en Latynse Bybels voeg Psalm 9 en 10 saam en nommer die meeste psalms een laer."},
         {{"Hebrew", "Hebreeus"}, {"Hebrew and Vulgate", "Hebreeus en Vulgaat"}}},

        {RMain, 2, Single, {"Main text", "Hoofteks"}, {"The first column. Verse numbers, search and copying follow it.", "Die eerste kolom. Versnommers, soek en kopieer volg dit."}, {}},
        {RBeside, 2, Multi, {"Beside it", "Langsaan"}, {"Columns beside the main text, four in all at most.", "Kolomme langs die hoofteks, hoogstens vier altesaam."}, {}},
        {RBar, 2, Multi, {"Top bar", "Boonste balk"}, {"Translations with a button in the top bar.", "Vertalings met 'n knoppie in die boonste balk."}, {}},
        {RGreek, 2, Single, {"Greek New Testament", "Griekse Nuwe Testament"}, {"The Greek text in the Hebrew and Greek column.", "Die Griekse teks in die grondtekskolom."},
         {{"Nestle-Aland 28", "Nestle-Aland 28"}, {"Textus Receptus", "Textus Receptus"}}},
        {RRed, 2, Single, {"Words of Christ", "Woorde van Christus"}, {"In red where the translation marks them.", "In rooi waar die vertaling hulle merk."}, {{"Ink", "Ink"}, {"Red", "Rooi"}}},
        {RSupplied, 2, Single, {"Supplied words", "Bygevoegde woorde"},
         {"Words the translators added for sense, which the King James Version prints in italics.", "Woorde wat die vertalers vir die sin bygevoeg het, wat die King James Version kursief druk."},
         {{"Dimmed", "Gedemp"}, {"Plain", "Gewoon"}}},
        {RPilcrow, 2, Single, {"Paragraph marks", "Paragraaftekens"}, {"The ¶ at the start of each paragraph.", "Die ¶ aan die begin van elke paragraaf."}, shownHidden()},
        {RHeadings, 2, Single, {"Section headings", "Opskrifte"}, {"Headings that some translations print above sections.", "Opskrifte wat sommige vertalings bo afdelings druk."}, shownHidden()},

        {RXref, 3, Single, {"Cross references", "Kruisverwysings"}, {"References from OpenBible.info in the left margin.", "Verwysings van OpenBible.info in die linkerkantlyn."}, shownHidden()},
        {RPar, 3, Single, {"Parallel accounts", "Parallelle verslae"}, {"The same event in another book, as par. Mark 6.", "Dieselfde gebeurtenis in 'n ander boek, soos par. Mark. 6."}, shownHidden()},
        {RDispute, 3, Single, {"Disputed passages", "Betwiste gedeeltes"}, {"A link where the churches read a passage differently.", "'n Skakel waar die kerke 'n gedeelte verskillend lees."}, shownHidden()},
        {RLaw, 3, Single, {"Commandment numbers", "Gebodnommers"}, {"The number beside each of the Ten Commandments.", "Die nommer langs elkeen van die Tien Gebooie."}, shownHidden()},
        {RNote, 3, Single, {"Notes", "Aantekeninge"}, {"The first line of your note on a verse.", "Die eerste reël van jou aantekening by 'n vers."}, shownHidden()},
        {RConf, 3, Single, {"Confessions", "Belydenisse"}, {"Articles and questions that cite the verse.", "Artikels en vrae wat die vers aanhaal."}, shownHidden()},

        {RStyle, 4, Single, {"Style", "Styl"}, {"Classic is a Windows 95 program.", "Klassiek is 'n Windows 95-program."},
         {{"Classic", "Klassiek"}, {"Modern", "Modern"}}},
        {RSize, 4, Slider, {"Type size", "Lettergrootte"}, {"Ctrl plus and Ctrl minus change it while you read.", "Ctrl plus en Ctrl minus verander dit terwyl jy lees."}, {}},
#ifdef _WIN32
        {RTheme, 4, Single, {"Theme", "Tema"}, {"Ctrl T switches between day and night.", "Ctrl T wissel tussen dag en nag."}, {{"Day", "Dag"}, {"Night", "Nag"}, {"Follow Windows", "Volg Windows"}}},
#else
        {RTheme, 4, Single, {"Theme", "Tema"}, {"Ctrl T switches between day and night.", "Ctrl T wissel tussen dag en nag."}, {{"Day", "Dag"}, {"Night", "Nag"}, {"Follow the system", "Volg die stelsel"}}},
#endif
        {RLanguage, 4, Single, {"Language", "Taal"}, {"The interface and the book names. Ctrl L switches it.", "Die koppelvlak en die boekname. Ctrl L wissel dit."}, {{"English", "English"}, {"Afrikaans", "Afrikaans"}}},
        {RBookTheme, 4, Single, {"Book themes", "Boektemas"}, {"The theme of each book under the heading of its first chapter.", "Die tema van elke boek onder die opskrif van sy eerste hoofstuk."}, shownHidden()},
    };
    return all;
}

const float kHeadH = 96, kNavW = 168, kPadX = 48, kGapX = 44, kOptH = 30, kOptGap = 24, kCellH = 78, kSizeMin = 14, kSizeMax = 30;

struct Frame {
    Rect panel, nav, content, close;
    float labelW = 0, optX = 0, optW = 0;
    bool stacked = false;
};

Frame frameFor(float W, float H, float cap) {
    Frame f;
    float w = std::min(1120.0f, W - 80);
    bool under = cap > 0 && (W + w) * 0.5f > W - cap - 12;
    float h = std::min(H - (under ? 128.0f : 64.0f), 960.0f);
    f.panel = Rect{std::floor((W - w) * 0.5f), std::floor((H - h) * 0.5f), w, h};
    f.nav = Rect{f.panel.x + kPadX, f.panel.y + kHeadH, kNavW, f.panel.h - kHeadH - 28};
    float cx = f.nav.r() + kGapX;
    f.content = Rect{cx, f.panel.y + kHeadH - 8, f.panel.r() - kPadX + 8 - cx, f.panel.b() - (f.panel.y + kHeadH - 8) - 4};
    float cw = f.content.w - 8;
    f.stacked = cw < 640;
    f.labelW = f.stacked ? cw : std::floor(std::min(320.0f, cw * 0.42f));
    f.optX = f.stacked ? 0 : f.labelW + 40;
    f.optW = cw - f.optX;
    f.close = Rect{f.panel.r() - kPadX - 90, f.panel.y + 30, 90, 30};
    return f;
}

Color alpha(const Color& c, float a) { return Color{c.r, c.g, c.b, c.a * a}; }

std::wstring abbr(int book, Lang lang) {
    std::string a = lang == Lang::Afrikaans ? kBookInfo[book].afAbbr : kBookInfo[book].abbr;
    if (!a.empty() && a.back() == '.') a.pop_back();
    return widen(a);
}

}

bool App::spanShelved(Span sp) const {
    if (sp.a < 0 || sp.a >= lib_.canon.verseCount()) return true;
    return shelved(lib_.canon.ref(sp.a).book);
}

bool App::barShows(int translation) const {
    if (std::find(columns_.begin(), columns_.end(), translation) != columns_.end()) return true;
    return !prefs_.offBar.count(lib_.translation(translation).code);
}

void App::churchDefaults(Tradition t) {
    prefs_.apocrypha = apocryphaFor(t);
    prefs_.lutherNT = t == Tradition::Lutheran;
    prefs_.vulgate = vulgatePsalms(t);
    prefs_.decalogue = decalogueFor(t);
    prefs_.lectionary = lectionaryFor(t);
    prefs_.confs = confScopeFor(t);
    prefs_.disputes = disputesFor(t);
    if (t == Tradition::Catholic || t == Tradition::Other || t == Tradition::Unset) prefs_.offBar.erase("DRA");
    else prefs_.offBar.insert("DRA");
}

void App::loadPrefs() {
    churchDefaults(tradition_);
    auto get = [&](const char* k) { return user_.get(k, ""); };
    prefFromKey(get("apocrypha"), prefs_.apocrypha);
    prefFromKey(get("calendar"), prefs_.lectionary);
    prefFromKey(get("confessions"), prefs_.confs);
    prefFromKey(get("disputes"), prefs_.disputes);
    prefFromKey(get("decalogue"), prefs_.decalogue);
    if (!get("ntorder").empty()) prefs_.lutherNT = get("ntorder") == "luther";
    if (!get("psalms").empty()) prefs_.vulgate = get("psalms") == "vulgate";
    auto flag = [&](const char* k, bool& v) {
        std::string s = get(k);
        if (!s.empty()) v = s == "1";
    };
    flag("supplied", prefs_.dimSupplied);
    flag("pilcrow", prefs_.pilcrow);
    flag("headings", prefs_.headings);
    flag("booktheme", prefs_.bookTheme);
    flag("margin.xrefs", prefs_.xrefs);
    flag("margin.parallels", prefs_.parallels);
    flag("margin.disputes", prefs_.disputed);
    flag("margin.commandments", prefs_.commandments);
    flag("margin.notes", prefs_.notes);
    flag("margin.confessions", prefs_.confessions);
    prefs_.classic = get("look") == "classic";
    std::string th = get("theme");
    prefs_.theme = th == "light" ? 0 : th == "dark" || get("look").empty() ? 1 : 2;
    std::string bar = user_.get("hidebar", "\x01");
    if (bar != "\x01") {
        prefs_.offBar.clear();
        size_t p = 0;
        while (p < bar.size()) {
            size_t e = bar.find(',', p);
            if (e == std::string::npos) e = bar.size();
            if (e > p) prefs_.offBar.insert(bar.substr(p, e - p));
            p = e + 1;
        }
    }
}

void App::savePrefs() {
    user_.set("apocrypha", prefKey(prefs_.apocrypha));
    user_.set("calendar", prefKey(prefs_.lectionary));
    user_.set("confessions", prefKey(prefs_.confs));
    user_.set("disputes", prefKey(prefs_.disputes));
    user_.set("decalogue", prefKey(prefs_.decalogue));
    user_.set("ntorder", prefs_.lutherNT ? "luther" : "usual");
    user_.set("psalms", prefs_.vulgate ? "vulgate" : "hebrew");
    auto flag = [&](const char* k, bool v) { user_.set(k, v ? "1" : "0"); };
    flag("supplied", prefs_.dimSupplied);
    flag("pilcrow", prefs_.pilcrow);
    flag("headings", prefs_.headings);
    flag("booktheme", prefs_.bookTheme);
    flag("margin.xrefs", prefs_.xrefs);
    flag("margin.parallels", prefs_.parallels);
    flag("margin.disputes", prefs_.disputed);
    flag("margin.commandments", prefs_.commandments);
    flag("margin.notes", prefs_.notes);
    flag("margin.confessions", prefs_.confessions);
    user_.set("look", prefs_.classic ? "classic" : "modern");
    user_.set("theme", prefs_.theme == 0 ? "light" : prefs_.theme == 1 ? "dark" : "system");
    std::string bar;
    for (const std::string& code : prefs_.offBar) bar += (bar.empty() ? "" : ",") + code;
    user_.set("hidebar", bar);
}

void App::refreshReader() {
    builtZoom_ = 0;
    docDirty_ = true;
    syn_.dirty = true;
    suggestedFor_ = L"\x01";
    invalidate();
}

void App::applyShelf() {
    const Canon& c = lib_.canon;
    std::vector<int> oldOrder = posChapter_;
    int here = blocks_.empty() ? -1 : c.chapterOf(topVid());
    rebuildShelf();
    if (here >= 0 && chapterPos_[here] < 0) {
        int dest = -1;
        auto at = std::find(oldOrder.begin(), oldOrder.end(), here);
        for (auto it = at; it != oldOrder.end() && dest < 0; ++it)
            if (chapterPos_[*it] >= 0) dest = *it;
        for (auto it = at; it != oldOrder.begin() && dest < 0;) {
            --it;
            if (chapterPos_[*it] >= 0) dest = *it;
        }
        if (dest < 0 && !posChapter_.empty()) dest = posChapter_[0];
        if (dest >= 0) {
            setFocus(-1, false);
            goTo(int(c.verseStart[dest]), false, false);
        }
    }
    if (bookFilter_ >= 0 && !shelved(bookFilter_)) bookFilter_ = -1;
    if (paneBook_ >= 0 && !shelved(paneBook_)) paneBook_ = c.ref(topVid()).book;
    rerunSearches();
    refreshReader();
}

void App::systemThemeChanged() {
    if (prefs_.theme == 2) {
        setTheme(systemPrefersDark(), true);
        syncChrome();
    }
}

void App::openSettings() {
    if (paletteOpen_) closePalette();
    if (helpOpen_) command("help");
    wantPopover(Span(), 0, 0);
    set_.open = true;
    set_.t.target = 1;
    set_.openedAt = time_;
    set_.dirty = true;
    set_.keyed = false;
    set_.hoverRow = set_.hoverOpt = set_.hoverNav = -1;
    invalidate();
}

void App::closeSettings() {
    if (!set_.open) return;
    set_.open = false;
    set_.t.target = 0;
    set_.drag = false;
    if (host_) host_->capture(false);
    saveState();
    invalidate();
}

int App::settingValue(int id) const {
    switch (id) {
        case RChurch: return int(tradition_);
        case RCalendar: return int(prefs_.lectionary);
        case RConfs: return int(prefs_.confs);
        case RDisputes: return int(prefs_.disputes);
        case RDecalogue: return int(prefs_.decalogue);
        case RApocrypha: return int(prefs_.apocrypha);
        case RNtOrder: return prefs_.lutherNT ? 1 : 0;
        case RPsalms: return prefs_.vulgate ? 1 : 0;
        case RMain: return primary();
        case RGreek: return greekTR_ ? 1 : 0;
        case RRed: return redLetter_ ? 1 : 0;
        case RSupplied: return prefs_.dimSupplied ? 0 : 1;
        case RPilcrow: return prefs_.pilcrow ? 0 : 1;
        case RHeadings: return prefs_.headings ? 0 : 1;
        case RXref: return prefs_.xrefs ? 0 : 1;
        case RPar: return prefs_.parallels ? 0 : 1;
        case RDispute: return prefs_.disputed ? 0 : 1;
        case RLaw: return prefs_.commandments ? 0 : 1;
        case RNote: return prefs_.notes ? 0 : 1;
        case RConf: return prefs_.confessions ? 0 : 1;
        case RTheme: return prefs_.theme;
        case RStyle: return prefs_.classic ? 0 : 1;
        case RLanguage: return lang_ == Lang::Afrikaans ? 1 : 0;
        case RBookTheme: return prefs_.bookTheme ? 0 : 1;
    }
    return -1;
}

bool App::settingOn(int id, const SetOpt& o) const {
    if (id == RBeside) return std::find(columns_.begin() + 1, columns_.end(), o.value) != columns_.end();
    if (id == RBar) return !prefs_.offBar.count(o.code);
    return settingValue(id) == o.value;
}

void App::settingPick(int id, const SetOpt& o) {
    int v = o.value;
    switch (id) {
        case RChurch:
            if (Tradition(v) != tradition_) setTradition(Tradition(v));
            break;
        case RCalendar: prefs_.lectionary = Lectionary(v); break;
        case RConfs: prefs_.confs = ConfScope(v); break;
        case RDisputes: prefs_.disputes = Disputes(v); openReadings_.clear(); break;
        case RDecalogue: prefs_.decalogue = Decalogue(v); break;
        case RApocrypha:
            if (Apocrypha(v) != prefs_.apocrypha) { prefs_.apocrypha = Apocrypha(v); applyShelf(); }
            break;
        case RNtOrder:
            if ((v == 1) != prefs_.lutherNT) { prefs_.lutherNT = v == 1; applyShelf(); }
            break;
        case RPsalms: prefs_.vulgate = v == 1; break;
        case RMain: command("primary:" + o.code); set_.dirty = true; break;
        case RBeside: command("toggle:" + o.code); break;
        case RBar:
            if (!prefs_.offBar.erase(o.code)) prefs_.offBar.insert(o.code);
            break;
        case RGreek: greekTR_ = v == 1; break;
        case RRed: redLetter_ = v == 1; break;
        case RSupplied: prefs_.dimSupplied = v == 0; break;
        case RPilcrow: prefs_.pilcrow = v == 0; break;
        case RHeadings: prefs_.headings = v == 0; break;
        case RXref: prefs_.xrefs = v == 0; break;
        case RPar: prefs_.parallels = v == 0; break;
        case RDispute: prefs_.disputed = v == 0; break;
        case RLaw: prefs_.commandments = v == 0; break;
        case RNote: prefs_.notes = v == 0; break;
        case RConf: prefs_.confessions = v == 0; break;
        case RTheme:
            prefs_.theme = v;
            setTheme(v == 1 || (v == 2 && systemPrefersDark()), true);
            break;
        case RLanguage:
            lang_ = v == 1 ? Lang::Afrikaans : Lang::English;
            set_.dirty = true;
            break;
        case RBookTheme: prefs_.bookTheme = v == 0; break;
        case RStyle:
            if ((v == 0) != prefs_.classic) { prefs_.classic = v == 0; applyStyle(); }
            break;
    }
    refreshReader();
    saveState();
}

void App::sliderTo(float x) {
    Frame F = frameFor(g_.width(), g_.height(), capWidth());
    float trackX = F.content.x + F.optX, trackW = std::min(360.0f, F.optW - 60);
    float f = std::clamp((x - trackX) / trackW, 0.0f, 1.0f);
    float z = std::round(kSizeMin + f * (kSizeMax - kSizeMin));
    if (z != zoom_) {
        zoom_ = z;
        invalidate();
    }
}

void App::buildShelfPreview(float w) {
    DialogFont dialog(g_);
    int key = int(prefs_.apocrypha) * 2 + (prefs_.lutherNT ? 1 : 0) + (lang_ == Lang::Afrikaans ? 16 : 0) + int(w) * 32;
    if (key == set_.shelfKey) return;
    bool animate = set_.shelfKey >= 0 && (set_.shelfKey % 32) % 16 != key % 16 && set_.shelfKey / 32 == key / 32;
    auto make = [&](Apocrypha a, bool luther) {
        std::vector<ShelfLine> out;
        Shelf sh = shelfFor(a, luther);
        TextStyle gs;
        gs.size = 12.5f;
        gs.nowrap = true;
        TextStyle bs;
        bs.size = 13;
        bs.leading = 1.6f;
        for (const ShelfGroup& g : sh.groups) {
            ShelfLine line;
            line.group = g_.layout(widen(lang_ == Lang::Afrikaans ? g.af : g.en), gs, 150);
            std::wstring text;
            std::vector<std::pair<uint32_t, uint32_t>> extra;
            for (int k = 0; k < g.count; ++k) {
                int b = sh.books[g.first + k];
                if (!text.empty()) text += L"   ";
                std::wstring name = abbr(b, lang_);
                if (b >= kProtoBooks) extra.push_back({uint32_t(text.size()), uint32_t(name.size())});
                text += name;
            }
            line.books = g_.layout(text, bs, w - 150);
            for (auto& e : extra) g_.tint(line.books, e.first, e.second, Role::Rubric);
            line.h = std::max(g_.layoutHeight(line.books), 18.0f) + 8;
            out.push_back(std::move(line));
        }
        return out;
    };
    if (animate) {
        if (set_.shelfOld.empty()) set_.shelfOld = std::move(set_.shelf);
        set_.shelfFade.target = 0;
    } else {
        set_.shelfOld.clear();
        set_.shelfFade.snap(1);
    }
    set_.shelf = make(prefs_.apocrypha, prefs_.lutherNT);
    set_.shelfKey = key;
}

void App::buildSettings() {
    DialogFont dialog(g_);
    Frame F = frameFor(g_.width(), g_.height(), capWidth());
    int langKey = lang_ == Lang::Afrikaans ? 1 : 0;
    if (!set_.dirty && set_.builtW == F.content.w && set_.builtH == F.content.h && set_.builtLang == langKey && set_.builtPrimary == primary()) return;
    bool af = langKey == 1;
    std::vector<SetRowUI> old = std::move(set_.rows);
    set_.rows.clear();
    set_.sections.clear();
    TextStyle hs;
    hs.size = 26;
    hs.nowrap = true;
    set_.heading = g_.layout(af ? L"Instellings" : L"Settings", hs, 400);
    TextStyle cs;
    cs.size = 13.5f;
    cs.nowrap = true;
    set_.closeL = g_.layout(af ? L"Maak toe   Esc" : L"Close   Esc", cs, 200);
    TextStyle sts;
    sts.size = 21;
    sts.nowrap = true;
    TextStyle navs;
    navs.size = 15;
    navs.nowrap = true;
    TextStyle ls;
    ls.size = 16.5f;
    ls.leading = 1.35f;
    TextStyle hp;
    hp.size = 13.5f;
    hp.leading = 1.5f;
    TextStyle os;
    os.size = 15;
    os.nowrap = true;
    TextStyle ns;
    ns.size = 17;
    ns.nowrap = true;
    float cw = F.content.w - 8;
    buildShelfPreview(cw);
    {
        float tallest = 0;
        for (int a = 0; a < 4; ++a) {
            Shelf sh = shelfFor(Apocrypha(a), prefs_.lutherNT);
            TextStyle bs;
            bs.size = 13;
            bs.leading = 1.6f;
            float h = 0;
            for (const ShelfGroup& g : sh.groups) {
                std::wstring text;
                for (int k = 0; k < g.count; ++k) text += (k ? L"   " : L"") + abbr(sh.books[g.first + k], lang_);
                h += std::max(g_.layoutHeight(g_.layout(text, bs, cw - 150)), 18.0f) + 8;
            }
            tallest = std::max(tallest, h);
        }
        set_.shelfH = tallest;
    }
    float y = 4;
    int section = -1;
    for (const Spec& sp : specs()) {
        if (sp.section != section) {
            if (section >= 0) y += 30;
            section = sp.section;
            SetSectionUI s;
            s.title = g_.layout(widen(kSections[section][af]), sts, cw);
            s.nav = g_.layout(widen(kSections[section][af]), navs, kNavW);
            s.y = y;
            set_.sections.push_back(std::move(s));
            y += 50;
        }
        SetRowUI row;
        row.id = sp.id;
        row.kind = sp.kind;
        row.section = sp.section;
        row.label = g_.layout(widen(sp.label[af]), ls, F.labelW);
        row.help = g_.layout(widen(sp.help[af]), hp, sp.kind == Churches ? std::min(cw, 640.0f) : F.labelW);
        float lh = g_.layoutHeight(row.label) + 4 + g_.layoutHeight(row.help);
        std::vector<std::pair<std::wstring, std::pair<int, std::string>>> opts;
        if (sp.id == RChurch) {
            for (int t = 1; t < kTraditions; ++t) opts.push_back({widen(traditionName(Tradition(t), lang_)), {t, ""}});
        } else if (sp.id == RMain) {
            for (int t = 0; t < lib_.translationCount(); ++t) opts.push_back({widen(lib_.translation(t).code), {t, lib_.translation(t).code}});
        } else if (sp.id == RBeside) {
            for (int t = 0; t < lib_.translationCount(); ++t)
                if (t != primary()) opts.push_back({widen(lib_.translation(t).code), {t, lib_.translation(t).code}});
            opts.push_back({af ? L"Grondteks" : L"Hebrew and Greek", {kOriginal, "ORIG"}});
        } else if (sp.id == RBar) {
            for (int t = 0; t < lib_.translationCount(); ++t) opts.push_back({widen(lib_.translation(t).code), {t, lib_.translation(t).code}});
        } else {
            for (size_t i = 0; i < sp.opts.size(); ++i) opts.push_back({widen(sp.opts[i][af]), {int(i), ""}});
        }
        if (sp.kind == Churches) {
            int cols = cw >= 720 ? 3 : 2;
            float cellW = std::floor((cw - float(cols - 1) * 20) / float(cols));
            row.extraY = lh + 22;
            for (size_t i = 0; i < opts.size(); ++i) {
                SetOpt o;
                o.layout = g_.layout(opts[i].first, ns, cellW - 60);
                TextStyle ds;
                ds.size = 12.5f;
                ds.leading = 1.4f;
                o.sub = g_.layout(widen(churchStandards(Tradition(opts[i].second.first), lang_)), ds, cellW - 60);
                o.value = opts[i].second.first;
                o.x = float(i % cols) * (cellW + 20);
                o.y = row.extraY + float(i / cols) * (kCellH + 6);
                o.w = cellW;
                row.opts.push_back(std::move(o));
            }
            int lines = int((opts.size() + cols - 1) / cols);
            row.h = row.extraY + lines * (kCellH + 6) - 6;
        } else if (sp.kind == Slider) {
            row.optX = F.optX;
            float top = F.stacked ? lh + 14 : 0;
            row.extraY = std::max(F.stacked ? top + 34 : lh, 34.0f) + 22;
            row.h = row.extraY + 20 + kSizeMax * 1.5f * 2 + 6;
            SetOpt o;
            o.y = top;
            row.opts.push_back(std::move(o));
        } else {
            row.optX = F.optX;
            float top = F.stacked ? lh + 12 : 0;
            float x = 0, line = 0;
            for (auto& op : opts) {
                SetOpt o;
                o.layout = g_.layout(op.first, os, 600);
                o.w = g_.layoutWidth(o.layout);
                o.value = op.second.first;
                o.code = op.second.second;
                if (x > 0 && x + o.w > F.optW) { x = 0; line += 1; }
                o.x = F.optX + x;
                o.y = top + line * kOptH;
                x += o.w + kOptGap;
                row.opts.push_back(std::move(o));
            }
            float optH = (line + 1) * kOptH - 6;
            row.h = F.stacked ? top + optH : std::max(lh, optH);
            if (sp.id == RApocrypha) {
                row.extraY = row.h + 22;
                row.h = row.extraY + set_.shelfH;
            }
        }
        for (SetRowUI& o : old)
            if (o.id == row.id) {
                row.ux = o.ux;
                row.uy = o.uy;
                row.uw = o.uw;
                row.lineSet = o.lineSet && o.opts.size() == row.opts.size();
                for (size_t k = 0; k < row.opts.size() && k < o.opts.size(); ++k)
                    if (o.opts[k].value == row.opts[k].value) row.opts[k].lit = o.opts[k].lit;
            }
        row.y = y;
        y += row.h + 34;
        set_.rows.push_back(std::move(row));
    }
    set_.contentH = y + 40;
    set_.builtW = F.content.w;
    set_.builtH = F.content.h;
    set_.builtLang = langKey;
    set_.builtPrimary = primary();
    set_.dirty = false;
    set_.focusRow = std::clamp(set_.focusRow, 0, int(set_.rows.size()) - 1);
}

bool App::stepSettings(float dt) {
    SettingsUI& s = set_;
    bool moving = s.t.step(dt, 260);
    if (s.t.v < 0.005f && !s.open) return moving;
    buildSettings();
    Frame F = frameFor(g_.width(), g_.height(), capWidth());
    buildShelfPreview(F.content.w - 8);
    float maxScroll = std::max(0.0f, s.contentH - F.content.h);
    s.scroll.target = std::clamp(s.scroll.target, 0.0f, maxScroll);
    moving |= s.scroll.step(dt, 220);
    if (!s.scroll.moving()) {
        float snapped = std::round(s.scroll.v * g_.scale()) / g_.scale();
        s.scroll.v = s.scroll.target = snapped;
    }
    if (!s.shelfOld.empty() && s.shelfFade.v < 0.04f) {
        s.shelfOld.clear();
        s.shelfFade.target = 1;
    }
    moving |= s.shelfFade.step(dt, s.shelfOld.empty() ? 150.0f : 900.0f);
    int current = 0;
    for (size_t i = 0; i < s.sections.size(); ++i)
        if (s.sections[i].y <= s.scroll.v + F.content.h * 0.4f) current = int(i);
    if (s.scroll.v >= maxScroll - 1 && maxScroll > 0) current = int(s.sections.size()) - 1;
    float navY = F.nav.y + current * 36.0f;
    if (!s.navSet) { s.nav.snap(navY); s.navSet = true; }
    s.nav.target = navY;
    moving |= s.nav.step(dt, 300);
    for (size_t r = 0; r < s.rows.size(); ++r) {
        SetRowUI& row = s.rows[r];
        int sel = -1;
        for (size_t k = 0; k < row.opts.size(); ++k) {
            SetOpt& o = row.opts[k];
            bool on = row.kind != Slider && settingOn(row.id, o);
            if (on && sel < 0) sel = int(k);
            bool hot = int(r) == s.hoverRow && int(k) == s.hoverOpt;
            o.lit.target = on ? 1.0f : hot ? 0.45f : 0.0f;
            moving |= o.lit.step(dt, 320);
        }
        if ((row.kind == Single || row.kind == Churches) && sel >= 0) {
            const SetOpt& o = row.opts[sel];
            if (!row.lineSet) {
                row.ux.snap(o.x);
                row.uy.snap(o.y);
                row.uw.snap(o.w);
                row.lineSet = true;
            }
            row.ux.target = o.x;
            row.uy.target = o.y;
            row.uw.target = o.w;
            moving |= row.ux.step(dt, 240);
            moving |= row.uy.step(dt, 240);
            moving |= row.uw.step(dt, 240);
        }
    }
    if (s.open && time_ - s.openedAt < 0.8) moving = true;
    return moving;
}

void App::drawSettings() {
    DialogFont dialog(g_);
    float a = std::clamp(set_.t.v, 0.0f, 1.0f);
    if (a < 0.005f) return;
    SettingsUI& s = set_;
    buildSettings();
    const Theme& t = theme_;
    bool af = lang_ == Lang::Afrikaans;
    float W = g_.width(), H = g_.height();
    Frame F = frameFor(W, H, capWidth());
    float ease = 1 - (1 - a) * (1 - a) * (1 - a);
    float lift = std::round((1 - ease) * 10 * g_.scale()) / g_.scale();
    if (!prefs_.classic) g_.fill(Rect{0, 0, W, H}, alpha(t.paper, 0.78f * a));
    Rect P = F.panel;
    P.y += lift;
    g_.pushOpacity(a, Rect{P.x - 2, P.y - 2, P.w + 4, P.h + 4});
    if (prefs_.classic) {
        window95(Rect{P.x, P.y + 20, P.w, P.h - 20}, trw("Settings", "Instellings"));
        bevel(Rect{F.close.r() - 82, P.y + 32, 90, 28}, Bevel::Raised);
    } else {
        g_.fill(P, t.raised);
        g_.stroke(P, t.rule);
    }
    g_.text(s.heading, P.x + kPadX, P.y + 30, t.ink);
    g_.line(P.x + kPadX, P.y + 76.5f, P.x + kPadX + 52, P.y + 76.5f, t.rubric, 1);
    g_.text(s.closeL, F.close.r() - g_.layoutWidth(s.closeL), P.y + 38, s.closeHot ? t.soft : t.faint);
    for (size_t i = 0; i < s.sections.size(); ++i) {
        float ny = F.nav.y + lift + float(i) * 36.0f;
        int cur = int(std::lround((s.nav.target - F.nav.y) / 36.0f));
        bool on = int(i) == cur;
        g_.text(s.sections[i].nav, F.nav.x, ny + 4, on ? t.ink : (s.hoverNav == int(i) ? t.soft : t.faint));
    }
    g_.fill(Rect{F.nav.x - 16, s.nav.v + lift + 6, 2, 22}, t.rubric);
    Rect C = F.content;
    C.y += lift;
    g_.pushClip(Rect{C.x - 22, C.y, C.w + 22, C.h});
    float oy = C.y - s.scroll.v;
    for (const SetSectionUI& sec : s.sections) {
        float y = oy + sec.y;
        if (y > C.b() || y + 40 < C.y) continue;
        g_.text(sec.title, C.x, y, t.ink);
    }
    for (size_t sec = 1; sec < s.sections.size(); ++sec) {
        float y = oy + s.sections[sec].y - 16.5f;
        if (y > C.y && y < C.b()) g_.line(C.x, y, C.r() - 8, y, t.rule, 1);
    }
    for (size_t r = 0; r < s.rows.size(); ++r) {
        SetRowUI& row = s.rows[r];
        float y = oy + row.y;
        if (y > C.b() || y + row.h < C.y) continue;
        float x = C.x;
        if (s.keyed && int(r) == s.focusRow) g_.fill(Rect{x - 16, y + 3, 2, std::min(row.h, 44.0f) - 6}, alpha(t.rubric, 0.85f));
        g_.text(row.label, x, y, t.ink);
        float labelH = g_.layoutHeight(row.label);
        g_.text(row.help, x, y + labelH + 4, t.faint);
        if (row.kind == Churches) {
            for (size_t k = 0; k < row.opts.size(); ++k) {
                SetOpt& o = row.opts[k];
                float lit = std::clamp(o.lit.v, 0.0f, 1.0f);
                float cx = x + o.x, cy = y + o.y;
                int choice = o.value - 1;
                drawEmblem(choice, 3, cx, cy + 10, 44, 1.0f);
                drawEmblem(choice, 0, cx, cy + 10, 44, lit);
                g_.text(o.layout, cx + 60, cy + 9, mix(t.soft, t.ink, lit));
                g_.text(o.sub, cx + 60, cy + 36, mix(t.faint, t.soft, lit));
            }
            if (prefs_.classic)
                for (const SetOpt& o : row.opts) control(x + o.x - 15, y + o.y + 26, true, settingOn(row.id, o));
            else if (row.lineSet && settingValue(row.id) > 0) g_.fill(Rect{x + row.ux.v - 14, y + row.uy.v + 13, 2, 40}, t.rubric);
            continue;
        }
        if (row.kind == Slider) {
            float trackX = x + row.optX, trackW = std::min(360.0f, F.optW - 60);
            float ty = y + row.opts[0].y + 15.5f;
            g_.line(trackX, ty, trackX + trackW, ty, t.rule, 1);
            for (int k = int(kSizeMin); k <= int(kSizeMax); ++k) {
                float tx = std::round(trackX + (float(k) - kSizeMin) / (kSizeMax - kSizeMin) * trackW) + 0.5f;
                bool major = k % 4 == 2;
                g_.line(tx, ty - (major ? 5 : 3), tx, ty, alpha(t.faint, major ? 0.8f : 0.5f), 1);
            }
            float f = (zoom_ - kSizeMin) / (kSizeMax - kSizeMin);
            float hx = std::round(trackX + f * trackW);
            g_.fill(Rect{trackX, ty - 0.5f, hx - trackX, 1.5f}, t.soft);
            bool hot = int(r) == s.hoverRow;
            if (prefs_.classic) bevel(Rect{hx - 5, ty - 12, 11, 22}, Bevel::Raised);
            else g_.fill(Rect{hx - 1, ty - 10, 2.5f, 20}, (hot || s.drag) ? t.rubric : mix(t.rubric, t.soft, 0.2f));
            TextStyle vs;
            vs.size = 15;
            vs.nowrap = true;
            g_.label(std::to_wstring(int(zoom_)), vs, trackX + trackW + 22, ty - 10, 60, t.ink);
            int sampleKey = primary() * 16 + (prefs_.pilcrow ? 8 : 0) + (prefs_.dimSupplied ? 4 : 0) + (redLetter_ ? 2 : 0);
            if (!s.sample || s.sampleZoom != zoom_ || s.samplePrimary != sampleKey) {
                const Canon& c = lib_.canon;
                int vid;
                {
                    ShiftGuard guard(c);
                    vid = c.vid(18, 23, 1);
                }
                Marked m = decodeMarked(lib_.text(primary(), vid), false);
                std::wstring text = m.text;
                uint32_t off = 0;
                if (m.para && prefs_.pilcrow) { text = L"¶ " + text; off = 2; }
                TextStyle st;
                st.size = zoom_;
                st.leading = 1.5f;
                s.sample = g_.layout(text, st, F.content.w - 8);
                if (off) g_.tint(s.sample, 0, 1, Role::Rubric);
                for (const Marked::Run& run : m.runs) {
                    if (run.kind == mark::AddOn && prefs_.dimSupplied) g_.tint(s.sample, run.start + off, run.len, Role::Dim);
                    else if (run.kind == mark::RedOn && redLetter_) g_.tint(s.sample, run.start + off, run.len, Role::Rubric);
                }
                s.sampleZoom = zoom_;
                s.samplePrimary = sampleKey;
            }
            TextStyle rs;
            rs.size = 12.5f;
            rs.nowrap = true;
            {
                const Canon& c = lib_.canon;
                int vid;
                {
                    ShiftGuard guard(c);
                    vid = c.vid(18, 23, 1);
                }
                g_.label(widen(formatSpan(c, Span{vid, vid}, RefStyle::Full, lang_)) + L"   " + widen(lib_.translation(primary()).code), rs, x, y + row.extraY, 400, t.faint);
            }
            g_.pushClip(Rect{x, y + row.extraY + 20, F.content.w, row.h - row.extraY - 20});
            g_.text(s.sample, x, y + row.extraY + 22, t.ink);
            g_.popClip();
            continue;
        }
        int focusOpt = s.keyed && int(r) == s.focusRow ? s.focusOpt : -1;
        for (size_t k = 0; k < row.opts.size(); ++k) {
            SetOpt& o = row.opts[k];
            float lit = std::clamp(o.lit.v, 0.0f, 1.0f);
            g_.text(o.layout, x + o.x, y + o.y + 1, prefs_.classic ? t.ink : mix(t.faint, t.ink, lit));
            if (prefs_.classic) {
                control(x + o.x - 17, y + o.y + 4, row.kind == Single, settingOn(row.id, o));
                continue;
            }
            if (row.kind == Multi && lit > 0.01f) g_.fill(Rect{x + o.x, y + o.y + 24, o.w * lit, 1.2f}, alpha(t.rubric, std::min(1.0f, lit * 1.4f)));
            if (int(k) == focusOpt && row.kind == Multi) g_.fill(Rect{x + o.x, y + o.y + 27, o.w, 1}, alpha(t.faint, 0.7f));
        }
        if (!prefs_.classic && row.kind == Single && row.lineSet) g_.fill(Rect{x + row.ux.v, y + row.uy.v + 24, row.uw.v, 1.2f}, t.rubric);
        if (row.id == RApocrypha) {
            float f = std::clamp(s.shelfFade.v, 0.0f, 1.0f);
            auto drawShelf = [&](const std::vector<ShelfLine>& lines, float op, float dy) {
                if (op < 0.01f) return;
                float yy = y + row.extraY + dy;
                for (const ShelfLine& l : lines) {
                    g_.text(l.group, x, yy + 1, alpha(t.faint, op));
                    g_.text(l.books, x + 150, yy, alpha(t.soft, op));
                    yy += l.h;
                }
            };
            if (!s.shelfOld.empty()) drawShelf(s.shelfOld, f, 0);
            else drawShelf(s.shelf, f, 6 * (1 - f));
        }
    }
    g_.popClip();
    {
        float maxScroll = std::max(0.0f, s.contentH - C.h);
        float topFade = std::clamp(s.scroll.v / 30.0f, 0.0f, 1.0f), bottomFade = std::clamp((maxScroll - s.scroll.v) / 30.0f, 0.0f, 1.0f);
        float px = 1.0f / g_.scale();
        int n = int(std::ceil(28.0f * g_.scale()));
        for (int i = 0; i < n; ++i) {
            float k = 1.0f - float(i) / float(n);
            k = k * k * (3 - 2 * k);
            if (topFade > 0) g_.fill(Rect{C.x - 20, C.y + i * px, C.w + 20, px}, alpha(t.raised, k * topFade));
            if (bottomFade > 0) g_.fill(Rect{C.x - 20, C.b() - (i + 1) * px, C.w + 20, px}, alpha(t.raised, k * bottomFade));
        }
    }
    if (s.contentH > C.h) {
        float frac = C.h / s.contentH;
        float barH = std::max(30.0f, C.h * frac);
        float maxScroll = s.contentH - C.h;
        float by = C.y + (C.h - barH) * std::clamp(s.scroll.v / maxScroll, 0.0f, 1.0f);
        g_.fill(Rect{P.r() - 14, by, 2, barH}, alpha(t.rule, 1.0f));
    }
    (void)af;
    g_.popOpacity();
}

void App::settingsMouse(float x, float y, bool click) {
    SettingsUI& s = set_;
    buildSettings();
    Frame F = frameFor(g_.width(), g_.height(), capWidth());
    if (s.drag) {
        sliderTo(x);
        return;
    }
    if (!click) s.keyed = false;
    bool closeHot = Rect{F.close.x, F.close.y, F.close.w, F.close.h}.has(x, y);
    int nav = -1;
    for (size_t i = 0; i < s.sections.size(); ++i)
        if (Rect{F.nav.x - 20, F.nav.y + float(i) * 36.0f, F.nav.w + 20, 34}.has(x, y)) nav = int(i);
    int hr = -1, ho = -1;
    if (F.content.has(x, y)) {
        float cy = y - F.content.y + s.scroll.v;
        float cx = x - F.content.x;
        for (size_t r = 0; r < s.rows.size() && hr < 0; ++r) {
            const SetRowUI& row = s.rows[r];
            if (cy < row.y - 10 || cy > row.y + row.h + 10) continue;
            if (row.kind == Slider) {
                float trackW = std::min(360.0f, F.optW - 60);
                if (Rect{row.optX - 14, row.y + row.opts[0].y - 4, trackW + 28, 40}.has(cx, cy)) { hr = int(r); ho = 0; }
                continue;
            }
            for (size_t k = 0; k < row.opts.size(); ++k) {
                const SetOpt& o = row.opts[k];
                Rect hit = row.kind == Churches ? Rect{o.x - 16, row.y + o.y, o.w + 16, kCellH} : Rect{o.x - 8, row.y + o.y - 4, o.w + 16, kOptH};
                if (hit.has(cx, cy)) { hr = int(r); ho = int(k); }
            }
        }
    }
    if (hr != s.hoverRow || ho != s.hoverOpt || nav != s.hoverNav || closeHot != s.closeHot) invalidate();
    s.hoverRow = hr;
    s.hoverOpt = ho;
    s.hoverNav = nav;
    s.closeHot = closeHot;
    if ((hr >= 0 || nav >= 0 || closeHot) && host_) host_->pointer(Pointer::Hand);
    if (!click) return;
    if (closeHot || !F.panel.has(x, y)) { closeSettings(); return; }
    if (nav >= 0) {
        s.scroll.target = s.sections[nav].y;
        invalidate();
        return;
    }
    if (hr < 0) return;
    s.focusRow = hr;
    s.focusOpt = ho;
    SetRowUI& row = s.rows[hr];
    if (row.kind == Slider) {
        s.drag = true;
        if (host_) host_->capture(true);
        sliderTo(x);
        return;
    }
    SetOpt o = row.opts[ho];
    settingPick(row.id, o);
    invalidate();
}

void App::settingsWheel(float delta) {
    set_.scroll.target -= delta * 96.0f;
    invalidate();
}

void App::settingsKey(int vk, bool ctrl) {
    SettingsUI& s = set_;
    buildSettings();
    Frame F = frameFor(g_.width(), g_.height(), capWidth());
    if (vk == key::Escape || (ctrl && vk == key::Comma)) { closeSettings(); return; }
    if (s.rows.empty()) return;
    auto reveal = [&] {
        const SetRowUI& row = s.rows[s.focusRow];
        float top = row.y - 60, bottom = row.y + row.h + 40;
        if (top < s.scroll.target) s.scroll.target = top;
        else if (bottom > s.scroll.target + F.content.h) s.scroll.target = bottom - F.content.h;
    };
    auto selected = [&](const SetRowUI& row) {
        for (size_t k = 0; k < row.opts.size(); ++k)
            if (row.kind != Slider && settingOn(row.id, row.opts[k])) return int(k);
        return 0;
    };
    s.keyed = true;
    SetRowUI& row = s.rows[s.focusRow];
    switch (vk) {
        case key::Up:
        case key::Down:
            s.focusRow = std::clamp(s.focusRow + (vk == key::Down ? 1 : -1), 0, int(s.rows.size()) - 1);
            s.focusOpt = selected(s.rows[s.focusRow]);
            reveal();
            break;
        case key::Left:
        case key::Right: {
            int dir = vk == key::Right ? 1 : -1;
            if (row.kind == Slider) {
                zoom_ = std::clamp(zoom_ + float(dir), kSizeMin, kSizeMax);
                break;
            }
            int n = int(row.opts.size());
            int at = row.kind == Multi ? s.focusOpt : selected(row);
            int next = std::clamp(at + dir, 0, n - 1);
            s.focusOpt = next;
            if (row.kind != Multi && next != at) settingPick(row.id, row.opts[next]);
            break;
        }
        case key::Space:
        case key::Return:
            if (row.kind == Multi && s.focusOpt >= 0 && s.focusOpt < int(row.opts.size())) {
                SetOpt o = row.opts[s.focusOpt];
                settingPick(row.id, o);
            }
            break;
        case key::Tab: {
            int sec = std::clamp(row.section + 1, 0, int(s.sections.size()) - 1);
            for (size_t r = 0; r < s.rows.size(); ++r)
                if (s.rows[r].section == sec) { s.focusRow = int(r); break; }
            s.focusOpt = selected(s.rows[s.focusRow]);
            s.scroll.target = s.sections[sec].y;
            break;
        }
        case key::PageUp: s.scroll.target -= F.content.h * 0.86f; break;
        case key::PageDown: s.scroll.target += F.content.h * 0.86f; break;
        case key::Home: s.scroll.target = 0; s.focusRow = 0; break;
        case key::End: s.scroll.target = 1e7f; s.focusRow = int(s.rows.size()) - 1; break;
    }
    invalidate();
}

}
