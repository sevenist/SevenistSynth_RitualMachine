// A board's control table as the parts of the simulator's drawing, on the board's front (sim_board.h). No SDL here.
#include "boards/desktop/sim_board.h"
#include <string.h>

/* ---------------- GRV-mini (HWV2) ----------------
 * From the user's front view of the case (CAD, 2026-12-10; 11.4 px a mm on that drawing), with the changes the user asked for: the
 * screen half as large again as the board's (44 x 55 mm of pixels), the keys and K1..K4 5 mm to the left, the microphone, R1..R3,
 * the joystick and B1..B3 lower, the lanyard's hole left out; then (the user, the same day) the screen as far from the keys as
 * from the case's edge and its top, the right side's parts moved left with it, B1..B3 without their collar. 181 x 153 mm. */

#define GRV_COL(c)  (52.9f + 19.05f * (float)(c))
#define GRV_ROW(r)  ((r) == 0 ? 59.3f : 81.6f + 19.05f * (float)((r) - 1))
#define GRV_KEY(r, c) {"KEY " #r "." #c, GRV_COL(c), GRV_ROW(r), 0.0f, 0}
#define GRV_KEYS(r)   GRV_KEY(r, 0), GRV_KEY(r, 1), GRV_KEY(r, 2), GRV_KEY(r, 3)

static const sim_place_t kGrvPlaces[] = {
    {"VOLUME", 27.2f, 22.1f, 0.0f, 0},
    {"ENC A",  25.4f, 81.6f, 0.0f, 0},
    {"ENC B",  25.4f, 110.7f, 0.0f, 0},
    {"PLAY",   25.4f, 138.8f, 7.9f, 0},
    GRV_KEYS(0), GRV_KEYS(1), GRV_KEYS(2), GRV_KEYS(3), GRV_KEYS(4),
    {"K1", GRV_COL(0), 22.1f, 0.0f, 0}, {"K2", GRV_COL(1), 36.2f, 0.0f, 0},     // K2 and K4 lower, as on the PCB
    {"K3", GRV_COL(2), 22.1f, 0.0f, 0}, {"K4", GRV_COL(3), 36.2f, 0.0f, 0},
    {"R1", 132.45f, 99.0f, 0.0f, 0}, {"R2", 148.45f, 85.5f, 0.0f, 0}, {"R3", 164.45f, 99.0f, 0.0f, 0},
    {"JOY X", 148.45f, 118.0f, 0.0f, 0},                                        // under the screen's middle
    {"B1", 135.65f, 142.5f, 4.4f, 1}, {"B2", 148.45f, 142.5f, 4.4f, 1}, {"B3", 161.25f, 142.5f, 4.4f, 1},   // (their caps: no collar)
};

static const sim_deco_t kGrvDecos[] = {
    {DECO_FRAME, 42.5f, 48.9f, 120.45f, 69.7f, 1.6f},                           // the function row's recess
    {DECO_FRAME, 42.5f, 71.2f, 120.45f, 149.15f, 1.6f},                         // the 4 x 4's
    {DECO_SLOT, 12.7f, 17.5f, 12.7f, 57.5f, 3.0f},                              // the VU meter's light pipe
    {DECO_SLOT, 23.0f, 50.7f, 34.0f, 55.3f, 2.1f},                              // the speaker's slots
    {DECO_SLOT, 23.0f, 54.6f, 34.0f, 59.2f, 2.1f},
    {DECO_SLOT, 23.0f, 58.5f, 34.0f, 63.1f, 2.1f},
    {DECO_HOLES, 132.85f, 83.0f, 0.0f, 0.0f, 5.5f},                              // the microphone, under the screen's bottom left
    {DECO_SWITCH, 154.6f, 0.2f, 168.6f, 7.1f, 0.0f},                            // the power button, on the top edge
};

const sim_front_t kSimFrontGrvMini = {
    0.0f, 3.7f, 181.0f, 153.3f, 12.3f,
    4.6f, 7.9f,
    125.45f, 13.3f, 46.0f, 57.0f,                                               // 5 mm from the keys' recess, the face's edge and its top
    kGrvPlaces, (int)(sizeof kGrvPlaces / sizeof kGrvPlaces[0]),
    kGrvDecos, (int)(sizeof kGrvDecos / sizeof kGrvDecos[0]),
};

/* ---------------- the parts ---------------- */

static bool same_place(const input_control_t *a, const input_control_t *b) { return a->px == b->px && a->py == b->py; }

static bool carries_a_push(uint8_t kind) { return kind == CK_ENCODER || kind == CK_ENDLESS || kind == CK_KNOB || kind == CK_AXIS; }

// The button at the place of control `i` (its push), or the first control with a push at the place of button `i`.
static int at_place(const input_control_t *table, int count, int i, bool want_button) {
    for (int k = 0; k < count; k++) {
        if (k == i || !same_place(&table[k], &table[i])) continue;
        if (want_button ? table[k].kind == CK_BUTTON : carries_a_push(table[k].kind)) return k;
    }
    return INPUT_NO_CONTROL;
}

// A kind's size (mm): a key's cap, a button's, an encoder's knob, a pot's, a joystick's hole.
static float kind_size(sim_part_kind_t kind) {
    switch (kind) {
        case PART_KEY:      return 9.0f;
        case PART_BUTTON:   return 7.0f;
        case PART_ENCODER:  return 9.4f;
        case PART_ENDLESS:  return 7.0f;
        case PART_KNOB:     return 3.8f;
        case PART_JOYSTICK: return 15.4f;
    }
    return 5.0f;
}

