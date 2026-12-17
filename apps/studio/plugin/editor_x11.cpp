// The editor's window on Linux (editor.h): X11, by XCB on a connection of its own. Xlib would not do: its error handler is the whole process's, and
// its default one ends the DAW. The DAW's timer drives it (wrap.h: wrap_timer), so everything here is on the DAW's main thread, as on Windows.
#include "editor.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace {
constexpr unsigned kFrameMs = 15;
constexpr uint8_t kSent = 0x80;                     // an event made by a program (xcb_send_event), not by the server
constexpr uint32_t kDoubleClickMs = 400;
// X11's names for keys (keysyms)
constexpr xcb_keysym_t kBackSpace = 0xFF08, kTab = 0xFF09, kReturn = 0xFF0D, kEscape = 0xFF1B, kHome = 0xFF50, kLeft = 0xFF51, kUp = 0xFF52, kRight = 0xFF53,
                       kDown = 0xFF54, kPageUp = 0xFF55, kPageDown = 0xFF56, kEnd = 0xFF57, kDelete = 0xFFFF, kPadEnter = 0xFF8D, kPadHome = 0xFF95, kPadDelete = 0xFF9F,
                       kPadFirst = 0xFF80, kPadLast = 0xFFBD;

int zoom_of(int w, int h) { return std::max(1, std::min(w / kCoreMinW, h / kCoreMinH)); }

// A key by its place (wg_input_t): the named keys by X11's name for them, the character keys by their US place (the key code is the kernel's and 8).
int key_of(xcb_keysym_t sym, int code, bool num_lock) {
    if (sym >= kPadHome && sym <= kPadDelete && !num_lock) {        // (the keypad's: Home, the arrows, Page Up / Down, End, Begin, Insert, Delete)
        static const int pad[] = {WG_KEY_HOME, WG_KEY_LEFT, WG_KEY_UP, WG_KEY_RIGHT, WG_KEY_DOWN, WG_KEY_PGUP, WG_KEY_PGDN, WG_KEY_END, 0, 0, WG_KEY_DELETE};
        return pad[sym - kPadHome];
    }
    switch (sym) {
    case kTab: return WG_KEY_TAB;
    case kReturn: case kPadEnter: return WG_KEY_ENTER;
    case kEscape: return WG_KEY_ESC;
    case kBackSpace: return WG_KEY_BACKSPACE;
    case kDelete: return WG_KEY_DELETE;
    case kLeft: return WG_KEY_LEFT;
    case kRight: return WG_KEY_RIGHT;
    case kUp: return WG_KEY_UP;
    case kDown: return WG_KEY_DOWN;
    case kHome: return WG_KEY_HOME;
    case kEnd: return WG_KEY_END;
    case kPageUp: return WG_KEY_PGUP;
    case kPageDown: return WG_KEY_PGDN;
    case ' ': return ' ';
    default: break;
    }
    static const char rows[] = "1234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'\0\0\0zxcvbnm,./";     // the kernel's codes 0x02 .. 0x35
    const int scan = code - 8;
    return scan >= 0x02 && scan <= 0x35 ? rows[scan - 2] : 0;
}

xcb_screen_t *screen_of(xcb_connection_t *x, int nth) {
    xcb_screen_iterator_t s = xcb_setup_roots_iterator(xcb_get_setup(x));
    for (; s.rem > 1 && nth > 0; nth--) xcb_screen_next(&s);
    return s.rem ? s.data : nullptr;
}

// A visual of 24 bits, red, green, blue, kept as 32: every screen of today has one. 0: none.
xcb_visualid_t visual_of(xcb_connection_t *x, const xcb_screen_t *screen) {
    bool wide = false;
    for (xcb_format_iterator_t f = xcb_setup_pixmap_formats_iterator(xcb_get_setup(x)); f.rem; xcb_format_next(&f)) wide = wide || (f.data->depth == 24 && f.data->bits_per_pixel == 32);
    if (!wide || xcb_get_setup(x)->image_byte_order != XCB_IMAGE_ORDER_LSB_FIRST) return 0;
    for (xcb_depth_iterator_t d = xcb_screen_allowed_depths_iterator(screen); d.rem; xcb_depth_next(&d)) {
        if (d.data->depth != 24) continue;
        for (xcb_visualtype_iterator_t v = xcb_depth_visuals_iterator(d.data); v.rem; xcb_visualtype_next(&v))
            if (v.data->_class == XCB_VISUAL_CLASS_TRUE_COLOR && v.data->red_mask == 0xFF0000 && v.data->blue_mask == 0xFF) return v.data->visual_id;
    }
    return 0;
}

