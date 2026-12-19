// The LED lines of src/leds.h, on the desktop. From the repo root:
//   g++ -std=c++17 -Wall -Wextra -I framework -I apps/usb_keyboard/src apps/usb_keyboard/tests/test_leds.cpp -o /tmp/test_leds && /tmp/test_leds
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include "leds.h"

namespace {
int failures = 0;

#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); failures++; } } while (0)

struct Rec {
    std::map<int, long> leds;
    int brightness = -1, sets = 0;
    void led(int t, uint8_t r, uint8_t g, uint8_t b) { leds[t] = (long)r << 16 | g << 8 | b; sets++; }
    void bright(int p) { brightness = p; }
};
}  // namespace

int main() {
    Rec r;
    CHECK(rmkb::led_line("k0=ff8800 f1=002000 k15=0000FF\r", r) == 0);
    CHECK(r.sets == 3 && r.leds[HWV2_KEY(1, 0)] == 0xff8800 && r.leds[HWV2_KEY(0, 0)] == 0x002000 && r.leds[HWV2_KEY(4, 3)] == 0x0000ff);

    r = Rec();
    CHECK(rmkb::led_line("vol=010101 knob1=020202 knob4=030303 r3=040404 vu1=050505 vu6=060606 enc=070707", r) == 0);
    CHECK(r.sets == 7 && r.leds[HWV2_VOLUME] == 0x010101 && r.leds[HWV2_COL_KNOB_3] == 0x030303 && r.leds[HWV2_KNOB_R3] == 0x040404);
    CHECK(r.leds[rmkb::kLedVu] == 0x050505 && r.leds[rmkb::kLedVu + 5] == 0x060606 && r.leds[rmkb::kLedEncoder] == 0x070707);

    // "all" and "off" reach each of the board's 35 LEDs once
    r = Rec();
    CHECK(rmkb::led_line("all=123456", r) == 0);
    CHECK(r.sets == 35 && (int)r.leds.size() == 35);
    r = Rec();
    CHECK(rmkb::led_line("off k3=ffffff", r) == 0);
    CHECK(r.sets == 36 && r.leds[HWV2_KEY(1, 3)] == 0xffffff && r.leds[HWV2_VOLUME] == 0);

    r = Rec();
    CHECK(rmkb::led_line("bright=0 bright=100", r) == 0 && r.brightness == 100);
    CHECK(rmkb::led_line("bright=101 bright= bright=x", r) == 3 && r.brightness == 100);

    // what is not a word of the protocol is counted, and lights nothing
    r = Rec();
    CHECK(rmkb::led_line("k16=000000 f0=000000 f5=000000 r4=000000 vu7=000000 knob=000000 kk1=000000 7=000000", r) == 8);
    CHECK(rmkb::led_line("k0=ff88 k0=gggggg k0 =000000 hello", r) == 5);
    CHECK(r.sets == 0);
    CHECK(rmkb::led_line("", r) == 0 && rmkb::led_line("   ", r) == 0);

    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("leds: all checks pass\n");
    return 0;
}
