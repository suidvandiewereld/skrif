#pragma once
#include <string>
#include <vector>

namespace skrif {

struct Launch {
    std::wstring shot, bench;
    int width = 1560, height = 980, settle = 150;
    float scale = 1.0f;
    std::vector<std::wstring> commands;
};

Launch parseLaunch(const std::vector<std::wstring>& args);
std::wstring findBase();

}
