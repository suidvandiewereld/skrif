#include "gfx.h"
#include <shlwapi.h>
#include <algorithm>
#include <cmath>
#pragma comment(lib, "shlwapi.lib")

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace skrif {

Theme lightTheme() {
    Theme t;
    t.paper = rgb(246, 242, 234);
    t.raised = rgb(238, 232, 221);
    t.ink = rgb(26, 23, 20);
    t.soft = rgb(72, 64, 57);
    t.faint = rgb(124, 113, 103);
    t.rule = rgb(214, 205, 190);
    t.rubric = rgb(139, 30, 22);
    t.wash = rgb(139, 30, 22, 0.09f);
    t.mark = rgb(196, 148, 42, 0.30f);
    return t;
}

Theme darkTheme() {
    Theme t;
    t.paper = rgb(17, 15, 13);
    t.raised = rgb(25, 22, 19);
    t.ink = rgb(229, 221, 208);
    t.soft = rgb(184, 174, 160);
    t.faint = rgb(128, 118, 106);
    t.rule = rgb(48, 42, 36);
    t.rubric = rgb(204, 78, 62);
    t.wash = rgb(204, 78, 62, 0.14f);
    t.mark = rgb(214, 168, 60, 0.26f);
    return t;
}

Theme mixTheme(const Theme& a, const Theme& b, float t) {
    Theme r;
    r.paper = mix(a.paper, b.paper, t);
    r.raised = mix(a.raised, b.raised, t);
    r.ink = mix(a.ink, b.ink, t);
    r.soft = mix(a.soft, b.soft, t);
    r.faint = mix(a.faint, b.faint, t);
    r.rule = mix(a.rule, b.rule, t);
    r.rubric = mix(a.rubric, b.rubric, t);
    r.wash = mix(a.wash, b.wash, t);
    r.mark = mix(a.mark, b.mark, t);
    return r;
}

std::wstring widen(std::string_view s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

std::string narrow(std::wstring_view w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

static D2D1_COLOR_F d2(const Color& c) { return D2D1::ColorF(c.r, c.g, c.b, c.a); }
static D2D1_RECT_F d2(const Rect& r) { return D2D1::RectF(r.x, r.y, r.x + r.w, r.y + r.h); }

bool Gfx::init(const std::wstring& fontDir, std::string& error) {
    D2D1_FACTORY_OPTIONS opts{};
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &opts, reinterpret_cast<void**>(d2d_.GetAddressOf())))) { error = "Direct2D is not available."; return false; }
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory5), reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf())))) { error = "DirectWrite is not available."; return false; }
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic_)))) { error = "The imaging component is not available."; return false; }

    ComPtr<IDWriteFontSetBuilder1> builder;
    if (FAILED(dwrite_->CreateFontSetBuilder(&builder))) { error = "Fonts could not be loaded."; return false; }
    int loaded = 0;
    for (const wchar_t* name : {L"GeistSerif-Regular.ttf", L"EBGaramond-Regular.otf"}) {
        std::wstring path = fontDir + L"\\" + name;
        ComPtr<IDWriteFontFile> file;
        if (SUCCEEDED(dwrite_->CreateFontFileReference(path.c_str(), nullptr, &file)) && SUCCEEDED(builder->AddFontFile(file.Get()))) ++loaded;
    }
    if (loaded < 2) { error = "The fonts folder beside the program is missing Geist Serif or EB Garamond."; return false; }
    ComPtr<IDWriteFontSet> set;
    builder->CreateFontSet(&set);
    if (FAILED(dwrite_->CreateFontCollectionFromFontSet(set.Get(), &fonts_))) { error = "Fonts could not be loaded."; return false; }

    ComPtr<IDWriteFontFallbackBuilder> fb;
    dwrite_->CreateFontFallbackBuilder(&fb);
    DWRITE_UNICODE_RANGE greek[] = {{0x0370, 0x03FF}, {0x1F00, 0x1FFF}};
    const wchar_t* greekFamily[] = {L"EB Garamond"};
    fb->AddMapping(greek, 2, greekFamily, 1, fonts_.Get(), nullptr, nullptr, 1.12f);
    DWRITE_UNICODE_RANGE hebrew[] = {{0x0590, 0x05FF}, {0xFB1D, 0xFB4F}};
    const wchar_t* hebrewFamily[] = {L"Times New Roman"};
    fb->AddMapping(hebrew, 2, hebrewFamily, 1, nullptr, nullptr, nullptr, 1.12f);
    ComPtr<IDWriteFontFallback> sys;
    if (SUCCEEDED(dwrite_->GetSystemFontFallback(&sys))) fb->AddMappings(sys.Get());
    fb->CreateFontFallback(&fallback_);
    return true;
}

