#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace skrif {

std::wstring widen(std::string_view utf8);
std::string narrow(std::wstring_view wide);
std::wstring upper(std::wstring text);

FILE* openFile(const std::wstring& path, const char* mode);
std::string readFile(const std::wstring& path);
bool fileExists(const std::wstring& path);
bool replaceFile(const std::wstring& from, const std::wstring& to);
bool makeDir(const std::wstring& path);
bool canWrite(const std::wstring& dir);
std::vector<std::wstring> listFiles(const std::wstring& dir, const std::wstring& extension);
std::wstring programDir();
std::wstring userDataDir(const std::wstring& base);

struct LocalDate {
    int year = 0, month = 0, day = 0;
};
LocalDate localDate();
bool systemPrefersDark();

std::vector<std::wstring> arguments(int argc, char** argv);

class MappedFile {
public:
    MappedFile() = default;
    ~MappedFile();
    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;
    bool open(const std::wstring& path);
    const uint8_t* data() const { return data_; }
    size_t size() const { return size_; }
    bool found() const { return found_; }

private:
    const uint8_t* data_ = nullptr;
    size_t size_ = 0;
    bool found_ = false;
    void* file_ = nullptr;
    void* mapping_ = nullptr;
};

}

#ifdef _WIN32
#define SKRIF_MAIN(run) \
    int wmain(int argc, wchar_t** argv) { return run(std::vector<std::wstring>(argv, argv + argc)); }
#else
#define SKRIF_MAIN(run) \
    int main(int argc, char** argv) { return run(skrif::arguments(argc, argv)); }
#endif
