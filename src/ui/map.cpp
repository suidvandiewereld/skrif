#include "app.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cwctype>
#include <mutex>
#include <set>
#include <thread>

namespace skrif {

static Color withAlpha(const Color& c, float a) { return Color{c.r, c.g, c.b, c.a * a}; }

struct TileJob {
    uint64_t key;
    int level, tx, ty;
    bool dark;
};

struct TileDone {
    uint64_t key;
    std::vector<uint32_t> px;
};

static uint64_t tileKey(int level, int tx, int ty, bool dark) {
    return (uint64_t(dark) << 62) | (uint64_t(level) << 48) | (uint64_t(uint32_t(tx)) << 24) | uint64_t(uint32_t(ty));
}

class DemCache {
public:
    explicit DemCache(const Atlas& a) : atlas_(a) {}
    std::shared_ptr<const std::vector<int16_t>> get(int level, int tx, int ty) {
        uint64_t key = tileKey(level, tx, ty, false);
        {
            std::lock_guard<std::mutex> lock(m_);
            auto it = map_.find(key);
            if (it != map_.end()) return it->second;
        }
        if (!atlas_.hasTile(level, tx, ty)) return nullptr;
        auto px = std::make_shared<std::vector<int16_t>>(kTile * kTile);
        if (!atlas_.tile(level, tx, ty, px->data())) return nullptr;
        std::lock_guard<std::mutex> lock(m_);
        map_[key] = px;
        order_.push_back(key);
        while (order_.size() > 420) {
            map_.erase(order_.front());
            order_.pop_front();
        }
        return px;
    }

private:
    const Atlas& atlas_;
    std::mutex m_;
    std::unordered_map<uint64_t, std::shared_ptr<const std::vector<int16_t>>> map_;
    std::deque<uint64_t> order_;
};

namespace {

struct Stop {
    float e, r, g, b;
};

struct Palette {
    Stop land[8];
    int landN;
    float shallow[3], deep[3], shadow[3], light[3], coast[3];
    float coastA, shadowFloor, lightGain;
};

const Palette kLight = {
    {{-500, 221, 219, 202}, {0, 225, 222, 204}, {250, 229, 223, 201}, {700, 224, 212, 184}, {1300, 212, 195, 163}, {2100, 199, 184, 158}, {3100, 199, 192, 182}, {4600, 230, 227, 222}},
    8,
    {207, 217, 217}, {184, 199, 203}, {92, 88, 97}, {251, 248, 241}, {74, 70, 66},
    0.62f, 0.22f, 0.62f};

const Palette kDark = {
    {{-500, 36, 34, 30}, {0, 39, 36, 31}, {300, 43, 39, 33}, {900, 50, 45, 38}, {1800, 57, 52, 45}, {2800, 64, 60, 55}, {4200, 74, 70, 66}, {5200, 80, 76, 72}},
    8,
    {22, 27, 30}, {13, 16, 19}, {7, 6, 6}, {128, 117, 101}, {150, 140, 124},
    0.55f, 0.40f, 0.65f};

struct Lut {
    std::vector<float> rgb;
    explicit Lut(const Palette& p) : rgb(6001 * 3) {
        for (int i = 0; i <= 6000; ++i) {
            float e = float(i - 600);
            int k = 0;
            while (k + 1 < p.landN && p.land[k + 1].e < e) ++k;
            const Stop& a = p.land[k];
            const Stop& b = p.land[std::min(k + 1, p.landN - 1)];
            float t = b.e > a.e ? std::clamp((e - a.e) / (b.e - a.e), 0.0f, 1.0f) : 0.0f;
            rgb[i * 3 + 0] = a.r + (b.r - a.r) * t;
            rgb[i * 3 + 1] = a.g + (b.g - a.g) * t;
            rgb[i * 3 + 2] = a.b + (b.b - a.b) * t;
        }
    }
    const float* at(float e) const { return &rgb[size_t(std::clamp(int(e) + 600, 0, 6000)) * 3]; }
};

struct Sampler {
    const Atlas& at;
    DemCache& cache;
    struct Slot {
        int level = -1, tx = 0, ty = 0;
        std::shared_ptr<const std::vector<int16_t>> p;
        bool missing = false;
    } slots[8];
    int next = 0;

    const int16_t* tile(int level, int tx, int ty) {
        for (Slot& s : slots)
            if (s.level == level && s.tx == tx && s.ty == ty) return s.missing ? nullptr : s.p->data();
        Slot& s = slots[next];
        next = (next + 1) % 8;
        s.level = level;
        s.tx = tx;
        s.ty = ty;
        s.p = cache.get(level, tx, ty);
        s.missing = !s.p;
        return s.missing ? nullptr : s.p->data();
    }

    bool covered(int level, int tx, int ty) const {
        const MapInfo& mi = at.info();
        const int32_t* c = mi.cover[level];
        return tx >= c[0] && ty >= c[1] && tx < c[0] + c[2] && ty < c[1] + c[3];
    }

    void pixel(int level, int gx, int gy, float& e, float& f) {
        int W = at.cols(level) * kTile, H = at.rows(level) * kTile;
        gx = std::clamp(gx, 0, W - 1);
        gy = std::clamp(gy, 0, H - 1);
        int tx = gx >> 8, ty = gy >> 8;
        if (const int16_t* t = tile(level, tx, ty)) {
            int v = t[(gy & 255) * kTile + (gx & 255)];
            if (v < -10000) { e = float(v + kSeaOffset); f = std::min(e, -1.0f); }
            else { e = float(v); f = std::max(e, 1.0f); }
            return;
        }
        if (level == 0) { e = -3000; f = -3000; return; }
        double r = at.res(level);
        double x = at.info().x0 + (gx + 0.5) * r, y = at.info().ytop - (gy + 0.5) * r;
        bilinear(level - 1, x, y, e, f);
        if (at.seaTile(level, tx, ty)) { e = std::min(e, -1.0f); f = std::min(f, -1.0f); }
    }

    void bilinear(int level, double x, double y, float& e, float& f) {
        double r = at.res(level);
        double px = (x - at.info().x0) / r - 0.5, py = (at.info().ytop - y) / r - 0.5;
        double fx = std::floor(px), fy = std::floor(py);
        int x0 = int(fx), y0 = int(fy);
        float tx = float(px - fx), ty = float(py - fy);
        float e00, f00, e10, f10, e01, f01, e11, f11;
        pixel(level, x0, y0, e00, f00);
        pixel(level, x0 + 1, y0, e10, f10);
        pixel(level, x0, y0 + 1, e01, f01);
        pixel(level, x0 + 1, y0 + 1, e11, f11);
        e = (e00 * (1 - tx) + e10 * tx) * (1 - ty) + (e01 * (1 - tx) + e11 * tx) * ty;
        f = (f00 * (1 - tx) + f10 * tx) * (1 - ty) + (f01 * (1 - tx) + f11 * tx) * ty;
    }

    void bicubic(int level, double x, double y, float& e, float& f) {
        double r = at.res(level);
        double px = (x - at.info().x0) / r - 0.5, py = (at.info().ytop - y) / r - 0.5;
        double fx = std::floor(px), fy = std::floor(py);
        int x0 = int(fx), y0 = int(fy);
        float t = float(px - fx), u = float(py - fy);
        float wx[4] = {(-t * t * t + 2 * t * t - t) * 0.5f, (3 * t * t * t - 5 * t * t + 2) * 0.5f, (-3 * t * t * t + 4 * t * t + t) * 0.5f, (t * t * t - t * t) * 0.5f};
        float wy[4] = {(-u * u * u + 2 * u * u - u) * 0.5f, (3 * u * u * u - 5 * u * u + 2) * 0.5f, (-3 * u * u * u + 4 * u * u + u) * 0.5f, (u * u * u - u * u) * 0.5f};
        e = f = 0;
        for (int j = 0; j < 4; ++j) {
            float re = 0, rf = 0;
            for (int i = 0; i < 4; ++i) {
                float pe, pf;
                pixel(level, x0 - 1 + i, y0 - 1 + j, pe, pf);
                re += pe * wx[i];
                rf += pf * wx[i];
            }
            e += re * wy[j];
            f += rf * wy[j];
        }
    }
};

}

struct WaterChunk {
    bool area = false;
    int rank = 0;
    double minx = 0, miny = 0, maxx = 0, maxy = 0;
    std::vector<float> pts;
    std::vector<uint32_t> rings;
};

struct Painter {
    ComPtr<ID2D1Factory> factory;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<ID2D1RenderTarget> rt;
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<ID2D1StrokeStyle> round;
    std::vector<ComPtr<ID2D1PathGeometry>> geoms;
    bool ok = false;

    bool init(size_t chunks) {
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()))) return false;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
        if (FAILED(wic->CreateBitmap(kTile, kTile, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap))) return false;
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);
        if (FAILED(factory->CreateWicBitmapRenderTarget(bitmap.Get(), props, &rt))) return false;
        rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &brush);
        D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
        factory->CreateStrokeStyle(sp, nullptr, 0, &round);
        geoms.resize(chunks);
        ok = brush && round;
        return ok;
    }

    ID2D1PathGeometry* geometry(size_t i, const WaterChunk& c) {
        if (geoms[i]) return geoms[i].Get();
        ComPtr<ID2D1PathGeometry> g;
        factory->CreatePathGeometry(&g);
        ComPtr<ID2D1GeometrySink> sink;
        g->Open(&sink);
        sink->SetFillMode(D2D1_FILL_MODE_ALTERNATE);
        for (size_t r = 0; r + 1 < c.rings.size(); ++r) {
            uint32_t a = c.rings[r], b = c.rings[r + 1];
            if (b - a < 2) continue;
            sink->BeginFigure(D2D1::Point2F(c.pts[a * 2], c.pts[a * 2 + 1]), c.area ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
            for (uint32_t k = a + 1; k < b; ++k) sink->AddLine(D2D1::Point2F(c.pts[k * 2], c.pts[k * 2 + 1]));
            sink->EndFigure(c.area ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
        }
        sink->Close();
        geoms[i] = g;
        return g.Get();
    }
};

class MapEngine {
public:
    MapEngine(const Atlas& a, std::vector<WaterChunk> water, bool threaded) : atlas(a), dem(a), water_(std::move(water)), light_(kLight), dark_(kDark) {
        if (!threaded) return;
        unsigned hc = std::max(2u, std::thread::hardware_concurrency());
        unsigned n = std::clamp(hc / 2, 1u, 4u);
        for (unsigned i = 0; i < n; ++i) threads_.emplace_back([this] { work(); });
    }
    ~MapEngine() {
        {
            std::lock_guard<std::mutex> lock(m_);
            stop_ = true;
        }
        cv_.notify_all();
        for (auto& t : threads_) t.join();
    }
    bool threaded() const { return !threads_.empty(); }
    void want(const std::vector<TileJob>& jobs) {
        std::lock_guard<std::mutex> lock(m_);
        jobs_.clear();
        for (const TileJob& j : jobs)
            if (!running_.count(j.key)) jobs_.push_back(j);
        if (!jobs_.empty()) cv_.notify_all();
    }
    void collect(std::vector<TileDone>& out) {
        std::lock_guard<std::mutex> lock(m_);
        for (TileDone& d : done_) out.push_back(std::move(d));
        done_.clear();
    }
    void renderHere(const TileJob& job, std::vector<uint32_t>& out) {
        if (!local_.ok) local_.init(water_.size());
        render(job, out, local_.ok ? &local_ : nullptr);
    }

    const Atlas& atlas;
    DemCache dem;

private:
    void render(const TileJob& job, std::vector<uint32_t>& out, Painter* painter);
    void paintWater(const TileJob& job, std::vector<uint32_t>& out, Painter& p);
    void work() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        Painter painter;
        painter.init(water_.size());
        for (;;) {
            TileJob job;
            {
                std::unique_lock<std::mutex> lock(m_);
                cv_.wait(lock, [this] { return stop_ || !jobs_.empty(); });
                if (stop_) break;
                job = jobs_.front();
                jobs_.pop_front();
                running_.insert(job.key);
            }
            TileDone d;
            d.key = job.key;
            render(job, d.px, painter.ok ? &painter : nullptr);
            std::lock_guard<std::mutex> lock(m_);
            running_.erase(job.key);
            done_.push_back(std::move(d));
        }
        painter = Painter();
        CoUninitialize();
    }
    std::vector<WaterChunk> water_;
    Lut light_, dark_;
    Painter local_;
    std::vector<std::thread> threads_;
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<TileJob> jobs_;
    std::set<uint64_t> running_;
    std::vector<TileDone> done_;
    bool stop_ = false;
};

