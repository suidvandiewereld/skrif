#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace skrif {

bool decodePngRgb(const std::wstring& path, int& width, int& height, std::vector<uint8_t>& rgb);
std::vector<uint8_t> encodePng(int width, int height, const uint8_t* bgra);

}
