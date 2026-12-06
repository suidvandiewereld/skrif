#include "../gfx.h"
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkData.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "include/core/SkStream.h"
#include "include/core/SkSurface.h"
#include "include/effects/SkDashPathEffect.h"
#include "include/encode/SkPngEncoder.h"
#include "include/gpu/ganesh/GrBackendSurface.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/SkSurfaceGanesh.h"
#include "include/gpu/ganesh/gl/GrGLAssembleInterface.h"
#include "include/gpu/ganesh/gl/GrGLBackendSurface.h"
#include "include/gpu/ganesh/gl/GrGLDirectContext.h"
#include "include/gpu/ganesh/gl/GrGLInterface.h"
#include "include/ports/SkFontMgr_empty.h"
#include "include/ports/SkFontMgr_fontconfig.h"
#include "include/ports/SkFontScanner_FreeType.h"
#include "modules/skparagraph/include/FontCollection.h"
#include "modules/skparagraph/include/Paragraph.h"
#include "modules/skparagraph/include/ParagraphBuilder.h"
#include "modules/skparagraph/include/ParagraphStyle.h"
#include "modules/skparagraph/include/TextStyle.h"
#include "modules/skparagraph/include/TypefaceFontProvider.h"
#include "modules/skunicode/include/SkUnicode_icu.h"
#include "modules/svg/include/SkSVGDOM.h"
#include <SDL.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <sys/resource.h>

namespace para = skia::textlayout;

namespace skrif {

namespace {

constexpr float kFallbackScale = 1.12f;
constexpr float kHebrewScale = 0.76f;
constexpr const char* kBodyFamily = "Geist Serif";
constexpr const char* kGreekFamily = "EB Garamond";
constexpr const char* kHebrewFamily = "Ezra SIL";

struct Override {
    enum Kind { Tint, Size, Family, Spacing };
    Kind kind;
    uint32_t start, length;
    float value;
};

struct GlyphRun {
    SkFont font;
    std::vector<SkGlyphID> glyphs;
    std::vector<SkPoint> positions;
    std::vector<int8_t> roles;
};

struct Row {
    uint32_t start = 0, length = 0;
    float offset = 0, left = 0, width = 0, middle = 0, top = 0, bottom = 0;
};

SkColor4f sk(const Color& c) { return SkColor4f{c.r, c.g, c.b, c.a}; }
SkRect sk(const Rect& r) { return SkRect::MakeXYWH(r.x, r.y, r.w, r.h); }
SkMatrix sk(const Affine& m) { return SkMatrix::MakeAll(m.a, m.c, m.x, m.b, m.d, m.y, 0, 0, 1); }

SkPaint paintOf(const Color& c, bool antialias = true) {
    SkPaint p;
    p.setAntiAlias(antialias);
    p.setColor4f(sk(c), nullptr);
    return p;
}

SkPaint strokeOf(const Color& c, float width, bool antialias = true) {
    SkPaint p = paintOf(c, antialias);
    p.setStyle(SkPaint::kStroke_Style);
    p.setStrokeWidth(width);
    return p;
}

SkPaint roundStroke(const Color& c, float width, bool dashed, bool antialias = true) {
    SkPaint p = strokeOf(c, width, antialias);
    p.setStrokeCap(SkPaint::kRound_Cap);
    p.setStrokeJoin(SkPaint::kRound_Join);
    if (dashed) {
        const SkScalar intervals[] = {0.1f * width, 2.6f * width};
        p.setPathEffect(SkDashPathEffect::Make(SkSpan<const SkScalar>(intervals, 2), 0));
    }
    return p;
}

SkPath pathOf(const PathData& data) {
    SkPathBuilder b;
    b.setFillType(SkPathFillType::kEvenOdd);
    for (const Figure& f : data.figures) {
        b.moveTo(f.start.x, f.start.y);
        for (const Segment& s : f.segments) {
            if (s.curve) b.cubicTo(s.c1.x, s.c1.y, s.c2.x, s.c2.y, s.to.x, s.to.y);
            else b.lineTo(s.to.x, s.to.y);
        }
        if (f.closed) b.close();
    }
    return b.detach();
}

bool isGreek(uint32_t c) { return (c >= 0x0370 && c <= 0x03FF) || (c >= 0x1F00 && c <= 0x1FFF); }
bool isHebrew(uint32_t c) { return (c >= 0x0590 && c <= 0x05FF) || (c >= 0xFB1D && c <= 0xFB4F); }
bool isMark(uint32_t c) { return c >= 0x0300 && c <= 0x036F; }

class SkiaTileRaster : public TileRaster {
public:
    SkiaTileRaster(int size, size_t shapes) : size_(size), paths_(shapes), built_(shapes, false) {}
    bool begin(uint32_t* pixels, const Affine& world) override {
        SkImageInfo info = SkImageInfo::Make(size_, size_, kBGRA_8888_SkColorType, kPremul_SkAlphaType);
        surface_ = SkSurfaces::WrapPixels(info, pixels, size_t(size_) * 4);
        if (!surface_) return false;
        surface_->getCanvas()->concat(sk(world));
        return true;
    }
    void fill(size_t id, const PathData& path, const Color& c) override { surface_->getCanvas()->drawPath(cached(id, path), paintOf(c)); }
    void stroke(size_t id, const PathData& path, const Color& c, float width) override { surface_->getCanvas()->drawPath(cached(id, path), roundStroke(c, width, false)); }
    bool end(uint32_t*) override {
        surface_.reset();
        return true;
    }

private:
    const SkPath& cached(size_t id, const PathData& path) {
        if (!built_[id]) {
            paths_[id] = pathOf(path);
            built_[id] = true;
        }
        return paths_[id];
    }
    int size_;
    std::vector<SkPath> paths_;
    std::vector<bool> built_;
    sk_sp<SkSurface> surface_;
};

}

struct TextLayout {
    std::wstring text;
    TextStyle style;
    float maxWidth = 0;
    std::vector<Override> overrides;
    bool dirty = true;
    std::unique_ptr<para::Paragraph> paragraph;
    std::vector<uint32_t> toUnit;
    std::vector<Row> rows;
    std::vector<GlyphRun> runs;
    float lineHeight = 0, width = 0;

