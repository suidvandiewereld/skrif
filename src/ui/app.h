#pragma once
#include "../core/atlas.h"
#include "../core/calendar.h"
#include "../core/intros.h"
#include "../core/library.h"
#include "../core/parallels.h"
#include "../core/readings.h"
#include "../core/search.h"
#include "../core/tradition.h"
#include "../core/userdata.h"
#include <set>
#include "gfx.h"
#include <array>
#include <deque>
#include <functional>
#include <memory>
#include <unordered_map>

namespace skrif {

struct Spring {
    float v = 0, target = 0, vel = 0;
    void snap(float x) { v = target = x; vel = 0; }
    bool step(float dt, float k = 240.0f);
    bool moving() const { return v != target || vel != 0; }
};

struct Marked {
    struct Run {
        uint32_t start, len;
        char kind;
    };
    std::wstring text;
    std::vector<Run> runs;
    std::vector<uint32_t> at;
    std::wstring head;
    bool para = false;
    bool joined = false;
};

Marked decodeMarked(std::string_view stored, bool wantMap);
std::wstring clipboardText(HWND hwnd);
void setClipboardText(HWND hwnd, const std::wstring& text);

struct Action {
    enum Kind { None, Go, Word, Strong, WordSearch, Conf, Query, Lemma, Mode, Book, Command, Parallel, Place, Journey, Reading, Expand };
    Kind kind = None;
    int a = -1, b = -1, c = -1;
    std::string s;
};

constexpr int kOriginal = -1;

struct Cell {
    struct Word {
        uint32_t start = 0, len = 0;
        uint16_t strong[3] = {};
        int orig = -1;
        int token = -1;
    };
    int source = 0;
    ComPtr<IDWriteTextLayout> layout;
    std::vector<Word> words;
    float h = 0;
    bool rtl = false;
};

struct MarginItem {
    std::wstring label;
    Action act;
    Span target;
};

struct Row {
    int slot = -1;
    int vid = -1;
    int span = 1;
    bool para = false;
    std::wstring head;
    ComPtr<IDWriteTextLayout> number;
    std::vector<Cell> cells;
    std::vector<MarginItem> left, right;
    ComPtr<IDWriteTextLayout> leftL, rightL, leftAll, rightAll;
    int leftShown = 0, rightShown = 0;
    bool marginsOpen = false;
    float textH = 0, gapBefore = 0;
    float y = 0, h = 0;
    Spring open, lead;
};

struct ChapterBlock {
    int chapter = 0;
    float y = 0, h = 0, headH = 0;
    ComPtr<IDWriteTextLayout> heading, bookLine;
    float bookLineY = 0, bookLineH = 0;
    std::vector<Row> rows;
};

struct Geo {
    Rect rail, top, reader, pane;
    float gutterX = 0, gutterW = 0;
    float textX = 0, colW = 0, colGap = 0;
    float leftX = 0, leftW = 0, rightX = 0, rightW = 0;
    int ncol = 1;
    bool margins = true;
};

struct TextEdit {
    std::wstring text;
    int caret = 0, anchor = 0;
    bool multiline = false;
    ComPtr<IDWriteTextLayout> layout;
    float width = 0;
    bool dirty = true;

