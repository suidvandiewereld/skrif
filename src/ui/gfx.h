#pragma once
#include "../core/platform.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace skrif {

struct Color {
    float r = 0, g = 0, b = 0, a = 1;
    Color with(float alpha) const { return Color{r, g, b, a * alpha}; }
};

inline Color rgb(int r, int g, int b, float a = 1.0f) { return Color{r / 255.0f, g / 255.0f, b / 255.0f, a}; }
inline Color mix(const Color& x, const Color& y, float t) {
    return Color{x.r + (y.r - x.r) * t, x.g + (y.g - x.g) * t, x.b + (y.b - x.b) * t, x.a + (y.a - x.a) * t};
}

struct Theme {
    Color paper, raised, ink, soft, faint, rule, rubric, wash, mark;
};

void setClassicPalette(bool on);
Theme lightTheme();
Theme darkTheme();
Theme mixTheme(const Theme& a, const Theme& b, float t);

enum class Face { Body, Greek, Hebrew, Ui };
enum class Role { Ink, Soft, Dim, Faint, Rubric, Count };

struct TextStyle {
    Face face = Face::Body;
    float size = 16;
    float leading = 1.45f;
    bool rtl = false;
    bool center = false;
    bool right = false;
    bool nowrap = false;
    float tracking = 0;
};

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool has(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    float r() const { return x + w; }
    float b() const { return y + h; }
};

struct Point {
    float x = 0, y = 0;
};

struct Affine {
    float a = 1, b = 0, c = 0, d = 1, x = 0, y = 0;
    static Affine translate(float dx, float dy) { return Affine{1, 0, 0, 1, dx, dy}; }
    static Affine scale(float s, Point at) { return Affine{s, 0, 0, s, at.x * (1 - s), at.y * (1 - s)}; }
    static Affine rotate(float degrees, Point at);
};

Affine operator*(const Affine& first, const Affine& then);

struct Segment {
    Point c1, c2, to;
    bool curve = false;
};

struct Figure {
    Point start;
    bool filled = false, closed = false;
    std::vector<Segment> segments;
};

struct PathData {
    std::vector<Figure> figures;
    void begin(float x, float y, bool filled) { figures.push_back(Figure{Point{x, y}, filled, false, {}}); }
    void line(float x, float y) { figures.back().segments.push_back(Segment{{}, {}, Point{x, y}, false}); }
    void cubic(Point c1, Point c2, Point to) { figures.back().segments.push_back(Segment{c1, c2, to, true}); }
    void end(bool closed) { figures.back().closed = closed; }
};

struct TextLayout;
struct Image;
struct Shape;
using Layout = std::shared_ptr<TextLayout>;
using Bitmap = std::shared_ptr<Image>;
using Geometry = std::shared_ptr<Shape>;

struct Caret {
    float x = 0, y = 0, h = 0;
};

struct TextHit {
    int position = -1;
    bool trailing = false;
    bool inside = false;
};

struct LineRange {
    uint32_t start = 0, length = 0;
};

class Gfx {
public:
    Gfx();
    ~Gfx();
    bool init(const std::wstring& fontDir, std::string& error);
    bool attachWindow(void* window);
    bool attachOffscreen(int widthDip, int heightDip, float scale);
    void resize();
    void begin(const Color& clear);
    void end();
    bool savePng(const std::wstring& path);

    float width() const;
    float height() const;
    float scale() const;
    double presentSeconds() const;
    void setScale(float s);
    void classic(bool on);
    void dialog(bool on);

    Layout layout(std::wstring_view text, const TextStyle& style, float maxWidth);
    void tint(const Layout& layout, uint32_t start, uint32_t length, Role role);
    void setRoles(const Theme& theme);
    Color role(Role r) const;
    void size(const Layout& layout, uint32_t start, uint32_t length, float sz);
    void face(const Layout& layout, uint32_t start, uint32_t length, Face f);
    void spacing(const Layout& layout, uint32_t start, uint32_t length, float tracking);
    float layoutHeight(const Layout& layout);
    float layoutWidth(const Layout& layout);
    std::vector<Rect> rangeRects(const Layout& layout, uint32_t start, uint32_t length);
    TextHit hit(const Layout& layout, float x, float y);
    int hitTest(const Layout& layout, float x, float y, bool* inside = nullptr);
    Caret caret(const Layout& layout, uint32_t position);
    std::vector<LineRange> lines(const Layout& layout);

    void fill(const Rect& r, const Color& c);
    void fillRound(const Rect& r, float radius, const Color& c);
    void stroke(const Rect& r, const Color& c, float width = 1);
    void line(float x1, float y1, float x2, float y2, const Color& c, float width = 1);
    void text(const Layout& layout, float x, float y, const Color& c);
    void label(std::wstring_view text, const TextStyle& style, float x, float y, float maxWidth, const Color& c);
    void pushClip(const Rect& r);
    void popClip();
    void pushOpacity(float opacity, const Rect& bounds);
    void popOpacity();
    void translate(float dx, float dy);
    void resetTransform();
    void pushTransform(const Affine& m);

    Bitmap bitmap(int w, int h, const void* bgra);
    void drawBitmap(const Bitmap& b, const Rect& dst, float opacity, const Rect* src = nullptr);
    void aliased(bool on);
    Geometry geometry(const PathData& path);
    Geometry transformed(const Geometry& g, const Affine& m);
    Bitmap svgSprite(const std::string& text, float size, float& dip);
    void fillGeometry(const Geometry& g, const Color& c);
    void strokeGeometry(const Geometry& g, const Color& c, float width, bool dashed = false);
    void disc(float x, float y, float r, const Color& c);
    void ring(float x, float y, float r, const Color& c, float width);
    Geometry outline(const Layout& layout);
    Bitmap sprite(float widthDip, float heightDip, const std::function<void()>& paint, float& outW, float& outH);
    void drawSprite(const Bitmap& b, float x, float y, float w, float h, float opacity, bool snap = true);

private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};

class TileRaster {
public:
    static std::unique_ptr<TileRaster> make(int size, size_t shapes);
    static void enterThread();
    static void leaveThread();
    virtual ~TileRaster() = default;
    virtual bool begin(uint32_t* pixels, const Affine& world) = 0;
    virtual void fill(size_t id, const PathData& path, const Color& c) = 0;
    virtual void stroke(size_t id, const PathData& path, const Color& c, float width) = 0;
    virtual bool end(uint32_t* pixels) = 0;
};

}
