#include "atlas.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace skrif {

static const double kPi = 3.14159265358979323846;
static double rad(double d) { return d * kPi / 180.0; }
static double deg(double r) { return r * 180.0 / kPi; }

Lcc::Lcc() {
    double p1 = rad(26), p2 = rad(40), p0 = rad(33);
    lam0 = rad(33);
    n = std::log(std::cos(p1) / std::cos(p2)) / std::log(std::tan(kPi / 4 + p2 / 2) / std::tan(kPi / 4 + p1 / 2));
    F = std::cos(p1) * std::pow(std::tan(kPi / 4 + p1 / 2), n) / n;
    rho0 = R * F / std::pow(std::tan(kPi / 4 + p0 / 2), n);
}

void Lcc::forward(double lon, double lat, double& x, double& y) const {
    double rho = R * F / std::pow(std::tan(kPi / 4 + rad(lat) / 2), n);
    double t = n * (rad(lon) - lam0);
    x = rho * std::sin(t);
    y = rho0 - rho * std::cos(t);
}

void Lcc::inverse(double x, double y, double& lon, double& lat) const {
    double rho = std::copysign(std::hypot(x, rho0 - y), n);
    double t = std::atan2(x, rho0 - y);
    lon = deg(lam0 + t / n);
    lat = deg(2 * std::atan(std::pow(R * F / rho, 1 / n)) - kPi / 2);
}

namespace {

struct BitWriter {
    std::vector<uint8_t>& out;
    uint64_t acc = 0;
    int bits = 0;
    explicit BitWriter(std::vector<uint8_t>& o) : out(o) {}
    void put(uint32_t v, int n) {
        while (n > 0) {
            int take = std::min(n, 24);
            acc = (acc << take) | (v >> (n - take) & ((1u << take) - 1));
            bits += take;
            n -= take;
            while (bits >= 8) { out.push_back(uint8_t(acc >> (bits - 8))); bits -= 8; }
        }
    }
    void flush() { if (bits > 0) out.push_back(uint8_t(acc << (8 - bits))); bits = 0; }
};

struct BitReader {
    const uint8_t* p;
    size_t size, at = 0;
    uint64_t acc = 0;
    int bits = 0;
    bool ok = true;
    BitReader(const uint8_t* d, size_t s) : p(d), size(s) {}
    void refill() {
        while (bits <= 56) {
            acc = (acc << 8) | (at < size ? p[at] : 0);
            if (at >= size + 8) ok = false;
            ++at;
            bits += 8;
        }
    }
    uint32_t get(int n) {
        if (n == 0) return 0;
        uint32_t v = 0;
        while (n > 0) {
            int take = std::min(n, 24);
            if (bits < take) refill();
            v = (v << take) | uint32_t((acc >> (bits - take)) & ((1u << take) - 1));
            bits -= take;
            n -= take;
        }
        return v;
    }
    int unary(int limit) {
        int q = 0;
        while (q < limit) {
            if (bits < 1) refill();
            if (!((acc >> (bits - 1)) & 1)) { --bits; return q; }
            --bits;
            ++q;
        }
        return q;
    }
};

inline int med(int a, int b, int c) {
    int mx = std::max(a, b), mn = std::min(a, b);
    if (c >= mx) return mn;
    if (c <= mn) return mx;
    return a + b - c;
}

}

void encodeTile(const int16_t* px, std::vector<uint8_t>& out) {
    out.clear();
    BitWriter bw(out);
    uint32_t A = 8, N = 1;
    for (int y = 0; y < kTile; ++y)
        for (int x = 0; x < kTile; ++x) {
            int a = x > 0 ? px[y * kTile + x - 1] : (y > 0 ? px[(y - 1) * kTile + x] : 0);
            int b = y > 0 ? px[(y - 1) * kTile + x] : a;
            int c = (x > 0 && y > 0) ? px[(y - 1) * kTile + x - 1] : b;
            int r = int(px[y * kTile + x]) - med(a, b, c);
            uint32_t u = uint32_t((r << 1) ^ (r >> 31));
            int k = 0;
            while ((N << k) < A && k < 20) ++k;
            uint32_t q = u >> k;
            if (q < 20) {
                bw.put((1u << q) - 1, int(q));
                bw.put(0, 1);
                bw.put(u & ((1u << k) - 1), k);
            } else {
                bw.put((1u << 20) - 1, 20);
                bw.put(u, 32);
            }
            A += uint32_t(std::abs(r));
            if (++N >= 64) { A >>= 1; N >>= 1; }
        }
    bw.flush();
}