    void set(const std::wstring& t) { text = t; caret = anchor = int(t.size()); dirty = true; }
    bool hasSelection() const { return caret != anchor; }
    void insert(const std::wstring& s);
    void erase(bool forward);
    std::wstring selection() const;
    bool key(WPARAM vk, bool ctrl, bool shift, Gfx& g, HWND hwnd);
    void ensure(Gfx& g, const TextStyle& st, float w);
    void draw(Gfx& g, float x, float y, const Theme& t, bool focused, double time);
    void click(Gfx& g, float x, float y, bool extend);
};

struct Block {
    enum Type { Text, Space, Rule, Interlinear, Bars, Rows, Editor, Swatch };
    Type type = Text;
    std::wstring text;
    TextStyle style;
    Role role = Role::Ink;
    Color color;
    struct Tint {
        uint32_t start, len;
        Role role;
        Face face;
        float size;
    };
    std::vector<Tint> tints;
    struct Link {
        uint32_t start, len;
        Action act;
    };
    std::vector<Link> links;
    ComPtr<IDWriteTextLayout> layout;
    std::wstring label;
    ComPtr<IDWriteTextLayout> labelLayout;
    float indent = 0, y = 0, h = 0;
    Action act;
    int rowCount = 0;
    float rowH = 0;
    int slot = -1;
};

struct InterWord {
    ComPtr<IDWriteTextLayout> word, translit, gloss, morph;
    float x = 0, y = 0, w = 0, h = 0;
    int index = 0;
    bool shown = true;
};

struct PaneDoc {
    std::vector<Block> blocks;
    std::vector<InterWord> inter;
    float height = 0;
    Spring scroll;
    float width = 0;
};

enum class PaneMode { Verse, Word, Search, Conf, Book, Sections, Place, Journeys, Readings, Today };
enum class View { Reader, Parallels, Map };

struct SynWordUI {
    uint32_t start = 0, len = 0;
    int token = -1;
};

struct SynNumUI {
    uint32_t start = 0, len = 0;
    int slot = -1;
};

struct SynCellUI {
    ComPtr<IDWriteTextLayout> layout;
    std::vector<SynWordUI> words;
    std::vector<SynNumUI> nums;
    float h = 0;
    bool rtl = false;
};

struct SynRowUI {
    std::vector<SynCellUI> cells;
    float y = 0, h = 0;
};

struct SynNote {
    ComPtr<IDWriteTextLayout> layout;
    struct Link {
        uint32_t start, len;
        Span span;
    };
    std::vector<Link> links;
    float y = 0, h = 0;
};

struct SynState {
    int section = -1;
    bool original = false;
    int translation = 0;
    std::vector<int> cols;
    std::vector<std::vector<int>> slots;
    std::vector<SynColumn> data;
    std::vector<SynSource> sources;
    Synopsis syn;
    std::vector<std::vector<std::pair<int, int>>> where;
    std::vector<ComPtr<IDWriteTextLayout>> heads;
    std::vector<Span> headSpans;
    ComPtr<IDWriteTextLayout> kicker, title, legend, prev, next, modeA, modeB;
    std::vector<SynNote> notes;
    std::vector<SynRowUI> rows;
    float x0 = 0, colW = 0, gap = 0, fontSize = 16;
    float titleY = 0, legendY = 0, headY = 0, rowsY = 0, navY = 0, height = 0;
    float builtW = -1, builtZoom = 0;
    bool dirty = true;
    Spring scroll;
    Spring fade;
    Spring originX;
    bool originSet = false;
    float total = 0;
    int hoverCol = -1, hoverToken = -1, hoverHead = -1, hoverNum = -1, hoverNumCol = -1, hoverNote = -1, hoverLink = -1, hoverNav = 0, hoverMode = 0;
};

class MapEngine;

struct MapTile {
    ComPtr<ID2D1Bitmap> bmp;
    Spring fade;
    uint64_t used = 0;
};

struct PlaceLabel {
    ComPtr<IDWriteTextLayout> layout;
    ComPtr<ID2D1Geometry> halo;
    float w = 0, h = 0;
    int style = -1;
};

struct Journey {
    std::string title, about, note;
    Span range;
    struct Stop {
        int place = -1;
        Span ref;
        bool sea = false;
        std::vector<std::pair<double, double>> via;
        std::string name;
    };
    std::vector<Stop> stops;
    ComPtr<ID2D1PathGeometry> land, sea;
    std::vector<std::array<float, 4>> arrows;
    double minx = 0, miny = 0, maxx = 0, maxy = 0;
};

struct MapSprite {
    ComPtr<ID2D1Bitmap> bmp;
    float w = 0, h = 0, pad = 0;
};

struct MapHit {
    Rect r;
    int place = -1;
    int alt = -1;
};

struct MapState {
    bool framed = false;
    double cx = 0, cy = 0;
    Spring logS, fx, fy;
    bool flying = false;
    bool anchor = false;
    double ax = 0, ay = 0;
    float apx = 0, apy = 0;
    bool drag = false, moved = false;
    float dx0 = 0, dy0 = 0, lastX = 0, lastY = 0, vx = 0, vy = 0;
    double dcx = 0, dcy = 0, lastT = 0;
    int sel = -1, hover = -1, journey = -1, chapter = -1, focusAlt = -1;
    std::vector<uint8_t> inChapter;
    std::vector<int> chapterList;
    std::vector<Spring> labelAlpha;
    std::vector<std::array<float, 2>> labelPos;
    std::vector<uint8_t> placedLast;
    std::vector<PlaceLabel> labels;
    std::vector<ComPtr<ID2D1PathGeometry>> shapes, bounds;
    std::vector<uint8_t> shapeBuilt;
    std::unordered_map<uint64_t, MapTile> tiles;
    std::vector<MapHit> hits;
    uint64_t frameNo = 0;
    SearchResult occ;
    std::vector<int> occRows;
    int occPlace = -1;
    std::unordered_map<uint64_t, MapSprite> sprites;
    float spriteScale = 0;
};

struct Suggestion {
    std::wstring title, detail;
    Action act;
};

struct Popover {
    Span span;
    std::wstring title;
    ComPtr<IDWriteTextLayout> head, body;
    float x = 0, y = 0, w = 0, h = 0;
    Spring alpha;
    double since = 0;
    bool wanted = false;
};

struct Position {
    int vid = 0;
};

struct Onboard {
    struct Sprite {
        ComPtr<ID2D1Bitmap> bmp;
        float px = 0, dip = 0;
    };
    bool open = false, first = false;
    Spring t, bar, detail, beginLit;
    std::array<Spring, 6> lit, sealOp, sealAng;
    int sel = 0, hover = -1, shown = 0;
    bool barSet = false, beginHot = false, cancelHot = false, warm = false;
    int langHot = -1;
    Rect begin, cancel;
    double openedAt = 0;
    std::array<std::string, 18> svg;
    std::array<Sprite, 48> sprites;
    float fitW = 0, fitH = 0, fitSeal = 0;
    int fitLang = -1;
};

class App {
public:
    App();
    ~App();
    bool init(const std::wstring& base, std::string& error);
    int run(HINSTANCE inst, int show);
    int bench(HINSTANCE inst, const std::wstring& outPath, const std::vector<std::wstring>& commands);
    bool shot(const std::wstring& path, int w, int h, float scale, const std::vector<std::wstring>& script, int settle = 150);
    LRESULT wnd(HWND h, UINT m, WPARAM w, LPARAM l);

private:
    friend struct TextEdit;

