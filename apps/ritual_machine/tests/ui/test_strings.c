// The Strings pages (ADR-059, 2026-12-13): STRINGS, VOICES, LOWPASS, ENVELOPE, one for each box of the voice on the map (VOICES: one for the four),
// the title going round them. VOICES is a table: the joystick goes from cell to cell, a push latches one (the user, 2026-11-29).
#include "ui_test.h"
#include "app/app_internal.h"
#include "core/patch.h"
#include "core/ui_screen.h"

#define LP_NODE  (NAV_OP0 + STR_BOX_LP)
#define ENV_NODE (NAV_OP0 + STR_BOX_ENV)

static void strings(int node) {
    ui_fresh();
    ui_set_type(SYNTH_STRINGS);
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, node, -1));
}
// The value the focus is on (as a macro would take it), -1: none; the one R(k + 1) drives.
static int focused_param(void) {
    macro_t t;
    return synth_ui_node_target(&ui_app.ui, &ui_app.rack, &t) && t.kind == MACRO_GLOBAL ? t.prm : -1;
}
static int r_param(int k) { macro_t t; return synth_ui_focus_target(&ui_app.ui, &ui_app.rack, k, &t) == 1 && t.kind == MACRO_GLOBAL ? t.prm : -1; }
static bool r_are(int a, int b, int c) { return r_param(0) == a && r_param(1) == b && r_param(2) == c; }
static const screen_def_t *on_screen(void) { return screen_shown(&ui_app.ui, &ui_app.rack, TAB_RACK); }

TEST(strings_title_goes_round_the_four_pages) {
    strings(NAV_VOICE);
    static const struct { int node; const char *title; } at[4] = {{NAV_VOICE, "STRINGS"}, {NAV_OP0, "VOICES"}, {LP_NODE, "LOWPASS"}, {ENV_NODE, "ENVELOPE"}};
    ui_app.ui.row = 2;                                                      // the title
    for (int k = 0; k <= 4; k++) {
        page_t p;
        ui_node_page_now(&p);
        CHECK_STR(p.title, at[k % 4].title);
        CHECK_EQ(ui_app.ui.map_at, at[k % 4].node + 1);
        CHECK(on_screen() == (k == 1 ? &scr_voices_screen : &scr_op_screen));
        app_draw_frame(&ui_app);
        CHECK_EQ(ui_app.ui.row, 2);
        if (k < 4) ev_tap(CTL_JOY_RIGHT);
    }
    ev_tap(CTL_JOY_LEFT);
    CHECK_EQ(ui_app.ui.map_at, ENV_NODE + 1);
    app_ui_event(&ui_app, UI_BACK);
    CHECK(ui_app.ui.map_at == 0 && ui_app.ui.row == ENV_NODE + 1);          // the map, on that box
}

// R1..R3: the box's three values, and the fourth one while the cursor is on it.
TEST(strings_pages_keep_the_boxes_knobs_and_lend_one_to_the_fourth_value) {
    strings(NAV_VOICE);
    CHECK(r_are(P_STR_DETUNE, P_STR_MIX, P_STR_LEVEL));
    ui_app.ui.row = 5 + 3;                                                  // PW
    CHECK_EQ(focused_param(), P_STR_PW);
    CHECK(r_are(P_STR_DETUNE, P_STR_MIX, P_STR_PW));
    strings(LP_NODE);
    CHECK(r_are(P_STR_LPCUT, P_STR_LPENV, P_STR_LPKEY));
    ui_app.ui.row = 5 + 4;                                                  // Vel
    CHECK(r_are(P_STR_LPCUT, P_STR_LPENV, P_STR_LPVEL));
    strings(ENV_NODE);
    CHECK(r_are(P_AMP_A, P_AMP_S, P_AMP_R));
    ui_app.ui.row = 5 + 1;                                                  // Dec
    CHECK(r_are(P_AMP_D, P_AMP_S, P_AMP_R));
}

// The envelope's picture: left / right a point, a push its value, again lets go.
TEST(strings_envelope_is_edited_on_its_picture) {
    strings(ENV_NODE);
    ui_app.ui.row = NODE_ENV_ROW;
    ui_app.ui.fm_pt = 0;
    ev_tap(CTL_JOY_RIGHT);
    CHECK_EQ(ui_app.ui.fm_pt, 1);
    CHECK_EQ(focused_param(), P_AMP_D);
    CHECK(r_are(P_AMP_D, P_AMP_S, P_AMP_R));
    const float dec = ui_app.params.amp_env.decay_ms;
    ev_tap(CTL_JOY_SW);
    CHECK(ui_app.ui.latched);
    app_draw_frame(&ui_app);
    ev_tap(CTL_JOY_RIGHT);
    CHECK(ui_app.params.amp_env.decay_ms > dec && ui_app.ui.fm_pt == 1);
    ev_tap(CTL_JOY_SW);
    CHECK(!ui_app.ui.latched);
    ev_tap(CTL_JOY_RIGHT);
    CHECK_EQ(ui_app.ui.fm_pt, 2);
    strings(NAV_VOICE);                                                     // (STRINGS' picture only shows: up from the first row is the title)
    ui_app.ui.row = 5;
    ev_tap(CTL_JOY_UP);
    CHECK_EQ(ui_app.ui.row, 2);
}

