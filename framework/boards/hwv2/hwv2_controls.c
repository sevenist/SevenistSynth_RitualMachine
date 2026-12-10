// The control table of HWV2 (hwv2_controls.h). The order is the ids' order. The panel places (px, py) are the parts' centres on the PCB
// (GRV-mini.kicad_pcb, read 2026-12-10), rounded to half key pitches from 131.4 / 89.0 mm; the simulator panel's are the same
// (panel_controls.c). The knob legend lays its cells out like K1..K4 (ui_legend.c): those four stay on one row here. The desktop draws
// the board from the case's front view instead, in mm (boards/desktop/sim_board.c).
#include "boards/hwv2/hwv2_controls.h"

#define KEY(row, col)  {"KEY " #row "." #col, CK_KEY, row, col, 5 + (col) * 2, 4 + (row) * 2, 1}
#define ROW(r)         KEY(r, 0), KEY(r, 1), KEY(r, 2), KEY(r, 3)
#define PART(name, kind, px, py) {name, kind, 0, 0, px, py, 0}
#define LIT(name, kind, px, py)  {name, kind, 0, 0, px, py, 1}      // with an LED under it

const input_control_t kHwv2Controls[HWV2_CONTROL_COUNT] = {
    LIT("VOLUME",    CK_KNOB,    2, 0),
    PART("ENC A",    CK_ENCODER, 2, 6),  PART("ENC A SW", CK_BUTTON, 2, 6),     // (the LED beside it, 11 in the chain, is off for now: the user, 2026-11-04)
    PART("ENC B",    CK_ENCODER, 2, 9),  PART("ENC B SW", CK_BUTTON, 2, 9),
    PART("PLAY",     CK_BUTTON,  2, 12),
    ROW(0), ROW(1), ROW(2), ROW(3), ROW(4),
    LIT("K1",        CK_KNOB,    5, 0),  LIT("K2", CK_KNOB, 7, 0),   LIT("K3", CK_KNOB, 9, 0),   LIT("K4", CK_KNOB, 11, 0),     // (K2, K4: 1.5 lower on the PCB; one row here, as the legend lays them out)
    LIT("R1",        CK_KNOB,   13, 7),  LIT("R2", CK_KNOB, 15, 5),  LIT("R3", CK_KNOB, 17, 7),
    PART("JOY X",    CK_AXIS,   15, 8),  PART("JOY Y", CK_AXIS, 15, 8),  PART("JOY PUSH", CK_BUTTON, 15, 8),
    PART("B1",       CK_BUTTON, 13, 12), PART("B2", CK_BUTTON, 15, 12),  PART("B3", CK_BUTTON, 17, 12),
};
