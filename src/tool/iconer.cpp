#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

using Microsoft::WRL::ComPtr;

namespace {

struct Rgb { float r, g, b; };
struct Pt { float x, y; };

float toLinear(float c) {
    c /= 255.0f;
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

uint8_t toSrgb(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    float s = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
    return uint8_t(std::lround(s * 255.0f));
}

Rgb lin(int r, int g, int b) { return {toLinear(float(r)), toLinear(float(g)), toLinear(float(b))}; }
Rgb mix(Rgb a, Rgb b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
Rgb scaled(Rgb a, float k) { return {a.r * k, a.g * k, a.b * k}; }

bool inside(const std::vector<Pt>& p, float x, float y) {
    bool in = false;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
        if ((p[i].y > y) != (p[j].y > y) && x < (p[j].x - p[i].x) * (y - p[i].y) / (p[j].y - p[i].y) + p[i].x) in = !in;
    return in;
}

enum class Fill { Ground, Paper, Rule };

struct Shape {
    std::vector<Pt> poly;
    Fill fill;
};

struct Mark {
    float size = 0, ground0 = 0, ground1 = 0;
    std::vector<Shape> shapes;
};

Mark layout(int s) {
    const float slope = -0.28f;
    float k = float(s) / 256.0f;
    float c = float(s) * 0.5f;
    auto snap = [&](float v) { return float(std::lround(v * k)); };
    Mark m;
    m.size = float(s);
    m.ground0 = snap(16);
    m.ground1 = float(s) - m.ground0;
    int rw = std::max(2, 2 * int(std::lround(4 * k)));
    int gap = int(std::floor(4 * k + 0.2f));
    float rl = c - float(rw / 2), rr = c + float(rw / 2);
    float il = rl - float(gap), ir = rr + float(gap);
    float ol = snap(44), orr = float(s) - ol;
    float h = 2.0f * float(std::lround(72 * k));
    float g0 = m.ground0, g1 = m.ground1;
    m.shapes.push_back({{{g0, g0}, {g1, g0}, {g1, g1}, {g0, g1}}, Fill::Ground});
    if (s >= 32) {
        float y0 = std::round(c - h * 0.5f - slope * (orr - ol) * 0.5f);
        auto top = [&](float x) { return y0 + slope * (x - ol); };
        m.shapes.push_back({{{ol, top(ol)}, {il, top(il)}, {il, top(il) + h}, {ol, top(ol) + h}}, Fill::Paper});
        m.shapes.push_back({{{ir, top(ir)}, {orr, top(orr)}, {orr, top(orr) + h}, {ir, top(ir) + h}}, Fill::Paper});
    } else {
        float step = 2.0f * std::max(1.0f, float(std::lround(-slope * ((orr + ir) - (ol + il)) * 0.25f)));
        float lt = c - h * 0.5f + step * 0.5f, rt = lt - step;
        m.shapes.push_back({{{ol, lt}, {il, lt}, {il, lt + h}, {ol, lt + h}}, Fill::Paper});
        m.shapes.push_back({{{ir, rt}, {orr, rt}, {orr, rt + h}, {ir, rt + h}}, Fill::Paper});
    }
    m.shapes.push_back({{{rl, g0}, {rr, g0}, {rr, g1}, {rl, g1}}, Fill::Rule});
    return m;
}

const Rgb kGroundLit = lin(48, 43, 38);
const Rgb kGroundShade = lin(12, 11, 10);
const Rgb kPaper = lin(242, 235, 221);
const Rgb kRubric = lin(172, 36, 26);

Rgb shade(const Mark& m, Fill f, float x, float y) {
    float u = (x - m.ground0) / (m.ground1 - m.ground0);
    float v = (y - m.ground0) / (m.ground1 - m.ground0);
    float d = std::clamp(std::hypot(u + 0.2f, v + 0.2f) / std::hypot(1.2f, 1.2f), 0.0f, 1.0f);
    switch (f) {
        case Fill::Ground: return mix(kGroundLit, kGroundShade, d * d * (3 - 2 * d));
        case Fill::Paper: return scaled(kPaper, 1.05f - 0.17f * d);
        case Fill::Rule: return scaled(kRubric, 1.12f - 0.28f * d);
    }
    return {};
}

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> bgra;
};

Image render(int s) {
    Mark m = layout(s);
    Image img;
    img.w = img.h = s;
    img.bgra.assign(size_t(s) * s * 4, 0);
    const int n = 16;
    for (int py = 0; py < s; ++py) {
        for (int px = 0; px < s; ++px) {
            float ar = 0, ag = 0, ab = 0, cover = 0;
            for (int sy = 0; sy < n; ++sy) {
                float y = float(py) + (float(sy) + 0.5f) / n;
                for (int sx = 0; sx < n; ++sx) {
                    float x = float(px) + (float(sx) + 0.5f) / n;
                    const Shape* top = nullptr;
                    for (const Shape& sh : m.shapes)
                        if (inside(sh.poly, x, y)) top = &sh;
                    if (!top) continue;
                    Rgb col = shade(m, top->fill, x, y);
                    ar += col.r; ag += col.g; ab += col.b; cover += 1;
                }
            }
            if (cover <= 0) continue;
            uint8_t* o = &img.bgra[(size_t(py) * s + px) * 4];
            o[0] = toSrgb(ab / cover);
            o[1] = toSrgb(ag / cover);
            o[2] = toSrgb(ar / cover);
            o[3] = uint8_t(std::lround(cover / float(n * n) * 255.0f));
        }
    }
    return img;
}

std::vector<uint8_t> encodePng(IWICImagingFactory* wic, int w, int h, const uint8_t* bgra) {
    std::vector<uint8_t> out;
    ComPtr<IStream> stream;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream))) return out;
    ComPtr<IWICBitmapEncoder> enc;
    ComPtr<IWICBitmapFrameEncode> frame;
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) ||
        FAILED(enc->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(enc->CreateNewFrame(&frame, nullptr)) ||
        FAILED(frame->Initialize(nullptr)) ||
        FAILED(frame->SetSize(UINT(w), UINT(h))) ||
        FAILED(frame->SetPixelFormat(&fmt)) ||
        FAILED(frame->WritePixels(UINT(h), UINT(w * 4), UINT(w * h * 4), const_cast<BYTE*>(bgra))) ||
        FAILED(frame->Commit()) ||
        FAILED(enc->Commit()))
        return out;
    STATSTG st{};
    stream->Stat(&st, STATFLAG_NONAME);
    out.resize(size_t(st.cbSize.QuadPart));
    LARGE_INTEGER zero{};
    stream->Seek(zero, STREAM_SEEK_SET, nullptr);
    ULONG got = 0;
    stream->Read(out.data(), ULONG(out.size()), &got);
    out.resize(got);
    return out;
}

