// The editor's window (editor.h).
#include "editor.h"
#include <algorithm>
#include <cstring>
#include <windowsx.h>

namespace {
const wchar_t kClass[] = L"SevenistStudioEditor";
constexpr UINT kFrameMs = 15;

int zoom_of(int w, int h) { return std::max(1, std::min(w / kCoreMinW, h / kCoreMinH)); }

// A key by its place (wg_input_t): the named keys by Windows' name for them, the character keys by their US place (the scan code).
int key_of(WPARAM vk, int scan) {
    switch (vk) {
    case VK_TAB: return WG_KEY_TAB;
    case VK_RETURN: return WG_KEY_ENTER;
    case VK_ESCAPE: return WG_KEY_ESC;
    case VK_BACK: return WG_KEY_BACKSPACE;
    case VK_DELETE: return WG_KEY_DELETE;
    case VK_LEFT: return WG_KEY_LEFT;
    case VK_RIGHT: return WG_KEY_RIGHT;
    case VK_UP: return WG_KEY_UP;
    case VK_DOWN: return WG_KEY_DOWN;
    case VK_HOME: return WG_KEY_HOME;
    case VK_END: return WG_KEY_END;
    case VK_PRIOR: return WG_KEY_PGUP;
    case VK_NEXT: return WG_KEY_PGDN;
    case VK_SPACE: return ' ';
    default: break;
    }
    static const char rows[] = "1234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'\0\0\0zxcvbnm,./";     // scan codes 0x02 .. 0x35
    return scan >= 0x02 && scan <= 0x35 ? rows[scan - 2] : 0;
}

uint8_t mods_now() {
    return static_cast<uint8_t>((GetKeyState(VK_SHIFT) < 0 ? WG_MOD_SHIFT : 0) | (GetKeyState(VK_CONTROL) < 0 ? WG_MOD_CTRL : 0) |
                                (GetKeyState(VK_MENU) < 0 ? WG_MOD_ALT : 0));
}
}  // namespace

bool Editor::register_class(HINSTANCE module) {
    WNDCLASSW c{};
    c.style = CS_DBLCLKS;
    c.lpfnWndProc = proc;
    c.hInstance = module;
    c.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    c.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    c.lpszClassName = kClass;
    return RegisterClassW(&c) != 0;
}

void Editor::unregister_class(HINSTANCE module) { UnregisterClassW(kClass, module); }

void Editor::first_size(int *w, int *h) {
    RECT area{0, 0, 0, 0};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    const int z = zoom_of((area.right - area.left) * 2 / 3, (area.bottom - area.top) * 2 / 3);
    *w = kCoreMinW * z;
    *h = kCoreMinH * z;
}

void Editor::set_parent(HWND parent) {
    if (hwnd_) {
        let_go();
        tick();                                 // (the core hears that the keys went up: a note they held ends)
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        hooks_.close();
    }
    if (!parent) return;
    in_ = wg_input_t{};
    in_.x = in_.y = -100;
    hwnd_ = CreateWindowExW(0, kClass, L"", WS_CHILD | WS_VISIBLE, 0, 0, w_, h_, parent, nullptr, module_, this);
    if (hwnd_ && !hooks_.error) SetTimer(hwnd_, 1, kFrameMs, nullptr);
}

void Editor::set_size(int w, int h) {
    w_ = w;
    h_ = h;
    hooks_.size(w, h);
    if (hwnd_) SetWindowPos(hwnd_, nullptr, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

LRESULT CALLBACK Editor::proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_NCCREATE) {
        Editor *e = static_cast<Editor *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
        e->hwnd_ = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(e));
    }
    if (Editor *e = reinterpret_cast<Editor *>(GetWindowLongPtrW(h, GWLP_USERDATA))) {
        if (msg == WM_NCDESTROY) {              // (the DAW may close the parent, and this window with it, before it says so)
            SetWindowLongPtrW(h, GWLP_USERDATA, 0);
            e->hwnd_ = nullptr;
        } else return e->handle(msg, w, l);
    }
    return DefWindowProcW(h, msg, w, l);
}

