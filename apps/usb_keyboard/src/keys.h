#pragma once
// HWV2's controls as keystrokes: the whole mapping, no hardware code (tests/test_keys.cpp builds it on the desktop). The keys are
// USB HID usage ids, a place on the keyboard rather than a character, so the web app reads them as KeyboardEvent.code whatever
// layout the computer uses. No Ctrl, Alt or GUI is ever sent: none of this can fire a browser or desktop shortcut with them.
#include <stdint.h>
#include "boards/hwv2/hwv2_controls.h"

namespace rmkb {

enum : uint8_t {
    kKeyA = 0x04, kKeyD = 0x07, kKeyE = 0x08, kKeyH = 0x0B, kKeyI = 0x0C, kKeyJ = 0x0D, kKeyK = 0x0E, kKeyL = 0x0F,
    kKeyM = 0x10, kKeyN = 0x11, kKeyO = 0x12, kKeyQ = 0x14, kKeyU = 0x18, kKeyW = 0x1A, kKeyY = 0x1C,
    kDigit1 = 0x1E, kDigit2, kDigit3, kDigit4, kDigit5, kDigit6, kDigit7, kDigit8, kDigit9,
    kEnter = 0x28, kBackspace = 0x2A, kSpace = 0x2C, kComma = 0x36, kPeriod = 0x37, kSlash = 0x38,
    kArrowRight = 0x4F, kArrowLeft, kArrowDown, kArrowUp,
    kNumpadMultiply = 0x55, kNumpadEnter = 0x58, kNumpad1 = 0x59, kNumpad0 = 0x62,      // Numpad1..Numpad9 are in a row
    kShiftLeft = 0xE1,
};

// The function row (F1..F4), then the 4 x 4 from the top left.
constexpr uint8_t kMatrix[HWV2_KEY_ROWS][HWV2_KEY_COLS] = {
    {kDigit1, kDigit2, kDigit3, kDigit4},
    {kDigit6, kDigit7, kDigit8, kDigit9},
    {kKeyY,   kKeyU,   kKeyI,   kKeyO},
    {kKeyH,   kKeyJ,   kKeyK,   kKeyL},
    {kKeyN,   kComma,  kPeriod, kSlash},
};

// The key a switch holds down (0: not a switch).
inline uint8_t key_of_switch(int ctl) {
    if (ctl >= HWV2_KEY_FIRST && ctl < HWV2_KEY(HWV2_KEY_ROWS, 0))
        return kMatrix[(ctl - HWV2_KEY_FIRST) / HWV2_KEY_COLS][(ctl - HWV2_KEY_FIRST) % HWV2_KEY_COLS];
    switch (ctl) {
        case HWV2_ENC_A_SW: return kKeyW;
        case HWV2_ENC_B_SW: return kNumpadEnter;
        case HWV2_PLAY:     return kSpace;
        case HWV2_BTN_1:    return kKeyM;          // Mod
        case HWV2_BTN_2:    return kShiftLeft;     // Shift
        case HWV2_BTN_3:    return kBackspace;     // Back
        case HWV2_JOY_SW:   return kEnter;
        default:            return 0;
    }
}

// A knob's number in its keystrokes: 0 = VOLUME, 1..4 = K1..K4, 5..7 = R1..R3; -1 = not a knob.
inline int knob_of(int ctl) {
    if (ctl == HWV2_VOLUME) return 0;
    if (ctl >= HWV2_COL_KNOB_0 && ctl <= HWV2_KNOB_R3) return 1 + ctl - HWV2_COL_KNOB_0;
    return -1;
}
constexpr int kKnobs = 8;

inline uint8_t numpad(int digit) { return digit ? (uint8_t)(kNumpad1 + digit - 1) : (uint8_t)kNumpad0; }

constexpr int kStickPress = 300;    // of 512 from the centre: the arrow goes down ...
constexpr int kStickRelease = 200;  // ... and comes up again below this
constexpr int kStickSwitch = 80;    // the other axis must lead by this much to take over

// Turns input events into key presses. `Out` has down(key) and up(key).
class Translator {
public:
    template <class Out> void handle(const input_event_t &e, Out &out) {
        if (e.kind == IN_PRESS || e.kind == IN_RELEASE) {
            const uint8_t key = key_of_switch(e.ctl);
            if (!key) return;
            if (e.kind == IN_PRESS) out.down(key); else out.up(key);
        } else if (e.kind == IN_DELTA) {                     // an encoder: a tap a detent
            const bool a = e.ctl == HWV2_ENC_A;
            if (!a && e.ctl != HWV2_ENC_B) return;
            const uint8_t key = e.value < 0 ? (a ? kKeyQ : kKeyA) : (a ? kKeyE : kKeyD);
            for (int n = e.value < 0 ? -e.value : e.value; n; n--) tap(key, out);
        } else if (e.kind == IN_VALUE) {
            if (e.ctl == HWV2_JOY_X) { x_ = e.value - INPUT_AXIS_CENTER; stick(out); }
            else if (e.ctl == HWV2_JOY_Y) { y_ = e.value - INPUT_AXIS_CENTER; stick(out); }
            else knob(knob_of(e.ctl), e.value, out);
        }
    }

private:
    template <class Out> static void tap(uint8_t key, Out &out) { out.down(key); out.up(key); }

    // Where a knob is, as NumpadMultiply, its number, then 00..99. Sent only when those two digits change.
    template <class Out> void knob(int n, int value, Out &out) {
        if (n < 0) return;
        const int v = (value * 99 + INPUT_VALUE_MAX / 2) / INPUT_VALUE_MAX;
        if (v == sent_[n]) return;
        sent_[n] = (int8_t)v;
        tap(kNumpadMultiply, out);
        tap(numpad(n), out);
        tap(numpad(v / 10), out);
        tap(numpad(v % 10), out);
    }

    int along(uint8_t key) const {
        return key == kArrowLeft ? -x_ : key == kArrowRight ? x_ : key == kArrowUp ? -y_ : y_;
    }

    // The joystick as one arrow at a time, held while it is pushed (the computer then repeats it).
    template <class Out> void stick(Out &out) {
        const int ax = x_ < 0 ? -x_ : x_, ay = y_ < 0 ? -y_ : y_;
        const int most = ax > ay ? ax : ay;
        if (arrow_ && along(arrow_) > kStickRelease && along(arrow_) + kStickSwitch >= most) return;
        if (arrow_) { out.up(arrow_); arrow_ = 0; }
        if (most <= kStickPress) return;
        arrow_ = ax >= ay ? (x_ < 0 ? kArrowLeft : kArrowRight) : (y_ < 0 ? kArrowUp : kArrowDown);
        out.down(arrow_);
    }

    int x_ = 0, y_ = 0;
    uint8_t arrow_ = 0;
    int8_t sent_[kKnobs] = {-1, -1, -1, -1, -1, -1, -1, -1};
};

}  // namespace rmkb
