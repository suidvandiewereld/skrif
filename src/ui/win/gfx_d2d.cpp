#include "../gfx.h"
#include <windows.h>
#include <d2d1_3.h>
#include <d3d11.h>
#include <dwrite_3.h>
#include <dxgi1_3.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <map>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shlwapi.lib")

namespace skrif {

using Microsoft::WRL::ComPtr;

struct TextLayout {
    ComPtr<IDWriteTextLayout> dw;
};

struct Image {
    ComPtr<ID2D1Bitmap> bmp;
};

struct Shape {
    ComPtr<ID2D1Geometry> geometry;
};

namespace {

std::atomic<bool> hardEdges{false};

bool uiFace(bool classic, const TextStyle& s) { return s.face == Face::Ui || (classic && s.face == Face::Body && s.size < 13.0f); }

D2D1_COLOR_F d2(const Color& c) { return D2D1::ColorF(c.r, c.g, c.b, c.a); }
D2D1_RECT_F d2(const Rect& r) { return D2D1::RectF(r.x, r.y, r.x + r.w, r.y + r.h); }
D2D1_POINT_2F d2(const Point& p) { return D2D1::Point2F(p.x, p.y); }
D2D1_MATRIX_3X2_F d2(const Affine& m) { return D2D1::Matrix3x2F(m.a, m.b, m.c, m.d, m.x, m.y); }

ComPtr<ID2D1PathGeometry> pathGeometry(ID2D1Factory* factory, const PathData& path) {
    ComPtr<ID2D1PathGeometry> g;
    factory->CreatePathGeometry(&g);
    ComPtr<ID2D1GeometrySink> sink;
    g->Open(&sink);
    sink->SetFillMode(D2D1_FILL_MODE_ALTERNATE);
    for (const Figure& f : path.figures) {
        sink->BeginFigure(d2(f.start), f.filled ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
        for (const Segment& s : f.segments) {
            if (s.curve) sink->AddBezier(D2D1::BezierSegment(d2(s.c1), d2(s.c2), d2(s.to)));
            else sink->AddLine(d2(s.to));
        }
        sink->EndFigure(f.closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
    }
    sink->Close();
    return g;
}

Geometry wrap(ID2D1Geometry* g) {
    auto s = std::make_shared<Shape>();
    s->geometry = g;
    return s;
}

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

class D2DTileRaster : public TileRaster {
public:
    bool init(int size, size_t shapes) {
        size_ = size;
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf()))) return false;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic_)))) return false;
        if (FAILED(wic_->CreateBitmap(size, size, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap_))) return false;
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);
        if (FAILED(factory_->CreateWicBitmapRenderTarget(bitmap_.Get(), props, &rt_))) return false;
        rt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &brush_);
        D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
        factory_->CreateStrokeStyle(sp, nullptr, 0, &round_);
        geometries_.resize(shapes);
        return brush_ && round_;
    }
    bool begin(uint32_t* pixels, const Affine& world) override {
        WICRect rc{0, 0, size_, size_};
        {
            ComPtr<IWICBitmapLock> lock;
            if (FAILED(bitmap_->Lock(&rc, WICBitmapLockWrite, &lock))) return false;
            UINT stride = 0, bytes = 0;
            BYTE* data = nullptr;
            lock->GetStride(&stride);
            lock->GetDataPointer(&bytes, &data);
            for (int j = 0; j < size_; ++j) memcpy(data + size_t(j) * stride, pixels + size_t(j) * size_, size_t(size_) * 4);
        }
        rt_->BeginDraw();
        rt_->SetAntialiasMode(hardEdges ? D2D1_ANTIALIAS_MODE_ALIASED : D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt_->SetTransform(d2(world));
        return true;
    }
    void fill(size_t id, const PathData& path, const Color& c) override {
        brush_->SetColor(d2(c));
        rt_->FillGeometry(cached(id, path), brush_.Get());
    }
    void stroke(size_t id, const PathData& path, const Color& c, float width) override {
        brush_->SetColor(d2(c));
        rt_->DrawGeometry(cached(id, path), brush_.Get(), width, round_.Get());
    }
    bool end(uint32_t* pixels) override {
        if (FAILED(rt_->EndDraw())) return false;
        WICRect rc{0, 0, size_, size_};
        ComPtr<IWICBitmapLock> lock;
        if (FAILED(bitmap_->Lock(&rc, WICBitmapLockRead, &lock))) return false;
        UINT stride = 0, bytes = 0;
        BYTE* data = nullptr;
        lock->GetStride(&stride);
        lock->GetDataPointer(&bytes, &data);
        for (int j = 0; j < size_; ++j) memcpy(pixels + size_t(j) * size_, data + size_t(j) * stride, size_t(size_) * 4);
        return true;
    }

private:
    ID2D1PathGeometry* cached(size_t id, const PathData& path) {
        if (!geometries_[id]) geometries_[id] = pathGeometry(factory_.Get(), path);
        return geometries_[id].Get();
    }
    int size_ = 0;
    ComPtr<ID2D1Factory> factory_;
    ComPtr<IWICImagingFactory> wic_;
    ComPtr<IWICBitmap> bitmap_;
    ComPtr<ID2D1RenderTarget> rt_;
    ComPtr<ID2D1SolidColorBrush> brush_;
    ComPtr<ID2D1StrokeStyle> round_;
    std::vector<ComPtr<ID2D1PathGeometry>> geometries_;
};

}