LRESULT Editor::handle(UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_TIMER: if (IsWindowVisible(hwnd_)) tick(); return 0;
    case WM_ERASEBKGND: if (!hooks_.error) return 1; break;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd_, &ps);
        if (hooks_.error) {
            RECT r;
            GetClientRect(hwnd_, &r);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(255, 255, 255));
            DrawTextA(dc, hooks_.error, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        EndPaint(hwnd_, &ps);                   // (the editor: the next frame, 15 ms at most)
        return 0;
    }
    case WM_MOUSEMOVE: {
        mouse(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, hwnd_, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: if (!in_.buttons) in_.x = in_.y = -100; return 0;
    case WM_LBUTTONDOWN: button(WG_BTN_LEFT, true, l); return 0;
    case WM_LBUTTONDBLCLK: button(WG_BTN_LEFT, true, l); in_.double_click = 1; return 0;
    case WM_LBUTTONUP: button(WG_BTN_LEFT, false, l); return 0;
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: button(WG_BTN_RIGHT, true, l); return 0;
    case WM_RBUTTONUP: button(WG_BTN_RIGHT, false, l); return 0;
    case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: button(WG_BTN_MIDDLE, true, l); return 0;
    case WM_MBUTTONUP: button(WG_BTN_MIDDLE, false, l); return 0;
    case WM_CAPTURECHANGED: buttons_up(); return 0;     // (also after each click, by ReleaseCapture: the keys held stay)
    case WM_KILLFOCUS: let_go(); return 0;
    case WM_MOUSEWHEEL: {
        POINT at{GET_X_LPARAM(l), GET_Y_LPARAM(l)};         // (of the screen, this one)
        ScreenToClient(hwnd_, &at);
        mouse(at.x, at.y);
        wheel_ += GET_WHEEL_DELTA_WPARAM(w);
        in_.wheel += wheel_ / WHEEL_DELTA;
        wheel_ %= WHEEL_DELTA;
        return 0;
    }
    case WM_GETDLGCODE: return DLGC_WANTALLKEYS;
    case WM_KEYDOWN: case WM_KEYUP:
        if (!key(msg, w, l)) PostMessageW(GetAncestor(hwnd_, GA_PARENT), msg, w, l);    // (Space starts the DAW, Ctrl+S saves its project ...)
        return 0;
    case WM_CHAR: {
        const size_t n = std::strlen(in_.text);
        if (w >= 32 && w < 127 && n + 1 < sizeof in_.text) { in_.text[n] = static_cast<char>(w); in_.text[n + 1] = 0; }   // (names are ASCII)
        return 0;
    }
    default: break;
    }
    return DefWindowProcW(hwnd_, msg, w, l);
}

void Editor::mouse(int x, int y) {
    const int z = zoom_of(w_, h_);
    in_.x = x / z;
    in_.y = y / z;
}

void Editor::button(int bit, bool down, LPARAM l) {
    mouse(GET_X_LPARAM(l), GET_Y_LPARAM(l));
    const uint8_t b = static_cast<uint8_t>(bit);
    if (down) {
        SetFocus(hwnd_);
        SetCapture(hwnd_);
        in_.buttons |= b;
        in_.pressed |= b;
        return;
    }
    if (!(in_.buttons & b)) return;
    in_.buttons &= static_cast<uint8_t>(~b);
    in_.released |= b;
    if (!in_.buttons) ReleaseCapture();
}

bool Editor::key(UINT msg, WPARAM w, LPARAM l) {
    const int k = key_of(w, (l >> 16) & 0xFF);
    if (!k) return hooks_.typing();
    const bool down = msg == WM_KEYDOWN, ctrl = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
    if (down && !hooks_.typing() && (k == ' ' || (k == 's' && ctrl && !shift))) return false;
    if (!down && !held_[k]) return false;       // (its press went to the DAW)
    held_[k] = down;
    if (in_.nkeys < WG_KEYS_MAX) in_.keys[in_.nkeys++] = wg_key_t{static_cast<uint16_t>(k), static_cast<uint8_t>(down), static_cast<uint8_t>(down && (l >> 30 & 1))};
    return true;
}

void Editor::buttons_up() {
    in_.released |= in_.buttons;
    in_.buttons = 0;
}

void Editor::let_go() {
    buttons_up();
    for (int k = 0; k < 512; k++) {
        if (!held_[k] || in_.nkeys >= WG_KEYS_MAX) continue;
        in_.keys[in_.nkeys++] = wg_key_t{static_cast<uint16_t>(k), 0, 0};
        held_[k] = false;
    }
}

void Editor::tick() {
    if (hooks_.error || w_ < 1 || h_ < 1) return;
    const int z = zoom_of(w_, h_);
    const int fw = std::clamp((w_ + z - 1) / z, kCoreMinW, kCoreMaxW), fh = std::clamp((h_ + z - 1) / z, kCoreMinH, kCoreMaxH);
    in_.mods = mods_now();
    hooks_.draw(in_, fw, fh, [&](const uint16_t *px, int stride) {
        struct { BITMAPINFOHEADER h; DWORD mask[3]; } bmi{};
        bmi.h.biSize = sizeof bmi.h;
        bmi.h.biWidth = stride;
        bmi.h.biHeight = -fh;                   // (the first row is the top one)
        bmi.h.biPlanes = 1;
        bmi.h.biBitCount = 16;
        bmi.h.biCompression = BI_BITFIELDS;
        bmi.mask[0] = 0xF800; bmi.mask[1] = 0x07E0; bmi.mask[2] = 0x001F;
        HDC dc = GetDC(hwnd_);
        SetStretchBltMode(dc, COLORONCOLOR);
        StretchDIBits(dc, 0, 0, fw * z, fh * z, 0, 0, fw, fh, px, reinterpret_cast<BITMAPINFO *>(&bmi), DIB_RGB_COLORS, SRCCOPY);
        ReleaseDC(hwnd_, dc);
    });
    const wg_input_t was = in_;
    in_ = wg_input_t{};
    in_.x = was.x;                              // (the pointer and the buttons held stay)
    in_.y = was.y;
    in_.buttons = was.buttons;
}