// Right goes along the line and wraps at its end (no edit); down a line, the node on show with it; push latches, then right steps the value;
// encoder B steps the focused one without a latch.
TEST(the_joystick_goes_through_the_voices_and_a_push_edits_a_cell) {
    strings(NAV_OP0);
    str_params_t *s = &ui_app.params.str;
    s->voices = 4;
    const str_params_t before = *s;
    static const int line1[5] = {P_STR_C1_PIT, P_STR_C1_DET, P_STR_C1_LP, P_STR_C1_LVL, P_STR_C1_PAN};
    for (int j = 0; j < 6; j++) { CHECK_EQ(focused_param(), line1[j % 5]); ev_tap(CTL_JOY_RIGHT); }
    ev_tap(CTL_JOY_LEFT); ev_tap(CTL_JOY_LEFT);
    CHECK_EQ(focused_param(), P_STR_C1_PAN);
    CHECK(r_are(P_STR_C1_PIT, P_STR_C1_DET, P_STR_C1_PAN));                 // the cursor on Pan: R3 takes it
    CHECK(!memcmp(s, &before, sizeof before));                              // moving edits nothing
    ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(focused_param(), P_STR_C2_PAN);
    CHECK_EQ(ui_app.ui.map_at, NAV_OP0 + 1 + 1);
    ev_tap(CTL_JOY_RIGHT); ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(focused_param(), P_STR_C3_PIT);
    CHECK(r_are(P_STR_C3_PIT, P_STR_C3_DET, P_STR_C3_LVL));
    ev_tap(CTL_JOY_SW);
    CHECK(ui_app.ui.latched);
    app_draw_frame(&ui_app);
    ev_tap(CTL_JOY_RIGHT);
    CHECK(s->cp_pit[2] == before.cp_pit[2] + 1 && s->cp_pit[1] == before.cp_pit[1] && s->cp_pit[3] == before.cp_pit[3]);
    ev_tap(CTL_JOY_SW);
    ev_turn(CTL_ENC_B, -1);
    CHECK(s->cp_pit[2] == before.cp_pit[2]);
    app_ui_event(&ui_app, UI_BACK);
    CHECK(ui_app.ui.map_at == 0 && ui_app.ui.row == NAV_OP0 + 2 + 1);       // the map, on the voice the cursor was on
}

TEST(a_free_line_of_voices_adds_the_next_one) {
    strings(NAV_OP0);
    str_params_t *s = &ui_app.params.str;
    CHECK_EQ(str_voices(s), 1);
    ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(focused_param(), -1);
    CHECK_EQ(ui_app.ui.map_at, NAV_OP0 + 2 + 1);
    app_draw_frame(&ui_app);
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(str_voices(s), 2);
    CHECK(focused_param() == P_STR_C2_PIT && ui_app.ui.map_at == NAV_OP0 + 1 + 1 && !ui_app.ui.latched);
    app_draw_frame(&ui_app);
}

// The table and the pages' last row inside the screen, whatever its height.
TEST(the_strings_pages_fit_the_screen) {
    strings(NAV_OP0);
    u8g2_t *g = ui_app.display;
    const int nodes[4] = {NAV_VOICE, NAV_OP0, LP_NODE, ENV_NODE};
    ui_app.params.str.voices = 4;
    for (int i = 0; i < 4; i++) {
        synth_ui_open_node(&ui_app.ui, &ui_app.rack, nodes[i], -1);
        for (int on = 0; on < 2; on++) { ui_app.params.str.lp_on = (uint8_t)on; synth_ui_draw(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, g); }
        gui_style_t st;
        const int w = u8g2_GetDisplayWidth(g), h = u8g2_GetDisplayHeight(g) - (ui_legend_shown(&ui_app.ui, &ui_app.rack, false) ? ui_legend_h(g) : 0);
        gui_style_init(&st, w, h);
        const gui_rect_t area = gui_inset(gui_rect(0, 0, w, h), st.margin);
        gui_rect_t rect[80];
        memset(rect, 0, sizeof rect);
        const screen_def_t *sc = on_screen();
        const ui_ctx_t c = {&ui_app.ui, &ui_app.rack, 0, &ui_app.params, &ui_app.seq};
        sc->layout(g, &st, &c, area, rect);
        ui_layout_boxes(g, &st, area, sc->el, sc->n, rect);
        page_t pg;
        ui_node_page_now(&pg);
        const int last = sc == &scr_voices_screen ? sc->n - 1 : 4 + pg.count - 1;
        CHECK(rect[last].h > 0 && rect[last].y + rect[last].h <= area.y + area.h);
        CHECK(rect[last].y + rect[last].h >= area.y + area.h - 8);            // (the picture takes what the rows leave)
    }
}

