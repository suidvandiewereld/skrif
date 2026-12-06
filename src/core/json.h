#pragma once
#include "format.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace skrif {

struct Json {
    enum Type { Null, Bool, Number, String, Array, Object };
    Type type = Null;
    bool flag = false;
    double number = 0;
    std::string text;
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> fields;

    const Json& operator[](std::string_view key) const {
        static const Json none;
        for (const auto& f : fields)
            if (f.first == key) return f.second;
        return none;
    }
    bool is(Type t) const { return type == t; }
    const std::string& str() const { return text; }
    int integer() const { return int(number); }
};

namespace jsondetail {

inline void space(std::string_view s, size_t& i) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i;
}

inline bool hex4(std::string_view s, size_t i, uint32_t& out) {
    if (i + 4 > s.size()) return false;
    out = 0;
    for (size_t k = 0; k < 4; ++k) {
        char c = s[i + k];
        uint32_t d = c >= '0' && c <= '9' ? uint32_t(c - '0') : c >= 'a' && c <= 'f' ? uint32_t(c - 'a' + 10) : c >= 'A' && c <= 'F' ? uint32_t(c - 'A' + 10) : 99u;
        if (d > 15) return false;
        out = out * 16 + d;
    }
    return true;
}

inline bool string(std::string_view s, size_t& i, std::string& out) {
    if (i >= s.size() || s[i] != '"') return false;
    ++i;
    while (i < s.size() && s[i] != '"') {
        if (s[i] != '\\') {
            out += s[i++];
            continue;
        }
        if (++i >= s.size()) return false;
        char c = s[i++];
        switch (c) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u': {
                uint32_t cp = 0, low = 0;
                if (!hex4(s, i, cp)) return false;
                i += 4;
                if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u' && hex4(s, i + 2, low) && low >= 0xDC00 && low <= 0xDFFF) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    i += 6;
                }
                appendUtf8(out, cp);
                break;
            }
            default: out += c;
        }
    }
    if (i >= s.size()) return false;
    ++i;
    return true;
}

inline bool value(std::string_view s, size_t& i, Json& out, int depth) {
    space(s, i);
    if (i >= s.size() || depth > 64) return false;
    char c = s[i];
    if (c == '"') {
        out.type = Json::String;
        return string(s, i, out.text);
    }
    if (c == '{') {
        out.type = Json::Object;
        ++i;
        space(s, i);
        if (i < s.size() && s[i] == '}') {
            ++i;
            return true;
        }
        while (true) {
            space(s, i);
            std::string key;
            if (!string(s, i, key)) return false;
            space(s, i);
            if (i >= s.size() || s[i] != ':') return false;
            ++i;
            Json child;
            if (!value(s, i, child, depth + 1)) return false;
            out.fields.push_back({std::move(key), std::move(child)});
            space(s, i);
            if (i < s.size() && s[i] == ',') {
                ++i;
                continue;
            }
            if (i < s.size() && s[i] == '}') {
                ++i;
                return true;
            }
            return false;
        }
    }
    if (c == '[') {
        out.type = Json::Array;
        ++i;
        space(s, i);
        if (i < s.size() && s[i] == ']') {
            ++i;
            return true;
        }
        while (true) {
            Json child;
            if (!value(s, i, child, depth + 1)) return false;
            out.items.push_back(std::move(child));
            space(s, i);
            if (i < s.size() && s[i] == ',') {
                ++i;
                continue;
            }
            if (i < s.size() && s[i] == ']') {
                ++i;
                return true;
            }
            return false;
        }
    }
    if (s.compare(i, 4, "true") == 0) {
        out.type = Json::Bool;
        out.flag = true;
        i += 4;
        return true;
    }
    if (s.compare(i, 5, "false") == 0) {
        out.type = Json::Bool;
        i += 5;
        return true;
    }
    if (s.compare(i, 4, "null") == 0) {
        i += 4;
        return true;
    }
    size_t start = i;
    while (i < s.size() && (s[i] == '-' || s[i] == '+' || s[i] == '.' || s[i] == 'e' || s[i] == 'E' || (s[i] >= '0' && s[i] <= '9'))) ++i;
    if (i == start) return false;
    out.type = Json::Number;
    out.number = atof(std::string(s.substr(start, i - start)).c_str());
    return true;
}

}

inline bool parseJson(std::string_view text, Json& out) {
    size_t i = 0;
    out = Json();
    return jsondetail::value(text, i, out, 0);
}

inline std::string jsonQuote(std::string_view s) {
    std::string out = "\"";
    for (char ch : s) {
        uint8_t c = uint8_t(ch);
        if (ch == '"') out += "\\\"";
        else if (ch == '\\') out += "\\\\";
        else if (ch == '\n') out += "\\n";
        else if (ch == '\r') out += "\\r";
        else if (ch == '\t') out += "\\t";
        else if (c < 0x20) {
            char buf[8];
            snprintf(buf, sizeof(buf), "\\u%04x", c);
            out += buf;
        } else out += ch;
    }
    return out + "\"";
}

}
