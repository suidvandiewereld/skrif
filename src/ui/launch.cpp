#include "launch.h"
#include "../core/platform.h"
#include <cwchar>

namespace skrif {

Launch parseLaunch(const std::vector<std::wstring>& args) {
    Launch out;
    for (size_t i = 1; i < args.size(); ++i) {
        const std::wstring& a = args[i];
        bool more = i + 1 < args.size();
        if (a == L"--shot" && more) out.shot = args[++i];
        else if (a == L"--bench" && more) out.bench = args[++i];
        else if (a == L"--size" && more) swscanf(args[++i].c_str(), L"%dx%d", &out.width, &out.height);
        else if (a == L"--scale" && more) out.scale = float(wcstod(args[++i].c_str(), nullptr));
        else if (a == L"--settle" && more) out.settle = int(wcstol(args[++i].c_str(), nullptr, 10));
        else if (a == L"--do" && more) {
            const std::wstring& all = args[++i];
            size_t p = 0;
            while (p <= all.size()) {
                size_t e = all.find(L';', p);
                if (e == std::wstring::npos) e = all.size();
                if (e > p) out.commands.push_back(all.substr(p, e - p));
                p = e + 1;
            }
        }
    }
    return out;
}

std::wstring findBase() {
    std::wstring base = programDir();
    if (!fileExists(base + L"/skrif.pack")) {
        std::wstring up = base.substr(0, base.find_last_of(L"\\/"));
        if (fileExists(up + L"/skrif.pack")) return up;
    }
    return base;
}

}
