// The OUT's page on the map (ADR-093): the song's backtrack, the sample that plays along with the sequencer. A push on the OUT, Edit.
//   the picture   a tape: its reels turn while it plays, the sample's shape between them; under it its own tempo and the speed it
//                 plays at now (it follows the sequencer's tempo, its pitch with it)
//   File          a push: the sample browser. The new file comes in heard, as long as the machine's tempo suggests
//   Play          On / Off: a push, or left / right
//   Lvl           its level beside the sound
//   Length        how many bars the loop is: twice as many, twice as fast
//   Start, End    the part of the file that is the loop; Snap: where the two go, Off / Attack / Zero (a zero crossing). On these three
//                 the picture is the sample, as wide as the page
//   Fit           Beat / Tonal: left / right (which stretch: drums, or chords and pads). A push: a new version of the sample that lasts its
//                 Length at the machine's tempo, its pitch kept (app/app_fit.c)
//   Overdub       a push: one pass of the loop is recorded with what is played over it, from the loop's next start, and becomes the backtrack
//                 (a new version of the sample: app/app_overdub.c). A push meanwhile gives it up
//   Undo          a push: the last overdub, Fit or edit off, the one before is the backtrack again
//   Edit sample   the pads' EDIT page on its sample (app/app_track.c app_track_edit_open): crop, fades, pitch .., its versions
//   Remove        the song has no backtrack any more; the sample stays in the library
// Back: the map, the cursor on the OUT. The page is a screen of its own: the OUT is no module and has no values of the sound.
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include "core/nav_graph.h"
#include <stdio.h>
#include <string.h>

enum { O_TITLE, O_PIC, O_FILE, O_PLAY, O_LEVEL, O_LENGTH, O_START, O_END, O_SNAP, O_FIT, O_DUB, O_UNDO, O_EDIT, O_REMOVE, O_COUNT };
#define LEVEL_STEP 2

bool synth_ui_out_page(const synth_ui_t *ui, const rack_t *rack) { return ui->track && !rack->fx; }   // (the Pads' effects: another OUT)

static backtrack_t *track(const ui_ctx_t *c) { return c->ui->track; }
static bool loaded(const ui_ctx_t *c) { return track(c)->file[0] != 0; }
static bool settled(const ui_ctx_t *c) { return loaded(c) && !c->ui->track_dub; }     // (an overdub: what it records must not change)
static bool can_file(const ui_ctx_t *c) { return !c->ui->track_dub; }
static bool can_undo(const ui_ctx_t *c) { return settled(c) && (c->ui->track_layers || c->ui->track_fit); }
static bool can_fit(const ui_ctx_t *c) { return loaded(c) && (!c->ui->track_dub || c->ui->track_dub == TRACK_DUB_FIT); }
static bool can_dub(const ui_ctx_t *c) { return loaded(c) && c->ui->track_dub != TRACK_DUB_FIT; }
static bool sample(const ui_ctx_t *c, audio_sample_info_t *in) {
    const int index = loaded(c) ? audio_sample_find(track(c)->file) : -1;
    return index >= 0 && audio_sample_info(index, in) && in->frames > 0 && !in->pending;
}

// Its loop as a pad's trim: the pads' points, their snaps and their picture work on that.
static pad_t as_pad(const ui_ctx_t *c) {
    pad_t p;
    pad_default(&p);
    snprintf(p.file, sizeof p.file, "%s", track(c)->file);
    p.start = track(c)->start;
    p.end = track(c)->end;
    p.snap = c->ui->track_snap;
    p.tail_ms = 0;                                                              // (a loop rings past nothing)
    return p;
}

static void title_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)focused; (void)latched;
    scr_node_title(g, c, r, "OUT", "backtrack", UC_OUT);
}