uint32_t rgb(uint16_t c) {
    const uint32_t r = c >> 11, g = c >> 5 & 63, b = c & 31;
    return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}
}  // namespace

void Editor::first_size(int *w, int *h) {
    int nth = 0, z = 1;
    xcb_connection_t *x = xcb_connect(nullptr, &nth);
    if (!xcb_connection_has_error(x))
        if (const xcb_screen_t *s = screen_of(x, nth)) z = zoom_of(s->width_in_pixels * 2 / 3, s->height_in_pixels * 2 / 3);
    xcb_disconnect(x);
    *w = kCoreMinW * z;
    *h = kCoreMinH * z;
}

void Editor::set_parent(xcb_window_t parent) {
    if (x_) {
        let_go();
        draw_frame();                           // (the core hears that the keys went up: a note they held ends)
        hooks_.timer(this, 0);
        close();
        hooks_.close();
    }
    if (!parent) return;
    in_ = wg_input_t{};
    in_.x = in_.y = -100;
    if (!open(parent)) { close(); return; }
    if (hooks_.error) write_error(hooks_.error);
    else if (!hooks_.timer(this, kFrameMs)) write_error("This DAW gives a plugin's window no timer: the editor cannot be shown");
}

bool Editor::open(xcb_window_t parent) {
    int nth = 0;
    x_ = xcb_connect(nullptr, &nth);
    if (xcb_connection_has_error(x_) || !(screen_ = screen_of(x_, nth))) return false;
    const xcb_visualid_t visual = visual_of(x_, screen_);
    if (!visual) return false;
    parent_ = parent;
    const xcb_colormap_t colours = xcb_generate_id(x_);
    xcb_create_colormap(x_, XCB_COLORMAP_ALLOC_NONE, colours, screen_->root, visual);
    win_ = xcb_generate_id(x_);
    // (the colours and the border said: the parent may have others. What was drawn stays in its corner when the size changes.)
    const uint32_t events = XCB_EVENT_MASK_EXPOSURE | XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_FOCUS_CHANGE | XCB_EVENT_MASK_KEY_PRESS | XCB_EVENT_MASK_KEY_RELEASE |
                            XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE | XCB_EVENT_MASK_POINTER_MOTION | XCB_EVENT_MASK_LEAVE_WINDOW;
    const uint32_t values[] = {0, 0, XCB_GRAVITY_NORTH_WEST, events, colours};
    const xcb_void_cookie_t made = xcb_create_window_checked(x_, 24, win_, parent, 0, 0, static_cast<uint16_t>(std::max(1, w_)), static_cast<uint16_t>(std::max(1, h_)), 0,
                                                             XCB_WINDOW_CLASS_INPUT_OUTPUT, visual,
                                                             XCB_CW_BACK_PIXEL | XCB_CW_BORDER_PIXEL | XCB_CW_BIT_GRAVITY | XCB_CW_EVENT_MASK | XCB_CW_COLORMAP, values);
    if (xcb_generic_error_t *e = xcb_request_check(x_, made)) { std::free(e); win_ = 0; return false; }     // (no such parent)
    gc_ = xcb_generate_id(x_);
    xcb_create_gc(x_, gc_, win_, 0, nullptr);
    static const char kName[] = "_XEMBED_INFO";     // (how a window says that it can be put in another: some DAWs look for it)
    if (xcb_intern_atom_reply_t *a = xcb_intern_atom_reply(x_, xcb_intern_atom(x_, 0, sizeof kName - 1, kName), nullptr)) {
        const uint32_t info[2] = {0, 1};            // version 0, shown
        xcb_change_property(x_, XCB_PROP_MODE_REPLACE, win_, a->atom, a->atom, 32, 2, info);
        std::free(a);
    }
    xcb_map_window(x_, win_);
    xcb_flush(x_);
    keysyms_.clear();
    shown_.clear();
    last_press_ = {};
    given_ = {};
    waits_ = false;
    return true;
}