bool decodeTile(const uint8_t* data, size_t size, int16_t* px) {
    BitReader br(data, size);
    uint32_t A = 8, N = 1;
    for (int y = 0; y < kTile; ++y)
        for (int x = 0; x < kTile; ++x) {
            int a = x > 0 ? px[y * kTile + x - 1] : (y > 0 ? px[(y - 1) * kTile + x] : 0);
            int b = y > 0 ? px[(y - 1) * kTile + x] : a;
            int c = (x > 0 && y > 0) ? px[(y - 1) * kTile + x - 1] : b;
            int k = 0;
            while ((N << k) < A && k < 20) ++k;
            uint32_t q = uint32_t(br.unary(20));
            uint32_t u;
            if (q < 20) u = (q << k) | br.get(k);
            else u = br.get(32);
            int r = int(u >> 1) ^ -int(u & 1);
            px[y * kTile + x] = int16_t(med(a, b, c) + r);
            A += uint32_t(std::abs(r));
            if (++N >= 64) { A >>= 1; N >>= 1; }
        }
    return br.ok;
}

Atlas::~Atlas() {
    if (base_) UnmapViewOfFile(base_);
    if (mapping_) CloseHandle(HANDLE(mapping_));
    if (file_ && file_ != INVALID_HANDLE_VALUE) CloseHandle(HANDLE(file_));
}

template <class T>
Arr<T> Atlas::section(uint32_t id, uint32_t index) const {
    const PackHeader* h = reinterpret_cast<const PackHeader*>(base_);
    const SectionEntry* table = reinterpret_cast<const SectionEntry*>(base_ + sizeof(PackHeader));
    for (uint32_t i = 0; i < h->sections; ++i)
        if (table[i].id == id && table[i].index == index)
            return Arr<T>{reinterpret_cast<const T*>(base_ + table[i].offset), size_t(table[i].size / sizeof(T))};
    return {};
}

bool Atlas::open(const wchar_t* path, std::string& error) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) { error = "The map file skrif.map was not found beside the program."; return false; }
    file_ = f;
    LARGE_INTEGER sz;
    GetFileSizeEx(f, &sz);
    size_ = size_t(sz.QuadPart);
    HANDLE m = CreateFileMappingW(f, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!m) { error = "The map file could not be mapped."; return false; }
    mapping_ = m;
    base_ = static_cast<const uint8_t*>(MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0));
    if (!base_ || size_ < sizeof(PackHeader)) { error = "The map file could not be read."; return false; }
    const PackHeader* h = reinterpret_cast<const PackHeader*>(base_);
    if (h->magic != kMapMagic || h->version != kMapVersion) { error = "The map file is from another version of Skrif."; return false; }
    Arr<MapInfo> info = section<MapInfo>(msec::Info, 0);
    if (info.empty()) { error = "The map file has no header."; return false; }
    info_ = info.p;
    for (uint32_t l = 0; l < info_->levels; ++l) {
        off_.push_back(section<uint32_t>(msec::TileOff, l));
        data_.push_back(section<uint8_t>(msec::TileData, l));
        sea_.push_back(section<uint8_t>(msec::TileSea, l));
    }
    places_ = section<PlaceRec>(msec::Places, 0);
    verses_ = section<uint32_t>(msec::Verses, 0);
    points_ = section<float>(msec::Points, 0);
    parts_ = section<PartRec>(msec::Parts, 0);
    alts_ = section<AltRec>(msec::Alts, 0);
    revStart_ = section<uint32_t>(msec::RevStart, 0);
    revList_ = section<uint16_t>(msec::RevList, 0);
    strings_ = section<char>(msec::Strings, 0).p;
    return true;
}

bool Atlas::hasTile(int level, int tx, int ty) const {
    if (!info_ || level < 0 || level >= int(info_->levels) || tx < 0 || ty < 0 || tx >= cols(level) || ty >= rows(level)) return false;
    size_t i = size_t(ty) * cols(level) + tx;
    return off_[level][i + 1] > off_[level][i];
}

bool Atlas::seaTile(int level, int tx, int ty) const {
    if (!info_ || level < 0 || level >= int(info_->levels) || tx < 0 || ty < 0 || tx >= cols(level) || ty >= rows(level)) return false;
    size_t i = size_t(ty) * cols(level) + tx;
    return i < sea_[level].n && sea_[level][i] != 0;
}

bool Atlas::tile(int level, int tx, int ty, int16_t* out) const {
    if (!hasTile(level, tx, ty)) return false;
    size_t i = size_t(ty) * cols(level) + tx;
    return decodeTile(data_[level].p + off_[level][i], off_[level][i + 1] - off_[level][i], out);
}

Arr<uint16_t> Atlas::placesIn(int slot) const {
    if (slot < 0 || size_t(slot) + 1 >= revStart_.n) return {};
    return Arr<uint16_t>{revList_.p + revStart_[slot], revStart_[slot + 1] - revStart_[slot]};
}

int Atlas::find(std::string_view friendly) const {
    for (size_t i = 0; i < places_.n; ++i)
        if (friendly == str(places_.p[i].friendly)) return int(i);
    for (size_t i = 0; i < places_.n; ++i)
        if (friendly == str(places_.p[i].name)) return int(i);
    return -1;
}

}