    Library lib_;
    std::unique_ptr<Searcher> searcher_;
    UserData user_;
    Intros intros_;
    Parallels parallels_;
    Readings readings_;
    Calendar calendar_;
    Tradition tradition_ = Tradition::Unset;
    Shelf shelf_;
    std::vector<int> chapterPos_, posChapter_;
    int readingLocus_ = -1;
    std::set<std::string> openReadings_;
    Date todayDate_;
    bool todayFixed_ = false;
    Onboard onboard_;
    bool interactive_ = false;
    Atlas atlas_;
    std::vector<Journey> journeys_;
    MapState map_;
    std::unique_ptr<MapEngine> engine_;
    View view_ = View::Reader;
    Spring parMix_, mapMix_;
    SynState syn_;
    int paneBook_ = -1;
    int readerBook_ = -1;
    Gfx g_;
    HWND hwnd_ = nullptr;
    HICON icons_[2] = {};
    std::wstring base_;

    Theme theme_;
    bool dark_ = false;
    Spring themeMix_;
    double time_ = 0;
    LARGE_INTEGER freq_{}, last_{};
    bool animating_ = true;

    std::vector<int> columns_;
    float zoom_ = 19.0f;
    bool redLetter_ = false;
    bool greekTR_ = false;
    Lang lang_ = Lang::English;