std::vector<uint8_t> encodeDib(const Image& img) {
    int w = img.w, h = img.h;
    int maskStride = ((w + 31) / 32) * 4;
    BITMAPINFOHEADER bi{};
    bi.biSize = sizeof(bi);
    bi.biWidth = w;
    bi.biHeight = h * 2;
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    bi.biCompression = BI_RGB;
    bi.biSizeImage = DWORD(w * h * 4 + maskStride * h);
    std::vector<uint8_t> out(sizeof(bi));
    memcpy(out.data(), &bi, sizeof(bi));
    for (int y = h - 1; y >= 0; --y) {
        const uint8_t* row = &img.bgra[size_t(y) * w * 4];
        out.insert(out.end(), row, row + w * 4);
    }
    for (int y = h - 1; y >= 0; --y) {
        std::vector<uint8_t> row(size_t(maskStride), 0);
        for (int x = 0; x < w; ++x)
            if (img.bgra[(size_t(y) * w + x) * 4 + 3] == 0) row[size_t(x / 8)] |= uint8_t(0x80 >> (x % 8));
        out.insert(out.end(), row.begin(), row.end());
    }
    return out;
}

bool writeFile(const std::wstring& path, const std::vector<uint8_t>& data) {
    if (data.empty()) return false;
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    fclose(f);
    return ok;
}

template <class T> void put(std::vector<uint8_t>& v, T x) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&x);
    v.insert(v.end(), p, p + sizeof(T));
}

