#pragma once
#include "library.h"
#include <string>
#include <vector>

namespace skrif {

constexpr uint32_t kMapMagic = 0x504D4B53u;
constexpr uint32_t kMapVersion = 1;

namespace msec {
constexpr uint32_t Info = tag('M', 'I', 'N', 'F');
constexpr uint32_t TileOff = tag('M', 'O', 'F', 'F');
constexpr uint32_t TileData = tag('M', 'D', 'A', 'T');
constexpr uint32_t TileSea = tag('M', 'S', 'E', 'A');
constexpr uint32_t Places = tag('P', 'L', 'C', 'E');
constexpr uint32_t Verses = tag('P', 'V', 'R', 'S');
constexpr uint32_t Points = tag('P', 'P', 'T', 'S');
constexpr uint32_t Parts = tag('P', 'P', 'R', 'T');
constexpr uint32_t Alts = tag('P', 'A', 'L', 'T');
constexpr uint32_t Strings = tag('P', 'S', 'T', 'R');
constexpr uint32_t RevStart = tag('P', 'R', 'V', 'S');
constexpr uint32_t RevList = tag('P', 'R', 'V', 'L');
}

struct MapInfo {
    double x0, ytop, x1, ybottom;
    double res0;
    uint32_t levels;
    uint32_t cols0, rows0;
    uint32_t places;
    uint32_t verses;
    int32_t cover[8][4];
};

enum class PlaceType : uint16_t { Settlement, Region, Mountain, River, Water, Valley, Island, Spring, Other };

namespace pflag {
constexpr uint16_t NoPosition = 1;
constexpr uint16_t Line = 2;
constexpr uint16_t Area = 4;
constexpr uint16_t LabelLine = 8;
constexpr uint16_t Boundary = 16;
}

struct PlaceRec {
    uint32_t name, friendly, modern, kinds, variants, article;
    float lon, lat, x, y;
    float confidence;
    uint16_t type, flags;
    uint32_t verseStart, verseCount, kjvCount;
    uint32_t partStart, partCount;
    uint32_t boundStart, boundCount;
    uint32_t altStart, altCount;
    float labelA[2], labelB[2];
};

struct PartRec {
    uint32_t start, count;
};

struct AltRec {
    uint32_t desc;
    float lon, lat, x, y, confidence;
};

struct Lcc {
    double n, F, rho0, R = 6371000.0, lam0;
    Lcc();
    void forward(double lon, double lat, double& x, double& y) const;
    void inverse(double x, double y, double& lon, double& lat) const;
};

constexpr int16_t kSeaOffset = 12000;
constexpr int kTile = 256;

void encodeTile(const int16_t* px, std::vector<uint8_t>& out);
bool decodeTile(const uint8_t* data, size_t size, int16_t* px);

class Atlas {
public:
    ~Atlas();
    bool open(const wchar_t* path, std::string& error);
    bool ready() const { return info_ != nullptr; }
    const MapInfo& info() const { return *info_; }
    const Lcc& lcc() const { return lcc_; }

    double res(int level) const { return info_->res0 / double(1 << level); }
    int cols(int level) const { return int(info_->cols0) << level; }
    int rows(int level) const { return int(info_->rows0) << level; }
    bool hasTile(int level, int tx, int ty) const;
    bool seaTile(int level, int tx, int ty) const;
    bool tile(int level, int tx, int ty, int16_t* out) const;

    int placeCount() const { return int(places_.n); }
    const PlaceRec& place(int i) const { return places_.p[i]; }
    const char* str(uint32_t off) const { return strings_ + off; }
    Arr<uint32_t> verses(int i) const { return Arr<uint32_t>{verses_.p + places_.p[i].verseStart, places_.p[i].verseCount}; }
    Arr<PartRec> parts(int i) const { return Arr<PartRec>{parts_.p + places_.p[i].partStart, places_.p[i].partCount}; }
    Arr<PartRec> bounds(int i) const { return Arr<PartRec>{parts_.p + places_.p[i].boundStart, places_.p[i].boundCount}; }
    const float* points(const PartRec& p) const { return points_.p + size_t(p.start) * 2; }
    Arr<AltRec> alts(int i) const { return Arr<AltRec>{alts_.p + places_.p[i].altStart, places_.p[i].altCount}; }
    Arr<uint16_t> placesIn(int slot) const;
    int find(std::string_view friendly) const;

private:
    template <class T>
    Arr<T> section(uint32_t id, uint32_t index) const;
    void* file_ = nullptr;
    void* mapping_ = nullptr;
    const uint8_t* base_ = nullptr;
    size_t size_ = 0;
    const MapInfo* info_ = nullptr;
    Lcc lcc_;
    std::vector<Arr<uint32_t>> off_;
    std::vector<Arr<uint8_t>> data_;
    std::vector<Arr<uint8_t>> sea_;
    Arr<PlaceRec> places_;
    Arr<uint32_t> verses_;
    Arr<float> points_;
    Arr<PartRec> parts_;
    Arr<AltRec> alts_;
    Arr<uint32_t> revStart_;
    Arr<uint16_t> revList_;
    const char* strings_ = nullptr;
};

}
