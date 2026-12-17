#pragma once
// The editor's window: a child of the one the DAW gives, which shows the core's frames and turns the system's messages into the widgets'
// input (wg_input_t): editor.cpp on Windows (GDI), editor_x11.cpp on Linux. As the Studio's own window (boards/desktop/desk_window.c) the
// frame follows the size: the largest whole zoom that leaves it at least kCoreMinW x kCoreMinH, and as much of it as the window shows.
#include <functional>
#include "core_api.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <deque>
#include <string>
#include <vector>
#include <xcb/xcb.h>
#endif

class Editor {
public:
    // draw(in, w, h, show): the next frame, given to show() while nothing else may change it. typing(): the keys are text.
    // error: shown instead of the editor (null: none).
    struct Hooks {
        std::function<void(const wg_input_t &in, int w, int h, const std::function<void(const uint16_t *px, int stride)> &show)> draw;
        std::function<bool()> typing;
        std::function<void(int w, int h)> size;             // the window has another size
        std::function<void()> close;                        // the window is gone
        const char *error;
#ifndef _WIN32
        std::function<bool(Editor *e, unsigned ms)> timer;  // the DAW's: tick() each `ms` on its main thread; 0: no more. False: it has none
#endif
    };
#ifdef _WIN32
    Editor(HINSTANCE module, Hooks hooks, int w, int h) : module_(module), hooks_(std::move(hooks)), w_(w), h_(h) {}
#else
    Editor(Hooks hooks, int w, int h) : hooks_(std::move(hooks)), w_(w), h_(h) {}
#endif
    ~Editor() { set_parent({}); }

#ifdef _WIN32
    void set_parent(HWND parent);               // the window is made in it; null: closed
    void show(bool on) { if (hwnd_) ShowWindow(hwnd_, on ? SW_SHOW : SW_HIDE); }
#else
    void set_parent(xcb_window_t parent);       // the window is made in it; 0: closed
    void show(bool on);
    void tick();                                // [the DAW's main thread] what happened since the last one, and the next frame
#endif
    void set_size(int w, int h);                // the window's pixels
    int width() const { return w_; }
    int height() const { return h_; }
    static void first_size(int *w, int *h);     // the largest whole zoom that takes no more than two thirds of the screen

#ifdef _WIN32
    static bool register_class(HINSTANCE module);
    static void unregister_class(HINSTANCE module);
#endif

private:
#ifdef _WIN32
    static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l);
    LRESULT handle(UINT msg, WPARAM w, LPARAM l);
    void tick();
    void mouse(int x, int y);                   // the pointer, in the window's pixels
    void button(int bit, bool down, LPARAM l);
    bool key(UINT msg, WPARAM w, LPARAM l);     // false: not the editor's
#else
    bool open(xcb_window_t parent);
    void close();
    void read_events();
    void handle(const xcb_generic_event_t *e);
    bool key(const xcb_key_press_event_t &e, bool down);        // false: not the editor's
    void type(const xcb_key_press_event_t &e);                  // the character it makes, if it is text
    void button(const xcb_button_press_event_t &e, bool down);
    void mouse(int x, int y);                   // the pointer, in the window's pixels
    bool visible();                             // the window, and those it is in; what the modifiers are
    void draw_frame();                          // the core's next frame
    void put(const uint16_t *px, int stride, int fw, int fh);   // on the window: the rows that changed
    void write_error(const char *text);
#endif
    void buttons_up();                          // the buttons held: up (the window lost the mouse)
    void let_go();                              // ... and the keys held (it lost the keyboard)

#ifdef _WIN32
    HINSTANCE module_;
    HWND hwnd_ = nullptr;
#else
    xcb_connection_t *x_ = nullptr;             // the editor's own connection: the DAW's hears nothing of it, not its errors either
    xcb_screen_t *screen_ = nullptr;
    xcb_window_t win_ = 0, parent_ = 0;
    xcb_gcontext_t gc_ = 0;
    std::deque<xcb_generic_event_t *> events_;  // read, not handled yet
    int keys_from_ = 0, keys_per_code_ = 0;
    std::vector<xcb_keysym_t> keysyms_;         // the keyboard's map: keys_per_code_ for each key code from keys_from_
    std::vector<uint16_t> shown_;               // the frame on the window (empty: none)
    int shown_w_ = 0, shown_h_ = 0, shown_zoom_ = 0;
    std::vector<uint32_t> rows_;                // ... the rows sent
    bool waits_ = false;                        // a key's release waits a tick: the press of a repeat may follow
    xcb_key_press_event_t given_{};             // the last key given to the DAW
    xcb_button_press_event_t last_press_{};     // (a double click: two presses)
    uint8_t mods_ = 0;
#endif
    Hooks hooks_;
    int w_, h_;
    wg_input_t in_{};
    int wheel_ = 0;                             // what is left of a wheel turn smaller than a detent
    bool held_[512] = {};                       // per key of wg_input_t
};