std::vector<uint8_t> buildIco(IWICImagingFactory* wic, const std::vector<Image>& images) {
    std::vector<std::vector<uint8_t>> blobs;
    for (const Image& img : images) blobs.push_back(img.w >= 256 ? encodePng(wic, img.w, img.h, img.bgra.data()) : encodeDib(img));
    std::vector<uint8_t> out;
    put<uint16_t>(out, 0);
    put<uint16_t>(out, 1);
    put<uint16_t>(out, uint16_t(images.size()));
    uint32_t offset = uint32_t(6 + 16 * images.size());
    for (size_t i = 0; i < images.size(); ++i) {
        if (blobs[i].empty()) return {};
        put<uint8_t>(out, uint8_t(images[i].w >= 256 ? 0 : images[i].w));
        put<uint8_t>(out, uint8_t(images[i].h >= 256 ? 0 : images[i].h));
        put<uint8_t>(out, 0);
        put<uint8_t>(out, 0);
        put<uint16_t>(out, 1);
        put<uint16_t>(out, 32);
        put<uint32_t>(out, uint32_t(blobs[i].size()));
        put<uint32_t>(out, offset);
        offset += uint32_t(blobs[i].size());
    }
    for (auto& b : blobs) out.insert(out.end(), b.begin(), b.end());
    return out;
}

struct Sheet {
    int w = 0, h = 0;
    std::vector<uint8_t> bgra;
    void fill(int x0, int y0, int x1, int y1, int r, int g, int b) {
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                uint8_t* o = &bgra[(size_t(y) * w + x) * 4];
                o[0] = uint8_t(b); o[1] = uint8_t(g); o[2] = uint8_t(r); o[3] = 255;
            }
    }
    void blit(const Image& img, int x0, int y0, int zoom) {
        for (int y = 0; y < img.h * zoom; ++y)
            for (int x = 0; x < img.w * zoom; ++x) {
                const uint8_t* s = &img.bgra[(size_t(y / zoom) * img.w + x / zoom) * 4];
                uint8_t* o = &bgra[(size_t(y0 + y) * w + x0 + x) * 4];
                float a = s[3] / 255.0f;
                for (int c = 0; c < 3; ++c) o[c] = uint8_t(std::lround(s[c] * a + o[c] * (1 - a)));
            }
    }
};

std::vector<uint8_t> previewSheet(IWICImagingFactory* wic, const std::vector<Image>& images) {
    const int row[] = {16, 20, 24, 32, 40, 48, 64, 96, 128, 256};
    const int zoomed[][2] = {{16, 12}, {20, 10}, {24, 8}, {32, 6}, {48, 4}};
    auto find = [&](int s) -> const Image& {
        for (const Image& i : images)
            if (i.w == s) return i;
        return images.back();
    };
    const int pad = 40, gapX = 32, panelH = pad + 256 + pad + 192 + pad;
    int rowW = pad * 2, zoomW = pad;
    for (int s : row) rowW += s + gapX;
    for (auto& z : zoomed) zoomW += z[0] * z[1] + pad;
    int width = std::max(rowW, zoomW);
    Sheet sh;
    sh.w = width;
    sh.h = panelH * 2;
    sh.bgra.assign(size_t(sh.w) * sh.h * 4, 255);
    const int bgs[2][3] = {{243, 243, 243}, {32, 32, 32}};
    for (int p = 0; p < 2; ++p) {
        int y0 = p * panelH;
        sh.fill(0, y0, sh.w, y0 + panelH, bgs[p][0], bgs[p][1], bgs[p][2]);
        int x = pad;
        for (int s : row) {
            sh.blit(find(s), x, y0 + pad + 256 - s, 1);
            x += s + gapX;
        }
        x = pad;
        for (auto& z : zoomed) {
            sh.blit(find(z[0]), x, y0 + pad + 256 + pad, z[1]);
            x += z[0] * z[1] + pad;
        }
    }
    return encodePng(wic, sh.w, sh.h, sh.bgra.data());
}

}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        fwprintf(stderr, L"usage: skrif-icon out.ico [preview.png] [large.png]\n");
        return 1;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return 1;
    const int sizes[] = {16, 20, 24, 30, 32, 36, 40, 48, 60, 64, 72, 80, 96, 128, 256};
    std::vector<Image> images;
    for (int s : sizes) images.push_back(render(s));
    if (!writeFile(argv[1], buildIco(wic.Get(), images))) return 1;
    if (argc >= 3 && !writeFile(argv[2], previewSheet(wic.Get(), images))) return 1;
    if (argc >= 4 && !writeFile(argv[3], encodePng(wic.Get(), images.back().w, images.back().h, images.back().bgra.data()))) return 1;
    return 0;
}
