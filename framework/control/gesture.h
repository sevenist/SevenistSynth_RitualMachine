#pragma once
// What a hand does with a control, from its plain events (hal/hal_input.h): a press that is short or held, a joystick as four buttons.
// Portable C (header only: static inline), usable from C++. The app owns the states (zeroed: nothing held) and gives the time, in ms
// (it may wrap around, and be a little older than the last press).
//
// A press that does one thing when short (at its release) and another when held (while it is still down):
//
//   case IN_PRESS:    gst_down(&menu, e.ctl, now); break;
//   case IN_RELEASE:  if (gst_up(&menu, e.ctl) == GST_SHORT) open_menu(); break;
//   every step:       if (gst_held(&menu, now, 500)) open_list();
//
// A press does one of the two, never both: it is long once gst_held has said so, not by its length. So an app can leave the long one out
// where it has no meaning (do not ask gst_held there: the press stays a short one). A key that counts only when held early (a reset at
// the start): give gst_down the presses of that time only.
//
// A joystick as four buttons, held ones repeating:
//
//   const int was = stick.dir;
//   if (gst_stick_move(&stick, gst_stick_dir(x - INPUT_AXIS_CENTER, y - INPUT_AXIS_CENTER, 212), now, 400)) { release(was); press(stick.dir); }
//   every step:       if (gst_stick_repeat(&stick, now, 140)) press(stick.dir);
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------- a press: short or held ---------------- */

enum { GST_NONE, GST_SHORT, GST_LONG };                     // what a release ends: not this press, a short one, one that was held
typedef struct { uint8_t state; int16_t ctl; uint32_t ms; } gst_press_t;    // state: GST_SHORT (down, not held long yet), GST_LONG

static inline void gst_down(gst_press_t *p, int ctl, uint32_t now) {        // (a press already down is replaced: the last one counts)
    p->state = GST_SHORT;
    p->ctl = (int16_t)ctl;
    p->ms = now;
}

// True once a press: when it has been down for long_ms.
static inline bool gst_held(gst_press_t *p, uint32_t now, int long_ms) {
    if (p->state != GST_SHORT || (int32_t)(now - p->ms) < long_ms) return false;
    p->state = GST_LONG;
    return true;
}

static inline int gst_up(gst_press_t *p, int ctl) {
    if (p->state == GST_NONE || p->ctl != ctl) return GST_NONE;
    const int was = p->state;
    p->state = GST_NONE;
    return was;
}

/* ---------------- a joystick as four buttons ---------------- */

enum { GST_CENTRE, GST_LEFT, GST_RIGHT, GST_UP, GST_DOWN, GST_DIRS };
typedef struct { uint8_t dir; uint32_t next_ms; } gst_stick_t;              // dir: the direction held; next_ms: when it repeats

// Where a stick dx, dy away from its centre points (left and up are negative): pushed more than `out` on an axis, the larger of the two.
static inline int gst_stick_dir(int dx, int dy, int out) {
    const int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    if (ax <= out && ay <= out) return GST_CENTRE;
    return ax >= ay ? (dx < 0 ? GST_LEFT : GST_RIGHT) : (dy < 0 ? GST_UP : GST_DOWN);
}

// The same for a pie's eight directions: 0 = up, then clockwise (1 up-right .. 7 up-left); -1 in the middle. A diagonal is the 45 degrees
// round it (the smaller axis more than tan 22.5 of the larger).
static inline int gst_stick_oct(int dx, int dy, int out) {
    const int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    if (ax <= out && ay <= out) return -1;
    if (ax * 12 > ay * 5 && ay * 12 > ax * 5) return dx > 0 ? (dy < 0 ? 1 : 3) : (dy < 0 ? 7 : 5);
    return ax >= ay ? (dx < 0 ? 6 : 2) : (dy < 0 ? 0 : 4);
}

// The stick points to `dir` now: true when that is new. Held, it repeats from first_ms on.
static inline bool gst_stick_move(gst_stick_t *s, int dir, uint32_t now, int first_ms) {
    if (dir == s->dir) return false;
    s->dir = (uint8_t)dir;
    s->next_ms = now + (uint32_t)first_ms;
    return true;
}

// True each time the direction held is due again: every_ms after this one.
static inline bool gst_stick_repeat(gst_stick_t *s, uint32_t now, int every_ms) {
    if (s->dir == GST_CENTRE || (int32_t)(now - s->next_ms) < 0) return false;
    s->next_ms = now + (uint32_t)every_ms;
    return true;
}

#ifdef __cplusplus
}
#endif
