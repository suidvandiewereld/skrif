#pragma once
#include <windows.h>
#include <d2d1_3.h>
#include <d3d11.h>
#include <dwrite_3.h>
#include <dxgi1_3.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace skrif {

using Microsoft::WRL::ComPtr;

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

Theme lightTheme();
Theme darkTheme();
Theme mixTheme(const Theme& a, const Theme& b, float t);

enum class Face { Body, Greek, Hebrew };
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

class Gfx {
public:
    bool init(const std::wstring& fontDir, std::string& error);
    bool attachWindow(HWND hwnd);
    bool attachOffscreen(int widthDip, int heightDip, float scale);
    void resize();
    void begin(const Color& clear);
    void end();
    bool savePng(const wchar_t* path);

    float width() const { return width_; }
    float height() const { return height_; }
    float scale() const { return scale_; }
    double presentSeconds() const { return present_; }
    void setScale(float s) { scale_ = s; }

    ComPtr<IDWriteTextLayout> layout(std::wstring_view text, const TextStyle& style, float maxWidth);
    void tint(IDWriteTextLayout* layout, uint32_t start, uint32_t length, Role role);
    void setRoles(const Theme& theme);
    Color role(Role r) const { return roles_[int(r)]; }
    void size(IDWriteTextLayout* layout, uint32_t start, uint32_t length, float sz);
    void face(IDWriteTextLayout* layout, uint32_t start, uint32_t length, Face f);
    void spacing(IDWriteTextLayout* layout, uint32_t start, uint32_t length, float tracking);
    float layoutHeight(IDWriteTextLayout* layout);
    float layoutWidth(IDWriteTextLayout* layout);
    std::vector<Rect> rangeRects(IDWriteTextLayout* layout, uint32_t start, uint32_t length);
    int hitTest(IDWriteTextLayout* layout, float x, float y, bool* inside = nullptr);

    void fill(const Rect& r, const Color& c);
    void fillRound(const Rect& r, float radius, const Color& c);
    void stroke(const Rect& r, const Color& c, float width = 1);
    void line(float x1, float y1, float x2, float y2, const Color& c, float width = 1);
    void text(IDWriteTextLayout* layout, float x, float y, const Color& c);
    void label(std::wstring_view text, const TextStyle& style, float x, float y, float maxWidth, const Color& c);
    void pushClip(const Rect& r);
    void popClip();
    void pushOpacity(float opacity, const Rect& bounds);
    void popOpacity();
    void translate(float dx, float dy);
    void resetTransform();
    void pushTransform(const D2D1_MATRIX_3X2_F& m);

    ID2D1RenderTarget* target() { return rt_.Get(); }
    ID2D1Factory1* factory() { return d2d_.Get(); }
    ComPtr<ID2D1Bitmap> bitmap(int w, int h, const void* bgra);
    void drawBitmap(ID2D1Bitmap* b, const Rect& dst, float opacity, const Rect* src = nullptr);
    void aliased(bool on);
    ComPtr<ID2D1PathGeometry> path();
    ComPtr<ID2D1SvgDocument> svg(const std::string& text);
    void drawSvg(ID2D1SvgDocument* doc, float x, float y, float size, float opacity = 1.0f);
    ComPtr<ID2D1Bitmap> svgSprite(const std::string& text, float size, float& dip);
    void fillGeometry(ID2D1Geometry* g, const Color& c);
    void strokeGeometry(ID2D1Geometry* g, const Color& c, float width, ID2D1StrokeStyle* style = nullptr);
    ID2D1StrokeStyle* strokeStyle(bool dashed);
    void disc(float x, float y, float r, const Color& c);
    void ring(float x, float y, float r, const Color& c, float width);
    ComPtr<ID2D1Geometry> outline(IDWriteTextLayout* layout);
    ComPtr<ID2D1Bitmap> sprite(float widthDip, float heightDip, const std::function<void(ID2D1RenderTarget*)>& paint, float& outW, float& outH);
    void drawSprite(ID2D1Bitmap* b, float x, float y, float w, float h, float opacity, bool snap = true);

private:
    ID2D1SolidColorBrush* brush(const Color& c);
    IDWriteTextFormat* format(const TextStyle& style);
    bool createTargetResources();

    ComPtr<ID2D1Factory1> d2d_;
    ComPtr<IDWriteFactory5> dwrite_;
    ComPtr<IWICImagingFactory> wic_;
    ComPtr<IDWriteFontCollection1> fonts_;
    ComPtr<IDWriteFontFallback> fallback_;
    ComPtr<ID3D11Device> d3d_;
    ComPtr<ID2D1Device> device_;
    ComPtr<ID2D1DeviceContext> dc_;
    ComPtr<IDXGISwapChain1> swap_;
    ComPtr<IWICBitmap> wicBitmap_;
    ComPtr<ID2D1RenderTarget> rt_;
    ComPtr<ID2D1SolidColorBrush> brush_;
    ComPtr<ID2D1SolidColorBrush> roleBrush_[int(Role::Count)];
    ComPtr<ID2D1StrokeStyle> round_, dashed_;
    ComPtr<IDWriteRenderingParams3> params_;
    Color roles_[int(Role::Count)];
    std::map<std::wstring, ComPtr<IDWriteTextFormat>> formats_;
    std::vector<D2D1_MATRIX_3X2_F> transforms_;
    HWND hwnd_ = nullptr;
    float width_ = 0, height_ = 0, scale_ = 1;
    float dx_ = 0, dy_ = 0;
    double present_ = 0;
};

std::wstring widen(std::string_view utf8);
std::string narrow(std::wstring_view utf16);

}