namespace {

struct Patch {
    int gx0 = 0, gy0 = 0, w = 0, h = 0, level = 0;
    std::vector<float> e, f;

    void fill(Sampler& s, int lv, double xmin, double xmax, double ymin, double ymax) {
        level = lv;
        double r = s.at.res(lv);
        const MapInfo& mi = s.at.info();
        gx0 = int(std::floor((xmin - mi.x0) / r - 0.5)) - 1;
        int gx1 = int(std::floor((xmax - mi.x0) / r - 0.5)) + 3;
        gy0 = int(std::floor((mi.ytop - ymax) / r - 0.5)) - 1;
        int gy1 = int(std::floor((mi.ytop - ymin) / r - 0.5)) + 3;
        w = gx1 - gx0 + 1;
        h = gy1 - gy0 + 1;
        e.resize(size_t(w) * h);
        f.resize(size_t(w) * h);
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i) s.pixel(lv, gx0 + i, gy0 + j, e[size_t(j) * w + i], f[size_t(j) * w + i]);
    }

    void bicubic(const MapInfo& mi, double r, double x, double y, float& oe, float& of) const {
        double px = (x - mi.x0) / r - 0.5 - gx0, py = (mi.ytop - y) / r - 0.5 - gy0;
        int x0 = int(std::floor(px)), y0 = int(std::floor(py));
        float t = float(px - x0), u = float(py - y0);
        float wx[4] = {(-t * t * t + 2 * t * t - t) * 0.5f, (3 * t * t * t - 5 * t * t + 2) * 0.5f, (-3 * t * t * t + 4 * t * t + t) * 0.5f, (t * t * t - t * t) * 0.5f};
        float wy[4] = {(-u * u * u + 2 * u * u - u) * 0.5f, (3 * u * u * u - 5 * u * u + 2) * 0.5f, (-3 * u * u * u + 4 * u * u + u) * 0.5f, (u * u * u - u * u) * 0.5f};
        oe = of = 0;
        for (int j = 0; j < 4; ++j) {
            int yy = std::clamp(y0 - 1 + j, 0, h - 1);
            float re = 0, rf = 0;
            for (int i = 0; i < 4; ++i) {
                int xx = std::clamp(x0 - 1 + i, 0, w - 1);
                re += e[size_t(yy) * w + xx] * wx[i];
                rf += f[size_t(yy) * w + xx] * wx[i];
            }
            oe += re * wy[j];
            of += rf * wy[j];
        }
    }
};

}

void MapEngine::render(const TileJob& job, std::vector<uint32_t>& out, Painter* painter) {
    const MapInfo& mi = atlas.info();
    int L = job.level;
    int maxDem = int(mi.levels) - 1;
    double r = mi.res0 / double(1 << L);
    Sampler s{atlas, dem};
    int dl = std::min(L, maxDem);
    while (dl > 0 && !s.covered(dl, job.tx >> (L - dl), job.ty >> (L - dl))) --dl;
    const int G = kTile + 2;
    std::vector<float> E(size_t(G) * G), F(size_t(G) * G);
    double rd = atlas.res(dl);
    const int32_t* cov = mi.cover[dl];
    double cx0 = mi.x0 + cov[0] * kTile * rd, cx1 = mi.x0 + (cov[0] + cov[2]) * kTile * rd;
    double cy1 = mi.ytop - cov[1] * kTile * rd, cy0 = mi.ytop - (cov[1] + cov[3]) * kTile * rd;
    bool edgeL = cov[0] > 0, edgeR = cov[0] + cov[2] < atlas.cols(dl), edgeT = cov[1] > 0, edgeB = cov[1] + cov[3] < atlas.rows(dl);
    double ramp = rd * 40.0;
    double xmin = mi.x0 + (double(job.tx) * kTile - 1) * r, xmax = mi.x0 + (double(job.tx) * kTile + kTile + 1) * r;
    double ymax = mi.ytop - (double(job.ty) * kTile - 1) * r, ymin = mi.ytop - (double(job.ty) * kTile + kTile + 1) * r;
    Patch fine, coarse;
    if (dl != L) fine.fill(s, dl, xmin, xmax, ymin, ymax);
    bool blend = false;
    if (dl > 0) {
        double d = 1e18;
        if (edgeL) d = std::min(d, xmin - cx0);
        if (edgeR) d = std::min(d, cx1 - xmax);
        if (edgeB) d = std::min(d, ymin - cy0);
        if (edgeT) d = std::min(d, cy1 - ymax);
        blend = d < ramp;
        if (blend) coarse.fill(s, dl - 1, xmin, xmax, ymin, ymax);
    }
    double rc = dl > 0 ? atlas.res(dl - 1) : rd;
    bool anySea = false;
    for (int j = 0; j < G; ++j)
        for (int i = 0; i < G; ++i) {
            double x = mi.x0 + (double(job.tx) * kTile + (i - 1) + 0.5) * r;
            double y = mi.ytop - (double(job.ty) * kTile + (j - 1) + 0.5) * r;
            float e, f;
            if (dl == L) s.pixel(dl, job.tx * kTile + i - 1, job.ty * kTile + j - 1, e, f);
            else fine.bicubic(mi, rd, x, y, e, f);
            if (blend) {
                double d = 1e18;
                if (edgeL) d = std::min(d, x - cx0);
                if (edgeR) d = std::min(d, cx1 - x);
                if (edgeB) d = std::min(d, y - cy0);
                if (edgeT) d = std::min(d, cy1 - y);
                if (d < ramp) {
                    float w = float(std::clamp(d / ramp, 0.0, 1.0));
                    w = w * w * (3 - 2 * w);
                    float ce, cf;
                    coarse.bicubic(mi, rc, x, y, ce, cf);
                    e = ce + (e - ce) * w;
                    f = cf + (f - cf) * w;
                }
            }
            if (f < 0) anySea = true;
            E[size_t(j) * G + i] = e;
            F[size_t(j) * G + i] = f;
        }
    const int D = 17;
    float depth[D * D] = {};
    if (anySea) {
        const double spread = 14000.0;
        const double ox[5] = {0, spread, -spread, 0, 0}, oy[5] = {0, 0, 0, spread, -spread};
        for (int j = 0; j < D; ++j)
            for (int i = 0; i < D; ++i) {
                double px = mi.x0 + (double(job.tx) * kTile + i * 16.0) * r;
                double py = mi.ytop - (double(job.ty) * kTile + j * 16.0) * r;
                float acc = 0, de, df;
                for (int q = 0; q < 5; ++q) {
                    s.bilinear(q == 0 ? std::min(dl, 1) : 0, px + ox[q], py + oy[q], de, df);
                    acc += std::min(de, -1.0f);
                }
                depth[j * D + i] = acc / 5.0f;
            }
    }
    const Palette& P = job.dark ? kDark : kLight;
    const Lut& lut = job.dark ? dark_ : light_;
    float ex = float(std::clamp(std::pow(r / 80.0, 0.36), 1.15, 3.8));
    float inv2r = float(1.0 / (2.0 * r)) * ex;
    const float l1[3] = {-0.5417f, 0.5417f, 0.6428f}, l2[3] = {-0.7071f, 0.0f, 0.7071f}, l3[3] = {0.0f, 0.7071f, 0.7071f};
    const float flat = 0.6f * l1[2] + 0.2f * l2[2] + 0.2f * l3[2];
    out.resize(size_t(kTile) * kTile);
    for (int j = 0; j < kTile; ++j)
        for (int i = 0; i < kTile; ++i) {
            size_t c = size_t(j + 1) * G + (i + 1);
            float e = E[c];
            float gx = (E[c + 1] - E[c - 1]) * inv2r;
            float gy = (E[c - G] - E[c + G]) * inv2r;
            float len = 1.0f / std::sqrt(gx * gx + gy * gy + 1.0f);
            float nx = -gx * len, ny = -gy * len, nz = len;
            auto dot = [&](const float* l) { return std::max(0.0f, nx * l[0] + ny * l[1] + nz * l[2]); };
            float rel = (0.6f * dot(l1) + 0.2f * dot(l2) + 0.2f * dot(l3)) / flat;
            const float* tint = lut.at(e);
            float lr, lg, lb;
            if (rel < 1.0f) {
                float k = P.shadowFloor + (1.0f - P.shadowFloor) * rel;
                lr = P.shadow[0] + (tint[0] - P.shadow[0]) * k;
                lg = P.shadow[1] + (tint[1] - P.shadow[1]) * k;
                lb = P.shadow[2] + (tint[2] - P.shadow[2]) * k;
            } else {
                float k = std::min(1.0f, (rel - 1.0f) * 0.9f) * P.lightGain;
                lr = tint[0] + (P.light[0] - tint[0]) * k;
                lg = tint[1] + (P.light[1] - tint[1]) * k;
                lb = tint[2] + (P.light[2] - tint[2]) * k;
            }
            float fv = F[c];
            float gfx = (F[c + 1] - F[c - 1]) * 0.5f, gfy = (F[c - G] - F[c + G]) * 0.5f;
            float grad = std::sqrt(gfx * gfx + gfy * gfy);
            float fs = std::clamp(fv / std::max(grad, 0.001f), -12.0f, 12.0f);
            bool up = fv > 0;
            if ((F[c - 1] > 0) == up && (F[c + 1] > 0) == up && (F[c - G] > 0) == up && (F[c + G] > 0) == up) fs = up ? 12.0f : -12.0f;
            float land = std::clamp(0.5f + fs, 0.0f, 1.0f);
            float r0 = 0, g0 = 0, b0 = 0;
            if (land < 1.0f) {
                float u = (i + 0.5f) / 16.0f, v = (j + 0.5f) / 16.0f;
                int ix = std::min(int(u), D - 2), iy = std::min(int(v), D - 2);
                float fu = u - ix, fv2 = v - iy;
                float dd = (depth[iy * D + ix] * (1 - fu) + depth[iy * D + ix + 1] * fu) * (1 - fv2) + (depth[(iy + 1) * D + ix] * (1 - fu) + depth[(iy + 1) * D + ix + 1] * fu) * fv2;
                float t = std::sqrt(std::clamp(-dd / 2600.0f, 0.0f, 1.0f));
                r0 = P.shallow[0] + (P.deep[0] - P.shallow[0]) * t;
                g0 = P.shallow[1] + (P.deep[1] - P.shallow[1]) * t;
                b0 = P.shallow[2] + (P.deep[2] - P.shallow[2]) * t;
            }
            float R = r0 + (lr - r0) * land, Gc = g0 + (lg - g0) * land, B = b0 + (lb - b0) * land;
            float af = std::fabs(fs);
            float line = af >= 1.05f ? 0.0f : (af <= 0.3f ? 1.0f : 1.0f - (af - 0.3f) / 0.75f);
            line *= P.coastA;
            R += (P.coast[0] - R) * line;
            Gc += (P.coast[1] - Gc) * line;
            B += (P.coast[2] - B) * line;
            uint32_t ri = uint32_t(std::clamp(R, 0.0f, 255.0f) + 0.5f), gi = uint32_t(std::clamp(Gc, 0.0f, 255.0f) + 0.5f), bi = uint32_t(std::clamp(B, 0.0f, 255.0f) + 0.5f);
            out[size_t(j) * kTile + i] = bi | (gi << 8) | (ri << 16) | 0xFF000000u;
        }
    if (painter) paintWater(job, out, *painter);
}