std::unique_ptr<TileRaster> TileRaster::make(int size, size_t shapes) {
    auto r = std::make_unique<D2DTileRaster>();
    if (!r->init(size, shapes)) return nullptr;
    return r;
}

void TileRaster::enterThread() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
}

void TileRaster::leaveThread() { CoUninitialize(); }

struct Gfx::Impl {
    ID2D1SolidColorBrush* brush(const Color& c) {
        brush_->SetColor(d2(c));
        return brush_.Get();
    }
    IDWriteTextFormat* format(const TextStyle& style);
    bool createTargetResources();
    ID2D1StrokeStyle* strokeStyle(bool dashed);

    ComPtr<ID2D1Factory1> d2d_;
    ComPtr<IDWriteFactory5> dwrite_;
    ComPtr<IWICImagingFactory> wic_;
    ComPtr<IDWriteFontCollection1> fonts_;
    ComPtr<IDWriteFontFallback> fallback_, plain_;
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
    bool classic_ = false, dialog_ = false;
    int dialogDepth_ = 0;
    std::map<std::wstring, ComPtr<IDWriteTextFormat>> formats_;
    std::vector<D2D1_MATRIX_3X2_F> transforms_;
    HWND hwnd_ = nullptr;
    float width_ = 0, height_ = 0, scale_ = 1;
    double present_ = 0;
};

Gfx::Gfx() : p_(std::make_unique<Impl>()) {}
Gfx::~Gfx() = default;

float Gfx::width() const { return p_->width_; }
float Gfx::height() const { return p_->height_; }
float Gfx::scale() const { return p_->scale_; }
double Gfx::presentSeconds() const { return p_->present_; }
void Gfx::setScale(float s) { p_->scale_ = s; }
void Gfx::dialog(bool on) {
    p_->dialogDepth_ += on ? 1 : -1;
    p_->dialog_ = p_->dialogDepth_ > 0;
}
void Gfx::classic(bool on) {
    p_->classic_ = on;
    hardEdges = on;
}
Color Gfx::role(Role r) const { return p_->roles_[int(r)]; }