bool Gfx::createTargetResources() {
    brush_.Reset();
    if (!rt_) return false;
    rt_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &brush_);
    for (auto& b : roleBrush_) { b.Reset(); rt_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &b); }
    rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    rt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    ComPtr<IDWriteRenderingParams> base;
    ComPtr<IDWriteRenderingParams3> params;
    dwrite_->CreateRenderingParams(&base);
    if (base && SUCCEEDED(dwrite_->CreateCustomRenderingParams(base->GetGamma(), base->GetEnhancedContrast(), 0.0f, 0.0f, DWRITE_PIXEL_GEOMETRY_FLAT, DWRITE_RENDERING_MODE1_NATURAL_SYMMETRIC, DWRITE_GRID_FIT_MODE_DISABLED, &params)))
        rt_->SetTextRenderingParams(params.Get());
    params_ = params;
    return brush_ != nullptr;
}

bool Gfx::attachWindow(HWND hwnd) {
    hwnd_ = hwnd;
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 4, D3D11_SDK_VERSION, &d3d_, nullptr, nullptr);
    if (FAILED(hr)) hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels, 4, D3D11_SDK_VERSION, &d3d_, nullptr, nullptr);
    if (FAILED(hr)) return false;
    ComPtr<IDXGIDevice1> dxgi;
    d3d_.As(&dxgi);
    if (FAILED(d2d_->CreateDevice(dxgi.Get(), &device_))) return false;
    if (FAILED(device_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc_))) return false;
    ComPtr<IDXGIAdapter> adapter;
    dxgi->GetAdapter(&adapter);
    ComPtr<IDXGIFactory2> factory;
    adapter->GetParent(IID_PPV_ARGS(&factory));
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_NONE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    if (FAILED(factory->CreateSwapChainForHwnd(d3d_.Get(), hwnd, &desc, nullptr, nullptr, &swap_))) return false;
    factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
    dxgi->SetMaximumFrameLatency(1);
    rt_ = dc_;
    scale_ = float(GetDpiForWindow(hwnd)) / 96.0f;
    resize();
    return createTargetResources();
}

void Gfx::resize() {
    if (!swap_ || !dc_) return;
    dc_->SetTarget(nullptr);
    swap_->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, 0);
    ComPtr<IDXGISurface> surface;
    if (FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(&surface)))) return;
    scale_ = float(GetDpiForWindow(hwnd_)) / 96.0f;
    D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96.0f * scale_, 96.0f * scale_);
    ComPtr<ID2D1Bitmap1> bitmap;
    if (FAILED(dc_->CreateBitmapFromDxgiSurface(surface.Get(), &props, &bitmap))) return;
    dc_->SetTarget(bitmap.Get());
    dc_->SetDpi(96.0f * scale_, 96.0f * scale_);
    RECT rc;
    GetClientRect(hwnd_, &rc);
    width_ = float(rc.right - rc.left) / scale_;
    height_ = float(rc.bottom - rc.top) / scale_;
}

bool Gfx::attachOffscreen(int widthDip, int heightDip, float scale) {
    scale_ = scale;
    width_ = float(widthDip);
    height_ = float(heightDip);
    UINT w = UINT(std::lround(widthDip * scale)), h = UINT(std::lround(heightDip * scale));
    if (FAILED(wic_->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &wicBitmap_))) return false;
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f * scale, 96.0f * scale);
    if (FAILED(d2d_->CreateWicBitmapRenderTarget(wicBitmap_.Get(), &props, &rt_))) return false;
    rt_.As(&dc_);
    return createTargetResources();
}

void Gfx::begin(const Color& clear) {
    rt_->BeginDraw();
    rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    transforms_.clear();
    dx_ = dy_ = 0;
    rt_->Clear(d2(clear));
}

void Gfx::end() {
    rt_->EndDraw();
    LARGE_INTEGER f, a, b;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&a);
    if (swap_) swap_->Present(1, 0);
    QueryPerformanceCounter(&b);
    present_ = double(b.QuadPart - a.QuadPart) / double(f.QuadPart);
}

