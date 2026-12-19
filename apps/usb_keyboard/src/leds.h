#pragma once
// The LEDs as the computer sets them, over the serial port: lines of name=value words, shown when the line ends. No hardware code
// (tests/test_leds.cpp builds it on the desktop).
//
//   k0=ff8800 f1=002000      colours as rrggbb
//   all=000000   off         every LED
//   bright=50                percent of the board's limit
//
// Names: k0..k15 (the 4 x 4 from the top left, as the web app's), f1..f4, knob1..knob4, r1..r3, vol (the LEDs by the knobs),
// vu1..vu6 (the meter from the bottom), enc (the one under encoder A).
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "boards/hwv2/hwv2_controls.h"

namespace rmkb {

// What a name lights: a control's id (hwv2_controls.h), or one of the LEDs that no control has.
constexpr int kLedVu = HWV2_CONTROL_COUNT;      // .. kLedVu + 5, from the bottom
constexpr int kLedEncoder = kLedVu + 6;
constexpr int kLedTargets = kLedEncoder + 1;

// The target a name stands for, -1 if it is none.
inline int led_target(const char *name, size_t len) {
    if (len == 3 && !memcmp(name, "vol", 3)) return HWV2_VOLUME;
    if (len == 3 && !memcmp(name, "enc", 3)) return kLedEncoder;
    size_t i = 0;
    while (i < len && !(name[i] >= '0' && name[i] <= '9')) i++;
    if (i == len || len - i > 2) return -1;
    int n = 0;
    for (size_t d = i; d < len; d++) {
        if (name[d] < '0' || name[d] > '9') return -1;
        n = n * 10 + name[d] - '0';
    }
    const auto is = [&](const char *p) { return strlen(p) == i && !memcmp(name, p, i); };
    if (is("k") && n <= 15) return HWV2_KEY(1 + n / HWV2_KEY_COLS, n % HWV2_KEY_COLS);
    if (n < 1) return -1;
    if (is("f") && n <= 4) return HWV2_KEY(0, n - 1);
    if (is("knob") && n <= 4) return HWV2_COL_KNOB_0 + n - 1;
    if (is("r") && n <= 3) return HWV2_KNOB_R1 + n - 1;
    if (is("vu") && n <= 6) return kLedVu + n - 1;
    return -1;
}

// Every target with an LED under it.
template <class Fn> void for_each_led(Fn fn) {
    for (int t = 0; t < kLedTargets; t++)
        if (t >= HWV2_CONTROL_COUNT || (t >= HWV2_KEY_FIRST && t <= HWV2_KNOB_R3) || t == HWV2_VOLUME) fn(t);
}

inline int hex_digit(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

// Six hex digits as 0xRRGGBB, -1 if they are not that.
inline long led_colour(const char *s, size_t len) {
    if (len != 6) return -1;
    long v = 0;
    for (size_t i = 0; i < len; i++) {
        const int d = hex_digit(s[i]);
        if (d < 0) return -1;
        v = v * 16 + d;
    }
    return v;
}

// Runs one line. `Out` has led(target, r, g, b) and bright(percent). Returns how many words it did not understand.
template <class Out> int led_line(const char *line, Out &out) {
    int bad = 0;
    const auto all = [&](long c) { for_each_led([&](int t) { out.led(t, (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c); }); };
    while (*line) {
        while (*line == ' ' || *line == '\r' || *line == '\t') line++;
        const char *word = line;
        while (*line && *line != ' ' && *line != '\r' && *line != '\t') line++;
        const size_t len = (size_t)(line - word);
        if (!len) break;
        const char *eq = (const char *)memchr(word, '=', len);
        if (!eq) {
            if (len == 3 && !memcmp(word, "off", 3)) all(0); else bad++;
            continue;
        }
        const size_t name = (size_t)(eq - word), value = len - name - 1;
        if (name == 6 && !memcmp(word, "bright", 6)) {
            int pct = 0;
            bool number = value > 0 && value <= 3;
            for (size_t i = 0; number && i < value; i++) {
                if (eq[1 + i] < '0' || eq[1 + i] > '9') number = false; else pct = pct * 10 + eq[1 + i] - '0';
            }
            if (number && pct <= 100) out.bright(pct); else bad++;
            continue;
        }
        const long c = led_colour(eq + 1, value);
        if (c < 0) { bad++; continue; }
        if (name == 3 && !memcmp(word, "all", 3)) { all(c); continue; }
        const int t = led_target(word, name);
        if (t < 0) bad++; else out.led(t, (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c);
    }
    return bad;
}

}  // namespace rmkb