bool Gfx::init(const std::wstring& fontDir, std::string& error) {
    Impl& m = *p_;
    D2D1_FACTORY_OPTIONS opts{};
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &opts, reinterpret_cast<void**>(m.d2d_.GetAddressOf())))) { error = "Direct2D is not available."; return false; }
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory5), reinterpret_cast<IUnknown**>(m.dwrite_.GetAddressOf())))) { error = "DirectWrite is not available."; return false; }
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&m.wic_)))) { error = "The imaging component is not available."; return false; }

    ComPtr<IDWriteFontSetBuilder1> builder;
    if (FAILED(m.dwrite_->CreateFontSetBuilder(&builder))) { error = "Fonts could not be loaded."; return false; }
    int loaded = 0;
    for (const wchar_t* name : {L"GeistSerif-Regular.ttf", L"EBGaramond-Regular.otf"}) {
        std::wstring path = fontDir + L"\\" + name;
        std::replace(path.begin(), path.end(), L'/', L'\\');
        ComPtr<IDWriteFontFile> file;
        if (SUCCEEDED(m.dwrite_->CreateFontFileReference(path.c_str(), nullptr, &file)) && SUCCEEDED(builder->AddFontFile(file.Get()))) ++loaded;
    }
    if (loaded < 2) { error = "The fonts folder beside the program is missing Geist Serif or EB Garamond."; return false; }
    ComPtr<IDWriteFontSet> set;
    builder->CreateFontSet(&set);
    if (FAILED(m.dwrite_->CreateFontCollectionFromFontSet(set.Get(), &m.fonts_))) { error = "Fonts could not be loaded."; return false; }

    ComPtr<IDWriteFontFallbackBuilder> fb;
    m.dwrite_->CreateFontFallbackBuilder(&fb);
    DWRITE_UNICODE_RANGE greek[] = {{0x0370, 0x03FF}, {0x1F00, 0x1FFF}};
    const wchar_t* greekFamily[] = {L"EB Garamond"};
    fb->AddMapping(greek, 2, greekFamily, 1, m.fonts_.Get(), nullptr, nullptr, 1.12f);
    DWRITE_UNICODE_RANGE hebrew[] = {{0x0590, 0x05FF}, {0xFB1D, 0xFB4F}};
    const wchar_t* hebrewFamily[] = {L"Times New Roman"};
    fb->AddMapping(hebrew, 2, hebrewFamily, 1, nullptr, nullptr, nullptr, 1.12f);
    ComPtr<IDWriteFontFallback> sys;
    if (SUCCEEDED(m.dwrite_->GetSystemFontFallback(&sys))) fb->AddMappings(sys.Get());
    fb->CreateFontFallback(&m.fallback_);
    ComPtr<IDWriteFontFallbackBuilder> pb;
    m.dwrite_->CreateFontFallbackBuilder(&pb);
    pb->AddMapping(greek, 2, hebrewFamily, 1, nullptr, nullptr, nullptr, 1.08f);
    pb->AddMapping(hebrew, 2, hebrewFamily, 1, nullptr, nullptr, nullptr, 1.12f);
    if (sys) pb->AddMappings(sys.Get());
    pb->CreateFontFallback(&m.plain_);
    return true;
}

bool Gfx::Impl::createTargetResources() {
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

bool Gfx::attachWindow(void* window) {
    Impl& m = *p_;
    HWND hwnd = static_cast<HWND>(window);
    m.hwnd_ = hwnd;
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 4, D3D11_SDK_VERSION, &m.d3d_, nullptr, nullptr);
    if (FAILED(hr)) hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels, 4, D3D11_SDK_VERSION, &m.d3d_, nullptr, nullptr);
    if (FAILED(hr)) return false;
    ComPtr<IDXGIDevice1> dxgi;
    m.d3d_.As(&dxgi);
    if (FAILED(m.d2d_->CreateDevice(dxgi.Get(), &m.device_))) return false;
    if (FAILED(m.device_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &m.dc_))) return false;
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
    if (FAILED(factory->CreateSwapChainForHwnd(m.d3d_.Get(), hwnd, &desc, nullptr, nullptr, &m.swap_))) return false;
    factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
    dxgi->SetMaximumFrameLatency(1);
    m.rt_ = m.dc_;
    m.scale_ = float(GetDpiForWindow(hwnd)) / 96.0f;
    resize();
    return m.createTargetResources();
}