    Geo geo_;
    float builtColW_ = -1;
    float builtZoom_ = 0;
    std::vector<int> builtColumns_;
    Spring originX_, marginA_, focusMix_;
    bool originSet_ = false;
    std::vector<float> railCum_;
    std::vector<uint16_t> railHits_;
    int railHitMax_ = 0;
    std::deque<ChapterBlock> blocks_;
    Spring scroll_;
    Spring fade_;
    int focus_ = -1, focusEnd_ = -1;
    std::vector<int> history_;
    int historyAt_ = -1;

    struct Hover {
        int slot = -1, cell = -1, word = -1;
        int side = 0, item = -1;
        uint16_t strong = 0;
        bool ot = false;
        bool number = false;
        bool bookLink = false;
        int book = -1;
    } hover_;
    float mx_ = -1, my_ = -1;
    bool railDrag_ = false;
    float railHoverY_ = -1;
    Spring railLabel_;

    bool paneOpen_ = false;
    Spring paneT_;
    PaneMode mode_ = PaneMode::Verse;
    PaneDoc doc_;
    bool docDirty_ = true;
    int paneVid_ = -1;
    int wordLex_ = -1, wordSlot_ = -1, wordIndex_ = -1;
    int bookFilter_ = -1;
    SearchResult result_;
    std::vector<int> resultRows_;
    SearchResult wordOcc_;
    std::vector<int> wordRows_;
    std::vector<std::pair<std::wstring, int>> renderings_;
    int confSection_ = -1;
    int confDoc_ = -1;
    int paneHoverBlock_ = -1, paneHoverLink_ = -1, paneHoverRow_ = -1, paneHoverInter_ = -1, paneHoverBar_ = -1;
    int paneHoverTab_ = -1;
    bool interRtl_ = false;
    float scrollToBlockY_ = -1;
    TextEdit noteEdit_;
    bool noteFocus_ = false;
    int noteVid_ = -1;
    std::map<int, std::array<ComPtr<IDWriteTextLayout>, 4>> rowCache_;

    bool paletteOpen_ = false;
    Spring paletteT_;
    TextEdit input_;
    std::vector<Suggestion> suggestions_;
    int suggestionAt_ = 0;
    std::wstring suggestedFor_;

    Popover pop_;
    bool helpOpen_ = false;
    Spring helpT_;
    std::wstring toast_;
    Spring toastT_;
    double toastUntil_ = 0;

    const wchar_t* tr(const char* en, const char* af);
    std::wstring trw(const char* en, const char* af);
    int primary() const { return columns_.empty() ? 0 : columns_[0]; }
    Lang langOf(int translation) const;
    void applyNumbering();
    bool openWindow(HINSTANCE inst, int show);

    void computeGeo();
    void frame(float dt);
    void draw();
    void invalidate();
    void saveState();
    void setTheme(bool dark, bool animate);
    void syncTitleBar();
    void syncIcons();

    ChapterBlock buildChapter(int chapter);
    void buildRow(Row& row, int ci, int slot);
    void buildMargins(Row& row, bool open);
    void rebuild(int anchorVid, float anchorOffset);
    void ensureBlocks();
    void placeRows();
    int topVid(float* offset = nullptr);
    Row* findRow(int vid, ChapterBlock** block = nullptr);
    void goTo(int vid, bool record, bool focusIt);
    void goSpan(Span sp, bool record);
    void setFocus(int vid, bool extend);
    void scrollIntoView(int vid);
    void scrollBy(float dy);
    void drawReader();
    void drawRow(ChapterBlock& b, Row& r, float top);
    void drawRail();
    void drawTop();
    int railChapterAt(float y);
    float railYOf(int chapter, float frac);
    bool readerHit(float x, float y, Hover& out);
    Action topHit(float x, float y, bool* any = nullptr);

    void openPane(PaneMode mode);
    void closePane();
    void buildDoc();
    void buildVerseDoc();
    void buildWordDoc();
    void buildSearchDoc();
    void buildConfDoc();
    void buildBookDoc();
    Block& addProse(const std::string& text, float size, Role role, int book);
    void layoutDoc();
    void drawPane();
    void drawRowsBlock(Block& b, float x, float y, float w, float clipTop, float clipBottom);
    void drawInterlinear(Block& b, float x, float y);
    void drawBars(Block& b, float x, float y, float w);
    Action paneHit(float x, float y, bool click);
    void showWord(int lex, int slot, int index);
    void showStrong(bool ot, int number, int slot);
    void runQuery(const std::string& q, int translation);
    void commitNote();
    Block& addText(const std::wstring& text, float size, Role role, float leading = 1.45f);
    void addSpace(float h);
    void addRule();

