#pragma once
#include "gfx.h"
#include <string>

namespace skrif {

enum class Pointer { Arrow, Hand, Text };

class Host {
public:
    virtual ~Host() = default;
    virtual void invalidate() = 0;
    virtual std::wstring clipboard() = 0;
    virtual void setClipboard(const std::wstring& text) = 0;
    virtual void pointer(Pointer p) = 0;
    virtual void capture(bool on) = 0;
    virtual void chrome(const Theme& theme, bool dark) = 0;
    virtual std::string placement() = 0;
    virtual void pump() = 0;
    virtual bool ownsTitle() const { return false; }
    virtual void windowButton(int) {}
    virtual bool zoomed() const { return false; }
};

namespace key {
constexpr int Back = 0x08;
constexpr int Tab = 0x09;
constexpr int Return = 0x0D;
constexpr int Escape = 0x1B;
constexpr int Space = 0x20;
constexpr int PageUp = 0x21;
constexpr int PageDown = 0x22;
constexpr int End = 0x23;
constexpr int Home = 0x24;
constexpr int Left = 0x25;
constexpr int Up = 0x26;
constexpr int Right = 0x27;
constexpr int Down = 0x28;
constexpr int Delete = 0x2E;
constexpr int Add = 0x6B;
constexpr int Subtract = 0x6D;
constexpr int F1 = 0x70;
constexpr int Plus = 0xBB;
constexpr int Minus = 0xBD;
constexpr int Comma = 0xBC;
}

}