bool Gfx::savePng(const wchar_t* path) {
    if (!wicBitmap_) return false;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(wic_->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(path, GENERIC_WRITE))) return false;
    if (FAILED(wic_->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))) return false;
    encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
    encoder->CreateNewFrame(&frame, nullptr);
    frame->Initialize(nullptr);
    UINT w, h;
    wicBitmap_->GetSize(&w, &h);
    frame->SetSize(w, h);
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    frame->SetPixelFormat(&fmt);
    bool ok = SUCCEEDED(frame->WriteSource(wicBitmap_.Get(), nullptr));
    frame->Commit();
    encoder->Commit();
    return ok;
}

ID2D1SolidColorBrush* Gfx::brush(const Color& c) {
    brush_->SetColor(d2(c));
    return brush_.Get();
}

IDWriteTextFormat* Gfx::format(const TextStyle& s) {
    wchar_t key[96];
    swprintf(key, 96, L"%d|%.2f|%.3f|%d%d%d%d", int(s.face), s.size, s.leading, s.rtl, s.center, s.right, s.nowrap);
    auto it = formats_.find(key);
    if (it != formats_.end()) return it->second.Get();
    const wchar_t* family = s.face == Face::Greek ? L"EB Garamond" : s.face == Face::Hebrew ? L"Times New Roman" : L"Geist Serif";
    IDWriteFontCollection* coll = s.face == Face::Hebrew ? nullptr : fonts_.Get();
    ComPtr<IDWriteTextFormat> f;
    dwrite_->CreateTextFormat(family, coll, DWRITE_FONT_WEIGHT_REGULAR, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, s.size, L"en-us", &f);
    if (!f) dwrite_->CreateTextFormat(L"Georgia", nullptr, DWRITE_FONT_WEIGHT_REGULAR, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, s.size, L"en-us", &f);
    float lh = s.size * s.leading;
    f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, lh, lh * 0.5f + s.size * 0.34f);
    f->SetTextAlignment(s.center ? DWRITE_TEXT_ALIGNMENT_CENTER : s.right ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
    if (s.rtl) f->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
    f->SetWordWrapping(s.nowrap ? DWRITE_WORD_WRAPPING_NO_WRAP : DWRITE_WORD_WRAPPING_WRAP);
    formats_[key] = f;
    return f.Get();
}

ComPtr<IDWriteTextLayout> Gfx::layout(std::wstring_view text, const TextStyle& style, float maxWidth) {
    ComPtr<IDWriteTextLayout> l;
    dwrite_->CreateTextLayout(text.data(), UINT32(text.size()), format(style), maxWidth > 1 ? maxWidth : 1, 100000.0f, &l);
    if (!l) return l;
    ComPtr<IDWriteTextLayout2> l2;
    if (SUCCEEDED(l.As(&l2)) && fallback_) l2->SetFontFallback(fallback_.Get());
    if (style.tracking != 0) spacing(l.Get(), 0, UINT32(text.size()), style.tracking);
    return l;
}

void Gfx::tint(IDWriteTextLayout* layout, uint32_t start, uint32_t length, Role role) {
    if (!layout || !length) return;
    layout->SetDrawingEffect(roleBrush_[int(role)].Get(), DWRITE_TEXT_RANGE{start, length});
}

void Gfx::setRoles(const Theme& t) {
    roles_[int(Role::Ink)] = t.ink;
    roles_[int(Role::Soft)] = t.soft;
    roles_[int(Role::Dim)] = mix(t.ink, t.paper, 0.42f);
    roles_[int(Role::Faint)] = t.faint;
    roles_[int(Role::Rubric)] = t.rubric;
    for (int i = 0; i < int(Role::Count); ++i)
        if (roleBrush_[i]) roleBrush_[i]->SetColor(d2(roles_[i]));
}

void Gfx::size(IDWriteTextLayout* layout, uint32_t start, uint32_t length, float sz) {
    if (layout && length) layout->SetFontSize(sz, DWRITE_TEXT_RANGE{start, length});
}

void Gfx::face(IDWriteTextLayout* layout, uint32_t start, uint32_t length, Face f) {
    if (!layout || !length) return;
    if (f == Face::Hebrew) {
        ComPtr<IDWriteFontCollection> sys;
        dwrite_->GetSystemFontCollection(&sys);
        layout->SetFontCollection(sys.Get(), DWRITE_TEXT_RANGE{start, length});
        layout->SetFontFamilyName(L"Times New Roman", DWRITE_TEXT_RANGE{start, length});
    } else {
        layout->SetFontCollection(fonts_.Get(), DWRITE_TEXT_RANGE{start, length});
        layout->SetFontFamilyName(f == Face::Greek ? L"EB Garamond" : L"Geist Serif", DWRITE_TEXT_RANGE{start, length});
    }
}