void Gfx::resize() {
    Impl& m = *p_;
    if (!m.swap_ || !m.dc_) return;
    m.dc_->SetTarget(nullptr);
    m.swap_->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, 0);
    ComPtr<IDXGISurface> surface;
    if (FAILED(m.swap_->GetBuffer(0, IID_PPV_ARGS(&surface)))) return;
    m.scale_ = float(GetDpiForWindow(m.hwnd_)) / 96.0f;
    D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96.0f * m.scale_, 96.0f * m.scale_);
    ComPtr<ID2D1Bitmap1> bitmap;
    if (FAILED(m.dc_->CreateBitmapFromDxgiSurface(surface.Get(), &props, &bitmap))) return;
    m.dc_->SetTarget(bitmap.Get());
    m.dc_->SetDpi(96.0f * m.scale_, 96.0f * m.scale_);
    RECT rc;
    GetClientRect(m.hwnd_, &rc);
    m.width_ = float(rc.right - rc.left) / m.scale_;
    m.height_ = float(rc.bottom - rc.top) / m.scale_;
}

bool Gfx::attachOffscreen(int widthDip, int heightDip, float scale) {
    Impl& m = *p_;
    m.scale_ = scale;
    m.width_ = float(widthDip);
    m.height_ = float(heightDip);
    UINT w = UINT(std::lround(widthDip * scale)), h = UINT(std::lround(heightDip * scale));
    if (FAILED(m.wic_->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &m.wicBitmap_))) return false;
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f * scale, 96.0f * scale);
    if (FAILED(m.d2d_->CreateWicBitmapRenderTarget(m.wicBitmap_.Get(), &props, &m.rt_))) return false;
    m.rt_.As(&m.dc_);
    return m.createTargetResources();
}

void Gfx::begin(const Color& clear) {
    Impl& m = *p_;
    m.rt_->BeginDraw();
    m.rt_->SetAntialiasMode(m.classic_ ? D2D1_ANTIALIAS_MODE_ALIASED : D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    m.rt_->SetTextAntialiasMode(m.classic_ ? D2D1_TEXT_ANTIALIAS_MODE_ALIASED : D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    m.rt_->SetTextRenderingParams(m.classic_ ? nullptr : m.params_.Get());
    m.rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    m.transforms_.clear();
    m.rt_->Clear(d2(clear));
}

void Gfx::end() {
    Impl& m = *p_;
    m.rt_->EndDraw();
    auto a = std::chrono::steady_clock::now();
    if (m.swap_) m.swap_->Present(1, 0);
    m.present_ = std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count();
}

bool Gfx::savePng(const std::wstring& path) {
    Impl& m = *p_;
    if (!m.wicBitmap_) return false;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(m.wic_->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))) return false;
    if (FAILED(m.wic_->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))) return false;
    encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
    encoder->CreateNewFrame(&frame, nullptr);
    frame->Initialize(nullptr);
    UINT w, h;
    m.wicBitmap_->GetSize(&w, &h);
    frame->SetSize(w, h);
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    frame->SetPixelFormat(&fmt);
    bool ok = SUCCEEDED(frame->WriteSource(m.wicBitmap_.Get(), nullptr));
    frame->Commit();
    encoder->Commit();
    return ok;
}

IDWriteTextFormat* Gfx::Impl::format(const TextStyle& s) {
    wchar_t key[96];
    swprintf(key, 96, L"%d|%.2f|%.3f|%d%d%d%d%d", int(s.face), s.size, s.leading, s.rtl, s.center, s.right, s.nowrap, classic_);
    auto it = formats_.find(key);
    if (it != formats_.end()) return it->second.Get();
    bool ui = uiFace(classic_, s);
    bool system = s.face == Face::Hebrew || (classic_ && (ui || s.face == Face::Greek));
    const wchar_t* family = s.face == Face::Greek && !classic_ ? L"EB Garamond" : s.face == Face::Hebrew ? L"Times New Roman" : !classic_ ? L"Geist Serif" : ui ? L"Microsoft Sans Serif" : L"Geist Serif";
    IDWriteFontCollection* coll = system ? nullptr : fonts_.Get();
    float em = classic_ ? std::max(1.0f, std::round(s.size * scale_)) / scale_ : s.size;
    ComPtr<IDWriteTextFormat> f;
    dwrite_->CreateTextFormat(family, coll, DWRITE_FONT_WEIGHT_REGULAR, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, em, L"en-us", &f);
    if (!f) dwrite_->CreateTextFormat(L"Georgia", nullptr, DWRITE_FONT_WEIGHT_REGULAR, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, em, L"en-us", &f);
    float lh = s.size * s.leading;
    f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, lh, lh * 0.5f + s.size * 0.34f);
    f->SetTextAlignment(s.center ? DWRITE_TEXT_ALIGNMENT_CENTER : s.right ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
    if (s.rtl) f->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
    f->SetWordWrapping(s.nowrap ? DWRITE_WORD_WRAPPING_NO_WRAP : DWRITE_WORD_WRAPPING_WRAP);
    formats_[key] = f;
    return f.Get();
}

