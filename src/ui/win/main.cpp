#include "../app.h"
#include "../launch.h"
#include <windows.h>
#include <windowsx.h>
#include <objbase.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <algorithm>
#include <chrono>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace skrif {
namespace {

class WinHost : public Host {
public:
    WinHost(App& app) : app_(app) {}

    bool open(HINSTANCE inst, int show) {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = L"SkrifWindow";
        wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
        wc.hIconSm = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
        RegisterClassExW(&wc);
        int x = CW_USEDEFAULT, y = CW_USEDEFAULT, w = 1560, h = 980;
        bool maximized = false;
        std::string saved = app_.setting("window");
        long l2, t2, r2, b2;
        int mx = 0;
        if (sscanf(saved.c_str(), "%ld,%ld,%ld,%ld,%d", &l2, &t2, &r2, &b2, &mx) == 5 && r2 - l2 > 400 && b2 - t2 > 300) {
            x = int(l2); y = int(t2); w = int(r2 - l2); h = int(b2 - t2);
            maximized = mx != 0;
        } else {
            UINT dpi = GetDpiForSystem();
            w = MulDiv(w, dpi, 96);
            h = MulDiv(h, dpi, 96);
            RECT wa;
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
            w = std::min(w, int(wa.right - wa.left) - 40);
            h = std::min(h, int(wa.bottom - wa.top) - 40);
            x = wa.left + (wa.right - wa.left - w) / 2;
            y = wa.top + (wa.bottom - wa.top - h) / 2;
        }
        hwnd_ = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP, wc.lpszClassName, L"Skrif", WS_OVERLAPPEDWINDOW, x, y, w, h, nullptr, nullptr, inst, this);
        if (!hwnd_) return false;
        if (!app_.gfx().attachWindow(hwnd_)) { MessageBoxW(nullptr, L"Direct3D could not start on this machine.", L"Skrif", MB_ICONERROR); return false; }
        app_.attach(this);
        SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        syncIcons();
        ShowWindow(hwnd_, maximized ? SW_SHOWMAXIMIZED : show);
        last_ = std::chrono::steady_clock::now();
        return true;
    }

    void close() {
        DestroyWindow(hwnd_);
        pump();
        app_.attach(nullptr);
        hwnd_ = nullptr;
    }

    void invalidate() override { InvalidateRect(hwnd_, nullptr, FALSE); }

    bool ownsTitle() const override { return true; }

    void windowButton(int i) override {
        if (i == 0) ShowWindow(hwnd_, SW_MINIMIZE);
        else if (i == 1) ShowWindow(hwnd_, IsZoomed(hwnd_) ? SW_RESTORE : SW_MAXIMIZE);
        else PostMessageW(hwnd_, WM_CLOSE, 0, 0);
    }

    bool zoomed() const override { return hwnd_ && IsZoomed(hwnd_); }