static const sim_place_t *place_of(const sim_front_t *front, const char *name) {
    for (int i = 0; front && i < front->place_count; i++)
        if (!strcmp(front->places[i].name, name)) return &front->places[i];
    return NULL;
}

static void add(sim_panel_t *panel, sim_part_kind_t kind, const input_control_t *table, int ctl, int sw, const sim_front_t *front) {
    if (panel->count >= SIM_PARTS_MAX) return;
    const sim_place_t *at = place_of(front, table[ctl].name);
    sim_part_t *p = &panel->parts[panel->count++];
    *p = (sim_part_t){(uint8_t)kind, 0, (int16_t)ctl, INPUT_NO_CONTROL, (int16_t)sw, 0.0f, 0.0f, kind_size(kind)};
    if (at) {
        p->x = at->x; p->y = at->y;
        if (at->r > 0.0f) p->r = at->r;
        p->round = at->round;
    } else {
        p->x = (float)table[ctl].px * SIM_HALF_PITCH;
        p->y = (float)table[ctl].py * SIM_HALF_PITCH;
    }
}

void sim_part_box(const sim_part_t *p, float *left, float *top, float *right, float *bottom) {
    *left = p->x - p->r; *right = p->x + p->r;
    *top = p->y - p->r;  *bottom = p->y + p->r;
}

void sim_screen_area(const sim_panel_t *panel, int display_w, int display_h, float *x, float *y, float *w, float *h) {
    const sim_front_t *f = &panel->front;
    *x = *y = *w = *h = 0.0f;
    if (f->sw <= 0.0f || display_w <= 0 || display_h <= 0) return;
    const float aw = f->sw - 2.0f * SIM_GLASS_BORDER, ah = f->sh - 2.0f * SIM_GLASS_BORDER;
    const float kw = aw / (float)display_w, kh = ah / (float)display_h, k = kw < kh ? kw : kh;
    *w = (float)display_w * k;
    *h = (float)display_h * k;
    *x = f->sx + (f->sw - *w) / 2.0f;
    *y = f->sy + (f->sh - *h) / 2.0f;
}

void sim_panel_build(sim_panel_t *panel, const input_control_t *table, int count, const sim_front_t *front,
                     int screen_px, int screen_py, int display_w, int display_h) {
    memset(panel, 0, sizeof *panel);
    for (int i = 0; table && i < count; i++) {
        const int push = at_place(table, count, i, true);
        switch (table[i].kind) {
            case CK_KEY:     add(panel, PART_KEY, table, i, INPUT_NO_CONTROL, front); break;
            case CK_BUTTON:  if (at_place(table, count, i, false) == INPUT_NO_CONTROL) add(panel, PART_BUTTON, table, i, INPUT_NO_CONTROL, front); break;
            case CK_ENCODER: add(panel, PART_ENCODER, table, i, push, front); break;
            case CK_ENDLESS: add(panel, PART_ENDLESS, table, i, push, front); break;
            case CK_KNOB:    add(panel, PART_KNOB, table, i, push, front); break;
            case CK_AXIS: {
                sim_part_t *stick = NULL;                                     // the second axis at a place joins the first one's joystick
                for (int k = 0; k < panel->count && !stick; k++) {
                    sim_part_t *p = &panel->parts[k];
                    if (p->kind == PART_JOYSTICK && p->ctl2 == INPUT_NO_CONTROL && same_place(&table[p->ctl], &table[i])) stick = p;
                }
                if (stick) stick->ctl2 = (int16_t)i;
                else add(panel, PART_JOYSTICK, table, i, push, front);
                break;
            }
            default: break;
        }
    }
    if (front) {
        panel->front = *front;
    } else {                                                                  // a plain case around the parts and the screen's window
        sim_front_t *f = &panel->front;
        float l = 0.0f, t = 0.0f, r = 0.0f, b = 0.0f;
        bool any = false;
        if (display_w > 0 && display_h > 0) {
            f->sw = SIM_SCREEN_MM + 2.0f * SIM_GLASS_BORDER;
            f->sh = SIM_SCREEN_MM * (float)display_h / (float)display_w + 2.0f * SIM_GLASS_BORDER;
            f->sx = (float)screen_px * SIM_HALF_PITCH;
            f->sy = (float)screen_py * SIM_HALF_PITCH;
            l = f->sx; t = f->sy; r = f->sx + f->sw; b = f->sy + f->sh; any = true;
        }
        for (int i = 0; i < panel->count; i++) {
            float pl, pt, pr, pb;
            sim_part_box(&panel->parts[i], &pl, &pt, &pr, &pb);
            if (!any || pl < l) l = pl;
            if (!any || pt < t) t = pt;
            if (!any || pr > r) r = pr;
            if (!any || pb > b) b = pb;
            any = true;
        }
        const float margin = 10.0f, dx = margin - l, dy = margin - t;
        for (int i = 0; i < panel->count; i++) { panel->parts[i].x += dx; panel->parts[i].y += dy; }
        f->sx += dx; f->sy += dy;
        f->x = 0.0f; f->y = 0.0f;
        f->w = r - l + 2.0f * margin;
        f->h = b - t + 2.0f * margin;
        f->corner = 8.0f; f->inset = 4.0f; f->face_corner = 5.0f;
    }
    panel->width = panel->front.x + panel->front.w;
    panel->height = panel->front.y + panel->front.h + SIM_STATUS_MM;
}