Layout Gfx::layout(std::wstring_view text, const TextStyle& requested, float maxWidth) {
    Impl& m = *p_;
    TextStyle style = requested;
    if (m.classic_ && m.dialog_ && style.face == Face::Body) style.face = Face::Ui;
    ComPtr<IDWriteTextLayout> l;
    if (m.classic_) m.dwrite_->CreateGdiCompatibleTextLayout(text.data(), UINT32(text.size()), m.format(style), maxWidth > 1 ? maxWidth : 1, 100000.0f, m.scale_, nullptr, FALSE, &l);
    else m.dwrite_->CreateTextLayout(text.data(), UINT32(text.size()), m.format(style), maxWidth > 1 ? maxWidth : 1, 100000.0f, &l);
    if (!l) return nullptr;
    ComPtr<IDWriteTextLayout2> l2;
    if (SUCCEEDED(l.As(&l2)) && m.fallback_) l2->SetFontFallback(m.classic_ ? m.plain_.Get() : m.fallback_.Get());
    auto out = std::make_shared<TextLayout>();
    out->dw = l;
    if (style.tracking != 0) spacing(out, 0, uint32_t(text.size()), style.tracking);
    return out;
}

void Gfx::tint(const Layout& layout, uint32_t start, uint32_t length, Role role) {
    if (!layout || !length) return;
    layout->dw->SetDrawingEffect(p_->roleBrush_[int(role)].Get(), DWRITE_TEXT_RANGE{start, length});
}

void Gfx::setRoles(const Theme& t) {
    Impl& m = *p_;
    m.roles_[int(Role::Ink)] = t.ink;
    m.roles_[int(Role::Soft)] = t.soft;
    m.roles_[int(Role::Dim)] = mix(t.ink, t.paper, 0.42f);
    m.roles_[int(Role::Faint)] = t.faint;
    m.roles_[int(Role::Rubric)] = t.rubric;
    for (int i = 0; i < int(Role::Count); ++i)
        if (m.roleBrush_[i]) m.roleBrush_[i]->SetColor(d2(m.roles_[i]));
}

void Gfx::size(const Layout& layout, uint32_t start, uint32_t length, float sz) {
    if (layout && length) layout->dw->SetFontSize(sz, DWRITE_TEXT_RANGE{start, length});
}

void Gfx::face(const Layout& layout, uint32_t start, uint32_t length, Face f) {
    if (!layout || !length) return;
    if (f == Face::Hebrew) {
        ComPtr<IDWriteFontCollection> sys;
        p_->dwrite_->GetSystemFontCollection(&sys);
        layout->dw->SetFontCollection(sys.Get(), DWRITE_TEXT_RANGE{start, length});
        layout->dw->SetFontFamilyName(L"Times New Roman", DWRITE_TEXT_RANGE{start, length});
    } else if (p_->classic_ && (f == Face::Ui || f == Face::Greek)) {
        ComPtr<IDWriteFontCollection> sys;
        p_->dwrite_->GetSystemFontCollection(&sys);
        layout->dw->SetFontCollection(sys.Get(), DWRITE_TEXT_RANGE{start, length});
        layout->dw->SetFontFamilyName(f == Face::Ui ? L"Microsoft Sans Serif" : L"Times New Roman", DWRITE_TEXT_RANGE{start, length});
    } else {
        layout->dw->SetFontCollection(p_->fonts_.Get(), DWRITE_TEXT_RANGE{start, length});
        layout->dw->SetFontFamilyName(f == Face::Greek ? L"EB Garamond" : L"Geist Serif", DWRITE_TEXT_RANGE{start, length});
    }
}

