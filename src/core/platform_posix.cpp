#include "platform.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwctype>
#include <dirent.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace skrif {

std::wstring widen(std::string_view s) {
    std::wstring w;
    w.reserve(s.size());
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp = c;
        int extra = 0;
        if (c >= 0xF0 && c <= 0xF4) { cp = c & 0x07; extra = 3; }
        else if (c >= 0xE0 && c <= 0xEF) { cp = c & 0x0F; extra = 2; }
        else if (c >= 0xC2 && c <= 0xDF) { cp = c & 0x1F; extra = 1; }
        else if (c >= 0x80) cp = 0xFFFD;
        ++i;
        for (int k = 0; k < extra; ++k) {
            if (i >= s.size() || (static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) { cp = 0xFFFD; break; }
            cp = (cp << 6) | (static_cast<unsigned char>(s[i++]) & 0x3F);
        }
        w += wchar_t(cp);
    }
    return w;
}

std::string narrow(std::wstring_view w) {
    std::string s;
    s.reserve(w.size());
    for (size_t i = 0; i < w.size(); ++i) {
        uint32_t cp = uint32_t(w[i]);
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < w.size() && uint32_t(w[i + 1]) >= 0xDC00 && uint32_t(w[i + 1]) <= 0xDFFF)
            cp = 0x10000 + ((cp - 0xD800) << 10) + (uint32_t(w[++i]) - 0xDC00);
        if (cp >= 0xD800 && cp <= 0xDFFF) cp = 0xFFFD;
        if (cp < 0x80) s += char(cp);
        else if (cp < 0x800) {
            s += char(0xC0 | (cp >> 6));
            s += char(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            s += char(0xE0 | (cp >> 12));
            s += char(0x80 | ((cp >> 6) & 0x3F));
            s += char(0x80 | (cp & 0x3F));
        } else {
            s += char(0xF0 | (cp >> 18));
            s += char(0x80 | ((cp >> 12) & 0x3F));
            s += char(0x80 | ((cp >> 6) & 0x3F));
            s += char(0x80 | (cp & 0x3F));
        }
    }
    return s;
}

std::wstring upper(std::wstring text) {
    for (wchar_t& c : text) c = wchar_t(std::towupper(wint_t(c)));
    return text;
}

FILE* openFile(const std::wstring& path, const char* mode) { return std::fopen(narrow(path).c_str(), mode); }

bool fileExists(const std::wstring& path) {
    struct stat st{};
    return ::stat(narrow(path).c_str(), &st) == 0;
}

bool replaceFile(const std::wstring& from, const std::wstring& to) { return std::rename(narrow(from).c_str(), narrow(to).c_str()) == 0; }

bool makeDir(const std::wstring& path) {
    std::string p = narrow(path);
    for (size_t at = 1; at < p.size(); ++at)
        if (p[at] == '/') ::mkdir(p.substr(0, at).c_str(), 0755);
    ::mkdir(p.c_str(), 0755);
    struct stat st{};
    return ::stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool canWrite(const std::wstring& dir) { return ::access(narrow(dir).c_str(), W_OK) == 0; }

std::vector<std::wstring> listFiles(const std::wstring& dir, const std::wstring& extension) {
    std::vector<std::wstring> files;
    if (DIR* d = ::opendir(narrow(dir).c_str())) {
        while (dirent* e = ::readdir(d)) {
            std::wstring name = widen(e->d_name);
            if (name.size() > extension.size() && name.compare(name.size() - extension.size(), extension.size(), extension) == 0) files.push_back(name);
        }
        ::closedir(d);
    }
    std::sort(files.begin(), files.end());
    return files;
}

std::wstring programDir() {
    char path[4096];
    ssize_t n = ::readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (n <= 0) return L".";
    std::string s(path, size_t(n));
    return widen(s.substr(0, s.find_last_of('/')));
}

std::wstring userDataDir(const std::wstring& base) {
    std::wstring beside = base + L"/user";
    if (fileExists(beside) ? canWrite(beside) : canWrite(base)) return beside;
    if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x) return widen(x) + L"/skrif";
    const char* home = std::getenv("HOME");
    return widen(home ? home : ".") + L"/.local/share/skrif/user";
}

LocalDate localDate() {
    std::time_t now = std::time(nullptr);
    std::tm t{};
    localtime_r(&now, &t);
    return LocalDate{t.tm_year + 1900, t.tm_mon + 1, t.tm_mday};
}

static std::string commandOutput(const char* command) {
    std::string out;
    if (FILE* p = ::popen(command, "r")) {
        char buf[256];
        while (std::fgets(buf, sizeof(buf), p)) out += buf;
        ::pclose(p);
    }
    return out;
}

bool systemPrefersDark() {
    if (const char* t = std::getenv("GTK_THEME"); t && std::strstr(t, "dark")) return true;
    if (commandOutput("gsettings get org.gnome.desktop.interface color-scheme 2>/dev/null").find("dark") != std::string::npos) return true;
    return commandOutput("gsettings get org.gnome.desktop.interface gtk-theme 2>/dev/null").find("dark") != std::string::npos;
}

std::vector<std::wstring> arguments(int argc, char** argv) {
    std::vector<std::wstring> out;
    for (int i = 0; i < argc; ++i) out.push_back(widen(argv[i]));
    return out;
}

bool MappedFile::open(const std::wstring& path) {
    int fd = ::open(narrow(path).c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    found_ = true;
    struct stat st{};
    if (::fstat(fd, &st) != 0 || st.st_size <= 0) { ::close(fd); return false; }
    void* p = ::mmap(nullptr, size_t(st.st_size), PROT_READ, MAP_PRIVATE, fd, 0);
    ::close(fd);
    if (p == MAP_FAILED) return false;
    data_ = static_cast<const uint8_t*>(p);
    size_ = size_t(st.st_size);
    return true;
}

MappedFile::~MappedFile() {
    if (data_) ::munmap(const_cast<uint8_t*>(data_), size_);
}

}