    uint32_t unit(uint32_t index) const { return toUnit[std::min<size_t>(index, toUnit.size() - 1)]; }
    uint32_t index(size_t unit) const { return uint32_t(std::lower_bound(toUnit.begin(), toUnit.end(), uint32_t(unit)) - toUnit.begin()); }
};

struct Image {
    sk_sp<SkImage> image;
};

struct Shape {
    SkPath path;
};

std::unique_ptr<TileRaster> TileRaster::make(int size, size_t shapes) { return std::make_unique<SkiaTileRaster>(size, shapes); }

void TileRaster::enterThread() { setpriority(PRIO_PROCESS, 0, 5); }

void TileRaster::leaveThread() {}

struct Gfx::Impl {
    void build(TextLayout& l);
    std::vector<SkRect> boxes(TextLayout& l, uint32_t start, uint32_t end, std::vector<int>& rows);
    void ensure(const Layout& l) {
        if (l->dirty) build(*l);
    }

    sk_sp<para::FontCollection> fonts;
    sk_sp<SkUnicode> unicode;
    sk_sp<SkFontMgr> files, system;
    sk_sp<GrDirectContext> context;
    sk_sp<const GrGLInterface> gl;
    sk_sp<SkSurface> surface;
    SDL_Window* window = nullptr;
    SDL_GLContext glContext = nullptr;
    SkCanvas* canvas = nullptr;
    std::vector<int> transforms, layers;
    Color roles[int(Role::Count)];
    float width = 0, height = 0, scale = 1;
    double present = 0;
    bool antialias = true;
};

Gfx::Gfx() : p_(std::make_unique<Impl>()) {}
Gfx::~Gfx() = default;

float Gfx::width() const { return p_->width; }
float Gfx::height() const { return p_->height; }
float Gfx::scale() const { return p_->scale; }
double Gfx::presentSeconds() const { return p_->present; }
void Gfx::setScale(float s) { p_->scale = s; }
void Gfx::classic(bool) {}
void Gfx::dialog(bool) {}
Color Gfx::role(Role r) const { return p_->roles[int(r)]; }

bool Gfx::init(const std::wstring& fontDir, std::string& error) {
    Impl& m = *p_;
    m.files = SkFontMgr_New_Custom_Empty();
    auto provider = sk_make_sp<para::TypefaceFontProvider>();
    for (const char* name : {"GeistSerif-Regular.ttf", "EBGaramond-Regular.otf", "EzraSIL-Regular.ttf"}) {
        std::string path = narrow(fontDir) + "/" + name;
        sk_sp<SkTypeface> face = m.files->makeFromFile(path.c_str());
        if (!face) { error = "The fonts folder beside the program is missing " + std::string(name) + "."; return false; }
        provider->registerTypeface(face);
    }
    m.system = SkFontMgr_New_FontConfig(nullptr, SkFontScanner_Make_FreeType());
    m.fonts = sk_make_sp<para::FontCollection>();
    m.fonts->setAssetFontManager(provider);
    m.fonts->setDefaultFontManager(m.system);
    m.fonts->enableFontFallback();
    m.unicode = SkUnicodes::ICU::Make();
    if (!m.unicode) { error = "Text shaping could not start."; return false; }
    return true;
}

bool Gfx::attachWindow(void* window) {
    Impl& m = *p_;
    m.window = static_cast<SDL_Window*>(window);
    m.glContext = SDL_GL_CreateContext(m.window);
    if (!m.glContext) return false;
    SDL_GL_MakeCurrent(m.window, m.glContext);
    SDL_GL_SetSwapInterval(1);
    m.gl = GrGLMakeAssembledInterface(nullptr, [](void*, const char name[]) { return reinterpret_cast<GrGLFuncPtr>(SDL_GL_GetProcAddress(name)); });
    if (!m.gl) return false;
    m.context = GrDirectContexts::MakeGL(m.gl);
    if (!m.context) return false;
    m.context->setResourceCacheLimit(size_t(512) << 20);
    resize();
    return m.surface != nullptr;
}

void Gfx::resize() {
    Impl& m = *p_;
    if (!m.context) return;
    int w = 0, h = 0, samples = 0, stencil = 0;
    SDL_GL_GetDrawableSize(m.window, &w, &h);
    SDL_GL_GetAttribute(SDL_GL_MULTISAMPLESAMPLES, &samples);
    SDL_GL_GetAttribute(SDL_GL_STENCIL_SIZE, &stencil);
    m.width = float(w) / m.scale;
    m.height = float(h) / m.scale;
    m.surface.reset();
    GrGLFramebufferInfo info;
    info.fFBOID = 0;
    info.fFormat = 0x8058;
    GrBackendRenderTarget target = GrBackendRenderTargets::MakeGL(w, h, samples, stencil, info);
    m.surface = SkSurfaces::WrapBackendRenderTarget(m.context.get(), target, kBottomLeft_GrSurfaceOrigin, kRGBA_8888_SkColorType, nullptr, nullptr);
}

bool Gfx::attachOffscreen(int widthDip, int heightDip, float scale) {
    Impl& m = *p_;
    m.scale = scale;
    m.width = float(widthDip);
    m.height = float(heightDip);
    int w = int(std::lround(widthDip * scale)), h = int(std::lround(heightDip * scale));
    m.surface = SkSurfaces::Raster(SkImageInfo::Make(w, h, kBGRA_8888_SkColorType, kPremul_SkAlphaType));
    return m.surface != nullptr;
}

void Gfx::begin(const Color& clear) {
    Impl& m = *p_;
    m.canvas = m.surface->getCanvas();
    m.canvas->restoreToCount(1);
    m.canvas->resetMatrix();
    m.canvas->clear(sk(clear));
    m.canvas->save();
    m.canvas->scale(m.scale, m.scale);
    m.transforms.clear();
    m.layers.clear();
    m.antialias = true;
}

void Gfx::end() {
    Impl& m = *p_;
    m.canvas->restoreToCount(1);
    auto a = std::chrono::steady_clock::now();
    if (m.context) {
        m.context->flushAndSubmit(m.surface.get());
        SDL_GL_SwapWindow(m.window);
    }
    m.present = std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count();
}

bool Gfx::savePng(const std::wstring& path) {
    Impl& m = *p_;
    if (!m.surface) return false;
    SkBitmap bitmap;
    bitmap.allocPixels(m.surface->imageInfo());
    if (!m.surface->readPixels(bitmap, 0, 0)) return false;
    SkFILEWStream stream(narrow(path).c_str());
    return stream.isValid() && SkPngEncoder::Encode(&stream, bitmap.pixmap(), SkPngEncoder::Options());
}

void Gfx::Impl::build(TextLayout& l) {
    l.dirty = false;
    l.rows.clear();
    l.runs.clear();
    size_t n = l.text.size();
    const TextStyle& base = l.style;
    std::vector<Face> faces(n, base.face);
    std::vector<float> sizes(n, base.size), tracking(n, base.tracking);
    std::vector<int8_t> role(n, -1);
    for (const Override& o : l.overrides) {
        size_t end = std::min<size_t>(n, size_t(o.start) + o.length);
        for (size_t i = o.start; i < end; ++i) {
            if (o.kind == Override::Tint) role[i] = int8_t(o.value);
            else if (o.kind == Override::Size) sizes[i] = o.value;
            else if (o.kind == Override::Family) faces[i] = Face(int(o.value));
            else tracking[i] = o.value;
        }
    }

    std::string utf8;
    std::vector<uint32_t> byteChar;
    l.toUnit.assign(n + 1, 0);
    uint32_t units = 0;
    std::vector<const char*> family(n, kBodyFamily);
    std::vector<float> drawn = sizes;
    for (size_t i = 0; i < n; ++i) {
        uint32_t c = uint32_t(l.text[i]);
        if (faces[i] == Face::Greek) family[i] = kGreekFamily;
        else if (faces[i] == Face::Hebrew) family[i] = kHebrewFamily;
        else if (isGreek(c)) { family[i] = kGreekFamily; drawn[i] *= kFallbackScale; }
        else if (isHebrew(c)) { family[i] = kHebrewFamily; drawn[i] *= kFallbackScale; }
        else if (isMark(c) && i > 0) { family[i] = family[i - 1]; drawn[i] = drawn[i - 1]; }
        if (family[i] == kHebrewFamily && !(isMark(c) && i > 0)) drawn[i] *= kHebrewScale;
        l.toUnit[i] = units;
        units += c >= 0x10000 ? 2 : 1;
        std::string bytes = narrow(std::wstring_view(&l.text[i], 1));
        utf8 += bytes;
        byteChar.insert(byteChar.end(), bytes.size(), uint32_t(i));
    }
    l.toUnit[n] = units;
    byteChar.push_back(uint32_t(n));

    auto textStyle = [&](const char* name, float size, float spacing) {
        para::TextStyle ts;
        ts.setFontFamilies({SkString(name), SkString(kGreekFamily), SkString(kHebrewFamily)});
        ts.setFontSize(size);
        ts.setLetterSpacing(spacing);
        ts.setFontHinting(SkFontHinting::kNone);
        ts.setSubpixel(true);
        ts.setFontEdging(SkFont::Edging::kAntiAlias);
        ts.setColor(SK_ColorBLACK);
        return ts;
    };
    const char* baseFamily = base.face == Face::Greek ? kGreekFamily : base.face == Face::Hebrew ? kHebrewFamily : kBodyFamily;
    para::ParagraphStyle ps;
    ps.setTextDirection(base.rtl ? para::TextDirection::kRtl : para::TextDirection::kLtr);
    ps.setTextAlign(para::TextAlign::kLeft);
    ps.setTextStyle(textStyle(baseFamily, base.size, base.tracking));
    ps.turnHintingOff();
    ps.setApplyRoundingHack(false);
    ps.setReplaceTabCharacters(true);
    auto builder = para::ParagraphBuilder::make(ps, fonts, unicode);
    size_t byte = 0;
    for (size_t i = 0; i < n;) {
        size_t j = i;
        size_t bytes = 0;
        while (j < n && family[j] == family[i] && drawn[j] == drawn[i] && tracking[j] == tracking[i]) {
            while (byte + bytes < utf8.size() && byteChar[byte + bytes] == j) ++bytes;
            ++j;
        }
        builder->pushStyle(textStyle(family[i], drawn[i], tracking[i]));
        builder->addText(utf8.data() + byte, bytes);
        builder->pop();
        byte += bytes;
        i = j;
    }
    l.paragraph = builder->Build();
    float limit = base.nowrap ? 1.0e6f : l.maxWidth;
    l.paragraph->layout(limit);

    l.lineHeight = base.size * base.leading;
    float baseline = l.lineHeight * 0.5f + base.size * 0.34f;
    std::vector<para::LineMetrics> metrics;
    l.paragraph->getLineMetrics(metrics);
    l.width = 0;
    for (const para::LineMetrics& lm : metrics) {
        Row row;
        row.start = l.index(lm.fStartIndex);
        row.length = l.index(std::max(lm.fEndIndex, lm.fStartIndex)) - row.start;
        row.left = float(lm.fLeft);
        row.width = float(lm.fWidth);
        row.top = float(lm.fBaseline - lm.fAscent);
        row.bottom = float(lm.fBaseline + lm.fDescent);
        row.middle = (row.top + row.bottom) * 0.5f;
        bool right = base.right != base.rtl && !base.center;
        if (base.center) row.offset = (l.maxWidth - row.width) * 0.5f - row.left;
        else if (right) row.offset = l.maxWidth - row.width - row.left;
        float full = row.width;
        uint32_t end = row.start + row.length;
        uint32_t tail = end;
        while (tail > row.start && l.text[tail - 1] == L' ') --tail;
        if (tail < end)
            for (const para::TextBox& b : l.paragraph->getRectsForRange(l.unit(tail), l.unit(end), para::RectHeightStyle::kTight, para::RectWidthStyle::kTight)) full += b.rect.width();
        l.width = std::max(l.width, full);
        l.rows.push_back(row);
    }
    if (n == 0 && l.rows.empty()) l.rows.push_back(Row{});

    l.paragraph->visit([&](int line, const para::Paragraph::VisitorInfo* info) {
        if (!info || info->count <= 0 || line < 0 || line >= int(l.rows.size())) return;
        GlyphRun run;
        run.font = info->font;
        run.font.setSubpixel(true);
        run.font.setLinearMetrics(true);
        run.font.setBaselineSnap(false);
        run.font.setHinting(SkFontHinting::kNone);
        run.font.setEdging(SkFont::Edging::kAntiAlias);
        float y = float(line) * l.lineHeight + baseline;
        for (int g = 0; g < info->count; ++g) {
            run.glyphs.push_back(info->glyphs[g]);
            run.positions.push_back(SkPoint{info->origin.x() + info->positions[g].x() + l.rows[line].offset, y + info->positions[g].y()});
            uint32_t at = byteChar[std::min<size_t>(info->utf8Starts[g], byteChar.size() - 1)];
            run.roles.push_back(at < n ? role[at] : int8_t(-1));
        }
        l.runs.push_back(std::move(run));
    });
}

Layout Gfx::layout(std::wstring_view text, const TextStyle& style, float maxWidth) {
    auto l = std::make_shared<TextLayout>();
    l->text.assign(text);
    l->style = style;
    l->maxWidth = maxWidth > 1 ? maxWidth : 1;
    return l;
}

void Gfx::tint(const Layout& layout, uint32_t start, uint32_t length, Role role) {
    if (!layout || !length) return;
    layout->overrides.push_back(Override{Override::Tint, start, length, float(int(role))});
    layout->dirty = true;
}

void Gfx::setRoles(const Theme& t) {
    p_->roles[int(Role::Ink)] = t.ink;
    p_->roles[int(Role::Soft)] = t.soft;
    p_->roles[int(Role::Dim)] = mix(t.ink, t.paper, 0.42f);
    p_->roles[int(Role::Faint)] = t.faint;
    p_->roles[int(Role::Rubric)] = t.rubric;
}

void Gfx::size(const Layout& layout, uint32_t start, uint32_t length, float sz) {
    if (!layout || !length) return;
    layout->overrides.push_back(Override{Override::Size, start, length, sz});
    layout->dirty = true;
}

void Gfx::face(const Layout& layout, uint32_t start, uint32_t length, Face f) {
    if (!layout || !length) return;
    layout->overrides.push_back(Override{Override::Family, start, length, float(int(f))});
    layout->dirty = true;
}

void Gfx::spacing(const Layout& layout, uint32_t start, uint32_t length, float tracking) {
    if (!layout || !length) return;
    layout->overrides.push_back(Override{Override::Spacing, start, length, tracking});
    layout->dirty = true;
}

float Gfx::layoutHeight(const Layout& layout) {
    if (!layout) return 0;
    p_->ensure(layout);
    return float(layout->rows.size()) * layout->lineHeight;
}

float Gfx::layoutWidth(const Layout& layout) {
    if (!layout) return 0;
    p_->ensure(layout);
    return layout->width;
}

std::vector<SkRect> Gfx::Impl::boxes(TextLayout& l, uint32_t start, uint32_t end, std::vector<int>& rows) {
    std::vector<SkRect> out;
    for (const para::TextBox& b : l.paragraph->getRectsForRange(l.unit(start), l.unit(end), para::RectHeightStyle::kMax, para::RectWidthStyle::kTight)) {
        float middle = b.rect.centerY();
        int best = 0;
        float distance = 1.0e9f;
        for (int i = 0; i < int(l.rows.size()); ++i) {
            float d = std::fabs(l.rows[i].middle - middle);
            if (d < distance) { distance = d; best = i; }
        }
        SkRect r = SkRect::MakeXYWH(b.rect.left() + l.rows[best].offset, float(best) * l.lineHeight, b.rect.width(), l.lineHeight);
        if (!out.empty() && rows.back() == best && std::fabs(out.back().right() - r.left()) < 0.6f) out.back().fRight = r.right();
        else if (!out.empty() && rows.back() == best && std::fabs(out.back().left() - r.right()) < 0.6f) out.back().fLeft = r.left();
        else {
            out.push_back(r);
            rows.push_back(best);
        }
    }
    return out;
}

std::vector<Rect> Gfx::rangeRects(const Layout& layout, uint32_t start, uint32_t length) {
    std::vector<Rect> out;
    if (!layout || !length) return out;
    p_->ensure(layout);
    std::vector<int> rows;
    for (const SkRect& r : p_->boxes(*layout, start, start + length, rows)) out.push_back(Rect{r.x(), r.y(), r.width(), r.height()});
    return out;
}

TextHit Gfx::hit(const Layout& layout, float x, float y) {
    if (!layout) return TextHit{};
    p_->ensure(layout);
    TextLayout& l = *layout;
    if (l.rows.empty()) return TextHit{};
    int at = std::clamp(int(std::floor(y / l.lineHeight)), 0, int(l.rows.size()) - 1);
    const Row& row = l.rows[at];
    float local = x - row.offset;
    TextHit hit;
    hit.inside = y >= 0 && y < float(l.rows.size()) * l.lineHeight && local >= row.left && local < row.left + row.width;
    if (!row.length) {
        hit.position = int(row.start);
        hit.inside = false;
        return hit;
    }
    para::PositionWithAffinity p = l.paragraph->getGlyphPositionAtCoordinate(local, row.middle);
    int unit = p.position;
    if (p.affinity == para::Affinity::kUpstream && unit > 0) {
        hit.position = int(l.index(size_t(unit - 1)));
        hit.trailing = true;
    } else {
        hit.position = int(l.index(size_t(unit)));
    }
    int last = int(row.start + row.length) - 1;
    if (hit.position > last) {
        hit.position = last;
        hit.trailing = true;
    }
    hit.position = std::max(hit.position, int(row.start));
    return hit;
}

Caret Gfx::caret(const Layout& layout, uint32_t position) {
    if (!layout) return Caret{};
    p_->ensure(layout);
    TextLayout& l = *layout;
    if (l.rows.empty()) return Caret{};
    int at = 0;
    while (at + 1 < int(l.rows.size()) && l.rows[at + 1].start <= position) ++at;
    const Row& row = l.rows[at];
    Caret c{row.offset + (l.style.rtl ? row.left + row.width : row.left), float(at) * l.lineHeight, l.lineHeight};
    if (!row.length) return c;
    bool past = position >= row.start + row.length;
    uint32_t target = past ? row.start + row.length - 1 : position;
    std::vector<int> rows;
    std::vector<SkRect> found = p_->boxes(l, target, target + 1, rows);
    if (!found.empty()) c.x = past != l.style.rtl ? found.front().right() : found.front().left();
    return c;
}

std::vector<LineRange> Gfx::lines(const Layout& layout) {
    std::vector<LineRange> out;
    if (!layout) return out;
    p_->ensure(layout);
    for (const Row& r : layout->rows) out.push_back(LineRange{r.start, r.length});
    return out;
}

void Gfx::fill(const Rect& r, const Color& c) {
    if (c.a <= 0 || r.w <= 0 || r.h <= 0) return;
    p_->canvas->drawRect(sk(r), paintOf(c, p_->antialias));
}

void Gfx::fillRound(const Rect& r, float radius, const Color& c) {
    if (c.a <= 0 || r.w <= 0 || r.h <= 0) return;
    p_->canvas->drawRRect(SkRRect::MakeRectXY(sk(r), radius, radius), paintOf(c, p_->antialias));
}

void Gfx::stroke(const Rect& r, const Color& c, float width) {
    if (c.a <= 0) return;
    p_->canvas->drawRect(SkRect::MakeLTRB(r.x + 0.5f, r.y + 0.5f, r.x + r.w - 0.5f, r.y + r.h - 0.5f), strokeOf(c, width, p_->antialias));
}

void Gfx::line(float x1, float y1, float x2, float y2, const Color& c, float width) {
    if (c.a <= 0) return;
    p_->canvas->drawLine(x1, y1, x2, y2, strokeOf(c, width, p_->antialias));
}

void Gfx::text(const Layout& layout, float x, float y, const Color& c) {
    if (!layout || c.a <= 0) return;
    p_->ensure(layout);
    for (const GlyphRun& run : layout->runs) {
        size_t i = 0;
        while (i < run.glyphs.size()) {
            size_t j = i + 1;
            while (j < run.glyphs.size() && run.roles[j] == run.roles[i]) ++j;
            Color ink = run.roles[i] < 0 ? c : p_->roles[run.roles[i]];
            p_->canvas->drawGlyphs(SkSpan<const SkGlyphID>(run.glyphs.data() + i, j - i), SkSpan<const SkPoint>(run.positions.data() + i, j - i), SkPoint{x, y}, run.font, paintOf(ink));
            i = j;
        }
    }
}

void Gfx::pushClip(const Rect& r) {
    p_->canvas->save();
    p_->canvas->clipRect(sk(r), false);
}

void Gfx::popClip() { p_->canvas->restore(); }

void Gfx::pushOpacity(float opacity, const Rect& bounds) {
    p_->layers.push_back(p_->canvas->save());
    SkRect r = sk(bounds);
    p_->canvas->clipRect(r, false);
    p_->canvas->saveLayerAlphaf(&r, std::clamp(opacity, 0.0f, 1.0f));
}

void Gfx::popOpacity() {
    if (p_->layers.empty()) return;
    p_->canvas->restoreToCount(p_->layers.back());
    p_->layers.pop_back();
}

void Gfx::translate(float dx, float dy) { pushTransform(Affine::translate(dx, dy)); }

void Gfx::resetTransform() {
    if (p_->transforms.empty()) return;
    p_->canvas->restoreToCount(p_->transforms.back());
    p_->transforms.pop_back();
}

void Gfx::pushTransform(const Affine& m) {
    p_->transforms.push_back(p_->canvas->save());
    p_->canvas->concat(sk(m));
}

Bitmap Gfx::bitmap(int w, int h, const void* bgra) {
    SkImageInfo info = SkImageInfo::Make(w, h, kBGRA_8888_SkColorType, kPremul_SkAlphaType);
    auto out = std::make_shared<Image>();
    out->image = SkImages::RasterFromData(info, SkData::MakeWithCopy(bgra, size_t(w) * h * 4), size_t(w) * 4);
    return out->image ? out : nullptr;
}

void Gfx::drawBitmap(const Bitmap& b, const Rect& dst, float opacity, const Rect* src) {
    if (!b || opacity <= 0) return;
    SkRect from = src ? sk(*src) : SkRect::MakeIWH(b->image->width(), b->image->height());
    SkPaint paint;
    paint.setAntiAlias(p_->antialias);
    paint.setAlphaf(std::min(1.0f, opacity));
    p_->canvas->drawImageRect(b->image.get(), from, sk(dst), SkSamplingOptions(SkCubicResampler::CatmullRom()), &paint, SkCanvas::kFast_SrcRectConstraint);
}

void Gfx::aliased(bool on) { p_->antialias = !on; }

Geometry Gfx::geometry(const PathData& path) {
    auto out = std::make_shared<Shape>();
    out->path = pathOf(path);
    return out;
}

Geometry Gfx::transformed(const Geometry& g, const Affine& m) {
    if (!g) return nullptr;
    auto out = std::make_shared<Shape>();
    out->path = g->path.makeTransform(sk(m));
    return out;
}

Bitmap Gfx::svgSprite(const std::string& text, float size, float& dip) {
    SkMemoryStream stream(text.data(), text.size(), false);
    sk_sp<SkSVGDOM> dom = SkSVGDOM::Builder().setFontManager(p_->system).make(stream);
    if (!dom) return nullptr;
    float w = 0, h = 0;
    Bitmap b = sprite(size, size, [&] {
        dom->setContainerSize(SkSize::Make(size, size));
        dom->render(p_->canvas);
    }, w, h);
    dip = w;
    return b;
}

void Gfx::fillGeometry(const Geometry& g, const Color& c) {
    if (g && c.a > 0) p_->canvas->drawPath(g->path, paintOf(c, p_->antialias));
}

void Gfx::strokeGeometry(const Geometry& g, const Color& c, float width, bool dashed) {
    if (g && c.a > 0) p_->canvas->drawPath(g->path, roundStroke(c, width, dashed, p_->antialias));
}

void Gfx::disc(float x, float y, float r, const Color& c) {
    if (c.a > 0) p_->canvas->drawCircle(x, y, r, paintOf(c, p_->antialias));
}

void Gfx::ring(float x, float y, float r, const Color& c, float width) {
    if (c.a > 0) p_->canvas->drawCircle(x, y, r, strokeOf(c, width, p_->antialias));
}

Geometry Gfx::outline(const Layout& layout) {
    if (!layout) return nullptr;
    p_->ensure(layout);
    SkPathBuilder all;
    bool any = false;
    for (const GlyphRun& run : layout->runs)
        for (size_t i = 0; i < run.glyphs.size(); ++i)
            if (std::optional<SkPath> glyph = run.font.getPath(run.glyphs[i])) {
                if (glyph->isEmpty()) continue;
                all.addPath(*glyph, run.positions[i].x(), run.positions[i].y());
                any = true;
            }
    if (!any) return nullptr;
    auto out = std::make_shared<Shape>();
    out->path = all.detach();
    return out;
}

Bitmap Gfx::sprite(float widthDip, float heightDip, const std::function<void()>& paint, float& outW, float& outH) {
    Impl& m = *p_;
    int pw = int(std::max(1.0f, std::ceil(widthDip * m.scale))), ph = int(std::max(1.0f, std::ceil(heightDip * m.scale)));
    SkImageInfo info = SkImageInfo::Make(pw, ph, kRGBA_8888_SkColorType, kPremul_SkAlphaType);
    sk_sp<SkSurface> target = m.context ? SkSurfaces::RenderTarget(m.context.get(), skgpu::Budgeted::kYes, info) : SkSurfaces::Raster(info);
    if (!target) return nullptr;
    SkCanvas* outer = m.canvas;
    std::vector<int> transforms, layers;
    transforms.swap(m.transforms);
    layers.swap(m.layers);
    bool antialias = m.antialias;
    m.antialias = true;
    m.canvas = target->getCanvas();
    m.canvas->clear(SK_ColorTRANSPARENT);
    m.canvas->scale(m.scale, m.scale);
    paint();
    m.canvas = outer;
    m.antialias = antialias;
    transforms.swap(m.transforms);
    layers.swap(m.layers);
    auto out = std::make_shared<Image>();
    out->image = target->makeImageSnapshot();
    if (!out->image) return nullptr;
    outW = float(pw) / m.scale;
    outH = float(ph) / m.scale;
    return out;
}

void Gfx::drawSprite(const Bitmap& b, float x, float y, float w, float h, float opacity, bool snap) {
    if (!b || opacity <= 0.003f) return;
    float s = p_->scale;
    if (snap) {
        x = std::round(x * s) / s;
        y = std::round(y * s) / s;
    }
    SkPaint paint;
    paint.setAlphaf(std::min(1.0f, opacity));
    p_->canvas->drawImageRect(b->image.get(), SkRect::MakeXYWH(x, y, w, h), SkSamplingOptions(SkFilterMode::kLinear), &paint);
}

}
