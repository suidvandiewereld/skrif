#include "userdata.h"
#include <windows.h>
#include <cstdio>

namespace skrif {

static std::string slurp(const std::wstring& path) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return {};
    std::string s;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    if (s.size() >= 3 && uint8_t(s[0]) == 0xEF && uint8_t(s[1]) == 0xBB && uint8_t(s[2]) == 0xBF) s.erase(0, 3);
    return s;
}

static void spit(const std::wstring& path, const std::string& data) {
    std::wstring tmp = path + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return;
    fwrite(data.data(), 1, data.size(), f);
    fclose(f);
    MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

static std::string osisId(const Canon& c, int vid) {
    Ref r = c.ref(vid);
    return std::string(kBookInfo[r.book].osis) + "." + std::to_string(r.chapter) + "." + std::to_string(r.verse);
}

void UserData::open(const std::wstring& dir, const Canon& canon) {
    dir_ = dir;
    canon_ = &canon;
    CreateDirectoryW(dir.c_str(), nullptr);
    const uint8_t* keep = canon.shift;
    const_cast<Canon&>(canon).shift = nullptr;
    std::string src = slurp(dir + L"\\notes.txt");
    int cur = -1;
    std::string body;
    auto flush = [&] {
        while (!body.empty() && (body.back() == '\n' || body.back() == '\r')) body.pop_back();
        if (cur >= 0 && !body.empty()) notes_[cur] = body;
        body.clear();
    };
    size_t p = 0;
    while (p < src.size()) {
        size_t e = src.find('\n', p);
        if (e == std::string::npos) e = src.size();
        std::string line = src.substr(p, e - p);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        p = e + 1;
        if (line.rfind("@ ", 0) == 0) {
            flush();
            Span sp;
            cur = parseOsis(canon, line.substr(2), sp) ? sp.a : -1;
        } else if (line.rfind("! ", 0) == 0) {
            Span sp;
            if (parseOsis(canon, line.substr(2), sp)) marks_.insert(sp.a);
        } else if (cur >= 0) {
            if (line.rfind("\\@", 0) == 0 || line.rfind("\\!", 0) == 0) line.erase(0, 1);
            body += line;
            body += '\n';
        }
    }
    flush();
    const_cast<Canon&>(canon).shift = keep;

    std::string st = slurp(dir + L"\\state.txt");
    p = 0;
    while (p < st.size()) {
        size_t e = st.find('\n', p);
        if (e == std::string::npos) e = st.size();
        std::string line = st.substr(p, e - p);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        p = e + 1;
        size_t eq = line.find('=');
        if (eq != std::string::npos) state_[line.substr(0, eq)] = line.substr(eq + 1);
    }
}

void UserData::save() {
    if (!canon_) return;
    if (dirtyNotes_) {
        std::string out;
        for (int v : marks_) out += "! " + osisId(*canon_, v) + "\n";
        if (!marks_.empty()) out += "\n";
        for (const auto& kv : notes_) {
            out += "@ " + osisId(*canon_, kv.first) + "\n";
            size_t p = 0;
            while (p <= kv.second.size()) {
                size_t e = kv.second.find('\n', p);
                if (e == std::string::npos) e = kv.second.size();
                std::string line = kv.second.substr(p, e - p);
                if (line.rfind("@ ", 0) == 0 || line.rfind("! ", 0) == 0) out += '\\';
                out += line + "\n";
                p = e + 1;
            }
            out += "\n";
        }
        spit(dir_ + L"\\notes.txt", out);
        dirtyNotes_ = false;
    }
    if (dirtyState_) {
        std::string out;
        for (const auto& kv : state_) out += kv.first + "=" + kv.second + "\n";
        spit(dir_ + L"\\state.txt", out);
        dirtyState_ = false;
    }
}

std::string UserData::note(int vid) const {
    auto it = notes_.find(vid);
    return it == notes_.end() ? std::string() : it->second;
}

void UserData::setNote(int vid, std::string text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
    if (text.empty()) {
        if (!notes_.erase(vid)) return;
    } else {
        auto it = notes_.find(vid);
        if (it != notes_.end() && it->second == text) return;
        notes_[vid] = std::move(text);
    }
    dirtyNotes_ = true;
}

void UserData::toggleMark(int vid) {
    if (!marks_.erase(vid)) marks_.insert(vid);
    dirtyNotes_ = true;
}

std::string UserData::get(const std::string& key, const std::string& fallback) const {
    auto it = state_.find(key);
    return it == state_.end() ? fallback : it->second;
}

void UserData::set(const std::string& key, const std::string& value) {
    auto it = state_.find(key);
    if (it != state_.end() && it->second == value) return;
    state_[key] = value;
    dirtyState_ = true;
}

}