void Editor::close() {
    for (xcb_generic_event_t *e : events_) std::free(e);
    events_.clear();
    if (win_) xcb_destroy_window(x_, win_);     // (gone with the DAW's window already: an error nobody hears)
    xcb_flush(x_);
    xcb_disconnect(x_);
    x_ = nullptr;
    win_ = 0;
}

void Editor::show(bool on) {
    if (!win_) return;
    if (on) xcb_map_window(x_, win_); else xcb_unmap_window(x_, win_);
    xcb_flush(x_);
}

void Editor::set_size(int w, int h) {
    w_ = w;
    h_ = h;
    hooks_.size(w, h);
    if (!win_) return;
    const uint32_t size[] = {static_cast<uint32_t>(std::max(1, w)), static_cast<uint32_t>(std::max(1, h))};
    xcb_configure_window(x_, win_, XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, size);
    if (hooks_.error) write_error(hooks_.error);
    xcb_flush(x_);
}

void Editor::tick() {
    if (!x_ || hooks_.error) return;
    read_events();
    if (win_ && visible()) draw_frame();
}

/* ---------------- what the user does ---------------- */

void Editor::read_events() {
    while (xcb_generic_event_t *e = xcb_poll_for_event(x_)) events_.push_back(e);
    while (!events_.empty()) {
        xcb_generic_event_t *e = events_.front();
        if (e->response_type == XCB_KEY_RELEASE) {  // a key held: X11 sends its release and a press again, at the same time
            if (events_.size() == 1 && !waits_) { waits_ = true; return; }
            const auto *up = reinterpret_cast<const xcb_key_release_event_t *>(e);
            const auto *next = events_.size() > 1 ? reinterpret_cast<const xcb_key_press_event_t *>(events_[1]) : nullptr;
            if (next && next->response_type == XCB_KEY_PRESS && next->detail == up->detail && next->time - up->time < 2) { events_.pop_front(); std::free(e); e = events_.front(); }
        }
        waits_ = false;
        events_.pop_front();
        handle(e);
        std::free(e);
    }
}

void Editor::handle(const xcb_generic_event_t *e) {
    switch (e->response_type & ~kSent) {            // (0: an error: none of ours stops anything)
    case XCB_EXPOSE: shown_.clear(); break;
    case XCB_DESTROY_NOTIFY:                        // (the DAW may close its window, and this one with it, before it says so)
        if (reinterpret_cast<const xcb_destroy_notify_event_t *>(e)->window == win_) { win_ = 0; let_go(); }
        break;
    case XCB_MAPPING_NOTIFY: keysyms_.clear(); break;       // (another keyboard layout)
    case XCB_MOTION_NOTIFY: { const auto *m = reinterpret_cast<const xcb_motion_notify_event_t *>(e); mouse(m->event_x, m->event_y); break; }
    case XCB_LEAVE_NOTIFY:                          // (a click's own grab of the pointer: it has not left)
        if (reinterpret_cast<const xcb_leave_notify_event_t *>(e)->mode == XCB_NOTIFY_MODE_NORMAL && !in_.buttons) in_.x = in_.y = -100;
        break;
    case XCB_BUTTON_PRESS: button(*reinterpret_cast<const xcb_button_press_event_t *>(e), true); break;
    case XCB_BUTTON_RELEASE: button(*reinterpret_cast<const xcb_button_press_event_t *>(e), false); break;
    case XCB_FOCUS_OUT: if (reinterpret_cast<const xcb_focus_out_event_t *>(e)->detail != XCB_NOTIFY_DETAIL_POINTER) let_go(); break;
    case XCB_KEY_PRESS: case XCB_KEY_RELEASE: {
        xcb_key_press_event_t k = *reinterpret_cast<const xcb_key_press_event_t *>(e);
        const bool down = (k.response_type & ~kSent) == XCB_KEY_PRESS;
        if ((k.response_type & kSent) && k.time && k.time == given_.time && k.detail == given_.detail && down == (given_.response_type == XCB_KEY_PRESS)) break;    // (given back by the DAW)
        if (key(k, down)) { if (down) type(k); break; }
        if (down) type(k);
        given_ = k;
        given_.response_type = down ? XCB_KEY_PRESS : XCB_KEY_RELEASE;
        // the DAW's (Space starts it, Ctrl+S saves its project ...): to the first window above that listens
        k.event = parent_;
        k.child = 0;
        k.response_type &= static_cast<uint8_t>(~kSent);
        xcb_send_event(x_, 1, parent_, down ? XCB_EVENT_MASK_KEY_PRESS : XCB_EVENT_MASK_KEY_RELEASE, reinterpret_cast<const char *>(&k));
        xcb_flush(x_);
        break;
    }
    default: break;
    }
}

