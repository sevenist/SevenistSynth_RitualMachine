#pragma once
// The editor's window: a child of the one the DAW gives, which shows the core's frames (GDI) and turns Windows' messages into the widgets'
// input (wg_input_t). As the Studio's own window (boards/desktop/desk_window.c) the frame follows the size: the largest whole zoom that
// leaves it at least kCoreMinW x kCoreMinH, and as much of it as the window shows.
#include <functional>
#include <windows.h>
#include "core_api.h"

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
    };
    Editor(HINSTANCE module, Hooks hooks, int w, int h) : module_(module), hooks_(std::move(hooks)), w_(w), h_(h) {}
    ~Editor() { set_parent(nullptr); }

    void set_parent(HWND parent);               // the window is made in it; null: closed
    void show(bool on) { if (hwnd_) ShowWindow(hwnd_, on ? SW_SHOW : SW_HIDE); }
    void set_size(int w, int h);                // the window's pixels
    int width() const { return w_; }
    int height() const { return h_; }
    static void first_size(int *w, int *h);     // the largest whole zoom that takes no more than two thirds of the screen

    static bool register_class(HINSTANCE module);
    static void unregister_class(HINSTANCE module);

private:
    static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l);
    LRESULT handle(UINT msg, WPARAM w, LPARAM l);
    void tick();
    void mouse(int x, int y);                   // the pointer, in the window's pixels
    void button(int bit, bool down, LPARAM l);
    bool key(UINT msg, WPARAM w, LPARAM l);     // false: not the editor's
    void buttons_up();                          // the buttons held: up (the window lost the mouse)
    void let_go();                              // ... and the keys held (it lost the keyboard)

    HINSTANCE module_;
    Hooks hooks_;
    HWND hwnd_ = nullptr;
    int w_, h_;
    wg_input_t in_{};
    int wheel_ = 0;                             // what is left of a wheel turn smaller than a detent
    bool held_[512] = {};                       // per key of wg_input_t
};