void MapEngine::paintWater(const TileJob& job, std::vector<uint32_t>& out, Painter& p) {
    const MapInfo& mi = atlas.info();
    int L = job.level;
    double r = mi.res0 / double(1 << L);
    double x0 = mi.x0 + double(job.tx) * kTile * r, x1 = x0 + kTile * r;
    double y1 = mi.ytop - double(job.ty) * kTile * r, y0 = y1 - kTile * r;
    double margin = 4 * r;
    std::vector<size_t> hits;
    for (size_t i = 0; i < water_.size(); ++i) {
        const WaterChunk& c = water_[i];
        if (c.maxx < x0 - margin || c.minx > x1 + margin || c.maxy < y0 - margin || c.miny > y1 + margin) continue;
        if (!c.area && L < 2 && c.rank < 2) continue;
        if (!c.area && L < 3 && c.rank < 1) continue;
        if (c.area && L < 2) continue;
        hits.push_back(i);
    }
    if (hits.empty()) return;
    {
        WICRect rc{0, 0, kTile, kTile};
        ComPtr<IWICBitmapLock> lock;
        if (FAILED(p.bitmap->Lock(&rc, WICBitmapLockWrite, &lock))) return;
        UINT stride = 0, size = 0;
        BYTE* data = nullptr;
        lock->GetStride(&stride);
        lock->GetDataPointer(&size, &data);
        for (int j = 0; j < kTile; ++j) memcpy(data + size_t(j) * stride, out.data() + size_t(j) * kTile, kTile * 4);
    }
    bool dark = job.dark;
    D2D1_COLOR_F line = dark ? D2D1::ColorF(96 / 255.0f, 128 / 255.0f, 140 / 255.0f, 0.85f) : D2D1::ColorF(88 / 255.0f, 122 / 255.0f, 136 / 255.0f, 0.85f);
    D2D1_COLOR_F lake = dark ? D2D1::ColorF(22 / 255.0f, 27 / 255.0f, 30 / 255.0f, 1.0f) : D2D1::ColorF(207 / 255.0f, 217 / 255.0f, 217 / 255.0f, 1.0f);
    float k = float(1000.0 / r);
    p.rt->BeginDraw();
    p.rt->SetTransform(D2D1::Matrix3x2F(k, 0, 0, -k, float(-x0 / r), float(y1 / r)));
    for (size_t i : hits) {
        const WaterChunk& c = water_[i];
        ID2D1PathGeometry* g = p.geometry(i, c);
        if (c.area) {
            p.brush->SetColor(lake);
            p.rt->FillGeometry(g, p.brush.Get());
            p.brush->SetColor(D2D1::ColorF(line.r, line.g, line.b, 0.7f));
            p.rt->DrawGeometry(g, p.brush.Get(), 0.9f / k, p.round.Get());
        } else {
            float w = c.rank >= 2 ? (L <= 1 ? 1.1f : L <= 3 ? 1.6f : 2.0f) : c.rank == 1 ? (L <= 3 ? 1.2f : 1.5f) : (L <= 3 ? 0.9f : 1.25f);
            p.brush->SetColor(line);
            p.rt->DrawGeometry(g, p.brush.Get(), w / k, p.round.Get());
        }
    }
    if (FAILED(p.rt->EndDraw())) return;
    WICRect rc{0, 0, kTile, kTile};
    ComPtr<IWICBitmapLock> lock;
    if (FAILED(p.bitmap->Lock(&rc, WICBitmapLockRead, &lock))) return;
    UINT stride = 0, size = 0;
    BYTE* data = nullptr;
    lock->GetStride(&stride);
    lock->GetDataPointer(&size, &data);
    for (int j = 0; j < kTile; ++j) memcpy(out.data() + size_t(j) * kTile, data + size_t(j) * stride, kTile * 4);
}

App::App() = default;
App::~App() { engine_.reset(); }

static float importance(const Atlas& at, int i) {
    const PlaceRec& p = at.place(i);
    float imp = std::log2(1.0f + float(p.kjvCount ? p.kjvCount : p.verseCount));
    switch (PlaceType(p.type)) {
        case PlaceType::Region: imp += 1.2f; break;
        case PlaceType::Water: imp += 1.0f; break;
        case PlaceType::River: imp += 0.6f; break;
        case PlaceType::Mountain: imp += 0.3f; break;
        default: break;
    }
    if (p.confidence < 0.4f) imp -= 1.0f;
    return imp;
}

std::wstring App::placeName(int place) const {
    if (place < 0 || place >= atlas_.placeCount()) return L"";
    std::wstring n = widen(atlas_.str(atlas_.place(place).name));
    if (!n.empty()) n[0] = wchar_t(towupper(n[0]));
    return n;
}

void App::loadJourneys(const std::wstring& path) {
    journeys_.clear();
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return;
    std::string text;
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
    fclose(f);
    ShiftGuard guard(lib_.canon);
    std::vector<std::pair<double, double>> via;
    size_t p = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(p, e - p);
        p = e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty()) continue;
        if (line.rfind("# ", 0) == 0) {
            journeys_.emplace_back();
            journeys_.back().title = line.substr(2);
            via.clear();
            continue;
        }
        if (journeys_.empty()) continue;
        Journey& j = journeys_.back();
        if (line.rfind("range: ", 0) == 0) parseRef(lib_.canon, line.substr(7), j.range);
        else if (line.rfind("about: ", 0) == 0) j.about = line.substr(7);
        else if (line.rfind("> ", 0) == 0) j.note = line.substr(2);
        else if (line.rfind("+ ", 0) == 0) {
            double lon = 0, lat = 0;
            if (sscanf(line.c_str() + 2, "%lf, %lf", &lon, &lat) == 2) via.push_back({lon, lat});
        } else if (line.rfind("* ", 0) == 0) {
            Journey::Stop st;
            std::string rest = line.substr(2);
            std::vector<std::string> parts;
            size_t q = 0;
            while (q <= rest.size()) {
                size_t bar = rest.find('|', q);
                if (bar == std::string::npos) bar = rest.size();
                std::string part = rest.substr(q, bar - q);
                while (!part.empty() && part.front() == ' ') part.erase(0, 1);
                while (!part.empty() && part.back() == ' ') part.pop_back();
                parts.push_back(part);
                q = bar + 1;
            }
            std::string key = parts[0], shown;
            size_t eq = key.find(" = ");
            if (eq != std::string::npos) { shown = key.substr(eq + 3); key = key.substr(0, eq); }
            st.place = atlas_.find(key);
            st.name = !shown.empty() ? shown : st.place >= 0 ? atlas_.str(atlas_.place(st.place).name) : key;
            if (parts.size() > 1) parseRef(lib_.canon, parts[1], st.ref);
            st.sea = parts.size() > 2 && parts[2] == "sea";
            st.via = via;
            via.clear();
            j.stops.push_back(std::move(st));
        }
    }
}

float App::mapScale() const { return std::exp2(map_.logS.v); }

static void viewLimits(const Atlas& at, const Rect& area, float& smin, float& smax) {
    const MapInfo& mi = at.info();
    smin = 14.0f;
    smax = float(std::max((mi.x1 - mi.x0) / std::max(200.0f, area.w), (mi.ytop - mi.ybottom) / std::max(200.0f, area.h)));
}

void App::flyTo(double minx, double miny, double maxx, double maxy, double minScale) {
    float paneFull = std::clamp(g_.width() * 0.36f, 440.0f, 560.0f);
    Rect view{geo_.reader.x, geo_.reader.y, g_.width() - geo_.rail.w - (paneOpen_ ? paneFull : 0.0f), geo_.reader.h};
    float smin, smax;
    viewLimits(atlas_, view, smin, smax);
    double w = std::max(1.0, maxx - minx), h = std::max(1.0, maxy - miny);
    double s = std::max({w / (view.w * 0.62), h / (view.h * 0.62), minScale});
    s = std::clamp(s, double(smin), double(smax));
    double cx = (minx + maxx) * 0.5, cy = (miny + maxy) * 0.5;
    if (!map_.framed) {
        map_.cx = cx;
        map_.cy = cy;
        map_.logS.snap(float(std::log2(s)));
        map_.framed = true;
        return;
    }
    map_.fx.v = float(map_.cx);
    map_.fy.v = float(map_.cy);
    map_.fx.vel = map_.fy.vel = 0;
    map_.fx.target = float(cx);
    map_.fy.target = float(cy);
    map_.logS.target = float(std::log2(s));
    map_.anchor = false;
    map_.flying = true;
    map_.vx = map_.vy = 0;
    invalidate();
}

void App::mapChapter(int chapter, bool reframe) {
    const Canon& c = lib_.canon;
    map_.chapter = chapter;
    map_.inChapter.assign(atlas_.placeCount(), 0);
    map_.chapterList.clear();
    int first = int(c.verseStart[chapter]), last = int(c.verseStart[chapter + 1]);
    for (int v = first; v < last; ++v)
        for (uint16_t id : atlas_.placesIn(v))
            if (!map_.inChapter[id]) { map_.inChapter[id] = 1; map_.chapterList.push_back(id); }
    if (paneOpen_ && mode_ == PaneMode::Place && map_.sel < 0) docDirty_ = true;
    if (!reframe || map_.journey >= 0) return;
    double minx = 1e18, miny = 1e18, maxx = -1e18, maxy = -1e18;
    int n = 0;
    for (int id : map_.chapterList) {
        const PlaceRec& p = atlas_.place(id);
        if (p.flags & pflag::NoPosition) continue;
        if (PlaceType(p.type) == PlaceType::Region && p.kjvCount > 300) continue;
        minx = std::min(minx, double(p.x)); maxx = std::max(maxx, double(p.x));
        miny = std::min(miny, double(p.y)); maxy = std::max(maxy, double(p.y));
        ++n;
    }
    if (n > 0) flyTo(minx, miny, maxx, maxy, 260.0);
    else if (!map_.framed) {
        double x, y;
        atlas_.lcc().forward(35.4, 31.6, x, y);
        flyTo(x - 1, y - 1, x + 1, y + 1, 1400.0);
    }
}