static void pic_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)focused; (void)latched;
    if (r.h < 12) return;
    const backtrack_t *t = track(c);
    audio_sample_info_t in;
    const bool have = sample(c, &in), on = loaded(c) && !t->off;
    if (ui_colour(g)) ui_fill(g, r.x, r.y, r.w, r.h, UC_PANEL); else u8g2_DrawFrame(g, r.x, r.y, r.w, r.h);
    u8g2_SetClipWindow(g, r.x, r.y, r.x + r.w, r.y + r.h);
    const uint8_t *font = g->font;
    u8g2_SetFont(g, u8g2_font_4x6_tr);
    int rad = (r.h - 13) / 2;
    if (rad > 14) rad = 14;
    const int at = c->ui->row - 1;
    if (have && in.frames >= 4 && at >= O_START && at <= O_SNAP) {              // the points are set: the sample, wide
        const pad_t p = as_pad(c);
        pads_ui_overview(g, gui_rect(r.x + 2, r.y + 1, r.w - 4, r.h - 10), &p, &in);
    } else if (rad >= 4) {
        const int cy = r.y + 3 + rad, lx = r.x + 5 + rad, rx = r.x + r.w - 6 - rad;
        const int frame = c->ui->run_anim != GUI_ANIM_INVALID && on ? gui_anim_frame(c->ui->run_anim) : 0;
        const uw_reel_t look = !loaded(c) ? UW_REEL_EMPTY : on ? UW_REEL_ON : UW_REEL_OFF;
        const int x0 = lx + rad + 4, w = rx - rad - 4 - x0;
        ui_ink(g, on ? UC_OUT : UC_DIM);
        u8g2_DrawHLine(g, lx, cy + rad, rx - lx + 1);                          // the tape, from reel to reel
        if (have)
            for (int x = 0; x < w; x++) {
                uint32_t s0;
                const uint32_t n = backtrack_part(t, in.frames, &s0);           // (what loops)
                const int p = in.peaks[(s0 + (uint64_t)n * x / w) * AUDIO_PEAKS / in.frames] * (rad - 3) / 255;
                u8g2_DrawVLine(g, x0 + x, cy - 1 - p, 2 * p + 1);
            }
        ui_ink(g, UC_TEXT);
        uw_reel(g, lx, cy, rad, look, UC_OUT, frame);
        uw_reel(g, rx, cy, rad, look, UC_OUT, frame);
    }
    char text[40] = "push File for a loop";
    if (loaded(c)) {
        const float own = have ? backtrack_own(t, in.frames, in.rate) : (float)t->bpm;
        const int now = c->seq ? c->seq->bpm : 0;
        const float speed = own > 0 && now > 0 ? (float)now / own : 1.0f;
        if (speed > BACKTRACK_SPEED_MAX || speed < 1.0f / BACKTRACK_SPEED_MAX) snprintf(text, sizeof text, "too far from %d BPM: silent", now);
        else if (have) snprintf(text, sizeof text, "%.1f BPM, speed x%.2f", (double)own, (double)speed);
        else snprintf(text, sizeof text, "sample not loaded");
    }
    uw_text(g, r.x + (r.w - u8g2_GetStrWidth(g, text)) / 2, r.y + r.h - 3, text, loaded(c) ? UC_TEXT : UC_DIM);
    u8g2_SetFont(g, font);
    u8g2_SetMaxClipWindow(g);
}