    void openPalette(const std::wstring& seed);
    void closePalette();
    void updateSuggestions();
    void drawPalette();
    void perform(const Action& a);
    void command(const std::string& name);

    void setView(View v);
    std::vector<PaneMode> paneTabs() const;
    const wchar_t* paneTabName(PaneMode m);
    void openParallel(int section);
    void parallelFor(int vid);
    void buildSynopsis();
    void layoutSynopsis();
    void drawSynopsis(float alpha);
    Action synopsisHit(float x, float y, bool click);
    void buildSectionsDoc();
    void addParallelBlock(int vid);

    void loadJourneys(const std::wstring& path);
    void openMap();
    void mapChapter(int chapter, bool reframe);
    void flyTo(double minx, double miny, double maxx, double maxy, double minScale);
    void selectPlace(int place, bool fly);
    void selectJourney(int journey);
    void buildPlaceOcc(int place);
    void mapStep(float dt, bool& moving);
    float mapScale() const;
    void drawMap(float alpha);
    void drawMapTiles(float alpha);
    void drawMapVectors(float alpha);
    void drawMapLabels(float alpha);
    PlaceLabel& placeLabel(int place, int style);
    MapSprite& labelSprite(int place, int style, int colorKey, bool dark);
    MapSprite& markerSprite(int kind, int colorKey, bool dark);
    MapSprite& noteSprite(uint64_t key, const std::wstring& text, float size, int colorKey, bool dark);
    void drawSpriteMixed(const std::function<MapSprite&(bool)>& make, float x, float y, float alpha, bool snap = true);
    ID2D1PathGeometry* placeShape(int place, bool boundary);
    void buildJourneyPaths(Journey& j);
    int mapHit(float x, float y, int* alt = nullptr);
    void mapMouseDown(float x, float y, bool dbl);
    void mapMouseMove(float x, float y);
    void mapMouseUp(float x, float y);
    void mapWheel(float delta);
    bool mapKey(WPARAM vk, bool ctrl, bool shift);
    void buildPlaceDoc();
    void buildJourneysDoc();
    void addPlacesBlock(int vid);
    std::wstring placeName(int place) const;

    void setTradition(Tradition t);
    void rebuildShelf();
    int nextChapter(int ci) const;
    int prevChapter(int ci) const;
    std::vector<uint32_t> orderedCiting(int vid) const;
    int catechismOn(int commandment) const;
    int confRank(uint32_t doc) const;
    void addReadingsBlock(int vid);
    void addReading(const Locus& l, const Reading& r, bool primary, int locus);
    void buildReadingsDoc();
    void buildTodayDoc();
    Date today() const;
    void openOnboarding(bool first);
    void closeOnboarding(bool apply);
    void drawOnboarding();
    bool stepOnboarding(float dt);
    ID2D1Bitmap* emblemSprite(int choice, int layer, bool dark, float size, float& dip);
    void drawEmblem(int choice, int layer, float x, float y, float size, float opacity, float angle = 0, float scale = 1);
    bool onboardingKey(WPARAM vk);
    void onboardingMouse(float x, float y, bool click, bool dbl);

    void drawPopover();
    void wantPopover(Span sp, float x, float y);
    void drawHelp();
    void toast(const std::wstring& text);

    std::wstring versePlain(int translation, int slot);
    void copyText(const std::wstring& text);
    void copyVerses(bool latex);

    void onMouseMove(float x, float y);
    void onClick(float x, float y, bool dbl, bool shift, bool ctrl);
    void onWheel(float delta, bool ctrl);
    void onKey(WPARAM vk, bool ctrl, bool shift, bool alt);
    void onChar(wchar_t ch);
    void script(const std::wstring& line);
};

}