void Gfx::spacing(const Layout& layout, uint32_t start, uint32_t length, float tracking) {
    ComPtr<IDWriteTextLayout1> l1;
    if (layout && length && SUCCEEDED(layout->dw.As(&l1))) l1->SetCharacterSpacing(0, tracking, 0, DWRITE_TEXT_RANGE{start, length});
}

float Gfx::layoutHeight(const Layout& layout) {
    if (!layout) return 0;
    DWRITE_TEXT_METRICS m{};
    layout->dw->GetMetrics(&m);
    return m.height;
}

float Gfx::layoutWidth(const Layout& layout) {
    if (!layout) return 0;
    DWRITE_TEXT_METRICS m{};
    layout->dw->GetMetrics(&m);
    return m.widthIncludingTrailingWhitespace;
}

std::vector<Rect> Gfx::rangeRects(const Layout& layout, uint32_t start, uint32_t length) {
    std::vector<Rect> out;
    if (!layout || !length) return out;
    DWRITE_HIT_TEST_METRICS stack[16];
    UINT32 count = 0;
    HRESULT hr = layout->dw->HitTestTextRange(start, length, 0, 0, stack, 16, &count);
    std::vector<DWRITE_HIT_TEST_METRICS> heap;
    const DWRITE_HIT_TEST_METRICS* m = stack;
    if (hr == E_NOT_SUFFICIENT_BUFFER) {
        heap.resize(count);
        layout->dw->HitTestTextRange(start, length, 0, 0, heap.data(), count, &count);
        m = heap.data();
    }
    for (UINT32 i = 0; i < count; ++i) out.push_back(Rect{m[i].left, m[i].top, m[i].width, m[i].height});
    return out;
}

TextHit Gfx::hit(const Layout& layout, float x, float y) {
    if (!layout) return TextHit{};
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    layout->dw->HitTestPoint(x, y, &trailing, &inside, &m);
    return TextHit{int(m.textPosition), trailing != FALSE, inside != FALSE};
}

Caret Gfx::caret(const Layout& layout, uint32_t position) {
    if (!layout) return Caret{};
    FLOAT x = 0, y = 0;
    DWRITE_HIT_TEST_METRICS m{};
    layout->dw->HitTestTextPosition(position, FALSE, &x, &y, &m);
    return Caret{x, y, m.height};
}

std::vector<LineRange> Gfx::lines(const Layout& layout) {
    std::vector<LineRange> out;
    if (!layout) return out;
    UINT32 n = 0;
    layout->dw->GetLineMetrics(nullptr, 0, &n);
    std::vector<DWRITE_LINE_METRICS> m(n);
    if (!n || FAILED(layout->dw->GetLineMetrics(m.data(), n, &n))) return out;
    uint32_t pos = 0;
    for (const DWRITE_LINE_METRICS& l : m) {
        out.push_back(LineRange{pos, l.length - l.newlineLength});
        pos += l.length;
    }
    return out;
}

void Gfx::fill(const Rect& r, const Color& c) {
    if (c.a <= 0 || r.w <= 0 || r.h <= 0) return;
    p_->rt_->FillRectangle(d2(r), p_->brush(c));
}

void Gfx::fillRound(const Rect& r, float radius, const Color& c) {
    if (c.a <= 0 || r.w <= 0 || r.h <= 0) return;
    p_->rt_->FillRoundedRectangle(D2D1::RoundedRect(d2(r), radius, radius), p_->brush(c));
}

void Gfx::stroke(const Rect& r, const Color& c, float width) {
    if (c.a <= 0) return;
    p_->rt_->DrawRectangle(D2D1::RectF(r.x + 0.5f, r.y + 0.5f, r.x + r.w - 0.5f, r.y + r.h - 0.5f), p_->brush(c), width);
}

void Gfx::line(float x1, float y1, float x2, float y2, const Color& c, float width) {
    if (c.a <= 0) return;
    p_->rt_->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), p_->brush(c), width);
}

