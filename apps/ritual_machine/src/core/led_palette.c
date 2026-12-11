// The LED colours by name (led_palette.h).
#include "core/led_palette.h"

static const struct { const char *name; led_color_t rgb; } palette[LED_PALETTE] = {
    {"Off",    {0, 0, 0}},       {"White",  {255, 255, 255}}, {"Red",    {255, 0, 0}},     {"Orange", {255, 90, 0}},
    {"Amber",  {255, 150, 0}},   {"Yellow", {255, 200, 0}},   {"Lime",   {140, 255, 0}},   {"Green",  {0, 255, 0}},
    {"Mint",   {0, 255, 190}},   {"Teal",   {0, 200, 255}},   {"Sky",    {60, 120, 255}},  {"Blue",   {0, 0, 255}},
    {"Indigo", {80, 0, 255}},    {"Violet", {170, 0, 255}},   {"Pink",   {255, 0, 140}},   {"Rose",   {255, 60, 90}},
};

const char *led_palette_name(int c) { return palette[(c % LED_PALETTE + LED_PALETTE) % LED_PALETTE].name; }
led_color_t led_palette_rgb(int c) { return palette[(c % LED_PALETTE + LED_PALETTE) % LED_PALETTE].rgb; }
