#pragma once
#include "canon.h"
#include <map>
#include <set>
#include <string>

namespace skrif {

class UserData {
public:
    void open(const std::wstring& dir, const Canon& canon);
    void save();

    std::string note(int vid) const;
    void setNote(int vid, std::string text);
    bool marked(int vid) const { return marks_.count(vid) != 0; }
    void toggleMark(int vid);
    bool hasNote(int vid) const { return notes_.count(vid) != 0; }
    const std::map<int, std::string>& notes() const { return notes_; }

    std::string get(const std::string& key, const std::string& fallback = {}) const;
    void set(const std::string& key, const std::string& value);

private:
    std::wstring dir_;
    const Canon* canon_ = nullptr;
    std::map<int, std::string> notes_;
    std::set<int> marks_;
    std::map<std::string, std::string> state_;
    bool dirtyNotes_ = false, dirtyState_ = false;
};

}
