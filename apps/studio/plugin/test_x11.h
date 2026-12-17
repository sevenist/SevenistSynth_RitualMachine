#pragma once
// The plugins' tests on Linux (test_host.h includes this): the DAW's window and its timers, the mouse and the keyboard as events sent to the editor's
// window, on a connection to the X server of the tests' own. The window asks for no keyboard, so that it does not take it from who is typing.
#include <cstdlib>
#include <dlfcn.h>
#include <unistd.h>
#include <xcb/xcb.h>

using Window = xcb_window_t;
constexpr const char *kWindowApi = CLAP_WINDOW_API_X11;
inline clap_window_t clap_window(Window h) { clap_window_t w{}; w.api = kWindowApi; w.x11 = h; return w; }

inline xcb_connection_t *x11() {
    static xcb_connection_t *const x = xcb_connect(nullptr, nullptr);
    if (xcb_connection_has_error(x)) { std::printf("no X11 display: the editors cannot be tested (DISPLAY)\n"); std::exit(1); }
    return x;
}
inline xcb_screen_t *screen() { return xcb_setup_roots_iterator(xcb_get_setup(x11())).data; }

inline Window child_of(Window h) {
    xcb_query_tree_reply_t *t = xcb_query_tree_reply(x11(), xcb_query_tree(x11(), h), nullptr);
    const Window c = t && xcb_query_tree_children_length(t) ? xcb_query_tree_children(t)[0] : 0;
    std::free(t);
    return c;
}
inline bool is_there(Window h) {
    xcb_get_window_attributes_reply_t *a = xcb_get_window_attributes_reply(x11(), xcb_get_window_attributes(x11(), h), nullptr);
    std::free(a);
    return a != nullptr;
}
inline void size_of(Window h, int *w, int *ht) {
    xcb_get_geometry_reply_t *g = xcb_get_geometry_reply(x11(), xcb_get_geometry(x11(), h), nullptr);
    if (g) { *w = g->width; *ht = g->height; }
    std::free(g);
}
inline void close_window(Window h) { xcb_destroy_window(x11(), h); xcb_flush(x11()); }

// The key code of a character key, by its US place.
inline uint8_t code_of(int c) {
    if (c == ' ') return 65;
    if (c == '\n') return 36;
    static const char rows[] = "1234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'\0\0\0zxcvbnm,./";
    for (size_t i = 0; i < sizeof rows - 1; i++) if (rows[i] && rows[i] == (c >= 'A' && c <= 'Z' ? c + 32 : c)) return static_cast<uint8_t>(i + 2 + 8);
    return 0;
}

inline int g_spaces = 0;                                           // Space key presses the DAW's window got

inline void pump(int ms) {
    xcb_flush(x11());
    const int64_t end = now_ms() + ms;
    while (now_ms() < end) {
        while (xcb_generic_event_t *e = xcb_poll_for_event(x11())) {
            g_spaces += (e->response_type & 0x7F) == XCB_KEY_PRESS && reinterpret_cast<xcb_key_press_event_t *>(e)->detail == code_of(' ');
            std::free(e);
        }
        for (size_t i = 0; i < g_timers.size(); i++) {              // (a call may take one away)
            if (g_timers[i].due > now_ms()) continue;
            g_timers[i].due = now_ms() + g_timers[i].every;
            const clap_plugin_t *p = *g_timers[i].plugin;
            static_cast<const clap_plugin_timer_support_t *>(p->get_extension(p, CLAP_EXT_TIMER_SUPPORT))->on_timer(p, g_timers[i].id);
        }
        sleep_ms(1);
    }
}

// What a window shows, as RGB565; how many colours it has is how much there is to see. (As much of it as is on the screen: the server has no more.)
inline int picture(Window h, const fs::path &png) {
    int w = 0, ht = 0;
    size_of(h, &w, &ht);
    xcb_translate_coordinates_reply_t *at = xcb_translate_coordinates_reply(x11(), xcb_translate_coordinates(x11(), h, screen()->root, 0, 0), nullptr);
    if (!at) return 0;
    const int x0 = std::max(0, -at->dst_x), y0 = std::max(0, -at->dst_y);
    w = (std::min(w, screen()->width_in_pixels - at->dst_x) - x0) & ~1;
    ht = std::min(ht, screen()->height_in_pixels - at->dst_y) - y0;
    std::free(at);
    if (w <= 0 || ht <= 0) return 0;
    xcb_get_image_reply_t *image = xcb_get_image_reply(x11(), xcb_get_image(x11(), XCB_IMAGE_FORMAT_Z_PIXMAP, h, static_cast<int16_t>(x0), static_cast<int16_t>(y0),
                                                                           static_cast<uint16_t>(w), static_cast<uint16_t>(ht), ~0u), nullptr);
    if (!image) return 0;
    std::vector<uint16_t> seen;
    const uint32_t *px = reinterpret_cast<const uint32_t *>(xcb_get_image_data(image));
    for (int i = 0; i < w * ht; i++) seen.push_back(static_cast<uint16_t>((px[i] >> 8 & 0xF800) | (px[i] >> 5 & 0x07E0) | (px[i] >> 3 & 0x001F)));
    std::free(image);
    png_write_rgb565(png.string().c_str(), seen.data(), w, ht, 1);
    std::sort(seen.begin(), seen.end());
    return static_cast<int>(std::unique(seen.begin(), seen.end()) - seen.begin());
}