void App::openMap() {
    if (!atlas_.ready()) { toast(trw("The map file skrif.map is missing.", "Die kaartlêer skrif.map ontbreek.")); return; }
    if (!engine_) {
        std::vector<WaterChunk> water;
        for (int i = 0; i < atlas_.placeCount(); ++i) {
            const PlaceRec& p = atlas_.place(i);
            if (!(p.flags & (pflag::Line | pflag::Area))) continue;
            int rank = p.kjvCount >= 30 ? 2 : p.kjvCount >= 6 ? 1 : 0;
            auto open = [&](WaterChunk& c) { c.minx = c.miny = 1e18; c.maxx = c.maxy = -1e18; c.rank = rank; c.area = (p.flags & pflag::Area) != 0; c.rings.push_back(0); };
            auto add = [&](WaterChunk& c, const float* pt) {
                c.pts.push_back(pt[0] / 1000.0f);
                c.pts.push_back(pt[1] / 1000.0f);
                c.minx = std::min(c.minx, double(pt[0])); c.maxx = std::max(c.maxx, double(pt[0]));
                c.miny = std::min(c.miny, double(pt[1])); c.maxy = std::max(c.maxy, double(pt[1]));
            };
            if (p.flags & pflag::Area) {
                WaterChunk c;
                open(c);
                for (const PartRec& pr : atlas_.parts(i)) {
                    const float* pts = atlas_.points(pr);
                    for (uint32_t k = 0; k < pr.count; ++k) add(c, pts + k * 2);
                    c.rings.push_back(uint32_t(c.pts.size() / 2));
                }
                water.push_back(std::move(c));
                continue;
            }
            for (const PartRec& pr : atlas_.parts(i)) {
                const float* pts = atlas_.points(pr);
                for (uint32_t a = 0; a + 1 < pr.count; a += 96) {
                    uint32_t b = std::min(pr.count, a + 97);
                    WaterChunk c;
                    open(c);
                    for (uint32_t k = a; k < b; ++k) add(c, pts + k * 2);
                    c.rings.push_back(uint32_t(c.pts.size() / 2));
                    water.push_back(std::move(c));
                }
            }
        }
        engine_ = std::make_unique<MapEngine>(atlas_, std::move(water), hwnd_ != nullptr);
    }
    if (map_.labelAlpha.size() != size_t(atlas_.placeCount())) {
        int n = atlas_.placeCount();
        map_.labelAlpha.assign(n, Spring());
        map_.labelPos.assign(n, {0, 0});
        map_.placedLast.assign(n, 0);
        map_.labels.assign(n * 2, PlaceLabel());
        map_.shapes.assign(n, nullptr);
        map_.bounds.assign(n, nullptr);
        map_.shapeBuilt.assign(n, 0);
        map_.inChapter.assign(n, 0);
    }
    setView(View::Map);
    computeGeo();
    mapChapter(lib_.canon.chapterOf(focus_ >= 0 ? focus_ : topVid()), true);
    invalidate();
}

void App::selectPlace(int place, bool fly) {
    if (place < 0 || place >= atlas_.placeCount()) {
        map_.sel = -1;
        map_.focusAlt = -1;
        if (paneOpen_ && mode_ == PaneMode::Place) docDirty_ = true;
        invalidate();
        return;
    }
    if (view_ != View::Map) openMap();
    map_.sel = place;
    map_.focusAlt = -1;
    buildPlaceOcc(place);
    if (!paneOpen_ || mode_ != PaneMode::Place) openPane(PaneMode::Place);
    else { docDirty_ = true; doc_.scroll.snap(0); }
    const PlaceRec& p = atlas_.place(place);
    if (fly && !(p.flags & pflag::NoPosition)) {
        float s = mapScale();
        double vx = (p.x - map_.cx) / s, vy = (map_.cy - p.y) / s;
        bool off = std::fabs(vx) > geo_.reader.w * 0.38 || std::fabs(vy) > geo_.reader.h * 0.38;
        double target = s > 1600.0f ? 700.0 : s;
        if (off || s > 1600.0f) flyTo(p.x, p.y, p.x, p.y, target);
    }
    invalidate();
}

void App::selectJourney(int journey) {
    if (view_ != View::Map) openMap();
    map_.journey = (journey >= 0 && journey < int(journeys_.size()) && journey != map_.journey) ? journey : -1;
    if (paneOpen_ && mode_ == PaneMode::Journeys) { docDirty_ = true; scrollToBlockY_ = -1.0f; doc_.scroll.snap(0); }
    else openPane(PaneMode::Journeys);
    if (map_.journey >= 0) {
        Journey& j = journeys_[map_.journey];
        if (!j.land && !j.sea) buildJourneyPaths(j);
        flyTo(j.minx, j.miny, j.maxx, j.maxy, 300.0);
    }
    invalidate();
}

void App::buildPlaceOcc(int place) {
    SearchResult& r = map_.occ;
    r = SearchResult();
    map_.occPlace = place;
    if (place < 0) return;
    const Canon& c = lib_.canon;
    int t = primary();
    r.translation = t;
    r.query = narrow(placeName(place));
    std::vector<std::vector<std::string>> names;
    {
        std::vector<std::string> own;
        tokenize(std::string_view(atlas_.str(atlas_.place(place).name)), [&](std::string_view tok, uint32_t, uint32_t) { own.emplace_back(tok); });
        if (!own.empty()) names.push_back(std::move(own));
    }
    std::string vars = atlas_.str(atlas_.place(place).variants);
    size_t q = 0;
    while (q <= vars.size() && !vars.empty()) {
        size_t bar = vars.find('|', q);
        if (bar == std::string::npos) bar = vars.size();
        std::vector<std::string> toks;
        tokenize(std::string_view(vars).substr(q, bar - q), [&](std::string_view tok, uint32_t, uint32_t) { toks.emplace_back(tok); });
        if (!toks.empty()) names.push_back(std::move(toks));
        q = bar + 1;
    }
    std::vector<uint32_t> slots;
    for (uint32_t v : atlas_.verses(place)) slots.push_back(v & 0x7FFFFFFFu);
    std::sort(slots.begin(), slots.end());
    slots.erase(std::unique(slots.begin(), slots.end()), slots.end());
    r.posStart.push_back(0);
    for (uint32_t slot : slots) {
        std::vector<std::string> toks;
        tokenize(lib_.text(t, int(slot)), [&](std::string_view tok, uint32_t, uint32_t) { toks.emplace_back(tok); });
        std::vector<uint8_t> hits;
        for (size_t ni = 0; ni < names.size(); ++ni) {
            if (ni == 1 && !hits.empty()) break;
            const auto& nm = names[ni];
            for (size_t k = 0; k + nm.size() <= toks.size() && k < 250; ++k) {
                bool ok = true;
                for (size_t m = 0; m < nm.size() && ok; ++m) ok = toks[k + m] == nm[m];
                if (ok)
                    for (size_t m = 0; m < nm.size(); ++m)
                        if (std::find(hits.begin(), hits.end(), uint8_t(k + m)) == hits.end()) hits.push_back(uint8_t(k + m));
            }
        }
        std::sort(hits.begin(), hits.end());
        r.slots.push_back(slot);
        r.pos.insert(r.pos.end(), hits.begin(), hits.end());
        r.posStart.push_back(uint32_t(r.pos.size()));
        r.total += std::max<int>(1, int(hits.size()));
        r.perBook[c.ref(int(slot)).book]++;
    }
    railHits_.assign(c.chapterCount(), 0);
    railHitMax_ = 0;
    for (uint32_t slot : slots) {
        int ci = c.chapterOf(int(slot));
        railHits_[ci]++;
        railHitMax_ = std::max(railHitMax_, int(railHits_[ci]));
    }
}

ID2D1PathGeometry* App::placeShape(int place, bool boundary) {
    if (!(map_.shapeBuilt[place] & 1)) {
        map_.shapeBuilt[place] |= 1;
        const PlaceRec& p = atlas_.place(place);
        auto build = [&](Arr<PartRec> parts, bool closed) -> ComPtr<ID2D1PathGeometry> {
            if (parts.empty()) return nullptr;
            ComPtr<ID2D1PathGeometry> g = g_.path();
            ComPtr<ID2D1GeometrySink> sink;
            g->Open(&sink);
            sink->SetFillMode(D2D1_FILL_MODE_ALTERNATE);
            for (const PartRec& pr : parts) {
                if (pr.count < 2) continue;
                const float* pts = atlas_.points(pr);
                sink->BeginFigure(D2D1::Point2F(pts[0] / 1000.0f, pts[1] / 1000.0f), closed ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
                for (uint32_t k = 1; k < pr.count; ++k) sink->AddLine(D2D1::Point2F(pts[k * 2] / 1000.0f, pts[k * 2 + 1] / 1000.0f));
                sink->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
            }
            sink->Close();
            return g;
        };
        map_.shapes[place] = build(atlas_.parts(place), (p.flags & pflag::Area) != 0);
        map_.bounds[place] = build(atlas_.bounds(place), true);
    }
    return boundary ? map_.bounds[place].Get() : map_.shapes[place].Get();
}

void App::buildJourneyPaths(Journey& j) {
    struct Pt { double x, y; };
    std::vector<Pt> pts;
    std::vector<int> legStart;
    std::vector<bool> legSea;
    j.minx = j.miny = 1e18;
    j.maxx = j.maxy = -1e18;
    auto add = [&](double lon, double lat, bool projected, double px, double py) {
        double x = px, y = py;
        if (!projected) atlas_.lcc().forward(lon, lat, x, y);
        pts.push_back({x / 1000.0, y / 1000.0});
        j.minx = std::min(j.minx, x); j.maxx = std::max(j.maxx, x);
        j.miny = std::min(j.miny, y); j.maxy = std::max(j.maxy, y);
    };
    for (size_t k = 0; k < j.stops.size(); ++k) {
        const Journey::Stop& st = j.stops[k];
        if (k > 0) {
            for (auto& [lo, la] : st.via) add(lo, la, false, 0, 0);
        }
        if (st.place >= 0) {
            const PlaceRec& p = atlas_.place(st.place);
            add(0, 0, true, p.x, p.y);
        }
        legStart.push_back(int(pts.size()) - 1);
        legSea.push_back(st.sea);
    }
    j.land = g_.path();
    j.sea = g_.path();
    ComPtr<ID2D1GeometrySink> ls, ss;
    j.land->Open(&ls);
    j.sea->Open(&ss);
    j.arrows.clear();
    auto norm = [](Pt v) { double l = std::hypot(v.x, v.y); return l > 0 ? Pt{v.x / l, v.y / l} : Pt{0, 0}; };
    for (size_t k = 1; k < legStart.size(); ++k) {
        int a = legStart[k - 1], b = legStart[k];
        if (b <= a) continue;
        ID2D1GeometrySink* sink = legSea[k] ? ss.Get() : ls.Get();
        auto P = [&](int i) { return pts[std::clamp(i, a, b)]; };
        sink->BeginFigure(D2D1::Point2F(float(P(a).x), float(P(a).y)), D2D1_FIGURE_BEGIN_HOLLOW);
        int mid = a + (b - a) / 2;
        for (int i = a; i < b; ++i) {
            Pt p0 = P(i - 1), p1 = P(i), p2 = P(i + 1), p3 = P(i + 2);
            double len = std::hypot(p2.x - p1.x, p2.y - p1.y);
            Pt c1, c2;
            if (b - a == 1) {
                Pt n{-(p2.y - p1.y) / std::max(len, 1e-9), (p2.x - p1.x) / std::max(len, 1e-9)};
                double off = 0.07 * len;
                c1 = {p1.x + (p2.x - p1.x) / 3.0 + n.x * off, p1.y + (p2.y - p1.y) / 3.0 + n.y * off};
                c2 = {p1.x + 2.0 * (p2.x - p1.x) / 3.0 + n.x * off, p1.y + 2.0 * (p2.y - p1.y) / 3.0 + n.y * off};
            } else {
                Pt d1 = i == a ? norm({p2.x - p1.x, p2.y - p1.y}) : norm({p2.x - p0.x, p2.y - p0.y});
                Pt d2 = i + 1 == b ? norm({p2.x - p1.x, p2.y - p1.y}) : norm({p3.x - p1.x, p3.y - p1.y});
                c1 = {p1.x + d1.x * len / 3.0, p1.y + d1.y * len / 3.0};
                c2 = {p2.x - d2.x * len / 3.0, p2.y - d2.y * len / 3.0};
            }
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(float(c1.x), float(c1.y)), D2D1::Point2F(float(c2.x), float(c2.y)), D2D1::Point2F(float(p2.x), float(p2.y))));
            if (i == mid) {
                double t = 0.5, u = 1 - t;
                double x = u * u * u * p1.x + 3 * u * u * t * c1.x + 3 * u * t * t * c2.x + t * t * t * p2.x;
                double y = u * u * u * p1.y + 3 * u * u * t * c1.y + 3 * u * t * t * c2.y + t * t * t * p2.y;
                double dx = 3 * u * u * (c1.x - p1.x) + 6 * u * t * (c2.x - c1.x) + 3 * t * t * (p2.x - c2.x);
                double dy = 3 * u * u * (c1.y - p1.y) + 6 * u * t * (c2.y - c1.y) + 3 * t * t * (p2.y - c2.y);
                double len = std::hypot(dx, dy);
                if (len > 0) j.arrows.push_back({float(x), float(y), float(dx / len), float(dy / len)});
            }
        }
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
    }
    ls->Close();
    ss->Close();
}