void Gfx::spacing(IDWriteTextLayout* layout, uint32_t start, uint32_t length, float tracking) {
    ComPtr<IDWriteTextLayout1> l1;
    if (layout && length && SUCCEEDED(layout->QueryInterface(IID_PPV_ARGS(&l1)))) l1->SetCharacterSpacing(0, tracking, 0, DWRITE_TEXT_RANGE{start, length});
}

float Gfx::layoutHeight(IDWriteTextLayout* layout) {
    if (!layout) return 0;
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    return m.height;
}

float Gfx::layoutWidth(IDWriteTextLayout* layout) {
    if (!layout) return 0;
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    return m.widthIncludingTrailingWhitespace;
}

std::vector<Rect> Gfx::rangeRects(IDWriteTextLayout* layout, uint32_t start, uint32_t length) {
    std::vector<Rect> out;
    if (!layout || !length) return out;
    DWRITE_HIT_TEST_METRICS stack[16];
    UINT32 count = 0;
    HRESULT hr = layout->HitTestTextRange(start, length, 0, 0, stack, 16, &count);
    std::vector<DWRITE_HIT_TEST_METRICS> heap;
    const DWRITE_HIT_TEST_METRICS* m = stack;
    if (hr == E_NOT_SUFFICIENT_BUFFER) {
        heap.resize(count);
        layout->HitTestTextRange(start, length, 0, 0, heap.data(), count, &count);
        m = heap.data();
    }
    for (UINT32 i = 0; i < count; ++i) out.push_back(Rect{m[i].left, m[i].top, m[i].width, m[i].height});
    return out;
}

int Gfx::hitTest(IDWriteTextLayout* layout, float x, float y, bool* inside) {
    if (!layout) return -1;
    BOOL trailing = FALSE, in = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    layout->HitTestPoint(x, y, &trailing, &in, &m);
    if (inside) *inside = in != FALSE;
    return int(m.textPosition);
}

void Gfx::fill(const Rect& r, const Color& c) {
    if (c.a <= 0 || r.w <= 0 || r.h <= 0) return;
    rt_->FillRectangle(d2(r), brush(c));
}

void Gfx::fillRound(const Rect& r, float radius, const Color& c) {
    if (c.a <= 0 || r.w <= 0 || r.h <= 0) return;
    rt_->FillRoundedRectangle(D2D1::RoundedRect(d2(r), radius, radius), brush(c));
}

void Gfx::stroke(const Rect& r, const Color& c, float width) {
    if (c.a <= 0) return;
    rt_->DrawRectangle(D2D1::RectF(r.x + 0.5f, r.y + 0.5f, r.x + r.w - 0.5f, r.y + r.h - 0.5f), brush(c), width);
}

void Gfx::line(float x1, float y1, float x2, float y2, const Color& c, float width) {
    if (c.a <= 0) return;
    rt_->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), brush(c), width);
}

void Gfx::text(IDWriteTextLayout* layout, float x, float y, const Color& c) {
    if (!layout || c.a <= 0) return;
    rt_->DrawTextLayout(D2D1::Point2F(x, y), layout, brush(c), D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
}

void Gfx::label(std::wstring_view text, const TextStyle& style, float x, float y, float maxWidth, const Color& c) {
    auto l = layout(text, style, maxWidth);
    this->text(l.Get(), x, y, c);
}

void Gfx::pushClip(const Rect& r) { rt_->PushAxisAlignedClip(d2(r), D2D1_ANTIALIAS_MODE_ALIASED); }
void Gfx::popClip() { rt_->PopAxisAlignedClip(); }

void Gfx::pushOpacity(float opacity, const Rect& bounds) {
    D2D1_LAYER_PARAMETERS1 p = D2D1::LayerParameters1(d2(bounds), nullptr, D2D1_ANTIALIAS_MODE_ALIASED, D2D1::IdentityMatrix(), opacity, nullptr, D2D1_LAYER_OPTIONS1_NONE);
    dc_->PushLayer(&p, nullptr);
}

void Gfx::popOpacity() { dc_->PopLayer(); }

void Gfx::translate(float dx, float dy) {
    D2D1_MATRIX_3X2_F m;
    rt_->GetTransform(&m);
    transforms_.push_back(m);
    rt_->SetTransform(D2D1::Matrix3x2F::Translation(dx, dy) * m);
}

void Gfx::resetTransform() {
    if (transforms_.empty()) return;
    rt_->SetTransform(transforms_.back());
    transforms_.pop_back();
}

void Gfx::pushTransform(const D2D1_MATRIX_3X2_F& m) {
    D2D1_MATRIX_3X2_F cur;
    rt_->GetTransform(&cur);
    transforms_.push_back(cur);
    rt_->SetTransform(m * cur);
}

ComPtr<ID2D1SvgDocument> Gfx::svg(const std::string& text) {
    ComPtr<ID2D1DeviceContext5> dc5;
    ComPtr<ID2D1SvgDocument> doc;
    if (!dc_ || FAILED(dc_.As(&dc5))) return doc;
    ComPtr<IStream> stream;
    stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(text.data()), UINT(text.size())));
    if (!stream) return doc;
    dc5->CreateSvgDocument(stream.Get(), D2D1::SizeF(96, 96), &doc);
    return doc;
}

