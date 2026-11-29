#pragma once
#include "../core/format.h"
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace skrif {

struct Json {
    enum Type { Null, Bool, Num, Str, Arr, Obj };
    Type type = Null;
    double num = 0;
    bool flag = false;
    std::string str;
    std::vector<Json> arr;
    std::vector<std::pair<std::string, Json>> obj;

    const Json* get(std::string_view key) const {
        for (const auto& kv : obj)
            if (kv.first == key) return &kv.second;
        return nullptr;
    }
    std::string text(std::string_view key) const {
        const Json* j = get(key);
        if (!j) return {};
        if (j->type == Str) return j->str;
        if (j->type == Num) return std::to_string(int(j->num));
        return {};
    }
    int integer(std::string_view key, int fallback = 0) const {
        const Json* j = get(key);
        if (!j) return fallback;
        if (j->type == Num) return int(j->num);
        if (j->type == Str && !j->str.empty()) return atoi(j->str.c_str());
        return fallback;
    }
};

class JsonParser {
public:
    explicit JsonParser(std::string_view s) : s_(s) {}
    Json parse() {
        Json j = value();
        return j;
    }
    bool ok() const { return ok_; }

private:
    std::string_view s_;
    size_t i_ = 0;
    bool ok_ = true;

    void ws() {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\n' || s_[i_] == '\r' || s_[i_] == '\t')) ++i_;
    }
    static int hex(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return 0;
    }
    std::string string() {
        std::string out;
        ++i_;
        while (i_ < s_.size() && s_[i_] != '"') {
            char c = s_[i_++];
            if (c != '\\') { out += c; continue; }
            if (i_ >= s_.size()) break;
            char e = s_[i_++];
            switch (e) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    if (i_ + 4 > s_.size()) break;
                    uint32_t cp = hex(s_[i_]) << 12 | hex(s_[i_ + 1]) << 8 | hex(s_[i_ + 2]) << 4 | hex(s_[i_ + 3]);
                    i_ += 4;
                    if (cp >= 0xD800 && cp <= 0xDBFF && i_ + 6 <= s_.size() && s_[i_] == '\\' && s_[i_ + 1] == 'u') {
                        uint32_t lo = hex(s_[i_ + 2]) << 12 | hex(s_[i_ + 3]) << 8 | hex(s_[i_ + 4]) << 4 | hex(s_[i_ + 5]);
                        i_ += 6;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: out += e;
            }
        }
        ++i_;
        return out;
    }
    Json value() {
        Json j;
        ws();
        if (i_ >= s_.size()) { ok_ = false; return j; }
        char c = s_[i_];
        if (c == '{') {
            j.type = Json::Obj;
            ++i_;
            ws();
            if (i_ < s_.size() && s_[i_] == '}') { ++i_; return j; }
            while (i_ < s_.size()) {
                ws();
                if (i_ >= s_.size() || s_[i_] != '"') { ok_ = false; return j; }
                std::string key = string();
                ws();
                if (i_ >= s_.size() || s_[i_] != ':') { ok_ = false; return j; }
                ++i_;
                j.obj.emplace_back(std::move(key), value());
                ws();
                if (i_ < s_.size() && s_[i_] == ',') { ++i_; continue; }
                if (i_ < s_.size() && s_[i_] == '}') { ++i_; return j; }
                ok_ = false;
                return j;
            }
        } else if (c == '[') {
            j.type = Json::Arr;
            ++i_;
            ws();
            if (i_ < s_.size() && s_[i_] == ']') { ++i_; return j; }
            while (i_ < s_.size()) {
                j.arr.push_back(value());
                ws();
                if (i_ < s_.size() && s_[i_] == ',') { ++i_; continue; }
                if (i_ < s_.size() && s_[i_] == ']') { ++i_; return j; }
                ok_ = false;
                return j;
            }
        } else if (c == '"') {
            j.type = Json::Str;
            j.str = string();
        } else if (c == 't' || c == 'f') {
            j.type = Json::Bool;
            j.flag = c == 't';
            i_ += j.flag ? 4 : 5;
        } else if (c == 'n') {
            i_ += 4;
        } else {
            size_t b = i_;
            while (i_ < s_.size() && (s_[i_] == '-' || s_[i_] == '+' || s_[i_] == '.' || s_[i_] == 'e' || s_[i_] == 'E' || (s_[i_] >= '0' && s_[i_] <= '9'))) ++i_;
            if (i_ == b) { ok_ = false; ++i_; return j; }
            j.type = Json::Num;
            j.num = atof(std::string(s_.substr(b, i_ - b)).c_str());
        }
        return j;
    }
};

}
