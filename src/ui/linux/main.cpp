#include "../app.h"
#include "../launch.h"
#include "include/codec/SkCodec.h"
#include "include/codec/SkPngDecoder.h"
#include "include/core/SkBitmap.h"
#include "include/core/SkData.h"
#include <SDL.h>
#include <SDL_syswm.h>
#include <algorithm>
#include <chrono>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

namespace skrif {
namespace {

void report(const std::string& message) {
    std::fprintf(stderr, "skrif: %s\n", message.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Skrif", message.c_str(), nullptr);
}

int virtualKey(SDL_Keycode k) {
    if (k >= SDLK_a && k <= SDLK_z) return 'A' + int(k - SDLK_a);
    if (k >= SDLK_0 && k <= SDLK_9) return '0' + int(k - SDLK_0);
    switch (k) {
        case SDLK_BACKSPACE: return key::Back;
        case SDLK_TAB: return key::Tab;
        case SDLK_RETURN:
        case SDLK_KP_ENTER: return key::Return;
        case SDLK_ESCAPE: return key::Escape;
        case SDLK_SPACE: return key::Space;
        case SDLK_PAGEUP: return key::PageUp;
        case SDLK_PAGEDOWN: return key::PageDown;
        case SDLK_END: return key::End;
        case SDLK_HOME: return key::Home;
        case SDLK_LEFT: return key::Left;
        case SDLK_UP: return key::Up;
        case SDLK_RIGHT: return key::Right;
        case SDLK_DOWN: return key::Down;
        case SDLK_DELETE: return key::Delete;
        case SDLK_KP_PLUS: return key::Add;
        case SDLK_KP_MINUS: return key::Subtract;
        case SDLK_F1: return key::F1;
        case SDLK_PLUS:
        case SDLK_EQUALS: return key::Plus;
        case SDLK_MINUS: return key::Minus;
        case SDLK_COMMA: return key::Comma;
        default: return 0;
    }
}

class SdlHost : public Host {
public:
    SdlHost(App& app, std::wstring base) : app_(app), base_(std::move(base)) {}

    ~SdlHost() override {
        for (SDL_Cursor* c : cursors_)
            if (c) SDL_FreeCursor(c);
    }

    bool open() {
        SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0");
        SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
        setenv("SDL_VIDEO_X11_WMCLASS", "skrif", 0);
        setenv("SDL_VIDEO_WAYLAND_WMCLASS", "skrif", 0);
        if (SDL_Init(SDL_INIT_VIDEO) != 0) { report(std::string("The display could not be opened. ") + SDL_GetError()); return false; }
        SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
        SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
        SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
        SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        int x = SDL_WINDOWPOS_CENTERED, y = SDL_WINDOWPOS_CENTERED, w = 1560, h = 980;
        bool maximized = false;
        long left, top, right, bottom;
        int max = 0;
        std::string saved = app_.setting("window");
        bool restored = std::sscanf(saved.c_str(), "%ld,%ld,%ld,%ld,%d", &left, &top, &right, &bottom, &max) == 5 && right - left > 400 && bottom - top > 300;
        if (restored) {
            x = int(left); y = int(top); w = int(right - left); h = int(bottom - top);
            maximized = max != 0;
        }
        window_ = SDL_CreateWindow("Skrif", x, y, w, h, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_HIDDEN);
        if (!window_) { report(std::string("The window could not be created. ") + SDL_GetError()); return false; }
        scale_ = measureScale();
        if (!restored) {
            float units = scale_ / ratio();
            w = int(w * units);
            h = int(h * units);
            SDL_Rect area{};
            if (SDL_GetDisplayUsableBounds(std::max(0, SDL_GetWindowDisplayIndex(window_)), &area) == 0) {
                w = std::min(w, area.w - 40);
                h = std::min(h, area.h - 40);
                SDL_SetWindowSize(window_, w, h);
                SDL_SetWindowPosition(window_, area.x + (area.w - w) / 2, area.y + (area.h - h) / 2);
            }
        }
        SDL_SetWindowMinimumSize(window_, int(880 * scale_ / ratio()), int(560 * scale_ / ratio()));
        remember();
        setIcon();
        app_.gfx().setScale(scale_);
        if (!app_.gfx().attachWindow(window_)) { report(std::string("OpenGL could not start on this machine. ") + SDL_GetError()); return false; }
        const int shapes[3] = {SDL_SYSTEM_CURSOR_ARROW, SDL_SYSTEM_CURSOR_HAND, SDL_SYSTEM_CURSOR_IBEAM};
        for (int i = 0; i < 3; ++i) cursors_[i] = SDL_CreateSystemCursor(SDL_SystemCursor(shapes[i]));
        app_.attach(this);
        SDL_ShowWindow(window_);
        if (maximized) SDL_MaximizeWindow(window_);
        SDL_StartTextInput();
        pump();
        app_.gfx().resize();
        app_.invalidate();
        return true;
    }

    void run() {
        auto last = std::chrono::steady_clock::now();
        while (!quit_) {
            SDL_Event e;
            bool hidden = (SDL_GetWindowFlags(window_) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0;
            if (hidden || (!dirty_ && !app_.animating())) {
                if (SDL_WaitEvent(&e)) handle(e);
            }
            pump();
            if (quit_) break;
            if ((SDL_GetWindowFlags(window_) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0) continue;
            if (!dirty_ && !app_.animating()) continue;
            auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(now - last).count();
            last = now;
            app_.frame(std::clamp(dt, 0.0005f, 0.05f));
            dirty_ = false;
            double spent = std::chrono::duration<double>(std::chrono::steady_clock::now() - now).count();
            double period = 1.0 / refresh();
            if (spent < period * 0.75) SDL_Delay(Uint32((period * 0.9 - spent) * 1000.0));
        }
    }

    void close() {
        app_.attach(nullptr);
    }

    void invalidate() override { dirty_ = true; }

    std::wstring clipboard() override {
        char* text = SDL_GetClipboardText();
        std::wstring out = text ? widen(text) : std::wstring();
        SDL_free(text);
        return out;
    }

    void setClipboard(const std::wstring& text) override { SDL_SetClipboardText(narrow(text).c_str()); }

    void pointer(Pointer p) override { wanted_ = p; }

    void capture(bool on) override { SDL_CaptureMouse(on ? SDL_TRUE : SDL_FALSE); }

    void chrome(const Theme&, bool dark) override {
        if (chromeDark_ == int(dark)) return;
        chromeDark_ = int(dark);
#ifdef SDL_VIDEO_DRIVER_X11
        SDL_SysWMinfo info;
        SDL_VERSION(&info.version);
        if (!SDL_GetWindowWMInfo(window_, &info) || info.subsystem != SDL_SYSWM_X11) return;
        const char* variant = dark ? "dark" : "light";
        Atom name = XInternAtom(info.info.x11.display, "_GTK_THEME_VARIANT", False);
        Atom type = XInternAtom(info.info.x11.display, "UTF8_STRING", False);
        XChangeProperty(info.info.x11.display, info.info.x11.window, name, type, 8, PropModeReplace, reinterpret_cast<const unsigned char*>(variant), int(std::strlen(variant)));
        XFlush(info.info.x11.display);
#endif
    }

    std::string placement() override {
        if (!window_) return {};
        bool maximized = (SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED) != 0;
        char out[96];
        std::snprintf(out, sizeof(out), "%d,%d,%d,%d,%d", normal_.x, normal_.y, normal_.x + normal_.w, normal_.y + normal_.h, maximized ? 1 : 0);
        return out;
    }

    void pump() override {
        SDL_Event e;
        while (SDL_PollEvent(&e)) handle(e);
    }

private:
    float ratio() const {
        int w = 0, h = 0, dw = 0, dh = 0;
        SDL_GetWindowSize(window_, &w, &h);
        SDL_GL_GetDrawableSize(window_, &dw, &dh);
        return w > 0 && dw > 0 ? float(dw) / float(w) : 1.0f;
    }

    float measureScale() const {
        if (const char* forced = std::getenv("SKRIF_SCALE")) {
            float s = float(std::atof(forced));
            if (s >= 0.5f && s <= 6.0f) return s;
        }
        float r = ratio();
        if (r > 1.01f) return r;
#ifdef SDL_VIDEO_DRIVER_X11
        SDL_SysWMinfo info;
        SDL_VERSION(&info.version);
        if (SDL_GetWindowWMInfo(window_, &info) && info.subsystem == SDL_SYSWM_X11) {
            if (const char* resources = XResourceManagerString(info.info.x11.display)) {
                if (const char* at = std::strstr(resources, "Xft.dpi:")) {
                    float s = float(std::atof(at + 8)) / 96.0f;
                    if (s >= 0.5f && s <= 6.0f) return s;
                }
            }
        }
#endif
        return 1.0f;
    }

    double refresh() const {
        SDL_DisplayMode mode{};
        if (SDL_GetWindowDisplayMode(window_, &mode) == 0 && mode.refresh_rate >= 30) return mode.refresh_rate;
        return 60.0;
    }

    void remember() {
        if (SDL_GetWindowFlags(window_) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN)) return;
        SDL_GetWindowPosition(window_, &normal_.x, &normal_.y);
        SDL_GetWindowSize(window_, &normal_.w, &normal_.h);
    }

    void setIcon() {
        std::string path = narrow(base_) + "/res/skrif.png";
        sk_sp<SkData> data = SkData::MakeFromFileName(path.c_str());
        if (!data) return;
        std::unique_ptr<SkCodec> codec = SkPngDecoder::Decode(data, nullptr);
        if (!codec) return;
        SkBitmap bitmap;
        bitmap.allocPixels(codec->getInfo().makeColorType(kRGBA_8888_SkColorType).makeAlphaType(kUnpremul_SkAlphaType));
        if (codec->getPixels(bitmap.pixmap()) != SkCodec::kSuccess) return;
        SDL_Surface* icon = SDL_CreateRGBSurfaceWithFormatFrom(bitmap.getPixels(), bitmap.width(), bitmap.height(), 32, int(bitmap.rowBytes()), SDL_PIXELFORMAT_RGBA32);
        if (!icon) return;
        SDL_SetWindowIcon(window_, icon);
        SDL_FreeSurface(icon);
    }

    void point(int px, int py, float& x, float& y) const {
        float k = ratio() / scale_;
        x = float(px) * k;
        y = float(py) * k;
    }

    void refit() {
        float s = measureScale();
        bool changed = std::fabs(s - scale_) > 0.001f;
        scale_ = s;
        app_.gfx().setScale(s);
        app_.gfx().resize();
        if (changed) app_.rescaled();
        else app_.invalidate();
    }

    void applyPointer() {
        if (shown_ == wanted_) return;
        shown_ = wanted_;
        SDL_SetCursor(cursors_[int(shown_)]);
    }

    void handle(const SDL_Event& e) {
        switch (e.type) {
            case SDL_QUIT:
                if (!quit_) app_.saveState();
                quit_ = true;
                break;
            case SDL_WINDOWEVENT:
                switch (e.window.event) {
                    case SDL_WINDOWEVENT_SIZE_CHANGED:
                        remember();
                        refit();
                        break;
                    case SDL_WINDOWEVENT_MOVED:
                        remember();
                        break;
                    case SDL_WINDOWEVENT_DISPLAY_CHANGED:
                        refit();
                        break;
                    case SDL_WINDOWEVENT_EXPOSED:
                    case SDL_WINDOWEVENT_SHOWN:
                    case SDL_WINDOWEVENT_RESTORED:
                        app_.invalidate();
                        break;
                    case SDL_WINDOWEVENT_LEAVE:
                        app_.pointerLeave();
                        break;
                    case SDL_WINDOWEVENT_CLOSE:
                        if (!quit_) app_.saveState();
                        quit_ = true;
                        break;
                    default: break;
                }
                break;
            case SDL_MOUSEMOTION: {
                float x, y;
                point(e.motion.x, e.motion.y, x, y);
                wanted_ = Pointer::Arrow;
                app_.pointerMove(x, y);
                applyPointer();
                break;
            }
            case SDL_MOUSEBUTTONDOWN: {
                if (e.button.button != SDL_BUTTON_LEFT) break;
                float x, y;
                point(e.button.x, e.button.y, x, y);
                SDL_Keymod mod = SDL_GetModState();
                app_.pointerDown(x, y, e.button.clicks % 2 == 0, (mod & KMOD_SHIFT) != 0, (mod & KMOD_CTRL) != 0);
                applyPointer();
                break;
            }
            case SDL_MOUSEBUTTONUP: {
                float x, y;
                point(e.button.x, e.button.y, x, y);
                if (e.button.button == SDL_BUTTON_LEFT) app_.pointerUp(x, y);
                else if (e.button.button == SDL_BUTTON_X1) app_.onKey(key::Left, false, false, true);
                else if (e.button.button == SDL_BUTTON_X2) app_.onKey(key::Right, false, false, true);
                break;
            }
            case SDL_MOUSEWHEEL: {
                float delta = e.wheel.preciseY;
                if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) delta = -delta;
                if (delta != 0) app_.onWheel(delta, (SDL_GetModState() & KMOD_CTRL) != 0);
                break;
            }
            case SDL_KEYDOWN: {
                int vk = virtualKey(e.key.keysym.sym);
                bool ctrl = (e.key.keysym.mod & KMOD_CTRL) != 0, shift = (e.key.keysym.mod & KMOD_SHIFT) != 0, alt = (e.key.keysym.mod & KMOD_LALT) != 0;
                if (!vk) break;
                if (alt) {
                    if (vk == key::Left || vk == key::Right) app_.onKey(vk, false, false, true);
                    break;
                }
                app_.onKey(vk, ctrl, shift, false);
                if (vk == key::Return && !ctrl) app_.onChar(L'\r');
                break;
            }
            case SDL_TEXTINPUT: {
                SDL_Keymod mod = SDL_GetModState();
                if ((mod & KMOD_CTRL) && !(mod & (KMOD_ALT | KMOD_MODE))) break;
                for (wchar_t ch : widen(e.text.text)) app_.onChar(ch);
                break;
            }
            default: break;
        }
    }

    App& app_;
    std::wstring base_;
    SDL_Window* window_ = nullptr;
    SDL_Cursor* cursors_[3] = {};
    SDL_Rect normal_{};
    Pointer wanted_ = Pointer::Arrow, shown_ = Pointer::Arrow;
    float scale_ = 1.0f;
    int chromeDark_ = -1;
    bool dirty_ = true, quit_ = false;
};

int start(const std::vector<std::wstring>& args) {
    std::setlocale(LC_CTYPE, "C.UTF-8");
    if (access("/dev/dxg", F_OK) == 0) setenv("GALLIUM_DRIVER", "d3d12", 0);
    Launch launch = parseLaunch(args);
    std::wstring base = findBase();
    auto app = std::make_unique<App>();
    std::string error;
    if (!app->init(base, error)) {
        report(error);
        return 1;
    }
    if (!launch.shot.empty()) return app->shot(launch.shot, launch.width, launch.height, launch.scale, launch.commands, launch.settle) ? 0 : 2;
    int code = 0;
    {
        SdlHost host(*app, base);
        bool bench = !launch.bench.empty();
        if (!bench) app->startInteractive();
        if (!host.open()) code = 1;
        else if (bench) code = app->bench(launch.bench, launch.commands);
        else host.run();
        host.close();
        app.reset();
    }
    SDL_Quit();
    return code;
}

}
}

int main(int argc, char** argv) { return skrif::start(skrif::arguments(argc, argv)); }