void Gfx::text(const Layout& layout, float x, float y, const Color& c) {
    if (!layout || c.a <= 0) return;
    if (p_->classic_) {
        float k = p_->scale_;
        p_->rt_->DrawTextLayout(D2D1::Point2F(std::round(x * k) / k, std::round(y * k) / k), layout->dw.Get(), p_->brush(c));
        return;
    }
    p_->rt_->DrawTextLayout(D2D1::Point2F(x, y), layout->dw.Get(), p_->brush(c), D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
}

void Gfx::pushClip(const Rect& r) { p_->rt_->PushAxisAlignedClip(d2(r), D2D1_ANTIALIAS_MODE_ALIASED); }
void Gfx::popClip() { p_->rt_->PopAxisAlignedClip(); }

void Gfx::pushOpacity(float opacity, const Rect& bounds) {
    D2D1_LAYER_PARAMETERS1 p = D2D1::LayerParameters1(d2(bounds), nullptr, D2D1_ANTIALIAS_MODE_ALIASED, D2D1::IdentityMatrix(), opacity, nullptr, D2D1_LAYER_OPTIONS1_NONE);
    p_->dc_->PushLayer(&p, nullptr);
}

void Gfx::popOpacity() { p_->dc_->PopLayer(); }

void Gfx::translate(float dx, float dy) { pushTransform(Affine::translate(dx, dy)); }

void Gfx::resetTransform() {
    if (p_->transforms_.empty()) return;
    p_->rt_->SetTransform(p_->transforms_.back());
    p_->transforms_.pop_back();
}

void Gfx::pushTransform(const Affine& m) {
    D2D1_MATRIX_3X2_F cur;
    p_->rt_->GetTransform(&cur);
    p_->transforms_.push_back(cur);
    D2D1::Matrix3x2F next = D2D1::Matrix3x2F(m.a, m.b, m.c, m.d, m.x, m.y) * *D2D1::Matrix3x2F::ReinterpretBaseType(&cur);
    p_->rt_->SetTransform(next);
}

Bitmap Gfx::svgSprite(const std::string& text, float size, float& dip) {
    float w = 0, h = 0;
    Bitmap b = sprite(size, size, [&] {
        ComPtr<ID2D1DeviceContext5> dc5;
        if (FAILED(p_->rt_.As(&dc5))) return;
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

Bitmap Gfx::bitmap(int w, int h, const void* bgra) {
    auto out = std::make_shared<Image>();
    D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);
    p_->rt_->CreateBitmap(D2D1::SizeU(UINT32(w), UINT32(h)), bgra, UINT32(w * 4), props, &out->bmp);
    return out->bmp ? out : nullptr;
}

void Gfx::drawBitmap(const Bitmap& b, const Rect& dst, float opacity, const Rect* src) {
    if (!b || opacity <= 0) return;
    D2D1_RECT_F d = d2(dst);
    D2D1_RECT_F s{};
    if (src) s = d2(*src);
    if (p_->dc_) p_->dc_->DrawBitmap(b->bmp.Get(), &d, opacity, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, src ? &s : nullptr, nullptr);
    else p_->rt_->DrawBitmap(b->bmp.Get(), &d, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, src ? &s : nullptr);
}

void Gfx::aliased(bool on) { p_->rt_->SetAntialiasMode(on || p_->classic_ ? D2D1_ANTIALIAS_MODE_ALIASED : D2D1_ANTIALIAS_MODE_PER_PRIMITIVE); }

Geometry Gfx::geometry(const PathData& path) { return wrap(pathGeometry(p_->d2d_.Get(), path).Get()); }

Geometry Gfx::transformed(const Geometry& g, const Affine& m) {
    if (!g) return nullptr;
    ComPtr<ID2D1TransformedGeometry> t;
    p_->d2d_->CreateTransformedGeometry(g->geometry.Get(), d2(m), &t);
    return t ? wrap(t.Get()) : nullptr;
}

void Gfx::fillGeometry(const Geometry& g, const Color& c) {
    if (g && c.a > 0) p_->rt_->FillGeometry(g->geometry.Get(), p_->brush(c));
}

void Gfx::strokeGeometry(const Geometry& g, const Color& c, float width, bool dashed) {
    if (g && c.a > 0) p_->rt_->DrawGeometry(g->geometry.Get(), p_->brush(c), width, p_->strokeStyle(dashed));
}

ID2D1StrokeStyle* Gfx::Impl::strokeStyle(bool dashed) {
    ComPtr<ID2D1StrokeStyle>& s = dashed ? dashed_ : round_;
    if (!s) {
        D2D1_STROKE_STYLE_PROPERTIES p = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10.0f, dashed ? D2D1_DASH_STYLE_CUSTOM : D2D1_DASH_STYLE_SOLID, 0.0f);
        float dashes[] = {0.1f, 2.6f};
        d2d_->CreateStrokeStyle(p, dashed ? dashes : nullptr, dashed ? 2 : 0, &s);
    }
    return s.Get();
}

void Gfx::disc(float x, float y, float r, const Color& c) {
    if (c.a > 0) p_->rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), r, r), p_->brush(c));
}