// A key, a button or the pointer: one layout for the three. Each is a second after the last: no two clicks are a double click.
inline void send(Window h, uint8_t type, uint8_t detail, int x, int y, uint16_t state) {
    static uint32_t time = 1000;
    xcb_button_press_event_t e{};
    e.response_type = type;
    e.detail = detail;
    e.time = time += 1000;
    e.root = screen()->root;
    e.event = h;
    e.event_x = static_cast<int16_t>(x);
    e.event_y = static_cast<int16_t>(y);
    e.state = state;
    e.same_screen = 1;
    xcb_send_event(x11(), 0, h, 0, reinterpret_cast<const char *>(&e));
    xcb_flush(x11());
}
inline void key(Window h, int c, bool down, uint16_t state = 0) { send(h, down ? XCB_KEY_PRESS : XCB_KEY_RELEASE, code_of(c), 0, 0, state); }
inline void mouse_move(Window h, int x, int y, bool held = false) { send(h, XCB_MOTION_NOTIFY, 0, x, y, held ? XCB_BUTTON_MASK_1 : 0); }
inline void mouse_down(Window h, int x, int y) { send(h, XCB_BUTTON_PRESS, 1, x, y, 0); }
inline void mouse_up(Window h, int x, int y) { send(h, XCB_BUTTON_RELEASE, 1, x, y, XCB_BUTTON_MASK_1); }
inline void wheel(Window h, int x, int y, int detents) {
    for (int i = 0; i < std::abs(detents); i++) for (uint8_t type : {XCB_BUTTON_PRESS, XCB_BUTTON_RELEASE}) send(h, type, detents > 0 ? 4 : 5, x, y, 0);
}
inline void lose_keyboard(Window h) {
    xcb_focus_out_event_t e{};
    e.response_type = XCB_FOCUS_OUT;
    e.detail = XCB_NOTIFY_DETAIL_NONLINEAR;
    e.event = h;
    xcb_send_event(x11(), 0, h, 0, reinterpret_cast<const char *>(&e));
    xcb_flush(x11());
}
inline void click(Window h, int x, int y) {
    mouse_move(h, x, y);
    pump(40);
    mouse_down(h, x, y);
    pump(40);
    mouse_up(h, x, y);
    pump(40);
}
inline void drag(Window h, int x, int y, int dy) {                  // a knob, in steps, the button still down
    mouse_move(h, x, y);
    pump(40);
    mouse_down(h, x, y);
    pump(40);
    for (int i = 1; i <= 5; i++) { mouse_move(h, x, y + dy * i / 5, true); pump(30); }
}

// The DAW's window.
inline Window host_window(int w, int h) {
    const Window top = xcb_generate_id(x11());
    const uint32_t values[] = {screen()->black_pixel, XCB_EVENT_MASK_KEY_PRESS | XCB_EVENT_MASK_STRUCTURE_NOTIFY};
    xcb_create_window(x11(), XCB_COPY_FROM_PARENT, top, screen()->root, 40, 40, static_cast<uint16_t>(w), static_cast<uint16_t>(h), 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
                      XCB_COPY_FROM_PARENT, XCB_CW_BACK_PIXEL | XCB_CW_EVENT_MASK, values);
    const uint32_t hints[9] = {1, 0};                               // WM_HINTS: it says whether it wants the keyboard: no
    xcb_change_property(x11(), XCB_PROP_MODE_REPLACE, top, XCB_ATOM_WM_HINTS, XCB_ATOM_WM_HINTS, 32, 9, hints);
    xcb_change_property(x11(), XCB_PROP_MODE_REPLACE, top, XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8, 11, "plugin_test");
    xcb_map_window(x11(), top);
    pump(300);                                                      // (the window manager puts it in a frame)
    return top;
}

// This process's copies of the core: files left, and copies still loaded (their file is gone, the map keeps its name).
inline int copies() {
    int n = 0;
    const std::string mine = "sevenist_core_" + std::to_string(getpid()) + "_";
    for (const fs::directory_entry &e : fs::directory_iterator(fs::temp_directory_path())) n += e.path().filename().string().rfind(mine, 0) == 0;
    std::ifstream maps("/proc/self/maps");
    for (std::string line; std::getline(maps, line);) n += line.find(mine) != std::string::npos;
    return n;
}

struct Library {
    explicit Library(const fs::path &file) : m(dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL)) { if (!m) std::printf("%s\n", dlerror()); }
    ~Library() { if (m) dlclose(m); }
    void *symbol(const char *name) const { return m ? dlsym(m, name) : nullptr; }
    void *m;
};
