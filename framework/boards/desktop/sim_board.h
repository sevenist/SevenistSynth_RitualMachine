#pragma once
// The board the desktop program simulates, and the parts its window draws.
//
// The board is picked when the program is built: .\build.ps1 -Board <name> (framework/tools/sim_build.ps1, Get-SimBoard, defines
// SIM_BOARD_<NAME> and adds the board's table to the sources). Nothing said = the desktop's own board, the panel
// (panel_controls.h). The desktop's files (input_sim.c, panel_sim.c, leds_sim.c) know a board through the names below only.
// To simulate another board: its branch here and its entry in Get-SimBoard.
//
// The window draws the board's front at its proportions, in millimetres (sim_front_t): its case, its parts where they sit, the
// window of its screen, its holes and slots. A board with a front (SIM_FRONT) is drawn from it; one without is drawn from its
// table's places (hal/hal_input.h: px, py, in half key pitches) in a plain case, its screen at SIM_SCREEN_PLACE. Controls at the same
// place in the table are one part: an encoder or a pot with its push, a joystick's two axes and its push.
#include "hal/hal_input.h"

#if defined(SIM_BOARD_HWV1)
#include "boards/hwv1/hwv1_controls.h"
#define SIM_BOARD_NAME      "hwv1"
#define SIM_CONTROLS        kHwv1Controls
#define SIM_CONTROL_COUNT   HWV1_CONTROL_COUNT
#define SIM_TURN_KEYS_FIRST HWV1_POT_1, HWV1_POT_2      // the top centre and top right pots (pot 0, top left, comes third)
#define SIM_FRONT           NULL
#define SIM_SCREEN_PLACE    HWV1_SCREEN_PLACE
#elif defined(SIM_BOARD_HWV2)
#include "boards/hwv2/hwv2_controls.h"
#define SIM_BOARD_NAME      "hwv2"
#define SIM_CONTROLS        kHwv2Controls
#define SIM_CONTROL_COUNT   HWV2_CONTROL_COUNT
#define SIM_TURN_KEYS_FIRST HWV2_ENC_A, HWV2_ENC_B
#define SIM_FRONT           (&kSimFrontGrvMini)
#define SIM_SCREEN_PLACE    0, 0
#else
#include "boards/desktop/panel_controls.h"
#define SIM_BOARD_NAME      "panel"
#define SIM_CONTROLS        kPanelControls
#define SIM_CONTROL_COUNT   PANEL_CONTROL_COUNT
#define SIM_TURN_KEYS_FIRST PANEL_ENC_A, PANEL_ENC_B
#define SIM_FRONT           (&kSimFrontGrvMini)
#define SIM_SCREEN_PLACE    0, 0
#endif
// SIM_TURN_KEYS_FIRST: the turning parts that take the PC's first two key pairs ([ ] and ; '); the others follow in the table's
// order (input_sim.c). SIM_FRONT: the board's front (NULL: none, drawn from the table). SIM_SCREEN_PLACE: without a front, the top
// left corner of the screen's window on the table's grid (in half pitches).

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { PART_KEY, PART_BUTTON, PART_ENCODER, PART_ENDLESS, PART_KNOB, PART_JOYSTICK } sim_part_kind_t;

typedef struct {
    uint8_t kind;           // sim_part_kind_t
    uint8_t round;          // a button: round (else square, a key's shape)
    int16_t ctl;            // the control (a joystick: its X axis, the first axis of the table at that place)
    int16_t ctl2;           // a joystick: its Y axis (INPUT_NO_CONTROL: none)
    int16_t sw;             // the push: a button at the place of an encoder, a pot or a joystick (INPUT_NO_CONTROL: none)
    float   x, y;           // the centre, in mm from the top left of the drawing
    float   r;              // a round part's radius, a square one's half side (mm)
} sim_part_t;

// What the front shows besides the parts.
typedef enum {
    DECO_SLOT,              // a slot: a capsule from (x0, y0) to (x1, y1), w wide
    DECO_VU,                // the VU meter's light pipe, (x0, y0) its top, (x1, y1) its bottom, w wide: its LEDs lit by the sound (panel_sim.c)
    DECO_HOLES,             // a microphone's holes: centred on (x0, y0), w its radius
    DECO_FRAME,             // the recess around a group of keys: the rectangle (x0, y0) - (x1, y1), w its corners' radius
    DECO_SWITCH,            // the power button on the case's top edge: x0 - x1 its shell's width (y0 - y1: what it takes)
} sim_deco_kind_t;

typedef struct { uint8_t kind; float x0, y0, x1, y1, w; } sim_deco_t;

// A part's place on a front: the control it is (its name in the table), its centre, its size (0: its kind's) and, for a button, its shape.
typedef struct { const char *name; float x, y, r; uint8_t round; } sim_place_t;

// A board's front, in mm from the top left of the drawing.
typedef struct {
    float x, y, w, h, corner;               // the case
    float inset, face_corner;               // its top face: that far inside the case
    float sx, sy, sw, sh;                   // the window of the screen (sw 0: none)
    const sim_place_t *places;  int place_count;
    const sim_deco_t  *decos;   int deco_count;
} sim_front_t;

// GRV-mini (HWV2), from its front view (the user's CAD drawing, 2026-12-10); the desktop's panel has the same parts.
extern const sim_front_t kSimFrontGrvMini;

#define SIM_PARTS_MAX    96
#define SIM_HALF_PITCH   9.525f     // mm a unit of a table's px / py (a board drawn without a front)
#define SIM_SCREEN_MM    44.0f      // without a front: the width of the screen's pixels (mm)
#define SIM_GLASS_BORDER 1.0f       // the black border of the screen inside its window (mm)
#define SIM_STATUS_MM    10.0f      // under the case: the app's two status lines

typedef struct {
    sim_part_t  parts[SIM_PARTS_MAX];
    int         count;
    sim_front_t front;              // the case, the screen's window, the decorations
    float       width, height;      // the whole drawing (mm), the status lines included
} sim_panel_t;

// The parts of a board, in the table's order, at their places on `front`. Without a front (NULL): at the table's places, in a plain
// case, the screen's window at (screen_px, screen_py) half pitches for a screen of display_w x display_h pixels (display_w 0: no
// screen). A control the front does not place is put at its table place. Plain data in, no window: the host tests lay out every board.
void sim_panel_build(sim_panel_t *panel, const input_control_t *table, int count, const sim_front_t *front,
                     int screen_px, int screen_py, int display_w, int display_h);
// The box a part's body takes (mm).
void sim_part_box(const sim_part_t *part, float *left, float *top, float *right, float *bottom);
// Where a screen of display_w x display_h pixels shows in the panel's window (mm): as large as it fits inside its black border.
void sim_screen_area(const sim_panel_t *panel, int display_w, int display_h, float *x, float *y, float *w, float *h);

#ifdef __cplusplus
}
#endif
