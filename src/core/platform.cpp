#include "platform.h"

namespace skrif {

std::string readFile(const std::wstring& path) {
    FILE* f = openFile(path, "rb");
    if (!f) return {};
    std::string s;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    return s;
}

}
