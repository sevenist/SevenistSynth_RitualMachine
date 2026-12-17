// The plugins' clipboard on Linux (clipboard_x11.h).
#include "clipboard_x11.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <poll.h>
#include <string>
#include <xcb/xcb.h>
#include "boards/desktop/desk_window.h"

namespace {
constexpr int kWaitMs = 300;                        // what another program has to answer
enum { kClipboard, kTargets, kUtf8, kPlain, kOurs, kAtoms };
const char *const kNames[kAtoms] = {"CLIPBOARD", "TARGETS", "UTF8_STRING", "text/plain;charset=utf-8", "SEVENIST_CLIPBOARD"};

xcb_connection_t *g_x;                              // made when first needed
xcb_window_t g_win;                                 // never shown: the one that owns the text, and gets the others'
xcb_atom_t g_atom[kAtoms];
bool g_own;                                         // the clipboard's text is ours: g_text
std::string g_text;

bool open() {
    if (g_x && !xcb_connection_has_error(g_x)) return true;
    clipboard_close();
    int nth = 0;
    g_x = xcb_connect(nullptr, &nth);
    if (xcb_connection_has_error(g_x)) { clipboard_close(); return false; }
    xcb_screen_iterator_t s = xcb_setup_roots_iterator(xcb_get_setup(g_x));
    for (; s.rem > 1 && nth > 0; nth--) xcb_screen_next(&s);
    g_win = xcb_generate_id(g_x);
    xcb_create_window(g_x, 0, g_win, s.data->root, 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT, 0, nullptr);
    for (int i = 0; i < kAtoms; i++) {
        xcb_intern_atom_reply_t *a = xcb_intern_atom_reply(g_x, xcb_intern_atom(g_x, 0, static_cast<uint16_t>(std::strlen(kNames[i])), kNames[i]), nullptr);
        g_atom[i] = a ? a->atom : 0;
        std::free(a);
    }
    return true;
}

void answer(const xcb_selection_request_event_t &ask) {
    xcb_selection_notify_event_t say{};
    say.response_type = XCB_SELECTION_NOTIFY;
    say.time = ask.time;
    say.requestor = ask.requestor;
    say.selection = ask.selection;
    say.target = ask.target;
    const xcb_atom_t to = ask.property ? ask.property : ask.target;
    if (g_own && ask.target == g_atom[kTargets]) {
        const xcb_atom_t can[] = {g_atom[kTargets], g_atom[kUtf8], g_atom[kPlain], XCB_ATOM_STRING};
        xcb_change_property(g_x, XCB_PROP_MODE_REPLACE, ask.requestor, to, XCB_ATOM_ATOM, 32, static_cast<uint32_t>(std::size(can)), can);
        say.property = to;
    } else if (g_own && (ask.target == g_atom[kUtf8] || ask.target == g_atom[kPlain] || ask.target == XCB_ATOM_STRING)) {
        xcb_change_property(g_x, XCB_PROP_MODE_REPLACE, ask.requestor, to, ask.target, 8, static_cast<uint32_t>(g_text.size()), g_text.data());
        say.property = to;
    }
    xcb_send_event(g_x, 0, ask.requestor, 0, reinterpret_cast<const char *>(&say));
    xcb_flush(g_x);
}

// What has come. True: the answer to our own question, its place in `property` (0: no such text).
bool read_events(xcb_atom_t *property) {
    bool answered = false;
    while (xcb_generic_event_t *e = xcb_poll_for_event(g_x)) {
        switch (e->response_type & 0x7F) {
        case XCB_SELECTION_REQUEST: answer(*reinterpret_cast<const xcb_selection_request_event_t *>(e)); break;
        case XCB_SELECTION_CLEAR: g_own = false; g_text.clear(); break;     // (another program copied)
        case XCB_SELECTION_NOTIFY:
            answered = true;
            if (property) *property = reinterpret_cast<const xcb_selection_notify_event_t *>(e)->property;
            break;
        default: break;
        }
        std::free(e);
    }
    return answered;
}
}  // namespace

void clipboard_serve() { if (g_x && g_own) read_events(nullptr); }

void clipboard_close() {
    if (g_x) xcb_disconnect(g_x);
    g_x = nullptr;
    g_own = false;
    g_text.clear();
}

extern "C" bool desk_clipboard_set(const char *text) {
    if (!open()) return false;
    xcb_set_selection_owner(g_x, g_win, g_atom[kClipboard], XCB_CURRENT_TIME);
    xcb_get_selection_owner_reply_t *r = xcb_get_selection_owner_reply(g_x, xcb_get_selection_owner(g_x, g_atom[kClipboard]), nullptr);
    read_events(nullptr);                           // (of a text of ours from before)
    g_own = r && r->owner == g_win;
    g_text = g_own && text ? text : "";
    std::free(r);
    return g_own;
}

extern "C" bool desk_clipboard_get(char *out, int n) {
    if (n <= 0) return false;
    out[0] = 0;
    if (!open()) return false;
    read_events(nullptr);
    std::string t = g_text;
    if (!g_own) {
        using Clock = std::chrono::steady_clock;
        const auto end = Clock::now() + std::chrono::milliseconds(kWaitMs);
        xcb_delete_property(g_x, g_win, g_atom[kOurs]);
        xcb_convert_selection(g_x, g_win, g_atom[kClipboard], g_atom[kUtf8], g_atom[kOurs], XCB_CURRENT_TIME);
        xcb_flush(g_x);
        xcb_atom_t at = 0;
        while (!read_events(&at)) {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count();
            if (left <= 0 || xcb_connection_has_error(g_x)) return false;
            pollfd p{xcb_get_file_descriptor(g_x), POLLIN, 0};
            poll(&p, 1, static_cast<int>(left));
        }
        if (!at) return false;
        xcb_get_property_reply_t *r = xcb_get_property_reply(g_x, xcb_get_property(g_x, 1, g_win, at, g_atom[kUtf8], 0, static_cast<uint32_t>(n) / 4 + 1), nullptr);
        if (r) t.assign(static_cast<const char *>(xcb_get_property_value(r)), static_cast<size_t>(xcb_get_property_value_length(r)));
        std::free(r);
    }
    const size_t len = std::min(t.size(), static_cast<size_t>(n) - 1);
    std::memcpy(out, t.data(), len);
    out[len] = 0;
    return out[0] != 0;
}