void App::mapStep(float dt, bool& moving) {
    if (!atlas_.ready() || map_.labelAlpha.empty()) return;
    if (std::max(mapMix_.v, mapMix_.target) <= 0.0f) return;
    float smin, smax;
    viewLimits(atlas_, geo_.reader, smin, smax);
    map_.logS.target = std::clamp(map_.logS.target, std::log2(smin), std::log2(smax));
    bool zooming = map_.logS.step(dt, map_.flying ? 110.0f : 170.0f);
    moving |= zooming;
    float vcx = geo_.reader.x + geo_.reader.w * 0.5f, vcy = geo_.reader.y + geo_.reader.h * 0.5f;
    if (map_.flying) {
        bool a = map_.fx.step(dt, 110.0f), b = map_.fy.step(dt, 110.0f);
        map_.cx = map_.fx.v;
        map_.cy = map_.fy.v;
        if (!a && !b && !zooming) map_.flying = false;
        moving = true;
    } else if (map_.anchor) {
        float s = mapScale();
        map_.cx = map_.ax - (map_.apx - vcx) * s;
        map_.cy = map_.ay + (map_.apy - vcy) * s;
        if (!zooming) map_.anchor = false;
    } else if (!map_.drag && (std::fabs(map_.vx) > 2.0f || std::fabs(map_.vy) > 2.0f)) {
        float s = mapScale();
        map_.cx -= map_.vx * dt * s;
        map_.cy += map_.vy * dt * s;
        float decay = std::exp(-dt * 4.2f);
        map_.vx *= decay;
        map_.vy *= decay;
        moving = true;
    } else if (!map_.drag) {
        map_.vx = map_.vy = 0;
    }
    const MapInfo& mi = atlas_.info();
    float s = mapScale();
    double hw = geo_.reader.w * 0.5 * s, hh = geo_.reader.h * 0.5 * s;
    double minx = mi.x0 + hw, maxx = mi.x1 - hw, miny = mi.ybottom + hh, maxy = mi.ytop - hh;
    map_.cx = minx > maxx ? (mi.x0 + mi.x1) * 0.5 : std::clamp(map_.cx, minx, maxx);
    map_.cy = miny > maxy ? (mi.ybottom + mi.ytop) * 0.5 : std::clamp(map_.cy, miny, maxy);
    for (Spring& sp : map_.labelAlpha)
        if (sp.step(dt, 420.0f)) moving = true;
    for (auto& [k, t] : map_.tiles)
        if (t.fade.step(dt, 300.0f)) moving = true;
    if (engine_ && engine_->threaded()) {
        std::vector<TileDone> done;
        engine_->collect(done);
        for (TileDone& d : done) {
            MapTile& t = map_.tiles[d.key];
            t.bmp = g_.bitmap(kTile, kTile, d.px.data());
            t.fade.v = 0;
            t.fade.vel = 0;
            t.fade.target = 1;
            t.used = map_.frameNo;
            moving = true;
        }
    }
}

void App::drawMapTiles(float alpha) {
    const MapInfo& mi = atlas_.info();
    Rect area = geo_.reader;
    float s = mapScale();
    float scale = g_.scale();
    double mdp = s / scale;
    int L = int(std::ceil(std::log2(mi.res0 / mdp) - 0.08));
    L = std::clamp(L, 0, 8);
    double r = mi.res0 / double(1 << L);
    double tileM = r * kTile;
    float vcx = area.x + area.w * 0.5f, vcy = area.y + area.h * 0.5f;
    double left = map_.cx - (vcx - area.x) * s, right = map_.cx + (area.r() - vcx) * s;
    double top = map_.cy + (vcy - area.y) * s, bottom = map_.cy - (area.b() - vcy) * s;
    int cols = int(mi.cols0) << L, rows = int(mi.rows0) << L;
    int tx0 = std::max(0, int(std::floor((left - mi.x0) / tileM))), tx1 = std::min(cols - 1, int(std::floor((right - mi.x0) / tileM)));
    int ty0 = std::max(0, int(std::floor((mi.ytop - top) / tileM))), ty1 = std::min(rows - 1, int(std::floor((mi.ytop - bottom) / tileM)));
    float mix = std::clamp(themeMix_.v, 0.0f, 1.0f);
    bool needLight = mix < 0.999f, needDark = mix > 0.001f;
    auto snap = [&](double v) { return float(std::round(v * scale) / scale); };
    auto screenX = [&](double x) { return snap((x - map_.cx) / s + vcx); };
    auto screenY = [&](double y) { return snap((map_.cy - y) / s + vcy); };
    std::vector<TileJob> jobs;
    struct Need { int tx, ty; double d; };
    std::vector<Need> needs;
    for (int ty = ty0; ty <= ty1; ++ty)
        for (int tx = tx0; tx <= tx1; ++tx) {
            double cx = mi.x0 + (tx + 0.5) * tileM, cy = mi.ytop - (ty + 0.5) * tileM;
            needs.push_back({tx, ty, std::hypot(cx - map_.cx, cy - map_.cy)});
        }
    std::sort(needs.begin(), needs.end(), [](const Need& a, const Need& b) { return a.d < b.d; });
    g_.aliased(true);
    auto drawVariant = [&](bool dark, float opacity) {
        for (const Need& nd : needs) {
            int tx = nd.tx, ty = nd.ty;
            Rect dst{screenX(mi.x0 + tx * tileM), screenY(mi.ytop - ty * tileM), 0, 0};
            dst.w = screenX(mi.x0 + (tx + 1) * tileM) - dst.x;
            dst.h = screenY(mi.ytop - (ty + 1) * tileM) - dst.y;
            uint64_t key = tileKey(L, tx, ty, dark);
            auto it = map_.tiles.find(key);
            if (it == map_.tiles.end() && engine_ && !engine_->threaded()) {
                std::vector<uint32_t> px;
                engine_->renderHere(TileJob{key, L, tx, ty, dark}, px);
                MapTile& t = map_.tiles[key];
                t.bmp = g_.bitmap(kTile, kTile, px.data());
                t.fade.snap(1);
                it = map_.tiles.find(key);
            }
            float fade = 0;
            if (it != map_.tiles.end() && it->second.bmp) {
                it->second.used = map_.frameNo;
                fade = std::clamp(it->second.fade.v, 0.0f, 1.0f);
            } else if (engine_) {
                jobs.push_back(TileJob{key, L, tx, ty, dark});
            }
            if (fade < 0.999f) {
                bool covered = false;
                for (int up = 1; up <= 6 && !covered && L - up >= 0; ++up) {
                    int pl = L - up;
                    auto pit = map_.tiles.find(tileKey(pl, tx >> up, ty >> up, dark));
                    if (pit == map_.tiles.end() || !pit->second.bmp) continue;
                    pit->second.used = map_.frameNo;
                    int sub = 1 << up;
                    float sw = float(kTile) / sub;
                    Rect src{float(tx & (sub - 1)) * sw, float(ty & (sub - 1)) * sw, sw, sw};
                    g_.drawBitmap(pit->second.bmp.Get(), dst, opacity * alpha, &src);
                    covered = true;
                }
                if (!covered && L + 1 <= 8) {
                    for (int q = 0; q < 4; ++q) {
                        auto cit = map_.tiles.find(tileKey(L + 1, tx * 2 + (q & 1), ty * 2 + (q >> 1), dark));
                        if (cit == map_.tiles.end() || !cit->second.bmp) continue;
                        cit->second.used = map_.frameNo;
                        Rect half{dst.x + (q & 1) * dst.w * 0.5f, dst.y + (q >> 1) * dst.h * 0.5f, dst.w * 0.5f, dst.h * 0.5f};
                        g_.drawBitmap(cit->second.bmp.Get(), half, opacity * alpha, nullptr);
                    }
                }
            }
            if (fade > 0.001f) g_.drawBitmap(it->second.bmp.Get(), dst, opacity * alpha * fade, nullptr);
        }
    };
    if (needLight) drawVariant(false, 1.0f);
    if (needDark) drawVariant(true, needLight ? mix : 1.0f);
    g_.aliased(false);
    if (engine_ && engine_->threaded()) engine_->want(jobs);
    if (map_.tiles.size() > 420) {
        std::vector<std::pair<uint64_t, uint64_t>> age;
        for (auto& [k, t] : map_.tiles) age.push_back({t.used, k});
        std::sort(age.begin(), age.end());
        for (size_t i = 0; i < age.size() && map_.tiles.size() > 360; ++i)
            if (age[i].first + 2 < map_.frameNo) map_.tiles.erase(age[i].second);
    }
}

PlaceLabel& App::placeLabel(int place, int style) {
    int slot = place * 2 + (style == 5 ? 1 : 0);
    PlaceLabel& l = map_.labels[slot];
    if (l.layout && l.style == style) return l;
    std::wstring text = placeName(place);
    TextStyle ts;
    ts.nowrap = true;
    switch (style) {
        case 1: ts.size = 14.5f; break;
        case 2: ts.size = 11.0f; ts.tracking = 2.4f; CharUpperBuffW(text.data(), DWORD(text.size())); break;
        case 3: ts.size = 12.0f; ts.tracking = 1.2f; break;
        case 5: ts.size = 15.0f; break;
        default: ts.size = 12.5f; break;
    }
    l.layout = g_.layout(text, ts, 800);
    l.halo.Reset();
    l.w = g_.layoutWidth(l.layout.Get());
    l.h = ts.size * ts.leading;
    l.style = style;
    return l;
}

static Color waterInk(bool dark) { return dark ? rgb(120, 152, 164) : rgb(64, 98, 112); }

static D2D1_COLOR_F d2c(const Color& c) { return D2D1::ColorF(c.r, c.g, c.b, c.a); }

