// The control table of the desktop's own board (panel_controls.h). The order is the ids' order. Panel places (px, py) are the centres
// of the parts in half key pitches, HWV2's (its PCB); the window draws the panel as HWV2's case (sim_board.c). An encoder's push and
// the joystick's push sit at the place of their part.
#include "boards/desktop/panel_controls.h"

#define KEY(row, col)  {"KEY " #row "." #col, CK_KEY, row, col, 5 + (col) * 2, 4 + (row) * 2, 1}
#define ROW(r)         KEY(r, 0), KEY(r, 1), KEY(r, 2), KEY(r, 3)
#define PART(name, kind, px, py) {name, kind, 0, 0, px, py, 0}
#define LIT(name, kind, px, py)  {name, kind, 0, 0, px, py, 1}      // with an LED under it (the next prototype: every pot and encoder A; ADR-045)

const input_control_t kPanelControls[PANEL_CONTROL_COUNT] = {
    LIT("VOLUME",    CK_KNOB,    2, 0),
    LIT("ENC A",     CK_ENCODER, 2, 6),  PART("ENC A SW", CK_BUTTON, 2, 6),
    PART("ENC B",    CK_ENCODER, 2, 9),  PART("ENC B SW", CK_BUTTON, 2, 9),
    PART("PLAY",     CK_BUTTON,  2, 12),
    ROW(0), ROW(1), ROW(2), ROW(3), ROW(4),
    LIT("K1",        CK_KNOB,    5, 0),  LIT("K2", CK_KNOB, 7, 0),   LIT("K3", CK_KNOB, 9, 0),   LIT("K4", CK_KNOB, 11, 0),     // (K2, K4: 1.5 lower on the PCB; one row here, as the legend lays them out)
    LIT("R1",        CK_KNOB,   13, 7),  LIT("R2", CK_KNOB, 15, 5),  LIT("R3", CK_KNOB, 17, 7),
    PART("JOY X",    CK_AXIS,   15, 8),  PART("JOY Y", CK_AXIS, 15, 8),  PART("JOY PUSH", CK_BUTTON, 15, 8),
    PART("B1",       CK_BUTTON, 13, 12), PART("B2", CK_BUTTON, 15, 12),  PART("B3", CK_BUTTON, 17, 12),
};
