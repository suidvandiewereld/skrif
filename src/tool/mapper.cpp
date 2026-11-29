#include "../core/atlas.h"
#include "json.h"
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

using namespace skrif;
using Microsoft::WRL::ComPtr;

static const double kPi = 3.14159265358979323846;

struct Section {
    uint32_t id, index;
    std::string data;
};
static std::vector<Section> g_sections;

template <class T>
static void addVec(uint32_t id, uint32_t index, const std::vector<T>& v) {
    Section s{id, index, {}};
    s.data.assign(reinterpret_cast<const char*>(v.data()), v.size() * sizeof(T));
    g_sections.push_back(std::move(s));
}

static std::string slurp(const std::wstring& path) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return {};
    std::string s;
    char buf[1 << 16];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    return s;
}

struct Pool {
    std::string data{std::string(1, '\0')};
    std::unordered_map<std::string, uint32_t> seen;
    uint32_t add(const std::string& s) {
        if (s.empty()) return 0;
        auto it = seen.find(s);
        if (it != seen.end()) return it->second;
        uint32_t off = uint32_t(data.size());
        data += s;
        data += '\0';
        seen.emplace(s, off);
        return off;
    }
};

class Terrain {
public:
    Terrain(IWICImagingFactory* wic, std::wstring dir) : wic_(wic), dir_(std::move(dir)) {}
    void clear() { cache_.clear(); }
    bool sample(int z, double lon, double lat, float& out) {
        double scale = 256.0 * double(1 << z);
        double mx = (lon + 180.0) / 360.0 * scale - 0.5;
        double r = lat * kPi / 180.0;
        double my = (1.0 - std::asinh(std::tan(r)) / kPi) / 2.0 * scale - 0.5;
        double fx = std::floor(mx), fy = std::floor(my);
        int x0 = int(fx), y0 = int(fy);
        float tx = float(mx - fx), ty = float(my - fy);
        float v[4];
        for (int k = 0; k < 4; ++k) {
            int px = x0 + (k & 1), py = y0 + (k >> 1);
            const std::vector<int16_t>* t = tile(z, px >> 8, py >> 8);
            if (!t || t->empty()) return false;
            v[k] = float((*t)[(py & 255) * 256 + (px & 255)]);
        }
        out = (v[0] * (1 - tx) + v[1] * tx) * (1 - ty) + (v[2] * (1 - tx) + v[3] * tx) * ty;
        return true;
    }

private:
    const std::vector<int16_t>* tile(int z, int x, int y) {
        uint64_t key = (uint64_t(z) << 48) | (uint64_t(uint32_t(x)) << 24) | uint64_t(uint32_t(y));
        auto it = cache_.find(key);
        if (it != cache_.end()) return &it->second;
        std::vector<int16_t>& px = cache_[key];
        wchar_t path[512];
        swprintf(path, 512, L"%s\\%d\\%d\\%d.png", dir_.c_str(), z, x, y);
        ComPtr<IWICBitmapDecoder> dec;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> conv;
        if (FAILED(wic_->CreateDecoderFromFilename(path, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))) return &px;
        if (FAILED(dec->GetFrame(0, &frame))) return &px;
        wic_->CreateFormatConverter(&conv);
        if (FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat24bppRGB, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return &px;
        UINT w = 0, h = 0;
        conv->GetSize(&w, &h);
        if (w != 256 || h != 256) return &px;
        std::vector<uint8_t> rgb(256 * 256 * 3);
        if (FAILED(conv->CopyPixels(nullptr, 256 * 3, UINT(rgb.size()), rgb.data()))) return &px;
        px.resize(256 * 256);
        for (int i = 0; i < 256 * 256; ++i) {
            double e = double(rgb[i * 3]) * 256.0 + double(rgb[i * 3 + 1]) + double(rgb[i * 3 + 2]) / 256.0 - 32768.0;
            px[i] = int16_t(std::clamp(std::lround(e), -11000L, 9000L));
        }
        return &px;
    }
    IWICImagingFactory* wic_;
    std::wstring dir_;
    std::unordered_map<uint64_t, std::vector<int16_t>> cache_;
};

struct LevelSpec {
    int z;
    double lon0, lon1, lat0, lat1;
    int ss;
    bool full;
};

struct Raster {
    int level = 0, tx0 = 0, ty0 = 0, tw = 0, th = 0;
    double res = 0;
    std::vector<float> e;
    std::vector<uint8_t> own;
    int w() const { return tw * kTile; }
    int h() const { return th * kTile; }
};

static const double X0 = -3584000.0, YTOP = 1650000.0, X1 = 2560000.0, YBOTTOM = -2300000.0, RES0 = 4000.0;

static bool sampleRaster(const Raster& r, double x, double y, float& out) {
    double px = (x - X0) / r.res - r.tx0 * kTile - 0.5;
    double py = (YTOP - y) / r.res - r.ty0 * kTile - 0.5;
    if (px < 0 || py < 0 || px > r.w() - 1 || py > r.h() - 1) return false;
    int x0 = std::min(int(px), r.w() - 2), y0 = std::min(int(py), r.h() - 2);
    float tx = float(px - x0), ty = float(py - y0);
    const float* p = r.e.data();
    float a = p[size_t(y0) * r.w() + x0], b = p[size_t(y0) * r.w() + x0 + 1];
    float c = p[size_t(y0 + 1) * r.w() + x0], d = p[size_t(y0 + 1) * r.w() + x0 + 1];
    out = (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty;
    return true;
}

static std::string stripTags(const std::string& s) {
    std::string out;
    bool in = false;
    for (char ch : s) {
        if (ch == '<') in = true;
        else if (ch == '>') in = false;
        else if (!in) out += ch;
    }
    return out;
}

static bool lonlat(const std::string& s, double& lon, double& lat) {
    size_t c = s.find(',');
    if (c == std::string::npos) return false;
    lon = atof(s.substr(0, c).c_str());
    lat = atof(s.substr(c + 1).c_str());
    return true;
}

static PlaceType typeOf(const Json* types, const std::string& resolved = std::string()) {
    if (!types) return PlaceType::Other;
    static const std::pair<const char*, PlaceType> table[] = {
        {"settlement", PlaceType::Settlement}, {"district in settlement", PlaceType::Settlement}, {"structure", PlaceType::Settlement}, {"gate", PlaceType::Settlement},
        {"fortification", PlaceType::Settlement}, {"hall", PlaceType::Settlement}, {"room", PlaceType::Settlement}, {"altar", PlaceType::Settlement},
        {"campsite", PlaceType::Settlement}, {"region", PlaceType::Region}, {"people group", PlaceType::Region}, {"natural area", PlaceType::Region},
        {"forest", PlaceType::Region}, {"mountain", PlaceType::Mountain}, {"hill", PlaceType::Mountain}, {"mountain range", PlaceType::Mountain},
        {"mountain ridge", PlaceType::Mountain}, {"mountain pass", PlaceType::Mountain}, {"cliff", PlaceType::Mountain}, {"rock", PlaceType::Mountain},
        {"promontory", PlaceType::Mountain}, {"stone heap", PlaceType::Mountain}, {"river", PlaceType::River}, {"wadi", PlaceType::River},
        {"canal", PlaceType::River}, {"ford", PlaceType::River}, {"body of water", PlaceType::Water}, {"pool", PlaceType::Water},
        {"valley", PlaceType::Valley}, {"field", PlaceType::Valley}, {"garden", PlaceType::Valley}, {"island", PlaceType::Island},
        {"spring", PlaceType::Spring}, {"well", PlaceType::Spring}, {"tree", PlaceType::Other}, {"road", PlaceType::Other}, {"mine", PlaceType::Other}};
    if (!resolved.empty())
        for (auto& [k, v] : table)
            if (resolved == k) return v;
    for (auto& [k, v] : table)
        for (const Json& t : types->arr)
            if (t.str == k) return v;
    return PlaceType::Other;
}

static void collectRings(const Json& geom, std::vector<std::vector<std::pair<double, double>>>& rings, bool& area) {
    std::string type = geom.text("type");
    const Json* coords = geom.get("coordinates");
    if (!coords) return;
    auto line = [&](const Json& arr) {
        std::vector<std::pair<double, double>> pts;
        for (const Json& p : arr.arr)
            if (p.arr.size() >= 2) pts.push_back({p.arr[0].num, p.arr[1].num});
        if (pts.size() >= 2) rings.push_back(std::move(pts));
    };
    if (type == "LineString") { line(*coords); area = false; }
    else if (type == "MultiLineString") { for (const Json& l : coords->arr) line(l); area = false; }
    else if (type == "Polygon") { for (const Json& l : coords->arr) line(l); area = true; }
    else if (type == "MultiPolygon") { for (const Json& poly : coords->arr) for (const Json& l : poly.arr) line(l); area = true; }
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 4) {
        printf("usage: skrif-map <data dir> <skrif.pack> <out skrif.map>\n");
        return 1;
    }
    setvbuf(stdout, nullptr, _IONBF, 0);
    std::wstring data = argv[1];
    Library lib;
    std::string err;
    if (!lib.open(argv[2], err)) { printf("%s\n", err.c_str()); return 1; }
    const Canon& canon = lib.canon;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ComPtr<IWICImagingFactory> wic;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    Terrain terrain(wic.Get(), data + L"\\geo\\terrain");
    Lcc lcc;

    const LevelSpec specs[] = {
        {7, -12, 66, 8, 48, 3, true},
        {7, -12, 66, 8, 48, 2, true},
        {8, 8, 58, 22, 44, 2, false},
        {8, 10, 50, 24, 43, 2, false},
        {10, 33.5, 38.5, 29, 35, 2, false},
        {11, 34.2, 36.2, 29.4, 33.5, 2, false},
    };
    int levels = int(sizeof(specs) / sizeof(specs[0]));
    MapInfo info{};
    info.x0 = X0;
    info.ytop = YTOP;
    info.x1 = X1;
    info.ybottom = YBOTTOM;
    info.res0 = RES0;
    info.levels = uint32_t(levels);
    info.cols0 = uint32_t(std::ceil((X1 - X0) / (RES0 * kTile)));
    info.rows0 = uint32_t(std::ceil((YTOP - YBOTTOM) / (RES0 * kTile)));
    Raster prev;
    size_t tileBytes = 0, tileCount = 0;
    for (int L = 0; L < levels; ++L) {
        const LevelSpec& sp = specs[L];
        Raster r;
        r.level = L;
        r.res = RES0 / double(1 << L);
        int cols = int(info.cols0) << L, rows = int(info.rows0) << L;
        double tileM = r.res * kTile;
        if (sp.full) {
            r.tx0 = 0; r.ty0 = 0; r.tw = cols; r.th = rows;
        } else {
            double minx = 1e18, maxx = -1e18, miny = 1e18, maxy = -1e18;
            for (int i = 0; i <= 200; ++i) {
                double f = i / 200.0;
                double pts[4][2] = {{sp.lon0 + (sp.lon1 - sp.lon0) * f, sp.lat0}, {sp.lon0 + (sp.lon1 - sp.lon0) * f, sp.lat1}, {sp.lon0, sp.lat0 + (sp.lat1 - sp.lat0) * f}, {sp.lon1, sp.lat0 + (sp.lat1 - sp.lat0) * f}};
                for (auto& p : pts) {
                    double x, y;
                    lcc.forward(p[0], p[1], x, y);
                    minx = std::min(minx, x); maxx = std::max(maxx, x); miny = std::min(miny, y); maxy = std::max(maxy, y);
                }
            }
            r.tx0 = std::max(0, int(std::floor((minx - X0) / tileM)));
            int tx1 = std::min(cols - 1, int(std::floor((maxx - X0) / tileM)));
            r.ty0 = std::max(0, int(std::floor((YTOP - maxy) / tileM)));
            int ty1 = std::min(rows - 1, int(std::floor((YTOP - miny) / tileM)));
            r.tw = tx1 - r.tx0 + 1;
            r.th = ty1 - r.ty0 + 1;
        }
        info.cover[L][0] = r.tx0;
        info.cover[L][1] = r.ty0;
        info.cover[L][2] = r.tw;
        info.cover[L][3] = r.th;
        int W = r.w(), H = r.h();
        r.e.assign(size_t(W) * H, 0.0f);
        r.own.assign(size_t(W) * H, 0);
        printf("level %d: %.0f m, %d x %d tiles, source zoom %d\n", L, r.res, r.tw, r.th, sp.z);
        int ss = sp.ss;
        for (int j = 0; j < H; ++j) {
            for (int i = 0; i < W; ++i) {
                double cx = X0 + (r.tx0 * kTile + i + 0.5) * r.res;
                double cy = YTOP - (r.ty0 * kTile + j + 0.5) * r.res;
                double sum = 0;
                int got = 0;
                for (int sy = 0; sy < ss; ++sy)
                    for (int sx = 0; sx < ss; ++sx) {
                        double x = cx + ((sx + 0.5) / ss - 0.5) * r.res;
                        double y = cy + ((sy + 0.5) / ss - 0.5) * r.res;
                        double lon, lat;
                        lcc.inverse(x, y, lon, lat);
                        float v;
                        if (lon < sp.lon0 - 1.5 || lon > sp.lon1 + 1.5 || lat < sp.lat0 - 1.5 || lat > sp.lat1 + 1.5) continue;
                        if (terrain.sample(sp.z, lon, lat, v)) { sum += v; ++got; }
                    }
                size_t k = size_t(j) * W + i;
                if (got == ss * ss) { r.e[k] = float(sum / got); r.own[k] = 1; }
                else {
                    float v = 0;
                    if (L > 0 && sampleRaster(prev, cx, cy, v)) r.e[k] = v;
                    else r.e[k] = got ? float(sum / got) : -3000.0f;
                }
            }
            if (j % 512 == 0) { printf("  row %d of %d\r", j, H); fflush(stdout); }
        }
        printf("\n");
        terrain.clear();
        std::vector<uint8_t> sea(size_t(W) * H, 0);
        auto flood = [&](bool caspian, float surface) {
            std::deque<size_t> queue;
            for (int j = 0; j < H; ++j)
                for (int i = 0; i < W; ++i) {
                    size_t k = size_t(j) * W + i;
                    if (sea[k] || r.e[k] > -600.0f) continue;
                    double cx = X0 + (r.tx0 * kTile + i + 0.5) * r.res;
                    double cy = YTOP - (r.ty0 * kTile + j + 0.5) * r.res;
                    double lon, lat;
                    lcc.inverse(cx, cy, lon, lat);
                    bool inCaspian = lon > 46.5 && lon < 55.5 && lat > 36.4 && lat < 47.5;
                    if (inCaspian != caspian) continue;
                    sea[k] = 1;
                    queue.push_back(k);
                }
            while (!queue.empty()) {
                size_t k = queue.front();
                queue.pop_front();
                int i = int(k % W), j = int(k / W);
                const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
                for (int d = 0; d < 4; ++d) {
                    int ni = i + dx[d], nj = j + dy[d];
                    if (ni < 0 || nj < 0 || ni >= W || nj >= H) continue;
                    size_t nk = size_t(nj) * W + ni;
                    if (sea[nk] || r.e[nk] > surface) continue;
                    if (!caspian) {
                        double cx = X0 + (r.tx0 * kTile + ni + 0.5) * r.res;
                        double cy = YTOP - (r.ty0 * kTile + nj + 0.5) * r.res;
                        double lon, lat;
                        lcc.inverse(cx, cy, lon, lat);
                        if (lon > 44.0 && lat > 40.0) continue;
                    }
                    sea[nk] = 1;
                    queue.push_back(nk);
                }
            }
        };
        flood(true, -26.0f);
        flood(false, 0.0f);
        std::vector<uint32_t> offs(size_t(cols) * rows + 1, 0);
        std::vector<uint8_t> seaFlags(size_t(cols) * rows, 0);
        std::vector<uint8_t> blob;
        std::vector<int16_t> px(kTile * kTile);
        std::vector<uint8_t> enc;
        std::vector<int16_t> check(kTile * kTile);
        size_t kept = 0;
        for (int ty = 0; ty < rows; ++ty)
            for (int tx = 0; tx < cols; ++tx) {
                size_t idx = size_t(ty) * cols + tx;
                offs[idx] = uint32_t(blob.size());
                int lx = tx - r.tx0, ly = ty - r.ty0;
                if (lx < 0 || ly < 0 || lx >= r.tw || ly >= r.th) continue;
                bool anyLand = false, anyOwn = false;
                for (int j = 0; j < kTile; ++j)
                    for (int i = 0; i < kTile; ++i) {
                        size_t k = size_t(ly * kTile + j) * W + (lx * kTile + i);
                        float e = r.e[k];
                        int v = int(std::lround(e));
                        if (sea[k]) v = std::clamp(v, -11000, 0) - kSeaOffset;
                        else { v = std::clamp(v, -11000, 9000); anyLand = true; }
                        if (r.own[k]) anyOwn = true;
                        px[j * kTile + i] = int16_t(v);
                    }
                if (!sp.full && (!anyLand || !anyOwn)) {
                    if (!anyLand && anyOwn) seaFlags[idx] = 1;
                    continue;
                }
                encodeTile(px.data(), enc);
                if (!decodeTile(enc.data(), enc.size(), check.data()) || check != px) { printf("codec mismatch at level %d tile %d,%d\n", L, tx, ty); return 2; }
                blob.insert(blob.end(), enc.begin(), enc.end());
                ++kept;
            }
        offs[size_t(cols) * rows] = uint32_t(blob.size());
        printf("  kept %zu tiles, %.1f MB, %.2f bits per sample\n", kept, blob.size() / 1048576.0, kept ? blob.size() * 8.0 / (kept * 65536.0) : 0.0);
        tileBytes += blob.size();
        tileCount += kept;
        addVec(msec::TileOff, uint32_t(L), offs);
        addVec(msec::TileData, uint32_t(L), blob);
        addVec(msec::TileSea, uint32_t(L), seaFlags);
        prev = std::move(r);
    }
    printf("terrain: %zu tiles, %.1f MB\n", tileCount, tileBytes / 1048576.0);

    std::wstring ob = data + L"\\geo\\openbible";
    struct GeoSuggest {
        std::vector<std::pair<double, double>> label, bound;
        std::string file;
    };
    std::unordered_map<std::string, GeoSuggest> suggest;
    {
        std::string text = slurp(ob + L"\\data\\geometry.jsonl");
        size_t p = 0;
        while (p < text.size()) {
            size_t e = text.find('\n', p);
            if (e == std::string::npos) e = text.size();
            JsonParser jp(std::string_view(text).substr(p, e - p));
            p = e + 1;
            Json j = jp.parse();
            if (j.type != Json::Obj) continue;
            GeoSuggest g;
            g.file = j.text("geojson_file");
            if (const Json* s = j.get("suggested")) {
                const Json* ll = s->get("label_line");
                if (!ll) ll = s->get("label_line_horizontal");
                if (ll)
                    for (const Json& q : ll->arr) { double lo, la; if (lonlat(q.str, lo, la)) g.label.push_back({lo, la}); }
                if (const Json* rb = s->get("rough_boundary"))
                    for (const Json& q : rb->arr) { double lo, la; if (lonlat(q.str, lo, la)) g.bound.push_back({lo, la}); }
            }
            suggest[j.text("id")] = std::move(g);
        }
    }
    printf("geometry suggestions: %zu\n", suggest.size());

    Pool pool;
    std::vector<PlaceRec> places;
    std::vector<uint32_t> verses;
    std::vector<float> points;
    std::vector<PartRec> parts;
    std::vector<AltRec> alts;
    std::vector<std::vector<uint16_t>> rev(canon.verseCount());
    int kjv = lib.taggedTranslation();
    auto addPart = [&](const std::vector<std::pair<double, double>>& ring) {
        PartRec pr{uint32_t(points.size() / 2), uint32_t(ring.size())};
        for (auto& [lo, la] : ring) {
            double x, y;
            lcc.forward(lo, la, x, y);
            points.push_back(float(x));
            points.push_back(float(y));
        }
        parts.push_back(pr);
    };
    std::string text = slurp(ob + L"\\data\\ancient.jsonl");
    size_t p = 0;
    int skippedArea = 0, withGeom = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        JsonParser jp(std::string_view(text).substr(p, e - p));
        p = e + 1;
        Json d = jp.parse();
        if (d.type != Json::Obj) continue;
        PlaceRec pr{};
        std::string friendly = d.text("friendly_id");
        std::string name = friendly;
        while (!name.empty() && name.back() >= '0' && name.back() <= '9') name.pop_back();
        while (!name.empty() && name.back() == ' ') name.pop_back();
        pr.friendly = pool.add(friendly);
        pr.article = pool.add(d.text("preceding_article"));
        const Json* types = d.get("types");
        pr.type = uint16_t(typeOf(types));
        std::string kinds;
        if (types) for (const Json& t : types->arr) { if (!kinds.empty()) kinds += ", "; kinds += t.str; }
        pr.kinds = pool.add(kinds);
        std::vector<std::string> variants;
        if (const Json* tn = d.get("translation_name_counts"))
            for (const auto& kv : tn->obj) variants.push_back(kv.first);
        std::sort(variants.begin(), variants.end(), [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
        std::string vjoined;
        for (const std::string& v : variants) { if (!vjoined.empty()) vjoined += '|'; vjoined += v; }
        pr.variants = pool.add(vjoined);
        pr.verseStart = uint32_t(verses.size());
        std::map<std::string, int> kjvHits;
        if (const Json* vs = d.get("verses")) {
            for (const Json& v : vs->arr) {
                Span sp;
                if (!parseOsis(canon, v.text("osis"), sp)) continue;
                bool inKjv = false;
                if (const Json* tr = v.get("translations"))
                    for (const Json& t : tr->arr) inKjv = inKjv || t.str == "kjv";
                for (int slot = sp.a; slot <= sp.b && slot < canon.verseCount(); ++slot) {
                    verses.push_back(uint32_t(slot) | (inKjv ? 0x80000000u : 0u));
                    if (inKjv) {
                        ++pr.kjvCount;
                        std::string t = std::string(lib.text(kjv, slot));
                        for (const std::string& var : variants) {
                            size_t at = t.find(var);
                            while (at != std::string::npos) {
                                bool before = at == 0 || !isalpha(uint8_t(t[at - 1]));
                                bool after = at + var.size() >= t.size() || !isalpha(uint8_t(t[at + var.size()]));
                                if (before && after) { kjvHits[var]++; break; }
                                at = t.find(var, at + 1);
                            }
                        }
                    }
                }
            }
        }
        pr.verseCount = uint32_t(verses.size()) - pr.verseStart;
        for (uint32_t k = pr.verseStart; k < verses.size(); ++k) {
            int slot = int(verses[k] & 0x7FFFFFFFu);
            uint16_t id = uint16_t(places.size());
            if (rev[slot].empty() || rev[slot].back() != id) rev[slot].push_back(id);
        }
        std::string display = name;
        int best = 0;
        for (auto& [var, n] : kjvHits)
            if (n > best || (n == best && var == name)) { best = n; display = var; }
        pr.name = pool.add(display);
        const Json* ids = d.get("identifications");
        bool placed = false;
        pr.altStart = uint32_t(alts.size());
        if (ids && !ids->arr.empty()) {
            for (size_t ii = 0; ii < ids->arr.size() && ii < 6; ++ii) {
                const Json& ident = ids->arr[ii];
                const Json* score = ident.get("score");
                float conf = score ? float(score->integer("time_total")) / 1000.0f : 0.0f;
                const Json* res = ident.get("resolutions");
                if (!res || res->arr.empty()) continue;
                const Json& r0 = res->arr[0];
                double lo, la;
                if (!lonlat(r0.text("lonlat"), lo, la)) continue;
                std::string desc = stripTags(ident.text("description"));
                if (const Json* roles = r0.get("geojson_roles"))
                    if (const Json* pt = roles->get("point"))
                        if (desc.rfind("another name for", 0) == 0) desc = stripTags(pt->text("description"));
                double x, y;
                lcc.forward(lo, la, x, y);
                if (!placed) {
                    placed = true;
                    pr.type = uint16_t(typeOf(types, r0.text("type")));
                    pr.lon = float(lo);
                    pr.lat = float(la);
                    pr.x = float(x);
                    pr.y = float(y);
                    pr.confidence = conf;
                    pr.modern = pool.add(desc);
                    const Json* roles = r0.get("geojson_roles");
                    std::string gid;
                    if (roles) {
                        for (const char* role : {"precise", "geometry"})
                            if (const Json* g = roles->get(role)) { gid = g->text("id"); break; }
                    }
                    pr.partStart = uint32_t(parts.size());
                    pr.boundStart = uint32_t(parts.size());
                    PlaceType pt = PlaceType(pr.type);
                    if (!gid.empty()) {
                        std::string base = gid.substr(0, gid.find('.'));
                        auto sg = suggest.find(base);
                        if (sg != suggest.end() && sg->second.label.size() >= 2) {
                            double ax, ay, bx, by;
                            lcc.forward(sg->second.label.front().first, sg->second.label.front().second, ax, ay);
                            lcc.forward(sg->second.label.back().first, sg->second.label.back().second, bx, by);
                            pr.labelA[0] = float(ax); pr.labelA[1] = float(ay);
                            pr.labelB[0] = float(bx); pr.labelB[1] = float(by);
                            pr.flags |= pflag::LabelLine;
                        }
                        std::string gfile = d.text("geojson_file");
                        if ((pt == PlaceType::River || pt == PlaceType::Water) && !gfile.empty()) {
                            std::string gj = slurp(ob + L"\\geometry\\" + std::wstring(gfile.begin(), gfile.end()));
                            JsonParser gp(gj);
                            Json g = gp.parse();
                            if (const Json* feats = g.get("features"))
                                for (const Json& f : feats->arr) {
                                    const Json* props = f.get("properties");
                                    if (!props || props->text("id") != gid) continue;
                                    std::vector<std::vector<std::pair<double, double>>> rings;
                                    bool area = false;
                                    if (const Json* geom = f.get("geometry")) collectRings(*geom, rings, area);
                                    double mnx = 1e9, mxx = -1e9, mny = 1e9, mxy = -1e9;
                                    for (auto& ring : rings)
                                        for (auto& [a, b] : ring) {
                                            double px2, py2;
                                            lcc.forward(a, b, px2, py2);
                                            mnx = std::min(mnx, px2); mxx = std::max(mxx, px2); mny = std::min(mny, py2); mxy = std::max(mxy, py2);
                                        }
                                    if (area && std::hypot(mxx - mnx, mxy - mny) > 400000.0) { ++skippedArea; break; }
                                    for (auto& ring : rings) addPart(ring);
                                    pr.flags |= area ? pflag::Area : pflag::Line;
                                    ++withGeom;
                                    break;
                                }
                        }
                    }
                    pr.partCount = uint32_t(parts.size()) - pr.partStart;
                    pr.boundStart = uint32_t(parts.size());
                    if (!gid.empty()) {
                        auto sg = suggest.find(gid.substr(0, gid.find('.')));
                        bool areal = pt == PlaceType::Region || pt == PlaceType::Mountain || pt == PlaceType::Valley || pt == PlaceType::Island;
                        if (sg != suggest.end() && areal) {
                            if (sg->second.bound.size() >= 3) {
                                addPart(sg->second.bound);
                                pr.flags |= pflag::Boundary;
                            } else if (!sg->second.file.empty()) {
                                std::string gj = slurp(ob + L"\\geometry\\" + std::wstring(sg->second.file.begin(), sg->second.file.end()));
                                JsonParser gp(gj);
                                Json g = gp.parse();
                                std::vector<std::vector<std::pair<double, double>>> rings;
                                bool area = false;
                                if (const Json* feats = g.get("features"))
                                    for (const Json& f : feats->arr)
                                        if (const Json* geom = f.get("geometry")) collectRings(*geom, rings, area);
                                if (area)
                                    for (auto& ring : rings)
                                        if (ring.size() >= 3) { addPart(ring); pr.flags |= pflag::Boundary; }
                            }
                        }
                    }
                    pr.boundCount = uint32_t(parts.size()) - pr.boundStart;
                } else {
                    AltRec a{};
                    a.desc = pool.add(desc);
                    a.lon = float(lo);
                    a.lat = float(la);
                    a.x = float(x);
                    a.y = float(y);
                    a.confidence = conf;
                    alts.push_back(a);
                }
            }
        }
        pr.altCount = uint32_t(alts.size()) - pr.altStart;
        if (!placed) { pr.flags |= pflag::NoPosition; pr.partStart = pr.boundStart = uint32_t(parts.size()); }
        places.push_back(pr);
    }
    printf("places: %zu, verses %zu, geometries %d, seas left to the terrain %d, points %zu\n", places.size(), verses.size(), withGeom, skippedArea, points.size() / 2);
    std::vector<uint32_t> revStart(canon.verseCount() + 1, 0);
    std::vector<uint16_t> revList;
    for (int v = 0; v < canon.verseCount(); ++v) {
        revStart[v] = uint32_t(revList.size());
        revList.insert(revList.end(), rev[v].begin(), rev[v].end());
    }
    revStart[canon.verseCount()] = uint32_t(revList.size());
    info.places = uint32_t(places.size());
    info.verses = uint32_t(canon.verseCount());
    addVec(msec::Info, 0, std::vector<MapInfo>{info});
    addVec(msec::Places, 0, places);
    addVec(msec::Verses, 0, verses);
    addVec(msec::Points, 0, points);
    addVec(msec::Parts, 0, parts);
    addVec(msec::Alts, 0, alts);
    addVec(msec::RevStart, 0, revStart);
    addVec(msec::RevList, 0, revList);
    {
        Section s{msec::Strings, 0, pool.data};
        g_sections.push_back(std::move(s));
    }
    FILE* f = _wfopen(argv[3], L"wb");
    if (!f) { printf("cannot write output\n"); return 1; }
    PackHeader h{};
    h.magic = kMapMagic;
    h.version = kMapVersion;
    h.sections = uint32_t(g_sections.size());
    h.verses = uint32_t(canon.verseCount());
    h.chapters = uint32_t(canon.chapterCount());
    std::vector<SectionEntry> table;
    uint64_t pos = sizeof(h) + sizeof(SectionEntry) * g_sections.size();
    for (const Section& s : g_sections) {
        pos = (pos + 15) & ~uint64_t(15);
        table.push_back(SectionEntry{s.id, s.index, pos, uint64_t(s.data.size())});
        pos += s.data.size();
    }
    fwrite(&h, sizeof(h), 1, f);
    fwrite(table.data(), sizeof(SectionEntry), table.size(), f);
    uint64_t at = sizeof(h) + sizeof(SectionEntry) * g_sections.size();
    static const char zeros[16] = {};
    for (size_t i = 0; i < g_sections.size(); ++i) {
        fwrite(zeros, 1, size_t(table[i].offset - at), f);
        fwrite(g_sections[i].data.data(), 1, g_sections[i].data.size(), f);
        at = table[i].offset + g_sections[i].data.size();
    }
    fclose(f);
    printf("wrote map, %.1f MB\n", double(at) / 1048576.0);
    return 0;
}