MapSprite& App::labelSprite(int place, int style, int colorKey, bool dark) {
    uint64_t key = (uint64_t(1) << 60) | (uint64_t(place) << 12) | (uint64_t(style) << 4) | (uint64_t(colorKey) << 1) | uint64_t(dark);
    auto it = map_.sprites.find(key);
    if (it != map_.sprites.end()) return it->second;
    PlaceLabel& lb = placeLabel(place, style);
    if (!lb.halo) lb.halo = g_.outline(lb.layout.Get());
    Theme th = dark ? darkTheme() : lightTheme();
    Color ink = style == 2 ? th.faint : style == 3 ? waterInk(dark) : style == 0 ? th.soft : th.ink;
    if (colorKey == 1) ink = th.rubric;
    else if (colorKey == 2) ink = th.ink;
    float haloW = style == 2 ? 2.4f : 3.2f;
    Color halo = th.paper.with(style == 2 ? 0.55f : 0.82f);
    MapSprite sp;
    sp.pad = haloW * 0.5f + 1.5f;
    ID2D1Geometry* outline = lb.halo.Get();
    IDWriteTextLayout* layout = lb.layout.Get();
    float pad = sp.pad;
    sp.bmp = g_.sprite(lb.w + pad * 2, lb.h + pad * 2, [&](ID2D1RenderTarget* rt) {
        ComPtr<ID2D1SolidColorBrush> b;
        rt->CreateSolidColorBrush(d2c(halo), &b);
        rt->SetTransform(D2D1::Matrix3x2F::Translation(pad, pad));
        if (outline) rt->DrawGeometry(outline, b.Get(), haloW, g_.strokeStyle(false));
        b->SetColor(d2c(ink));
        rt->DrawTextLayout(D2D1::Point2F(0, 0), layout, b.Get(), D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
    }, sp.w, sp.h);
    return map_.sprites.emplace(key, std::move(sp)).first->second;
}

MapSprite& App::markerSprite(int kind, int colorKey, bool dark) {
    uint64_t key = (uint64_t(2) << 60) | (uint64_t(kind) << 4) | (uint64_t(colorKey) << 1) | uint64_t(dark);
    auto it = map_.sprites.find(key);
    if (it != map_.sprites.end()) return it->second;
    Theme th = dark ? darkTheme() : lightTheme();
    Color ink = colorKey == 1 ? th.rubric : th.ink;
    float mr = kind == 4 ? 3.0f : (kind & 1) ? 3.6f : 2.6f;
    bool hollow = kind >= 2;
    float haloR = kind == 4 ? 4.2f : mr + (hollow ? 1.2f : 1.3f);
    float half = haloR + 1.5f;
    MapSprite sp;
    sp.pad = half;
    sp.bmp = g_.sprite(half * 2, half * 2, [&](ID2D1RenderTarget* rt) {
        ComPtr<ID2D1SolidColorBrush> b;
        rt->CreateSolidColorBrush(d2c(th.paper.with(kind == 4 ? 0.8f : hollow ? 0.8f : 0.85f)), &b);
        D2D1_POINT_2F c = D2D1::Point2F(half, half);
        rt->FillEllipse(D2D1::Ellipse(c, haloR, haloR), b.Get());
        b->SetColor(d2c(ink));
        if (kind == 4) rt->DrawEllipse(D2D1::Ellipse(c, 3.0f, 3.0f), b.Get(), 1.2f);
        else if (hollow) rt->DrawEllipse(D2D1::Ellipse(c, mr - 0.2f, mr - 0.2f), b.Get(), 1.3f);
        else rt->FillEllipse(D2D1::Ellipse(c, mr, mr), b.Get());
    }, sp.w, sp.h);
    return map_.sprites.emplace(key, std::move(sp)).first->second;
}

MapSprite& App::noteSprite(uint64_t key, const std::wstring& text, float size, int colorKey, bool dark) {
    key = (uint64_t(3) << 60) | ((key & 0x0FFFFFFFFFFFFFFull) << 2) | (uint64_t(colorKey & 1) << 1) | uint64_t(dark);
    auto it = map_.sprites.find(key);
    if (it != map_.sprites.end()) return it->second;
    Theme th = dark ? darkTheme() : lightTheme();
    Color ink = colorKey == 1 ? th.rubric : th.soft;
    TextStyle ts;
    ts.size = size;
    ts.nowrap = true;
    auto layout = g_.layout(text, ts, 800);
    auto outline = g_.outline(layout.Get());
    float w = g_.layoutWidth(layout.Get()), h = size * ts.leading;
    MapSprite sp;
    sp.pad = 3.0f;
    float pad = sp.pad;
    sp.bmp = g_.sprite(w + pad * 2, h + pad * 2, [&](ID2D1RenderTarget* rt) {
        ComPtr<ID2D1SolidColorBrush> b;
        rt->CreateSolidColorBrush(d2c(th.paper.with(0.8f)), &b);
        rt->SetTransform(D2D1::Matrix3x2F::Translation(pad, pad));
        if (outline) rt->DrawGeometry(outline.Get(), b.Get(), 3.0f, g_.strokeStyle(false));
        b->SetColor(d2c(ink));
        rt->DrawTextLayout(D2D1::Point2F(0, 0), layout.Get(), b.Get(), D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
    }, sp.w, sp.h);
    return map_.sprites.emplace(key, std::move(sp)).first->second;
}

void App::drawSpriteMixed(const std::function<MapSprite&(bool)>& make, float x, float y, float alpha, bool snap) {
    float mix = std::clamp(themeMix_.v, 0.0f, 1.0f);
    if (mix < 0.999f) {
        MapSprite& sp = make(false);
        g_.drawSprite(sp.bmp.Get(), x - sp.pad, y - sp.pad, sp.w, sp.h, alpha * (mix > 0.001f ? 1.0f - mix : 1.0f), snap);
    }
    if (mix > 0.001f) {
        MapSprite& sp = make(true);
        g_.drawSprite(sp.bmp.Get(), x - sp.pad, y - sp.pad, sp.w, sp.h, alpha * (mix < 0.999f ? mix : 1.0f), snap);
    }
}

void App::drawMapVectors(float alpha) {
    Rect area = geo_.reader;
    float s = mapScale();
    float vcx = area.x + area.w * 0.5f, vcy = area.y + area.h * 0.5f;
    float k = 1000.0f / s;
    D2D1_MATRIX_3X2_F m = D2D1::Matrix3x2F(k, 0, 0, -k, float(vcx - map_.cx / s), float(vcy + map_.cy / s));
    auto transformed = [&](ID2D1Geometry* g) {
        ComPtr<ID2D1TransformedGeometry> t;
        g_.factory()->CreateTransformedGeometry(g, m, &t);
        return t;
    };
    if (map_.sel >= 0) {
        if (ID2D1PathGeometry* b = placeShape(map_.sel, true)) {
            auto t = transformed(b);
            g_.fillGeometry(t.Get(), withAlpha(theme_.rubric, 0.07f * alpha));
            g_.strokeGeometry(t.Get(), withAlpha(theme_.rubric, 0.65f * alpha), 1.2f, g_.strokeStyle(true));
        }
    }
    if (map_.journey >= 0) {
        Journey& j = journeys_[map_.journey];
        if (!j.land && !j.sea) buildJourneyPaths(j);
        Color halo = withAlpha(theme_.paper, 0.75f * alpha);
        for (ID2D1PathGeometry* g : {j.land.Get(), j.sea.Get()}) {
            if (!g) continue;
            auto t = transformed(g);
            g_.strokeGeometry(t.Get(), halo, 5.0f);
        }
        if (j.land) g_.strokeGeometry(transformed(j.land.Get()).Get(), withAlpha(theme_.rubric, alpha), 2.0f);
        if (j.sea) g_.strokeGeometry(transformed(j.sea.Get()).Get(), withAlpha(theme_.rubric, alpha), 2.6f, g_.strokeStyle(true));
        for (const auto& a : j.arrows) {
            float x = a[0] * k + float(vcx - map_.cx / s), y = -a[1] * k + float(vcy + map_.cy / s);
            float dx = a[2], dy = -a[3];
            float len = 6.0f, wing = 4.2f;
            float bx = x - dx * len, by = y - dy * len;
            g_.line(bx - dy * wing, by + dx * wing, x, y, withAlpha(theme_.rubric, alpha), 1.8f);
            g_.line(bx + dy * wing, by - dx * wing, x, y, withAlpha(theme_.rubric, alpha), 1.8f);
        }
    }
}

void App::drawMapLabels(float alpha) {
    Rect area = geo_.reader;
    float s = mapScale();
    float vcx = area.x + area.w * 0.5f, vcy = area.y + area.h * 0.5f;
    const Theme& t = theme_;
    map_.hits.clear();
    std::vector<uint8_t> stop(atlas_.placeCount(), 0);
    if (map_.journey >= 0)
        for (const Journey::Stop& st : journeys_[map_.journey].stops)
            if (st.place >= 0) stop[st.place] = 1;
    float threshold = std::max(0.0f, 1.15f * std::log2(s / 90.0f));
    struct Cand { int id; float pri; float x, y; int style; };
    std::vector<Cand> cands;
    for (int i = 0; i < atlas_.placeCount(); ++i) {
        const PlaceRec& p = atlas_.place(i);
        if (p.flags & pflag::NoPosition) continue;
        float x = float((p.x - map_.cx) / s + vcx), y = float((map_.cy - p.y) / s + vcy);
        if (x < area.x - 140 || x > area.r() + 140 || y < area.y - 60 || y > area.b() + 60) continue;
        bool chapter = map_.inChapter.size() > size_t(i) && map_.inChapter[i];
        bool emph = chapter || stop[i] || i == map_.sel || i == map_.hover;
        float imp = importance(atlas_, i);
        PlaceType pt = PlaceType(p.type);
        if (pt == PlaceType::Region) {
            float len = (p.flags & pflag::LabelLine) ? std::hypot(p.labelB[0] - p.labelA[0], p.labelB[1] - p.labelA[1]) / s : 0.0f;
            if (p.flags & pflag::LabelLine) {
                if (len < 50 || len > 900) { if (!emph) continue; }
            } else if (s > 2600 && imp < 7) continue;
        }
        if (!emph && imp < threshold) continue;
        float pri = imp + (emph ? 8.0f : 0.0f) + (i == map_.sel ? 20.0f : 0.0f) + (map_.placedLast[i] ? 1.5f : 0.0f);
        int style = pt == PlaceType::Region ? 2 : (pt == PlaceType::Water || pt == PlaceType::River) ? 3 : (emph ? 5 : (imp > 5.5f ? 1 : 0));
        if (pt == PlaceType::Region && emph) style = 2;
        if (stop[i]) style = 5;
        cands.push_back({i, pri, x, y, style});
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.pri > b.pri; });
    std::vector<Rect> taken;
    auto clash = [&](const Rect& r) {
        for (const Rect& q : taken)
            if (r.x < q.r() && q.x < r.r() && r.y < q.b() && q.y < r.b()) return true;
        return false;
    };
    std::vector<uint8_t> placed(atlas_.placeCount(), 0);
    std::vector<float> angle(atlas_.placeCount(), 0.0f);
    std::vector<Rect> pins;
    auto pinned = [&](const Rect& r) {
        for (const Rect& q : pins)
            if (r.x < q.r() && q.x < r.r() && r.y < q.b() && q.y < r.b()) return true;
        return false;
    };
    for (const Cand& c : cands) {
        if (c.pri < 8.0f || c.style == 2 || c.style == 3) continue;
        float mr = c.style == 1 || c.style == 5 ? 4.0f : 3.0f;
        pins.push_back(Rect{c.x - mr - 1, c.y - mr - 1, mr * 2 + 2, mr * 2 + 2});
    }
    for (const Cand& c : cands) {
        if (taken.size() > 300) break;
        PlaceLabel& lb = placeLabel(c.id, c.style);
        const PlaceRec& p = atlas_.place(c.id);
        if (c.style == 2 || c.style == 3) {
            float cx = c.x, cy = c.y, ang = 0;
            if ((p.flags & pflag::LabelLine) && c.style == 2) {
                float ax = float((p.labelA[0] - map_.cx) / s + vcx), ay = float((map_.cy - p.labelA[1]) / s + vcy);
                float bx = float((p.labelB[0] - map_.cx) / s + vcx), by = float((map_.cy - p.labelB[1]) / s + vcy);
                cx = (ax + bx) * 0.5f;
                cy = (ay + by) * 0.5f;
                ang = std::atan2(by - ay, bx - ax);
                if (ang > 1.5708f) ang -= 3.14159f;
                if (ang < -1.5708f) ang += 3.14159f;
                if (std::fabs(ang) < 0.12f) ang = 0;
            }
            float ca = std::fabs(std::cos(ang)), sa = std::fabs(std::sin(ang));
            float bw = lb.w * ca + lb.h * sa, bh = lb.w * sa + lb.h * ca;
            Rect r{cx - bw * 0.5f - 3, cy - bh * 0.5f - 2, bw + 6, bh + 4};
            if (clash(r) || (c.id != map_.sel && pinned(r))) continue;
            taken.push_back(r);
            placed[c.id] = 1;
            map_.labelPos[c.id] = {cx - lb.w * 0.5f, cy - lb.h * 0.5f};
            angle[c.id] = ang;
            continue;
        }
        float mr = c.style == 1 || c.style == 5 ? 4.0f : 3.0f;
        Rect marker{c.x - mr - 1, c.y - mr - 1, mr * 2 + 2, mr * 2 + 2};
        const float off = mr + 5;
        Rect opts[4] = {{c.x + off, c.y - lb.h * 0.5f, lb.w, lb.h}, {c.x - off - lb.w, c.y - lb.h * 0.5f, lb.w, lb.h},
                        {c.x - lb.w * 0.5f, c.y - off - lb.h + 3, lb.w, lb.h}, {c.x - lb.w * 0.5f, c.y + off - 3, lb.w, lb.h}};
        bool reserved = c.pri >= 8.0f;
        bool chosen = c.id == map_.sel;
        bool markerFree = reserved || (!clash(marker) && !pinned(marker));
        for (int pass = 0; pass < (chosen ? 2 : 1) && !placed[c.id]; ++pass)
            for (const Rect& o : opts) {
                Rect pad{o.x - 2, o.y + 1, o.w + 4, o.h - 2};
                if (pass == 0 && (!markerFree || clash(pad) || (!chosen && pinned(pad)))) continue;
                taken.push_back(pad);
                if (!reserved) taken.push_back(marker);
                placed[c.id] = 1;
                map_.labelPos[c.id] = {o.x, o.y};
                break;
            }
    }
    for (int i = 0; i < atlas_.placeCount(); ++i) {
        map_.labelAlpha[i].target = placed[i] ? 1.0f : 0.0f;
        map_.placedLast[i] = placed[i];
    }
    if (map_.sel >= 0 && !(atlas_.place(map_.sel).flags & pflag::NoPosition)) {
        const PlaceRec& sp = atlas_.place(map_.sel);
        float sx = float((sp.x - map_.cx) / s + vcx), sy = float((map_.cy - sp.y) / s + vcy);
        for (size_t k = 0; k < atlas_.alts(map_.sel).size(); ++k) {
            const AltRec& al = atlas_.alts(map_.sel)[k];
            float x = float((al.x - map_.cx) / s + vcx), y = float((map_.cy - al.y) / s + vcy);
            if (!area.has(x, y)) continue;
            bool focus = int(k) == map_.focusAlt;
            drawSpriteMixed([&](bool dk) -> MapSprite& { return markerSprite(4, 1, dk); }, x, y, (focus ? 1.0f : 0.8f) * alpha);
            map_.hits.push_back(MapHit{Rect{x - 7, y - 7, 14, 14}, map_.sel, int(k)});
            if (std::hypot(x - sx, y - sy) < 28.0f) continue;
            std::wstring text = widen(atlas_.str(al.desc));
            uint64_t key = (uint64_t(map_.sel) << 8) | k;
            MapSprite& probe = noteSprite(key, text, 12.0f, 1, themeMix_.v > 0.5f);
            float lw = probe.w - probe.pad * 2, lh = probe.h - probe.pad * 2;
            Rect spots[2] = {{x + 8, y - lh * 0.5f, lw, lh}, {x - 8 - lw, y - lh * 0.5f, lw, lh}};
            for (const Rect& r : spots) {
                if (clash(r)) continue;
                taken.push_back(r);
                drawSpriteMixed([&](bool dk) -> MapSprite& { return noteSprite(key, text, 12.0f, 1, dk); }, r.x, r.y, (focus ? 1.0f : 0.85f) * alpha);
                break;
            }
        }
    }
    for (const Cand& c : cands) {
        if (c.style == 2 || c.style == 3) continue;
        float la = std::clamp(map_.labelAlpha[c.id].v, 0.0f, 1.0f) * alpha;
        const PlaceRec& p = atlas_.place(c.id);
        bool sel = c.id == map_.sel, hot = c.id == map_.hover;
        bool chapter = map_.inChapter.size() > size_t(c.id) && map_.inChapter[c.id];
        bool emph = chapter || stop[c.id] || sel || hot;
        float a = emph ? alpha : la;
        if (a < 0.01f) continue;
        float dim = (map_.journey >= 0 || !map_.chapterList.empty()) && !emph ? 0.62f : 1.0f;
        int kind = (c.style == 1 || c.style == 5 ? 1 : 0) + (p.confidence < 0.5f ? 2 : 0);
        int colorKey = (sel || stop[c.id]) ? 1 : 0;
        drawSpriteMixed([&](bool dk) -> MapSprite& { return markerSprite(kind, colorKey, dk); }, c.x, c.y, a * dim, false);
        if (sel) g_.ring(c.x, c.y, (kind & 1 ? 3.6f : 2.6f) + 4.5f, withAlpha(t.rubric, a), 1.3f);
        map_.hits.push_back(MapHit{Rect{c.x - 7, c.y - 7, 14, 14}, c.id, -1});
    }
    for (const Cand& c : cands) {
        float a = std::clamp(map_.labelAlpha[c.id].v, 0.0f, 1.0f) * alpha;
        if (a < 0.01f) continue;
        bool sel = c.id == map_.sel, hot = c.id == map_.hover;
        bool chapter = map_.inChapter.size() > size_t(c.id) && map_.inChapter[c.id];
        bool emph = chapter || stop[c.id] || sel || hot;
        PlaceLabel& lb = placeLabel(c.id, c.style);
        float dim = (map_.journey >= 0 || !map_.chapterList.empty()) && !emph ? 0.62f : 1.0f;
        auto lp = map_.labelPos[c.id];
        int colorKey = (sel || hot) ? 1 : stop[c.id] ? 2 : 0;
        float ang = angle[c.id];
        auto make = [&](bool dk) -> MapSprite& { return labelSprite(c.id, c.style, colorKey, dk); };
        if (ang != 0) {
            float cx = lp[0] + lb.w * 0.5f, cy = lp[1] + lb.h * 0.5f;
            g_.pushTransform(D2D1::Matrix3x2F::Rotation(ang * 57.29578f, D2D1::Point2F(cx, cy)));
            drawSpriteMixed(make, lp[0], lp[1], a * dim, false);
            g_.resetTransform();
        } else drawSpriteMixed(make, lp[0], lp[1], a * dim, true);
        if (a > 0.5f) map_.hits.push_back(MapHit{Rect{lp[0] - 2, lp[1], lb.w + 4, lb.h}, c.id, -1});
    }
}

void App::drawMap(float alpha) {
    if (alpha < 0.01f || !atlas_.ready() || map_.labelAlpha.empty()) return;
    ++map_.frameNo;
    if (map_.spriteScale != g_.scale() || map_.sprites.size() > 4000) {
        map_.sprites.clear();
        map_.spriteScale = g_.scale();
    }
    Rect area = geo_.reader;
    g_.pushClip(area);
    g_.fill(area, withAlpha(theme_.paper, alpha));
    drawMapTiles(alpha);
    drawMapVectors(alpha);
    drawMapLabels(alpha);
    {
        float s = mapScale();
        double nice[] = {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000};
        double km = s * 120.0 / 1000.0, pick = nice[0];
        for (double v : nice) if (v <= km) pick = v;
        float w = float(pick * 1000.0 / s);
        float x = area.x + 28, y = area.b() - 30;
        Color ink = withAlpha(theme_.soft, alpha);
        Color halo = withAlpha(theme_.paper, 0.8f * alpha);
        g_.fill(Rect{x - 1, y - 1, w + 2, 3.2f}, halo);
        g_.fill(Rect{x, y, w, 1.2f}, ink);
        g_.fill(Rect{x, y - 4, 1.2f, 5.2f}, ink);
        g_.fill(Rect{x + w - 1.2f, y - 4, 1.2f, 5.2f}, ink);
        std::wstring text = std::to_wstring(int(pick)) + L" km";
        drawSpriteMixed([&](bool dk) -> MapSprite& { return noteSprite((uint64_t(1) << 40) | uint64_t(pick), text, 11.5f, 0, dk); }, x, y - 19, alpha);
    }
    g_.popClip();
}

int App::mapHit(float x, float y, int* alt) {
    for (size_t i = map_.hits.size(); i-- > 0;)
        if (map_.hits[i].r.has(x, y)) {
            if (alt) *alt = map_.hits[i].alt;
            return map_.hits[i].place;
        }
    if (alt) *alt = -1;
    return -1;
}

void App::mapMouseDown(float x, float y, bool dbl) {
    if (dbl) {
        map_.flying = false;
        float vcx = geo_.reader.x + geo_.reader.w * 0.5f, vcy = geo_.reader.y + geo_.reader.h * 0.5f;
        float s = mapScale();
        map_.ax = map_.cx + (x - vcx) * s;
        map_.ay = map_.cy - (y - vcy) * s;
        map_.apx = x;
        map_.apy = y;
        map_.anchor = true;
        map_.logS.target -= 1.0f;
        invalidate();
        return;
    }
    map_.drag = true;
    map_.moved = false;
    map_.dx0 = map_.lastX = x;
    map_.dy0 = map_.lastY = y;
    map_.dcx = map_.cx;
    map_.dcy = map_.cy;
    map_.lastT = time_;
    map_.vx = map_.vy = 0;
    if (map_.flying) {
        map_.flying = false;
        map_.logS.target = map_.logS.v;
        map_.logS.vel = 0;
    }
    map_.anchor = false;
    if (hwnd_) SetCapture(hwnd_);
}

void App::mapMouseMove(float x, float y) {
    if (map_.drag) {
        if (std::fabs(x - map_.dx0) + std::fabs(y - map_.dy0) > 3) map_.moved = true;
        float s = mapScale();
        map_.cx = map_.dcx - (x - map_.dx0) * s;
        map_.cy = map_.dcy + (y - map_.dy0) * s;
        double dt = std::max(0.001, time_ - map_.lastT);
        float ivx = float((x - map_.lastX) / dt), ivy = float((y - map_.lastY) / dt);
        map_.vx = map_.vx * 0.6f + ivx * 0.4f;
        map_.vy = map_.vy * 0.6f + ivy * 0.4f;
        map_.lastX = x;
        map_.lastY = y;
        map_.lastT = time_;
        invalidate();
        return;
    }
    int alt = -1;
    int h = mapHit(x, y, &alt);
    if (h != map_.hover) { map_.hover = h; invalidate(); }
}

void App::mapMouseUp(float x, float y) {
    if (!map_.drag) return;
    map_.drag = false;
    if (hwnd_) ReleaseCapture();
    if (!map_.moved) {
        map_.vx = map_.vy = 0;
        int alt = -1;
        int h = mapHit(x, y, &alt);
        if (h >= 0 && alt >= 0) { map_.focusAlt = alt; invalidate(); }
        else if (h >= 0) selectPlace(h, false);
        else if (map_.sel >= 0) selectPlace(-1, false);
        return;
    }
    if (time_ - map_.lastT > 0.08) map_.vx = map_.vy = 0;
    invalidate();
}

void App::mapWheel(float delta) {
    float vcx = geo_.reader.x + geo_.reader.w * 0.5f, vcy = geo_.reader.y + geo_.reader.h * 0.5f;
    float s = mapScale();
    map_.flying = false;
    map_.vx = map_.vy = 0;
    map_.ax = map_.cx + (mx_ - vcx) * s;
    map_.ay = map_.cy - (my_ - vcy) * s;
    map_.apx = mx_;
    map_.apy = my_;
    map_.anchor = true;
    map_.logS.target -= delta * 0.42f;
    invalidate();
}

bool App::mapKey(WPARAM vk, bool ctrl, bool shift) {
    (void)shift;
    float s = mapScale();
    float step = geo_.reader.w * 0.18f * s;
    auto pan = [&](double dx, double dy) {
        map_.fx.v = float(map_.cx);
        map_.fy.v = float(map_.cy);
        map_.fx.target = float(map_.cx + dx);
        map_.fy.target = float(map_.cy + dy);
        map_.logS.target = map_.logS.v;
        map_.flying = true;
        invalidate();
    };
    if (ctrl) return false;
    switch (vk) {
        case VK_LEFT: pan(-step, 0); return true;
        case VK_RIGHT: pan(step, 0); return true;
        case VK_UP: pan(0, step); return true;
        case VK_DOWN: pan(0, -step); return true;
        case VK_OEM_PLUS: case VK_ADD: case VK_PRIOR: map_.anchor = false; map_.logS.target -= 0.8f; invalidate(); return true;
        case VK_OEM_MINUS: case VK_SUBTRACT: case VK_NEXT: map_.anchor = false; map_.logS.target += 0.8f; invalidate(); return true;
        case VK_HOME: map_.journey = -1; mapChapter(map_.chapter, true); return true;
        case VK_ESCAPE:
            if (map_.sel >= 0) selectPlace(-1, false);
            else if (map_.journey >= 0) { map_.journey = -1; docDirty_ = true; invalidate(); }
            else if (paneOpen_) closePane();
            else setView(View::Reader);
            return true;
    }
    return false;
}

static const wchar_t* confidenceText(float c, bool af) {
    if (c >= 0.9f) return af ? L"Die identifikasie is seker." : L"The identification is certain.";
    if (c >= 0.65f) return af ? L"Die identifikasie is waarskynlik." : L"The identification is likely.";
    if (c >= 0.35f) return af ? L"Die identifikasie is moontlik; geleerdes verskil." : L"The identification is possible; scholars differ.";
    return af ? L"Die ligging is onseker; dit is die beste van verskeie voorstelle." : L"The site is uncertain; this is the best of several proposals.";
}

void App::buildPlaceDoc() {
    const Canon& c = lib_.canon;
    bool af = lang_ == Lang::Afrikaans;
    if (!atlas_.ready()) { addText(trw("The map file is missing.", "Die kaartlêer ontbreek."), 15, Role::Faint); return; }
    if (map_.sel < 0) {
        int ci = map_.chapter >= 0 ? map_.chapter : c.chapterOf(topVid());
        Ref cr = c.chapterRef(ci);
        std::wstring head = widen(bookName(cr.book, lang_));
        if (c.chaptersIn[cr.book] > 1) head += L" " + std::to_wstring(cr.chapter);
        addText(trw("Places in ", "Plekke in ") + head, 23, Role::Ink, 1.25f);
        addSpace(10);
        if (map_.chapterList.empty()) { addText(trw("No places are named in this chapter. Click a place on the map to read every verse that names it.", "Geen plekke word in hierdie hoofstuk genoem nie. Klik op 'n plek op die kaart om elke vers te lees wat dit noem."), 15, Role::Faint, 1.55f); return; }
        addText(trw("Click a place to read every verse that names it.", "Klik op 'n plek om elke vers te lees wat dit noem."), 13.5f, Role::Faint);
        addSpace(14);
        for (int id : map_.chapterList) {
            const PlaceRec& p = atlas_.place(id);
            std::wstring name = placeName(id);
            std::wstring kinds = widen(atlas_.str(p.kinds));
            std::wstring modern = widen(atlas_.str(p.modern));
            std::wstring line = name + L"\n" + kinds + (modern.empty() || modern == name ? L"" : L", " + modern);
            Block& b = addText(line, 14.5f, Role::Faint, 1.45f);
            Action a;
            a.kind = Action::Place;
            a.a = id;
            b.links.push_back(Block::Link{0, uint32_t(name.size()), a});
            b.tints.push_back(Block::Tint{0, uint32_t(name.size()), Role::Rubric, Face::Body, 15.5f});
            b.label = std::to_wstring(p.kjvCount ? p.kjvCount : p.verseCount);
            b.indent = 52;
            b.act = a;
            addSpace(8);
        }
        addSpace(40);
        return;
    }
    const PlaceRec& p = atlas_.place(map_.sel);
    addText(placeName(map_.sel), 26, Role::Ink, 1.2f);
    addSpace(6);
    std::wstring kinds = widen(atlas_.str(p.kinds));
    if (!kinds.empty()) kinds[0] = wchar_t(towupper(kinds[0]));
    addText(kinds, 13.5f, Role::Faint);
    addSpace(16);
    if (!(p.flags & pflag::NoPosition)) {
        addText(trw("Location", "Ligging"), 12.5f, Role::Rubric).style.tracking = 0.6f;
        addSpace(4);
        std::wstring modern = widen(atlas_.str(p.modern));
        std::wstring text;
        if (!modern.empty() && modern != placeName(map_.sel)) text = trw("Identified with ", "Geïdentifiseer met ") + modern + L". ";
        text += confidenceText(p.confidence, af);
        wchar_t coord[96];
        swprintf(coord, 96, L"\n%.4f° %c, %.4f° %c", std::fabs(p.lat), p.lat >= 0 ? L'N' : L'S', std::fabs(p.lon), p.lon >= 0 ? L'E' : L'W');
        Block& b = addText(text + coord, 15, Role::Soft, 1.55f);
        (void)b;
        addSpace(14);
        Arr<AltRec> alts = atlas_.alts(map_.sel);
        if (!alts.empty()) {
            addText(trw("Other proposed sites", "Ander voorgestelde liggings"), 12.5f, Role::Rubric).style.tracking = 0.6f;
            addSpace(4);
            for (size_t k = 0; k < alts.size(); ++k) {
                std::wstring d = widen(atlas_.str(alts[k].desc));
                if (d.empty()) continue;
                Block& b = addText(d + L"   " + std::to_wstring(int(std::round(alts[k].confidence * 100))) + L"%", 14.5f, Role::Soft, 1.5f);
                Action a;
                a.kind = Action::Place;
                a.a = map_.sel;
                a.b = int(k);
                b.links.push_back(Block::Link{0, uint32_t(d.size()), a});
                b.tints.push_back(Block::Tint{0, uint32_t(d.size()), Role::Rubric, Face::Body, 0});
                addSpace(4);
            }
            addSpace(12);
        }
    } else {
        addText(trw("The site has not been identified.", "Die ligging is nie geïdentifiseer nie."), 15, Role::Faint);
        addSpace(14);
    }
    const SearchResult& r = map_.occ;
    addText(trw("Named in ", "Genoem in ") + std::to_wstring(r.count()) + L" " + (r.count() == 1 ? trw("verse", "vers") : trw("verses", "verse")), 12.5f, Role::Rubric).style.tracking = 0.6f;
    addSpace(8);
    if (!r.count()) return;
    {
        Block b;
        b.type = Block::Bars;
        b.h = 70;
        doc_.blocks.push_back(std::move(b));
    }
    addSpace(8);
    map_.occRows.clear();
    for (int i = 0; i < r.count(); ++i) {
        int slot = int(r.slots[i]);
        if (bookFilter_ >= 0 && c.ref(slot).book != bookFilter_) continue;
        map_.occRows.push_back(i);
    }
    Block b;
    b.type = Block::Rows;
    b.rowCount = int(map_.occRows.size());
    b.rowH = 30;
    doc_.blocks.push_back(std::move(b));
    addSpace(40);
}

void App::buildJourneysDoc() {
    const Canon& c = lib_.canon;
    addText(trw("Journeys", "Reise"), 23, Role::Ink, 1.25f);
    addSpace(16);
    auto stopsOf = [&](int ji) {
        const Journey& j = journeys_[ji];
        for (size_t k = 0; k < j.stops.size(); ++k) {
            const Journey::Stop& st = j.stops[k];
            std::wstring name = widen(st.name);
            std::wstring ref = st.ref.valid() ? widen(formatSpanShort(c, st.ref, c.ref(st.ref.a).book, -1, lang_)) : L"";
            std::wstring mode = (k > 0 && st.sea) ? trw("   by sea", "   per see") : L"";
            Block& b = addText(name + L"   " + ref + mode, 14.5f, Role::Faint, 1.45f);
            Action pa;
            pa.kind = Action::Place;
            pa.a = st.place;
            b.links.push_back(Block::Link{0, uint32_t(name.size()), pa});
            b.tints.push_back(Block::Tint{0, uint32_t(name.size()), Role::Ink, Face::Body, 0});
            if (!ref.empty()) {
                Action ga;
                ga.kind = Action::Go;
                ga.a = st.ref.a;
                ga.b = st.ref.b;
                uint32_t at = uint32_t(name.size() + 3);
                b.links.push_back(Block::Link{at, uint32_t(ref.size()), ga});
                b.tints.push_back(Block::Tint{at, uint32_t(ref.size()), Role::Rubric, Face::Body, 0});
            }
            b.label = std::to_wstring(k + 1);
            b.indent = 36;
            b.act = pa;
            addSpace(3);
        }
    };
    if (map_.journey >= 0) {
        const Journey& j = journeys_[map_.journey];
        Block& t = addText(widen(j.title), 18, Role::Ink, 1.3f);
        t.slot = -2;
        addSpace(4);
        if (j.range.valid()) {
            std::wstring ref = widen(formatSpan(c, j.range, RefStyle::Full, lang_));
            Block& b = addText(ref, 13.5f, Role::Rubric);
            Action a;
            a.kind = Action::Go;
            a.a = j.range.a;
            a.b = j.range.a;
            b.links.push_back(Block::Link{0, uint32_t(ref.size()), a});
            addSpace(8);
        }
        addText(widen(j.about), 15, Role::Soft, 1.55f);
        if (!j.note.empty()) { addSpace(8); addText(widen(j.note), 14, Role::Faint, 1.5f); }
        addSpace(14);
        stopsOf(map_.journey);
        addSpace(26);
        addRule();
        addSpace(18);
    }
    for (int ji = 0; ji < int(journeys_.size()); ++ji) {
        if (ji == map_.journey) continue;
        const Journey& j = journeys_[ji];
        std::wstring title = widen(j.title);
        Block& b = addText(title, 16.5f, Role::Ink, 1.35f);
        Action a;
        a.kind = Action::Journey;
        a.a = ji;
        b.links.push_back(Block::Link{0, uint32_t(title.size()), a});
        addSpace(2);
        if (j.range.valid()) addText(widen(formatSpan(c, j.range, RefStyle::Full, lang_)), 13, Role::Faint);
        addSpace(4);
        addText(widen(j.about), 14, Role::Soft, 1.5f);
        addSpace(18);
    }
    addSpace(30);
}

void App::addPlacesBlock(int vid) {
    if (!atlas_.ready()) return;
    Arr<uint16_t> ids = atlas_.placesIn(vid);
    if (ids.empty()) return;
    addSpace(22);
    addText(trw("Places", "Plekke"), 12.5f, Role::Rubric).style.tracking = 0.6f;
    addSpace(8);
    std::wstring text;
    std::vector<std::pair<std::pair<uint32_t, uint32_t>, int>> spans;
    for (uint16_t id : ids) {
        if (!text.empty()) text += L", ";
        std::wstring n = placeName(id);
        spans.push_back({{uint32_t(text.size()), uint32_t(n.size())}, int(id)});
        text += n;
    }
    Block& b = addText(text, 15, Role::Soft, 1.55f);
    for (auto& [sp, id] : spans) {
        Action a;
        a.kind = Action::Place;
        a.a = id;
        b.links.push_back(Block::Link{sp.first, sp.second, a});
        b.tints.push_back(Block::Tint{sp.first, sp.second, Role::Rubric, Face::Body, 0});
    }
}

}