static void row_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    const backtrack_t *t = track(c);
    static const char *const label[O_COUNT] = {[O_FILE] = "File", [O_PLAY] = "Play", [O_LEVEL] = "Lvl", [O_LENGTH] = "Length", [O_START] = "Start", [O_END] = "End", [O_SNAP] = "Snap", [O_FIT] = "Fit", [O_DUB] = "Overdub", [O_UNDO] = "Undo"};
    char v[PAD_NAME_MAX] = "--";
    float frac = -1;
    if (c->arg == O_FILE) snprintf(v, sizeof v, "%s", loaded(c) ? pad_file_base(t->file) : "none");
    else if (loaded(c)) switch (c->arg) {
        case O_PLAY: snprintf(v, sizeof v, "%s", t->off ? "Off" : "On"); break;
        case O_LEVEL: snprintf(v, sizeof v, "%d%%", t->level); frac = (float)t->level / 100.0f; break;
        case O_LENGTH: backtrack_length_text(t->ticks, v, sizeof v); break;
        case O_START: case O_END: {
            const pad_t p = as_pad(c);
            audio_sample_info_t in;
            if (sample(c, &in)) {
                pad_param_format(&p, c->arg == O_START ? PADP_START : PADP_END, in.frames, in.rate, v, sizeof v);
                frac = (float)(c->arg == O_START ? p.start : pad_end(&p, in.frames)) / (float)in.frames;
            }
        } break;
        case O_SNAP: snprintf(v, sizeof v, "%s", c->ui->track_snap == PAD_SNAP_ATTACK ? "Attack" : c->ui->track_snap == PAD_SNAP_ZERO ? "Zero" : "Off"); break;
        case O_FIT:
            if (c->ui->track_dub == TRACK_DUB_FIT) { snprintf(v, sizeof v, "making %d%%", c->ui->track_dub_pct); frac = (float)c->ui->track_dub_pct / 100.0f; }
            else snprintf(v, sizeof v, "%s to %d", c->ui->track_tonal ? "Tonal" : "Beat", c->seq ? c->seq->bpm : 0);
            break;
        case O_DUB:
            if (c->ui->track_dub == TRACK_DUB_REC) { snprintf(v, sizeof v, "rec %d%%", c->ui->track_dub_pct); frac = (float)c->ui->track_dub_pct / 100.0f; }
            else snprintf(v, sizeof v, "%s", c->ui->track_dub == TRACK_DUB_WAIT ? "at the start" : c->ui->track_dub == TRACK_DUB_SAVE ? "saving" : "one pass");
            break;
        case O_UNDO: if (c->ui->track_fit) snprintf(v, sizeof v, c->ui->track_fit == 3 ? "the edit" : "the Fit"); else if (c->ui->track_layers) snprintf(v, sizeof v, "%d layer%s", c->ui->track_layers, c->ui->track_layers > 1 ? "s" : ""); break;
    }
    uw_value_row(g, st, r, label[c->arg], v, frac, UC_OUT, latched ? GUI_LATCHED : focused ? GUI_FOCUSED : GUI_PLAIN, false, 0, -1);
}

static bool file_adjust(const ui_ctx_t *c, int dir) { if (!dir) c->ui->br_req = BROWSE_TRACK; return false; }    // (the app opens the browser)

static bool play_adjust(const ui_ctx_t *c, int dir) {
    track(c)->off = dir ? dir < 0 : !track(c)->off;
    return false;                                                              // (the app sees what changed: app_track_step)
}

static bool level_adjust(const ui_ctx_t *c, int dir) {
    if (!dir) { c->ui->latched = !c->ui->latched; return false; }
    const int v = track(c)->level + dir * LEVEL_STEP;
    track(c)->level = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
    return false;
}

static bool length_adjust(const ui_ctx_t *c, int dir) {
    if (!dir) { c->ui->latched = !c->ui->latched; return false; }
    backtrack_t *t = track(c);
    backtrack_step_length(t, dir);
    audio_sample_info_t in;
    if (sample(c, &in)) t->bpm = (uint16_t)(backtrack_own(t, in.frames, in.rate) + 0.5f);
    return false;
}

static bool point_adjust(const ui_ctx_t *c, int dir) {
    if (!dir) { c->ui->latched = !c->ui->latched; return false; }
    backtrack_t *t = track(c);
    pad_t p = as_pad(c);
    audio_sample_info_t in;
    if (!sample(c, &in) || !pads_ui_trim_of(c->ui, &p, c->arg == O_START ? PADP_START : PADP_END, dir, 0.0f)) return false;
    backtrack_set_part(t, p.start, p.end, in.frames, in.rate, backtrack_own(t, in.frames, in.rate), c->seq ? c->seq->bpm : 0);
    return false;
}