void Gfx::ring(float x, float y, float r, const Color& c, float width) {
    if (c.a > 0) p_->rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), r, r), p_->brush(c), width);
}

Bitmap Gfx::sprite(float widthDip, float heightDip, const std::function<void()>& paint, float& outW, float& outH) {
    Impl& m = *p_;
    UINT pw = UINT(std::max(1.0f, std::ceil(widthDip * m.scale_))), ph = UINT(std::max(1.0f, std::ceil(heightDip * m.scale_)));
    D2D1_SIZE_F dip = D2D1::SizeF(float(pw) / m.scale_, float(ph) / m.scale_);
    D2D1_SIZE_U px = D2D1::SizeU(pw, ph);
    D2D1_PIXEL_FORMAT fmt = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    ComPtr<ID2D1BitmapRenderTarget> brt;
    if (FAILED(m.rt_->CreateCompatibleRenderTarget(&dip, &px, &fmt, D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS_NONE, &brt))) return nullptr;
    brt->SetTextAntialiasMode(m.classic_ ? D2D1_TEXT_ANTIALIAS_MODE_ALIASED : D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    brt->SetAntialiasMode(m.classic_ ? D2D1_ANTIALIAS_MODE_ALIASED : D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    if (m.params_ && !m.classic_) brt->SetTextRenderingParams(m.params_.Get());
    brt->BeginDraw();
    brt->Clear(D2D1::ColorF(0, 0, 0, 0));
    ComPtr<ID2D1RenderTarget> outer = m.rt_;
    ComPtr<ID2D1DeviceContext> outerDc = m.dc_;
    std::vector<D2D1_MATRIX_3X2_F> saved;
    saved.swap(m.transforms_);
    brt.As(&m.rt_);
    brt.As(&m.dc_);
    paint();
    m.rt_ = outer;
    m.dc_ = outerDc;
    m.transforms_.swap(saved);
    if (FAILED(brt->EndDraw())) return nullptr;
    auto out = std::make_shared<Image>();
    brt->GetBitmap(&out->bmp);
    outW = dip.width;
    outH = dip.height;
    return out;
}

void Gfx::drawSprite(const Bitmap& b, float x, float y, float w, float h, float opacity, bool snap) {
    if (!b || opacity <= 0.003f) return;
    float s = p_->scale_;
    if (snap) {
        x = std::round(x * s) / s;
        y = std::round(y * s) / s;
    }
    p_->rt_->DrawBitmap(b->bmp.Get(), D2D1::RectF(x, y, x + w, y + h), std::min(1.0f, opacity), D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
}

Geometry Gfx::outline(const Layout& layout) {
    if (!layout) return nullptr;
    OutlineSink sink(p_->d2d_.Get());
    layout->dw->Draw(nullptr, &sink, 0, 0);
    if (sink.parts.empty()) return nullptr;
    std::vector<ID2D1Geometry*> raw;
    for (auto& p : sink.parts) raw.push_back(p.Get());
    ComPtr<ID2D1GeometryGroup> group;
    p_->d2d_->CreateGeometryGroup(D2D1_FILL_MODE_WINDING, raw.data(), UINT32(raw.size()), &group);
    return group ? wrap(group.Get()) : nullptr;
}

}