void Gfx::drawSvg(ID2D1SvgDocument* doc, float x, float y, float size, float opacity) {
    ComPtr<ID2D1DeviceContext5> dc5;
    if (!doc || opacity <= 0.003f || FAILED(dc_.As(&dc5))) return;
    doc->SetViewportSize(D2D1::SizeF(size, size));
    bool layer = opacity < 0.997f;
    if (layer) pushOpacity(opacity, Rect{x - 2, y - 2, size + 4, size + 4});
    pushTransform(D2D1::Matrix3x2F::Translation(x, y));
    dc5->DrawSvgDocument(doc);
    resetTransform();
    if (layer) popOpacity();
}

ComPtr<ID2D1Bitmap> Gfx::svgSprite(const std::string& text, float size, float& dip) {
    float w = 0, h = 0;
    auto b = sprite(size, size, [&](ID2D1RenderTarget* rt) {
        ComPtr<ID2D1DeviceContext5> dc5;
        if (FAILED(rt->QueryInterface(IID_PPV_ARGS(&dc5)))) return;
        ComPtr<IStream> stream;
        stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(text.data()), UINT(text.size())));
        if (!stream) return;
        ComPtr<ID2D1SvgDocument> doc;
        if (FAILED(dc5->CreateSvgDocument(stream.Get(), D2D1::SizeF(size, size), &doc))) return;
        dc5->DrawSvgDocument(doc.Get());
    }, w, h);
    dip = w;
    return b;
}

ComPtr<ID2D1Bitmap> Gfx::bitmap(int w, int h, const void* bgra) {
    ComPtr<ID2D1Bitmap> b;
    D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);
    rt_->CreateBitmap(D2D1::SizeU(UINT32(w), UINT32(h)), bgra, UINT32(w * 4), props, &b);
    return b;
}

void Gfx::drawBitmap(ID2D1Bitmap* b, const Rect& dst, float opacity, const Rect* src) {
    if (!b || opacity <= 0) return;
    D2D1_RECT_F d = d2(dst);
    D2D1_RECT_F s{};
    if (src) s = d2(*src);
    if (dc_) dc_->DrawBitmap(b, &d, opacity, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, src ? &s : nullptr, nullptr);
    else rt_->DrawBitmap(b, &d, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, src ? &s : nullptr);
}

void Gfx::aliased(bool on) { rt_->SetAntialiasMode(on ? D2D1_ANTIALIAS_MODE_ALIASED : D2D1_ANTIALIAS_MODE_PER_PRIMITIVE); }

ComPtr<ID2D1PathGeometry> Gfx::path() {
    ComPtr<ID2D1PathGeometry> p;
    d2d_->CreatePathGeometry(&p);
    return p;
}

void Gfx::fillGeometry(ID2D1Geometry* g, const Color& c) {
    if (g && c.a > 0) rt_->FillGeometry(g, brush(c));
}

void Gfx::strokeGeometry(ID2D1Geometry* g, const Color& c, float width, ID2D1StrokeStyle* style) {
    if (g && c.a > 0) rt_->DrawGeometry(g, brush(c), width, style ? style : strokeStyle(false));
}