static bool snap_adjust(const ui_ctx_t *c, int dir) {
    static const uint8_t snap[3] = {PAD_SNAP_OFF, PAD_SNAP_ATTACK, PAD_SNAP_ZERO};
    int i = c->ui->track_snap == PAD_SNAP_ATTACK ? 1 : c->ui->track_snap == PAD_SNAP_ZERO ? 2 : 0;
    i = (i + (dir < 0 ? 2 : 1)) % 3;                                            // (a push: the next)
    c->ui->track_snap = snap[i];
    return false;
}

static bool fit_adjust(const ui_ctx_t *c, int dir) {
    if (c->ui->track_dub) return false;
    if (dir) c->ui->track_tonal = dir > 0; else c->ui->track_req = TRACK_REQ_FIT;
    return false;
}
static bool dub_adjust(const ui_ctx_t *c, int dir) { if (!dir) c->ui->track_req = TRACK_REQ_DUB; return false; }      // (the app does both)
static bool undo_adjust(const ui_ctx_t *c, int dir) { if (!dir) c->ui->track_req = TRACK_REQ_UNDO; return false; }

static void edit_activate(const ui_ctx_t *c) { c->ui->smp_edit_req = SMP_ED_TRACK; }

static void remove_activate(const ui_ctx_t *c) {
    backtrack_clear(track(c));
    c->ui->row = O_FILE + 1;
}

static bool out_back(const ui_ctx_t *c) {
    c->ui->row = c->ui->map_at;                                                // the map, its cursor on the OUT (element node + 1)
    c->ui->map_at = 0;
    c->ui->latched = false;
    return true;
}

#define ROW_NEXT  {PL_BELOW, 0, {0, UN_PX, 0}, {1, UN_PX, 0}, {0, UN_SAME, 0}, {0, UN_SAME, 0}}
#define ROW(i, adjust, on) [i] = {"", EL_VALUE, i, 0, 1, NULL, adjust, NULL, row_draw, on, NULL, i, EF_SCROLL | EF_PUSH, ROW_NEXT}
static const el_def_t elements[O_COUNT] = {
    [O_TITLE] = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, title_draw, NULL, NULL, 0, EF_STATIC | EF_HEAD,
                 {PL_IN, 0, {0, UN_PX, 0}, {0, UN_PX, 0}, {100, UN_PCT, 0}, {1, UN_ROW, 3}}},
    [O_PIC]   = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, pic_draw, NULL, NULL, 0, EF_STATIC,
                 {PL_BELOW, 0, {0, UN_PX, 0}, {2, UN_PX, 0}, {0, UN_SAME, 0}, {30, UN_PCT, 0}}},
    [O_FILE]  = {"", EL_VALUE, O_FILE, 0, 1, NULL, file_adjust, NULL, row_draw, can_file, NULL, O_FILE, EF_SCROLL | EF_PUSH,
                 {PL_BELOW, 0, {0, UN_PX, 0}, {2, UN_PX, 0}, {0, UN_SAME, 0}, {1, UN_ROW, 3}}},
    ROW(O_PLAY, play_adjust, settled), ROW(O_LEVEL, level_adjust, loaded), ROW(O_LENGTH, length_adjust, settled),
    ROW(O_START, point_adjust, settled), ROW(O_END, point_adjust, settled), ROW(O_SNAP, snap_adjust, settled),
    ROW(O_FIT, fit_adjust, can_fit), ROW(O_DUB, dub_adjust, can_dub), ROW(O_UNDO, undo_adjust, can_undo),
    [O_EDIT] = {"Edit sample", EL_BUTTON, O_EDIT, 0, 1, NULL, NULL, edit_activate, NULL, settled, NULL, 0, EF_SCROLL | EF_HIDE_WHEN_DISABLED, ROW_NEXT},
    [O_REMOVE] = {"Remove", EL_BUTTON, O_REMOVE, 0, 1, NULL, NULL, remove_activate, NULL, settled, NULL, 0, EF_SCROLL | EF_HIDE_WHEN_DISABLED, ROW_NEXT},
};

const screen_def_t scr_out_screen = {elements, O_COUNT, true, true, NULL, out_back, NULL, NULL, NULL, true};
const int scr_out_first_row = O_FILE + 1;