void Editor::mouse(int x, int y) {
    const int z = zoom_of(w_, h_);
    in_.x = x / z;
    in_.y = y / z;
}

void Editor::button(const xcb_button_press_event_t &e, bool down) {
    mouse(e.event_x, e.event_y);
    if (e.detail == 4 || e.detail == 5) { if (down) in_.wheel += e.detail == 4 ? 1 : -1; return; }      // (the wheel: a click per detent)
    const uint8_t b = e.detail == 1 ? WG_BTN_LEFT : e.detail == 2 ? WG_BTN_MIDDLE : e.detail == 3 ? WG_BTN_RIGHT : 0;
    if (!b) return;
    if (!down) {
        if (!(in_.buttons & b)) return;
        in_.buttons &= static_cast<uint8_t>(~b);
        in_.released |= b;
        return;
    }
    xcb_set_input_focus(x_, XCB_INPUT_FOCUS_PARENT, win_, e.time);
    in_.buttons |= b;
    in_.pressed |= b;
    const bool again = last_press_.detail == e.detail && e.time - last_press_.time < kDoubleClickMs && std::abs(e.event_x - last_press_.event_x) < 4 && std::abs(e.event_y - last_press_.event_y) < 4;
    if (again && b == WG_BTN_LEFT) in_.double_click = 1;
    last_press_ = again ? xcb_button_press_event_t{} : e;   // (a third press is a first one)
}

bool Editor::key(const xcb_key_press_event_t &e, bool down) {
    if (keysyms_.empty()) {
        const xcb_setup_t *s = xcb_get_setup(x_);
        keys_from_ = s->min_keycode;
        if (xcb_get_keyboard_mapping_reply_t *m = xcb_get_keyboard_mapping_reply(x_, xcb_get_keyboard_mapping(x_, s->min_keycode, static_cast<uint8_t>(s->max_keycode - s->min_keycode + 1)), nullptr)) {
            keys_per_code_ = m->keysyms_per_keycode;
            const xcb_keysym_t *k = xcb_get_keyboard_mapping_keysyms(m);
            keysyms_.assign(k, k + xcb_get_keyboard_mapping_keysyms_length(m));
            std::free(m);
        }
    }
    const size_t at = static_cast<size_t>(std::max(0, e.detail - keys_from_) * keys_per_code_);
    const int k = key_of(at < keysyms_.size() ? keysyms_[at] : 0, e.detail, (e.state & XCB_MOD_MASK_2) != 0);
    if (!k) return hooks_.typing();
    const bool ctrl = (e.state & XCB_MOD_MASK_CONTROL) != 0, shift = (e.state & XCB_MOD_MASK_SHIFT) != 0;
    if (down && !hooks_.typing() && (k == ' ' || (k == 's' && ctrl && !shift))) return false;
    if (!down && !held_[k]) return false;           // (its press went to the DAW)
    const bool repeat = down && held_[k];
    held_[k] = down;
    if (in_.nkeys < WG_KEYS_MAX) in_.keys[in_.nkeys++] = wg_key_t{static_cast<uint16_t>(k), static_cast<uint8_t>(down), static_cast<uint8_t>(repeat)};
    return true;
}