    std::wstring clipboard() override {
        std::wstring out;
        if (!OpenClipboard(hwnd_)) return out;
        if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
            if (const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(h))) { out = p; GlobalUnlock(h); }
        }
        CloseClipboard();
        return out;
    }

    void setClipboard(const std::wstring& text) override {
        if (!OpenClipboard(hwnd_)) return;
        EmptyClipboard();
        size_t bytes = (text.size() + 1) * sizeof(wchar_t);
        if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
            memcpy(GlobalLock(h), text.c_str(), bytes);
            GlobalUnlock(h);
            SetClipboardData(CF_UNICODETEXT, h);
        }
        CloseClipboard();
    }

    void pointer(Pointer p) override { SetCursor(LoadCursor(nullptr, p == Pointer::Hand ? IDC_HAND : p == Pointer::Text ? IDC_IBEAM : IDC_ARROW)); }

    void capture(bool on) override {
        if (on) SetCapture(hwnd_);
        else ReleaseCapture();
    }

    void chrome(const Theme& theme, bool dark) override {
        BOOL dk = dark;
        DwmSetWindowAttribute(hwnd_, 20, &dk, sizeof(dk));
        auto ref = [](const Color& c) { return COLORREF(RGB(int(c.r * 255 + 0.5f), int(c.g * 255 + 0.5f), int(c.b * 255 + 0.5f))); };
        COLORREF bord = ref(theme.rule);
        DwmSetWindowAttribute(hwnd_, 34, &bord, sizeof(bord));
    }

    std::string placement() override {
        WINDOWPLACEMENT wp{sizeof(wp)};
        if (!hwnd_ || !GetWindowPlacement(hwnd_, &wp)) return {};
        char w[96];
        snprintf(w, sizeof(w), "%ld,%ld,%ld,%ld,%d", wp.rcNormalPosition.left, wp.rcNormalPosition.top, wp.rcNormalPosition.right, wp.rcNormalPosition.bottom, wp.showCmd == SW_SHOWMAXIMIZED ? 1 : 0);
        return w;
    }

    void pump() override {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

private:
    void syncIcons() {
        UINT dpi = GetDpiForWindow(hwnd_);
        HINSTANCE inst = GetModuleHandleW(nullptr);
        const int metric[2] = {SM_CXSMICON, SM_CXICON};
        for (int i = 0; i < 2; ++i) {
            int px = GetSystemMetricsForDpi(metric[i], dpi);
            HICON icon = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, px, px, LR_DEFAULTCOLOR));
            if (!icon) continue;
            SendMessageW(hwnd_, WM_SETICON, i ? ICON_BIG : ICON_SMALL, reinterpret_cast<LPARAM>(icon));
            if (icons_[i]) DestroyIcon(icons_[i]);
            icons_[i] = icon;
        }
    }

    static int frameThickness(HWND h) {
        UINT dpi = GetDpiForWindow(h);
        return GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
    }

    static bool autoHideBar(HMONITOR monitor, UINT edge) {
        MONITORINFO mi{sizeof(mi)};
        if (!GetMonitorInfoW(monitor, &mi)) return false;
        APPBARDATA bar{sizeof(bar)};
        bar.uEdge = edge;
        bar.rc = mi.rcMonitor;
        return SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &bar) != 0;
    }

    bool cursorInside(HWND h) const {
        POINT p;
        if (!GetCursorPos(&p) || WindowFromPoint(p) != h) return false;
        RECT rc;
        GetClientRect(h, &rc);
        ScreenToClient(h, &p);
        return PtInRect(&rc, p) != 0;
    }

    static int frameButton(WPARAM hit) { return hit == HTMINBUTTON ? 1 : hit == HTMAXBUTTON ? 2 : hit == HTCLOSE ? 3 : 0; }

    LRESULT handle(HWND h, UINT m, WPARAM w, LPARAM l) {
        float scale = app_.gfx().scale();
        float x = float(GET_X_LPARAM(l)) / scale, y = float(GET_Y_LPARAM(l)) / scale;
        switch (m) {
            case WM_SIZE:
                if (w != SIZE_MINIMIZED) { app_.gfx().resize(); app_.invalidate(); }
                return 0;
            case WM_DPICHANGED: {
                RECT* r = reinterpret_cast<RECT*>(l);
                SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
                app_.gfx().resize();
                syncIcons();
                app_.rescaled();
                return 0;
            }
            case WM_ERASEBKGND: return 1;
            case WM_NCCALCSIZE: {
                if (!w) break;
                RECT& r = reinterpret_cast<NCCALCSIZE_PARAMS*>(l)->rgrc[0];
                LONG top = r.top;
                LRESULT result = DefWindowProcW(h, m, w, l);
                if (result) return result;
                r.top = top;
                if (IsZoomed(h)) {
                    r.top += frameThickness(h);
                    HMONITOR monitor = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
                    if (autoHideBar(monitor, ABE_TOP)) r.top += 2;
                    if (autoHideBar(monitor, ABE_BOTTOM)) r.bottom -= 2;
                    if (autoHideBar(monitor, ABE_LEFT)) r.left += 2;
                    if (autoHideBar(monitor, ABE_RIGHT)) r.right -= 2;
                }
                return 0;
            }
            case WM_NCHITTEST: {
                LRESULT side = DefWindowProcW(h, m, w, l);
                if (side != HTCLIENT) return side;
                POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
                ScreenToClient(h, &p);
                if (!IsZoomed(h)) {
                    RECT rc;
                    GetClientRect(h, &rc);
                    int edge = frameThickness(h);
                    if (p.y < edge) return p.x < 2 * edge ? HTTOPLEFT : p.x >= rc.right - 2 * edge ? HTTOPRIGHT : HTTOP;
                }
                switch (app_.frameHit(float(p.x) / scale, float(p.y) / scale)) {
                    case 1: return HTCAPTION;
                    case 2: return HTMINBUTTON;
                    case 3: return HTMAXBUTTON;
                    case 4: return HTCLOSE;
                }
                return HTCLIENT;
            }
            case WM_NCMOUSEMOVE:
                if (w == HTCAPTION || frameButton(w)) {
                    POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
                    ScreenToClient(h, &p);
                    TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE | TME_NONCLIENT, h, 0};
                    TrackMouseEvent(&tme);
                    app_.pointerMove(float(p.x) / scale, float(p.y) / scale);
                    if (frameButton(w)) return 0;
                }
                break;
            case WM_NCMOUSELEAVE:
                if (!cursorInside(h)) app_.pointerLeave();
                break;
            case WM_NCLBUTTONDOWN:
            case WM_NCLBUTTONDBLCLK:
                if (frameButton(w)) {
                    app_.framePress(frameButton(w));
                    return 0;
                }
                break;
            case WM_NCLBUTTONUP:
                if (frameButton(w)) {
                    bool same = app_.framePressed() == frameButton(w);
                    app_.framePress(0);
                    if (same) windowButton(frameButton(w) - 1);
                    return 0;
                }
                break;
            case WM_ACTIVATE:
                app_.windowActive(LOWORD(w) != WA_INACTIVE);
                break;
            case WM_PAINT: {
                auto now = std::chrono::steady_clock::now();
                float dt = std::chrono::duration<float>(now - last_).count();
                last_ = now;
                app_.frame(std::clamp(dt, 0.0005f, 0.05f));
                ValidateRect(h, nullptr);
                if (app_.animating()) InvalidateRect(h, nullptr, FALSE);
                return 0;
            }
            case WM_MOUSEMOVE: {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, h, 0};
                TrackMouseEvent(&tme);
                app_.pointerMove(x, y);
                return 0;
            }
            case WM_MOUSELEAVE:
                if (!cursorInside(h)) app_.pointerLeave();
                return 0;
            case WM_LBUTTONDOWN:
            case WM_LBUTTONDBLCLK:
                SetFocus(h);
                app_.pointerDown(x, y, m == WM_LBUTTONDBLCLK, (w & MK_SHIFT) != 0, (w & MK_CONTROL) != 0);
                return 0;
            case WM_LBUTTONUP:
                app_.pointerUp(x, y);
                return 0;
            case WM_XBUTTONUP:
                app_.onKey(GET_XBUTTON_WPARAM(w) == XBUTTON1 ? key::Left : key::Right, false, false, true);
                return TRUE;
            case WM_MOUSEWHEEL:
                app_.onWheel(float(GET_WHEEL_DELTA_WPARAM(w)) / float(WHEEL_DELTA), (GET_KEYSTATE_WPARAM(w) & MK_CONTROL) != 0);
                return 0;
            case WM_SYSKEYDOWN:
                if (w == VK_LEFT || w == VK_RIGHT) { app_.onKey(int(w), false, false, true); return 0; }
                break;
            case WM_KEYDOWN:
                app_.onKey(int(w), GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0, false);
                return 0;
            case WM_CHAR:
                if (!(GetKeyState(VK_CONTROL) < 0 && !(GetKeyState(VK_MENU) < 0))) app_.onChar(wchar_t(w));
                return 0;
            case WM_SETTINGCHANGE:
                if (l && lstrcmpW(reinterpret_cast<LPCWSTR>(l), L"ImmersiveColorSet") == 0) app_.systemThemeChanged();
                break;
            case WM_SETCURSOR:
                if (LOWORD(l) == HTCLIENT) { SetCursor(LoadCursor(nullptr, IDC_ARROW)); return TRUE; }
                break;
            case WM_GETMINMAXINFO: {
                MINMAXINFO* mm = reinterpret_cast<MINMAXINFO*>(l);
                float s = float(GetDpiForWindow(h)) / 96.0f;
                mm->ptMinTrackSize.x = LONG(880 * s);
                mm->ptMinTrackSize.y = LONG(560 * s);
                return 0;
            }
            case WM_CLOSE:
                app_.saveState();
                DestroyWindow(h);
                return 0;
            case WM_DESTROY:
                for (HICON& icon : icons_) {
                    if (icon) DestroyIcon(icon);
                    icon = nullptr;
                }
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }

    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
        WinHost* host = reinterpret_cast<WinHost*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (m == WM_NCCREATE) {
            host = static_cast<WinHost*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            host->hwnd_ = h;
            SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(host));
        }
        return host ? host->handle(h, m, w, l) : DefWindowProcW(h, m, w, l);
    }

    App& app_;
    HWND hwnd_ = nullptr;
    HICON icons_[2] = {};
    std::chrono::steady_clock::time_point last_;
};

}
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    using namespace skrif;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    Launch launch = parseLaunch(std::vector<std::wstring>(argv, argv + argc));
    auto app = std::make_unique<App>();
    std::string error;
    if (!app->init(findBase(), error)) {
        MessageBoxW(nullptr, widen(error).c_str(), L"Skrif", MB_ICONERROR);
        return 1;
    }
    if (!launch.shot.empty()) return app->shot(launch.shot, launch.width, launch.height, launch.scale, launch.commands, launch.settle) ? 0 : 2;
    WinHost host(*app);
    if (!launch.bench.empty()) {
        if (!host.open(inst, SW_SHOWNORMAL)) return 1;
        int code = app->bench(launch.bench, launch.commands);
        host.close();
        return code;
    }
    app->startInteractive();
    if (!host.open(inst, show)) return 1;
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
