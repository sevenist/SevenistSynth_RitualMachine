#pragma once
// The plugins' tests on Windows (test_host.h includes this): the DAW's window, the mouse and the keyboard as messages to the editor's.
using Window = HWND;
constexpr const char *kWindowApi = CLAP_WINDOW_API_WIN32;
inline clap_window_t clap_window(Window h) { clap_window_t w{}; w.api = kWindowApi; w.win32 = h; return w; }
inline Window child_of(Window h) { return GetWindow(h, GW_CHILD); }
inline bool is_there(Window h) { return IsWindow(h); }
inline void size_of(Window h, int *w, int *ht) { RECT r{}; GetClientRect(h, &r); *w = r.right; *ht = r.bottom; }
inline void close_window(Window h) { DestroyWindow(h); }

inline int g_spaces = 0;                                           // Space key presses the DAW's window got

inline void pump(int ms) {
    const int64_t end = now_ms() + ms;
    while (now_ms() < end) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        Sleep(1);
    }
}

// What a top-level window shows inside its frame, as RGB565; how many colours it has is how much there is to see.
inline int picture(Window h, const fs::path &png) {
    RECT r;
    GetClientRect(h, &r);
    const int w = r.right & ~1, ht = r.bottom;
    HDC dc = GetDC(h), mem = CreateCompatibleDC(dc);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -ht, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void *px = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &px, nullptr, 0);
    HGDIOBJ old = SelectObject(mem, bmp);
    PrintWindow(h, mem, PW_CLIENTONLY | 2);                 // (2: PW_RENDERFULLCONTENT; the window itself, whatever lies over it)
    GdiFlush();
    std::vector<uint16_t> seen;
    for (int i = 0; i < w * ht; i++) { const uint32_t c = static_cast<const uint32_t *>(px)[i]; seen.push_back(static_cast<uint16_t>((c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x001F))); }
    png_write_rgb565(png.string().c_str(), seen.data(), w, ht, 1);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(h, dc);
    std::sort(seen.begin(), seen.end());
    return static_cast<int>(std::unique(seen.begin(), seen.end()) - seen.begin());
}

inline void key(Window h, UINT vk, bool down) {
    const LPARAM scan = static_cast<LPARAM>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC)) << 16;
    PostMessageW(h, down ? WM_KEYDOWN : WM_KEYUP, vk, down ? scan | 1 : static_cast<LPARAM>(scan | 0xC0000001));
}
inline void mouse_up(Window h, int x, int y) { PostMessageW(h, WM_LBUTTONUP, 0, MAKELPARAM(x, y)); }
inline void wheel(Window h, int x, int y, int detents) {
    POINT at{x, y};
    ClientToScreen(h, &at);
    PostMessageW(h, WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(detents * WHEEL_DELTA)), MAKELPARAM(at.x, at.y));
}
inline void lose_keyboard(Window h) { PostMessageW(h, WM_KILLFOCUS, 0, 0); }
inline void click(Window h, int x, int y) {
    const LPARAM at = MAKELPARAM(x, y);
    PostMessageW(h, WM_MOUSEMOVE, 0, at);
    pump(40);
    PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, at);
    pump(40);
    PostMessageW(h, WM_LBUTTONUP, 0, at);
    pump(40);
}

inline void drag(Window h, int x, int y, int dy) {                    // a knob, in steps, the button still down
    PostMessageW(h, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
    pump(40);
    PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
    pump(40);
    for (int i = 1; i <= 5; i++) { PostMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x, y + dy * i / 5)); pump(30); }
}

// The DAW's window.
inline Window host_window(int w, int h) {
    WNDCLASSW c{};
    c.lpfnWndProc = [](HWND hw, UINT m, WPARAM wp, LPARAM l) -> LRESULT { if (m == WM_KEYDOWN && wp == VK_SPACE) g_spaces++; return DefWindowProcW(hw, m, wp, l); };
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = L"plugin_test";
    RegisterClassW(&c);                                     // (the second time: it is there already)
    return CreateWindowExW(0, L"plugin_test", L"plugin_test", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, w, h, nullptr, nullptr, c.hInstance, nullptr);
}
inline int copies() {                                              // this process's copies of the core
    int n = 0;
    const std::string mine = "core_" + std::to_string(GetCurrentProcessId()) + "_";
    for (const fs::directory_entry &e : fs::directory_iterator(fs::temp_directory_path() / "Sevenist")) n += e.path().filename().string().rfind(mine, 0) == 0;
    return n;
}

struct Library {
    explicit Library(const fs::path &file) : m(LoadLibraryW(file.c_str())) {}
    ~Library() { if (m) FreeLibrary(m); }
    void *symbol(const char *name) const { return m ? reinterpret_cast<void *>(GetProcAddress(m, name)) : nullptr; }
    HMODULE m;
};
