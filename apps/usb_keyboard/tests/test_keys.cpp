// The mapping of src/keys.h, on the desktop. From the repo root:
//   g++ -std=c++17 -Wall -Wextra -I framework -I apps/usb_keyboard/src apps/usb_keyboard/tests/test_keys.cpp -o /tmp/test_keys && /tmp/test_keys
#include <cstdio>
#include <set>
#include <string>
#include "keys.h"

namespace {
int failures = 0;

#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); failures++; } } while (0)

// What was sent: "+key " down, "-key " up, in hex.
struct Rec {
    std::string s;
    void add(char c, uint8_t k) { char b[8]; std::snprintf(b, sizeof b, "%c%02X ", c, k); s += b; }
    void down(uint8_t k) { add('+', k); }
    void up(uint8_t k) { add('-', k); }
    std::string take() { std::string r; r.swap(s); return r; }
};

input_event_t ev(int ctl, input_kind_t kind, int value = 0) { return input_event_t{ctl, kind, value, false}; }
}  // namespace

int main() {
    rmkb::Translator t;
    Rec r;

    // every switch has a key of its own, and every other control has none
    std::set<int> keys;
    int switches = 0;
    for (int c = 0; c < HWV2_CONTROL_COUNT; c++) {
        const bool encoder_or_analog = c == HWV2_ENC_A || c == HWV2_ENC_B || c == HWV2_JOY_X || c == HWV2_JOY_Y || rmkb::knob_of(c) >= 0;
        CHECK((rmkb::key_of_switch(c) == 0) == encoder_or_analog);
        if (rmkb::key_of_switch(c)) { switches++; keys.insert(rmkb::key_of_switch(c)); }
    }
    CHECK((int)keys.size() == switches);

    t.handle(ev(HWV2_KEY(0, 0), IN_PRESS), r);   CHECK(r.take() == "+1E ");            // F1 = Digit1
    t.handle(ev(HWV2_KEY(4, 3), IN_RELEASE), r); CHECK(r.take() == "-38 ");            // bottom right = Slash
    t.handle(ev(HWV2_BTN_2, IN_PRESS), r);       CHECK(r.take() == "+E1 ");            // B2 = Shift

    t.handle(ev(HWV2_ENC_A, IN_DELTA, 2), r);    CHECK(r.take() == "+08 -08 +08 -08 ");  // two detents: E twice
    t.handle(ev(HWV2_ENC_B, IN_DELTA, -1), r);   CHECK(r.take() == "+04 -04 ");

    // the joystick: down past the press point, held in between, up below the release point
    t.handle(ev(HWV2_JOY_X, IN_VALUE, 512 - 250), r); CHECK(r.take() == "");
    t.handle(ev(HWV2_JOY_X, IN_VALUE, 0), r);         CHECK(r.take() == "+50 ");
    t.handle(ev(HWV2_JOY_X, IN_VALUE, 512 - 250), r); CHECK(r.take() == "");
    t.handle(ev(HWV2_JOY_Y, IN_VALUE, 512 - 300), r); CHECK(r.take() == "");           // not enough ahead to take over
    t.handle(ev(HWV2_JOY_Y, IN_VALUE, 0), r);         CHECK(r.take() == "-50 +52 ");   // left, then up
    t.handle(ev(HWV2_JOY_Y, IN_VALUE, 512), r);       CHECK(r.take() == "-52 ");       // left is still pushed, but only by 250
    t.handle(ev(HWV2_JOY_X, IN_VALUE, 512), r);       CHECK(r.take() == "");

    // knobs: *, number, two digits; nothing until those change
    t.handle(ev(HWV2_VOLUME, IN_VALUE, 0), r);                  CHECK(r.take() == "+55 -55 +62 -62 +62 -62 +62 -62 ");
    t.handle(ev(HWV2_VOLUME, IN_VALUE, 3), r);                  CHECK(r.take() == "");
    t.handle(ev(HWV2_COL_KNOB_1, IN_VALUE, INPUT_VALUE_MAX), r);  CHECK(r.take() == "+55 -55 +5A -5A +61 -61 +61 -61 ");   // K2, 99
    t.handle(ev(HWV2_KNOB_R3, IN_VALUE, 512), r);               CHECK(r.take() == "+55 -55 +5F -5F +5D -5D +62 -62 ");   // R3 = 7, 50

    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("keys: all checks pass\n");
    return 0;
}