ID2D1StrokeStyle* Gfx::strokeStyle(bool dashed) {
    ComPtr<ID2D1StrokeStyle>& s = dashed ? dashed_ : round_;
    if (!s) {
        D2D1_STROKE_STYLE_PROPERTIES p = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10.0f, dashed ? D2D1_DASH_STYLE_CUSTOM : D2D1_DASH_STYLE_SOLID, 0.0f);
        float dashes[] = {0.1f, 2.6f};
        d2d_->CreateStrokeStyle(p, dashed ? dashes : nullptr, dashed ? 2 : 0, &s);
    }
    return s.Get();
}

void Gfx::disc(float x, float y, float r, const Color& c) {
    if (c.a > 0) rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), r, r), brush(c));
}

void Gfx::ring(float x, float y, float r, const Color& c, float width) {
    if (c.a > 0) rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), r, r), brush(c), width);
}

namespace {

class OutlineSink : public IDWriteTextRenderer {
public:
    OutlineSink(ID2D1Factory* f) : factory_(f) {}
    std::vector<ComPtr<ID2D1Geometry>> parts;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override {
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWriteTextRenderer) || riid == __uuidof(IDWritePixelSnapping)) { *out = this; return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* d) override { *d = TRUE; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* m) override { *m = DWRITE_MATRIX{1, 0, 0, 1, 0, 0}; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* p) override { *p = 1; return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*, FLOAT x, FLOAT y, DWRITE_MEASURING_MODE, const DWRITE_GLYPH_RUN* run, const DWRITE_GLYPH_RUN_DESCRIPTION*, IUnknown*) override {
        ComPtr<ID2D1PathGeometry> path;
        factory_->CreatePathGeometry(&path);
        ComPtr<ID2D1GeometrySink> sink;
        path->Open(&sink);
        run->fontFace->GetGlyphRunOutline(run->fontEmSize, run->glyphIndices, run->glyphAdvances, run->glyphOffsets, run->glyphCount, run->isSideways, run->bidiLevel % 2, sink.Get());
        sink->Close();
        ComPtr<ID2D1TransformedGeometry> moved;
        factory_->CreateTransformedGeometry(path.Get(), D2D1::Matrix3x2F::Translation(x, y), &moved);
        parts.push_back(moved);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL, BOOL, IUnknown*) override { return S_OK; }

private:
    ID2D1Factory* factory_;
};

}

ComPtr<ID2D1Bitmap> Gfx::sprite(float widthDip, float heightDip, const std::function<void(ID2D1RenderTarget*)>& paint, float& outW, float& outH) {
    UINT pw = UINT(std::max(1.0f, std::ceil(widthDip * scale_))), ph = UINT(std::max(1.0f, std::ceil(heightDip * scale_)));
    D2D1_SIZE_F dip = D2D1::SizeF(float(pw) / scale_, float(ph) / scale_);
    D2D1_SIZE_U px = D2D1::SizeU(pw, ph);
    D2D1_PIXEL_FORMAT fmt = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    ComPtr<ID2D1BitmapRenderTarget> brt;
    if (FAILED(rt_->CreateCompatibleRenderTarget(&dip, &px, &fmt, D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS_NONE, &brt))) return nullptr;
    brt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    brt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    if (params_) brt->SetTextRenderingParams(params_.Get());
    brt->BeginDraw();
    brt->Clear(D2D1::ColorF(0, 0, 0, 0));
    paint(brt.Get());
    if (FAILED(brt->EndDraw())) return nullptr;
    ComPtr<ID2D1Bitmap> b;
    brt->GetBitmap(&b);
    outW = dip.width;
    outH = dip.height;
    return b;
}

void Gfx::drawSprite(ID2D1Bitmap* b, float x, float y, float w, float h, float opacity, bool snap) {
    if (!b || opacity <= 0.003f) return;
    if (snap) {
        x = std::round(x * scale_) / scale_;
        y = std::round(y * scale_) / scale_;
    }
    rt_->DrawBitmap(b, D2D1::RectF(x, y, x + w, y + h), std::min(1.0f, opacity), D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
}

ComPtr<ID2D1Geometry> Gfx::outline(IDWriteTextLayout* layout) {
    if (!layout) return nullptr;
    OutlineSink sink(d2d_.Get());
    layout->Draw(nullptr, &sink, 0, 0);
    if (sink.parts.empty()) return nullptr;
    std::vector<ID2D1Geometry*> raw;
    for (auto& p : sink.parts) raw.push_back(p.Get());
    ComPtr<ID2D1GeometryGroup> group;
    d2d_->CreateGeometryGroup(D2D1_FILL_MODE_WINDING, raw.data(), UINT32(raw.size()), &group);
    return group;
}

}