TEST(a_preset_keeps_the_voices_and_an_old_one_plays_one_voice_a_key) {
    strings(NAV_OP0);
    str_params_t *s = &ui_app.params.str;
    s->voices = 3; s->cp_pit[2] = 7; s->cp_det[3] = -40; s->cp_lp[1] = -2.5f; s->cp_lvl[2] = 65; s->cp_pan[1] = -35; s->cp_pit[0] = 12; s->mute = 2; s->lp_vel = 0.5f;
    static char txt[STORAGE_FILE_MAX];
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    const str_params_t was = *s;
    synth_params_default(&ui_app.params);
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK(s->voices == 3 && !memcmp(s->cp_pit, was.cp_pit, sizeof was.cp_pit) && !memcmp(s->cp_det, was.cp_det, sizeof was.cp_det) &&
          !memcmp(s->cp_lp, was.cp_lp, sizeof was.cp_lp) && !memcmp(s->cp_lvl, was.cp_lvl, sizeof was.cp_lvl) && !memcmp(s->cp_pan, was.cp_pan, sizeof was.cp_pan));
    CHECK(s->mute == 2 && s->lp_vel == 0.5f);
    char *m = strstr(txt, "\nmulti ");                                      // a file from before the voices: one a key
    CHECK(m != NULL);
    if (m) m[1] = '#';
    s->voices = 3;
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK(s->voices == 1);
}

// A sound saved while the voice had its own filter: an FL module after the voice at the same values, and what drove its Cut drives the module's.
TEST(an_old_strings_sound_opens_with_its_filter_as_a_module) {
    strings(NAV_VOICE);
    const int count = ui_app.rack.count;
    mapping_t *joy = &ui_app.ui.joy[0];
    joy->t = (macro_t){MACRO_GLOBAL, 0, P_STR_OLD_FCUT};
    joy->min = 0; joy->max = 1;
    static char txt[STORAGE_FILE_MAX], in[STORAGE_FILE_MAX];
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    char *line = strstr(txt, "\nstr ");
    CHECK(line != NULL);
    if (!line) return;
    *line = 0;
    const char *rest = strchr(line + 1, '\n');
    snprintf(in, sizeof in, "%s\nstr 0 1 1 %d 12 0.8 0.5 0.5 1500 2 0.5 2000 3%s", txt, FILT_LP, rest ? rest : "\n");   // the 13 values it had
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, in));
    CHECK_EQ(ui_app.rack.count, count + 1);
    int fl = -1;
    for (int k = 0; k < ui_app.rack.count; k++) if (ui_app.rack.slot[k].type == MOD_FILTER && ui_app.rack.slot[k].v[MP_FL_CUT] == 2000) fl = k;
    CHECK(fl >= 0);
    if (fl < 0) return;
    CHECK(ui_app.rack.slot[fl].v[MP_FL_TYPE] == FILT_LP && ui_app.rack.slot[fl].v[MP_FL_RES] == 3);
    CHECK(joy->t.kind == MACRO_MODULE && joy->t.id == ui_app.rack.slot[fl].id && joy->t.prm == MP_FL_CUT);
    nav_graph_t g;
    nav_build(&g, &ui_app.rack);
    bool first = false;
    for (int e = 0; e < g.n_edges; e++) first |= g.edge[e].from == NAV_VOICE && g.edge[e].to == fl;
    CHECK(first);                                                           // right after the voice
}

// A jump slot on a voice's line opens VOICES on it again; an old one on STR TONE opens STRINGS.
TEST(a_jump_slot_comes_back_to_a_voices_line) {
    strings(NAV_OP0);
    ui_app.params.str.voices = 4;
    ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_RIGHT);
    CHECK_EQ(focused_param(), P_STR_C3_DET);
    synth_ui_jump_save(&ui_app.ui, &ui_app.rack, 0);
    synth_ui_go_home(&ui_app.ui, &ui_app.rack);
    ui_app.ui.map_at = 0;
    synth_ui_jump_resolve(&ui_app.ui, &ui_app.rack);
    app_ui_event(&ui_app, UI_JUMP_1);
    CHECK_EQ(focused_param(), P_STR_C3_DET);
    CHECK_EQ(ui_app.ui.map_at, NAV_OP0 + 2 + 1);
    ui_app.ui.jump[0].def = 6;                                              // (GP_STR_TONE's number)
    synth_ui_jump_resolve(&ui_app.ui, &ui_app.rack);
    app_ui_event(&ui_app, UI_JUMP_1);
    CHECK_EQ(ui_app.ui.map_at, NAV_VOICE + 1);
}