void Editor::type(const xcb_key_press_event_t &e) {
    const size_t at = static_cast<size_t>(std::max(0, e.detail - keys_from_) * keys_per_code_), n = static_cast<size_t>(keys_per_code_);
    if (at + n > keysyms_.size() || n < 2 || (e.state & (XCB_MOD_MASK_CONTROL | XCB_MOD_MASK_1))) return;      // (Ctrl+..., Alt+...: no text)
    const bool shift = (e.state & XCB_MOD_MASK_SHIFT) != 0, altgr = (e.state & XCB_MOD_MASK_5) != 0;
    // the key's row of the map: plain, Shift; the second layout's two; AltGr, AltGr+Shift; the second layout's two
    const size_t column = ((e.state >> 13 & 3) ? 2u : 0u) + (altgr ? 4u : 0u) + (shift ? 1u : 0u);
    xcb_keysym_t c = column < n ? keysyms_[at + column] : 0;
    if (!c && !altgr) c = keysyms_[at + (shift ? 1 : 0)];
    if (!c && !altgr) c = keysyms_[at];
    if (c >= kPadFirst && c <= kPadLast) {          // (the keypad: its digits are the second column, for Num Lock)
        if (e.state & XCB_MOD_MASK_2) c = keysyms_[at + 1];
        c = c >= 0xFFAA && c <= 0xFFB9 ? c - 0xFF80 : 0;
    }
    if ((e.state & XCB_MOD_MASK_LOCK) && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) c ^= 0x20;
    const size_t len = std::strlen(in_.text);
    if (c >= 32 && c < 127 && len + 1 < sizeof in_.text) { in_.text[len] = static_cast<char>(c); in_.text[len + 1] = 0; }       // (names are ASCII)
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

/* ---------------- what they see ---------------- */

bool Editor::visible() {
    const xcb_get_window_attributes_cookie_t a = xcb_get_window_attributes(x_, win_);
    const xcb_query_pointer_cookie_t p = xcb_query_pointer(x_, win_);
    xcb_get_window_attributes_reply_t *attributes = xcb_get_window_attributes_reply(x_, a, nullptr);
    xcb_query_pointer_reply_t *pointer = xcb_query_pointer_reply(x_, p, nullptr);
    const bool seen = attributes && attributes->map_state == XCB_MAP_STATE_VIEWABLE;
    if (pointer) mods_ = static_cast<uint8_t>((pointer->mask & XCB_MOD_MASK_SHIFT ? WG_MOD_SHIFT : 0) | (pointer->mask & XCB_MOD_MASK_CONTROL ? WG_MOD_CTRL : 0) |
                                              (pointer->mask & XCB_MOD_MASK_1 ? WG_MOD_ALT : 0));
    std::free(attributes);
    std::free(pointer);
    return seen;
}

void Editor::draw_frame() {
    if (hooks_.error || w_ < 1 || h_ < 1) return;
    const int z = zoom_of(w_, h_);
    const int fw = std::clamp((w_ + z - 1) / z, kCoreMinW, kCoreMaxW), fh = std::clamp((h_ + z - 1) / z, kCoreMinH, kCoreMaxH);
    in_.mods = mods_;
    hooks_.draw(in_, fw, fh, [&](const uint16_t *px, int stride) { if (win_) put(px, stride, fw, fh); });
    const wg_input_t was = in_;
    in_ = wg_input_t{};
    in_.x = was.x;                                  // (the pointer and the buttons held stay)
    in_.y = was.y;
    in_.buttons = was.buttons;
}

void Editor::put(const uint16_t *px, int stride, int fw, int fh) {
    const int z = zoom_of(w_, h_);
    const size_t row = static_cast<size_t>(fw);
    const bool all = shown_.size() != row * static_cast<size_t>(fh) || shown_w_ != fw || shown_h_ != fh || shown_zoom_ != z;
    if (all) shown_.resize(row * static_cast<size_t>(fh));
    shown_w_ = fw;
    shown_h_ = fh;
    shown_zoom_ = z;
    const size_t wide = row * static_cast<size_t>(z);
    // what one request takes, in rows of the frame (the server's limit, and no more than 4 MB of ours)
    const size_t room = std::min<size_t>(static_cast<size_t>(xcb_get_maximum_request_length(x_)) * 4 - 64, 4u << 20);
    const int most = std::max(1, static_cast<int>(room / (wide * 4 * static_cast<size_t>(z))));
    for (int y = 0; y < fh;) {
        int n = 0;                                  // rows that changed, one under the other
        for (; y + n < fh && n < most; n++) {
            const uint16_t *from = px + static_cast<ptrdiff_t>(y + n) * stride;
            uint16_t *seen = &shown_[static_cast<size_t>(y + n) * row];
            if (!all && std::memcmp(from, seen, row * 2) == 0) break;
            std::memcpy(seen, from, row * 2);
        }
        if (!n) { y++; continue; }
        rows_.resize(wide * static_cast<size_t>(n * z));
        uint32_t *to = rows_.data();
        for (int i = 0; i < n; i++) {
            const uint16_t *seen = &shown_[static_cast<size_t>(y + i) * row];
            uint32_t *first = to;
            for (size_t c = 0; c < row; c++) for (int k = 0; k < z; k++) *to++ = rgb(seen[c]);
            for (int k = 1; k < z; k++, to += wide) std::memcpy(to, first, wide * 4);
        }
        xcb_put_image(x_, XCB_IMAGE_FORMAT_Z_PIXMAP, win_, gc_, static_cast<uint16_t>(wide), static_cast<uint16_t>(n * z), 0, static_cast<int16_t>(y * z), 0, 24,
                      static_cast<uint32_t>(rows_.size() * 4), reinterpret_cast<const uint8_t *>(rows_.data()));
        y += n;
    }
    xcb_flush(x_);
}

// Instead of the editor. Drawn once, as the window's background: the server shows it without a timer of ours.
void Editor::write_error(const char *text) {
    const uint16_t w = static_cast<uint16_t>(std::max(1, w_)), h = static_cast<uint16_t>(std::max(1, h_));
    const xcb_pixmap_t back = xcb_generate_id(x_);
    const xcb_gcontext_t gc = xcb_generate_id(x_);
    const xcb_font_t font = xcb_generate_id(x_);
    xcb_create_pixmap(x_, 24, back, win_, w, h);
    xcb_open_font(x_, font, 5, "fixed");            // (6 x 13 pixels a character: every X server has it)
    const uint32_t black[] = {0, 0, font};
    xcb_create_gc(x_, gc, back, XCB_GC_FOREGROUND | XCB_GC_BACKGROUND | XCB_GC_FONT, black);
    const xcb_rectangle_t whole = {0, 0, w, h};
    xcb_poly_fill_rectangle(x_, back, gc, 1, &whole);
    const uint32_t white = 0xFFFFFF;
    xcb_change_gc(x_, gc, XCB_GC_FOREGROUND, &white);
    const std::string t = text;
    const size_t line = static_cast<size_t>(std::clamp(w / 6 - 4, 1, 250)), lines = (t.size() + line - 1) / line;
    for (size_t i = 0; i < lines; i++) {
        const std::string part = t.substr(i * line, line);
        xcb_image_text_8(x_, static_cast<uint8_t>(part.size()), back, gc, static_cast<int16_t>((w - 6 * static_cast<int>(part.size())) / 2),
                         static_cast<int16_t>(h / 2 + 16 * (static_cast<int>(i) - static_cast<int>(lines) / 2)), part.c_str());
    }
    xcb_change_window_attributes(x_, win_, XCB_CW_BACK_PIXMAP, &back);
    xcb_clear_area(x_, 0, win_, 0, 0, 0, 0);
    xcb_close_font(x_, font);
    xcb_free_gc(x_, gc);
    xcb_free_pixmap(x_, back);                      // (the window keeps it)
    xcb_flush(x_);
}
