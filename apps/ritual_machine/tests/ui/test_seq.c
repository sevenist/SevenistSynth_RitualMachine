// The step sequencer's model and pages (core/seq.h, the SEQUENCER and SEQ SETUP pages): step values, chords, long patterns, what the
// application hands to the engine's sequencer (core/audio.h audio_seq_set; ADR-042), and the pattern in the working state's file.
#include "ui_test.h"
#include "core/patch.h"
#include "core/card_layout.h"

extern seq_t ui_stub_seq;                    // tools/host/ui_stubs.c: the pattern the app handed over last, the step the "engine" plays
extern int ui_stub_seq_pos, ui_stub_clock_run, ui_stub_clock_bpm;

static bool open_page(const char *title) {
    char t[24];
    for (int p = 0; p < ui_app.ui.page_count; p++) {
        ui_app.ui.in_rack = false; ui_app.ui.page = p;
        ui_page_title(t, sizeof t);
        if (!strcmp(t, title)) { ui_app.ui.row = 0; ev_idle(1); return true; }
    }
    return false;
}

static void row_turn(int row, int detents) { ui_app.ui.row = row; ev_turn(CTL_ENC_B, detents); }

// A value of the selected step, on its page (the step's menu: Edit), with encoder B.
static void field_turn(seq_field_t field, int detents) {
    ui_app.ui.row = SEQ_ROW_PIC; ui_app.ui.seq_open = SEQ_EDIT; ui_app.ui.seq_item = (uint8_t)field;
    ev_turn(CTL_ENC_B, detents);
    ui_app.ui.seq_open = SEQ_WALK;
}
// An option of the step's pie, run: the push that opens it, then the push on the option.
static void menu(int which) {
    ui_app.ui.row = SEQ_ROW_PIC; ui_app.ui.seq_open = SEQ_WALK;
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_MENU);
    for (int more = 0; more < 2; more++) {
        uint8_t slot[PIE_SLOTS];
        seq_menu_pie(&ui_app.seq, more, slot);
        for (int k = 0; k < PIE_SLOTS; k++)
            if (slot[k] == which) { ui_app.ui.pie_more = (uint8_t)more; ui_app.ui.seq_item = (uint8_t)k; ev_tap(CTL_JOY_SW); return; }
    }
    CHECK(0);
}

static void joy(control_id_t c, int times) {                             // the joystick on the roll (from a value row, not the header)
    if (ui_app.ui.row == 0) ui_app.ui.row = SEQ_ROW_PIC;
    for (int i = 0; i < times; i++) ev_tap(c);
}

TEST(seq_page_edits_the_values_of_a_step) {
    ui_fresh(); ui_demo_pattern();
    CHECK(open_page("SEQUENCER"));
    seq_t *q = &ui_app.seq;
    joy(CTL_JOY_RIGHT, 2);
    CHECK_EQ(ui_app.ui.cursor, 2);
    const int n0 = q->step[2].note[0];
    CHECK(n0 > 0);                                                       // the demo pattern has a note there
    field_turn(SQF_NOTE, 1);
    CHECK_EQ(q->step[2].note[0], n0 + 1);
    field_turn(SQF_LEN, 3);
    CHECK_EQ(q->step[2].len, 4);
    field_turn(SQF_VEL, -1);
    CHECK_EQ(q->step[2].vel, 95);
    field_turn(SQF_VEL, 8);
    CHECK_EQ(q->step[2].vel, 127);                                       // the top of the range is not on the fives
    field_turn(SQF_VEL, -1);
    CHECK_EQ(q->step[2].vel, 125);
    field_turn(SQF_PROB, -4);
    CHECK_EQ(q->step[2].prob, 80);
    field_turn(SQF_PROB, 9);
    CHECK_EQ(q->step[2].prob, 100);
    field_turn(SQF_RATCHET, 2);
    CHECK_EQ(q->step[2].ratchet, 3);
    field_turn(SQF_RATCHET, 5);
    CHECK_EQ(q->step[2].ratchet, SEQ_RATCHET_MAX);
    // the engine's sequencer has what the page shows
    CHECK_EQ(ui_stub_seq.step[2].note[0], n0 + 1);
    CHECK_EQ(ui_stub_seq.step[2].len, 4);
    CHECK_EQ(ui_stub_seq.step[2].ratchet, SEQ_RATCHET_MAX);
    // a note lowered below the range is a rest; raised again it is the last note entered
    for (int i = 0; i < 200 && q->step[2].note[0]; i++) field_turn(SQF_NOTE, -1);
    CHECK(seq_step_is_rest(&q->step[2]));
    field_turn(SQF_NOTE, -1);
    CHECK(seq_step_is_rest(&q->step[2]));
    field_turn(SQF_NOTE, 1);
    CHECK_EQ(q->step[2].note[0], SEQ_NOTE_MIN);                          // (the walk down ended on the lowest note)
}

// The joystick picks the note of a chord (ADR-042 decisions 25, 27): up / down its notes by pitch and the empty slot where a note
// would go; up past the highest, the header; its push adds or removes the selected note.
TEST(seq_chord_notes_are_picked_with_the_joystick) {
    ui_fresh();
    CHECK(open_page("SEQUENCER"));
    seq_t *q = &ui_app.seq;
    for (int k = 0; k < SEQ_CHORD; k++) q->step[0].note[k] = 0;
    q->step[0].note[0] = 60;
    field_turn(SQF_NOTE, 4);                                           // voice 1: 64, now the last note entered
    CHECK_EQ(q->step[0].note[0], 64);
    uint8_t v[SEQ_CHORD], p[SEQ_CHORD];
    CHECK_EQ(seq_chord_slots(q, 0, v, p), 2);                            // the empty slot: the pitch above (64 is taken)
    CHECK_EQ(p[0], 65); CHECK_EQ(v[0], 1);
    CHECK_EQ(p[1], 64); CHECK_EQ(v[1], 0);
    joy(CTL_JOY_UP, 1);
    CHECK_EQ(ui_app.ui.seq_voice, 1);
    CHECK_EQ(q->step[0].note[1], 0);
    field_turn(SQF_NOTE, 1);                                           // an empty voice starts where its slot is ...
    CHECK_EQ(q->step[0].note[1], 65);
    field_turn(SQF_NOTE, 3);                                           // ... and moves from there
    CHECK_EQ(q->step[0].note[1], 68);
    CHECK_EQ(q->step[0].note[0], 64);                                    // the other voice stays
    CHECK_EQ(ui_stub_seq.step[0].note[1], 68);
    joy(CTL_JOY_DOWN, 1);                                                // down: the lower note
    CHECK_EQ(ui_app.ui.seq_voice, 0);
    joy(CTL_JOY_DOWN, 1);                                                // past the lowest: it stays
    CHECK_EQ(ui_app.ui.row, SEQ_ROW_PIC);
    CHECK_EQ(ui_app.ui.seq_voice, 0);
    joy(CTL_JOY_UP, 2);                                                  // 68, then the empty slot above it
    CHECK_EQ(q->step[0].note[ui_app.ui.seq_voice], 0);
    ev_tap(CTL_JOY_UP);                                                  // past the top: the header ...
    CHECK_EQ(ui_app.ui.row, 0);
    ev_tap(CTL_JOY_DOWN);                                                // ... and back to the picture
    CHECK_EQ(ui_app.ui.row, SEQ_ROW_PIC);
    // the menu: Add note gives the slot the pitch it shows, Remove note takes it away
    const int slot = ui_app.ui.seq_voice;
    menu(SQM_NOTE);
    CHECK_EQ(q->step[0].note[slot], 69);
    menu(SQM_NOTE);
    CHECK_EQ(q->step[0].note[slot], 0);
    CHECK_EQ(q->step[0].note[0], 64);
    // a step whose last note goes is a rest with the default values; Undo brings it back
    q->step[0] = (seq_step_t){{64, 0, 0, 0}, 5, SEQ_VEL_DEFAULT, 100, 1};
    ui_app.ui.seq_voice = 0;
    menu(SQM_NOTE);
    CHECK(seq_step_is_rest(&q->step[0]));
    CHECK_EQ(q->step[0].len, 1);
    ui_app.ui.seq_open = SEQ_TOOLS; ui_app.ui.pie_more = 0; ui_app.ui.seq_item = 5;   // (Undo: down-left)
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(q->step[0].note[0], 64);
    CHECK_EQ(q->step[0].len, 5);
    // left / right: the note of the next step nearest in pitch; a rest: its empty slot
    q->step[1] = (seq_step_t){{40, 70, 62, 0}, 1, SEQ_VEL_DEFAULT, 100, 1};
    seq_step_clear(&q->step[2]);
    ui_app.ui.row = SEQ_ROW_PIC;
    joy(CTL_JOY_RIGHT, 1);
    CHECK_EQ(ui_app.ui.cursor, 1);
    CHECK_EQ(q->step[1].note[ui_app.ui.seq_voice], 62);
    joy(CTL_JOY_RIGHT, 1);
    CHECK_EQ(q->step[2].note[ui_app.ui.seq_voice], 0);
    // a full chord has no empty slot; the highest note is the top
    q->step[0] = (seq_step_t){{50, 60, 70, SEQ_NOTE_MAX}, 1, SEQ_VEL_DEFAULT, 100, 1};
    CHECK_EQ(seq_chord_slots(q, 0, v, p), SEQ_CHORD);
    CHECK_EQ(v[0], 3);
    ui_app.ui.cursor = 0; ui_app.ui.seq_voice = 3;
    field_turn(SQF_NOTE, 1);
    CHECK_EQ(q->step[0].note[3], SEQ_NOTE_MAX);
}

TEST(seq_play_runs_the_engine_sequencer_with_the_clock) {
    ui_fresh();
    CHECK(open_page("SEQUENCER"));
    CHECK(!ui_stub_seq.running && !ui_stub_clock_run);
    CHECK_EQ(ui_app.seq.pos, -1);
    ev_tap(CTL_PLAY);
    CHECK(ui_app.seq.running && ui_stub_seq.running && ui_stub_clock_run);
    CHECK_EQ(ui_stub_clock_bpm, ui_app.seq.bpm);
    ui_stub_seq_pos = 5;                                                 // the engine plays step 5: the page shows it
    ev_idle(1);
    CHECK_EQ(ui_app.seq.pos, 5);
    ev_tap(CTL_PLAY);                                                    // Play stops it
    CHECK(!ui_app.seq.running && !ui_stub_seq.running && !ui_stub_clock_run);
    CHECK_EQ(ui_app.seq.pos, -1);
    ui_stub_seq_pos = -1;
}

TEST(seq_long_patterns_page_by_sixteen_steps) {
    ui_fresh();
    CHECK(open_page("SEQ SETUP"));
    row_turn(6, 16); row_turn(6, 14);                                    // Steps 16 -> 46 (an encoder turn is 16 steps at most)
    CHECK_EQ(ui_app.seq.steps, 46);
    row_turn(6, 16); row_turn(6, 16);
    CHECK_EQ(ui_app.seq.steps, SEQ_MAX_STEPS);
    CHECK_EQ(ui_stub_seq.steps, SEQ_MAX_STEPS);
    CHECK(open_page("SEQUENCER"));
    joy(CTL_JOY_LEFT, 1);                                                // around to the last step: the fourth page is drawn
    CHECK_EQ(ui_app.ui.cursor, SEQ_MAX_STEPS - 1);
    field_turn(SQF_NOTE, 1);
    CHECK(ui_app.seq.step[SEQ_MAX_STEPS - 1].note[0] > 0);
    CHECK_EQ(ui_stub_seq.step[SEQ_MAX_STEPS - 1].note[0], ui_app.seq.step[SEQ_MAX_STEPS - 1].note[0]);
    joy(CTL_JOY_RIGHT, 1);
    CHECK_EQ(ui_app.ui.cursor, 0);
    // the pattern gets shorter than the cursor: the cursor comes back into it
    ui_app.ui.cursor = 40;
    CHECK(open_page("SEQ SETUP"));
    row_turn(6, -16); row_turn(6, -16); row_turn(6, -12);
    CHECK_EQ(ui_app.seq.steps, 20);
    CHECK_EQ(ui_app.ui.cursor, 19);
    CHECK(open_page("SEQUENCER"));                                       // (drawn on its second page: steps 17..20)
    // the playhead on another page than the cursor's, and on the cursor's
    ev_tap(CTL_PLAY);
    ui_stub_seq_pos = 3; ev_idle(1);
    ui_stub_seq_pos = 18; ev_idle(1);
    CHECK_EQ(ui_app.seq.pos, 18);
    ev_tap(CTL_PLAY);
    ui_stub_seq_pos = -1;
}

TEST(seq_setup_has_the_rate_and_the_direction) {
    ui_fresh();
    CHECK(open_page("SEQ SETUP"));
    char v[16];
    seq_param_format(&ui_app.seq, SQP_RATE, v, sizeof v);
    CHECK_STR(v, "1/16");
    row_turn(5, 1);
    CHECK_EQ(ui_app.seq.rate, SQR_16T);
    row_turn(5, 5);
    CHECK_EQ(ui_app.seq.rate, SQR_32);
    seq_param_format(&ui_app.seq, SQP_RATE, v, sizeof v);
    CHECK_STR(v, "1/32");
    row_turn(5, -9);
    CHECK_EQ(ui_app.seq.rate, SQR_8);
    row_turn(7, 2);
    CHECK_EQ(ui_app.seq.dir, SQD_PINGPONG);
    seq_param_format(&ui_app.seq, SQP_DIR, v, sizeof v);
    CHECK_STR(v, "Ping");
    CHECK_EQ(ui_stub_seq.rate, SQR_8);
    CHECK_EQ(ui_stub_seq.dir, SQD_PINGPONG);
    // the old settings keep their numbers (a knob's target in ui.cfg names them)
    CHECK_EQ(SQP_BPM, 0); CHECK_EQ(SQP_STEPS, 1); CHECK_EQ(SQP_TRANSPOSE, 2); CHECK_EQ(SQP_SWING, 3);
}

TEST(seq_motion_lanes_keep_sixteen_steps_under_a_long_pattern) {
    ui_fresh();
    ui_set_type(SYNTH_MODULAR);
    CHECK(rack_insert(&ui_app.rack, ui_app.rack.count, MOD_MSEQ));
    synth_ui_rebuild_pages(&ui_app.ui, &ui_app.rack);
    ui_app.seq.steps = 40;
    CHECK_EQ(seq_motion_steps(&ui_app.seq), SEQ_PAGE);
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, ui_app.rack.count - 1, 0));   // its node page: the steps
    page_t pg;
    ui_node_page_now(&pg);
    CHECK(strstr(pg.title, " MOTION") != NULL);
    ui_app.ui.ms_step = 0;
    row_turn(5 + 1, -1);                                                 // the lane's Step row: around its 16 steps, not the pattern's 40
    CHECK_EQ(ui_app.ui.ms_step, SEQ_PAGE - 1);
    ev_tap(CTL_PLAY);
    ui_stub_seq_pos = 37; ev_idle(1);                                    // the playhead: step 37 of the pattern is the lane's step 5
    ev_tap(CTL_PLAY);
    ui_stub_seq_pos = -1;
    ui_app.seq.steps = 5;                                                // a short pattern: the lane has its 5 steps
    row_turn(5 + 1, 1);
    CHECK(ui_app.ui.ms_step < 5);
}

/* ---------------- a pattern as text (its file on the card) ---------------- */

static char text[STORAGE_FILE_MAX];

TEST(seq_pattern_text_round_trip_and_limits) {
    ui_fresh();
    seq_t *q = &ui_app.seq;
    q->steps = 48; q->rate = SQR_8T; q->dir = SQD_RANDOM; q->swing = 25; q->transpose = -5;
    seq_step_clear(&q->step[0]);                                         // a rest where the demo has a note
    q->step[5] = (seq_step_t){{60, 64, 67, 70}, 3, 90, 75, 2};
    q->step[40] = (seq_step_t){{36, 0, 0, 0}, 1, SEQ_VEL_DEFAULT, 100, 1};
    q->step[63] = (seq_step_t){{0, 0, 72, 0}, 1, SEQ_VEL_DEFAULT, 100, 4};   // only its third voice
    seq_pattern_t want, back;
    seq_pattern_get(q, &want);
    CHECK(seq_pattern_to_text(&want, text, sizeof text) > 0);
    CHECK(strstr(text, "\npattern 48 -5 25 1 3\n") != NULL);
    CHECK(strstr(text, "\nstep 5 60 3 90 75 2 64 67 70\n") != NULL);
    CHECK(strstr(text, "\nstep 40 36\n") != NULL);                       // the defaults at the end are left out
    CHECK(strstr(text, "\nstep 0 ") == NULL);                            // a plain rest has no line
    seq_pattern_clear(&back);
    CHECK(seq_pattern_from_text(&back, text));
    CHECK(!memcmp(&back, &want, sizeof want));
    CHECK_EQ(seq_pattern_hash(&back, SEQ_FILE_PATTERN), seq_pattern_hash(&want, SEQ_FILE_PATTERN));
    // values out of range in a file are brought back into it; a text that is not a pattern changes nothing
    CHECK(seq_pattern_from_text(&back, "pattern 99 0 0 9 9\nstep 2 200 0 300 150 99 5\nstep 70 60\nstep -1 60\n"));
    CHECK_EQ(back.steps, SEQ_MAX_STEPS); CHECK_EQ(back.rate, SQR_COUNT - 1); CHECK_EQ(back.dir, SQD_COUNT - 1);
    CHECK_EQ(back.step[2].note[0], SEQ_NOTE_MAX); CHECK_EQ(back.step[2].len, 1); CHECK_EQ(back.step[2].vel, 127);
    CHECK_EQ(back.step[2].prob, 100); CHECK_EQ(back.step[2].ratchet, SEQ_RATCHET_MAX); CHECK_EQ(back.step[2].note[1], SEQ_NOTE_MIN);
    CHECK(seq_step_is_rest(&back.step[0]));
    const seq_pattern_t kept = back;
    CHECK(!seq_pattern_from_text(&back, "patch 1\nstep 3 60\n"));
    CHECK(!memcmp(&back, &kept, sizeof kept));
    // the longest pattern there can be fits the file buffer
    for (int k = 0; k < SEQ_MAX_STEPS; k++) want.step[k] = (seq_step_t){{100, 101, 102, 103}, 16, 127, 95, 4};
    const int n = seq_pattern_to_text(&want, text, sizeof text);
    printf("    the longest pattern: %d characters of %d\n", n, STORAGE_FILE_MAX);
    CHECK(n > 0);
    CHECK_EQ(seq_pattern_to_text(&want, text, 300), -1);                 // does not fit: said so
    // the sound's own text has no sequencer in it
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, true, "", false, text, sizeof text) > 0);
    CHECK(strstr(text, "step ") == NULL && strstr(text, "seq ") == NULL);
}

// The roll scrolls (user, 2026-10-14): while it runs it shows the page and the pitch of the step that plays; a move of the cursor or
// an edit by hand holds it on the cursor for a moment; stopped, it is the cursor's.
TEST(seq_roll_follows_the_playhead_and_stays_on_the_cursor_after_an_edit) {
    ui_fresh();
    CHECK(open_page("SEQUENCER"));
    seq_t *q = &ui_app.seq;
    int first = -1, low = -1;
    q->steps = 40;
    for (int k = 16; k < 40; k++) seq_step_clear(&q->step[k]);
    q->step[20].note[0] = 96;                                            // C7, alone on the second page
    q->step[36].note[0] = 30; q->step[36].note[1] = 84;                  // the third page: F#1, and a chord up to C6
    synth_ui_seq_view(&ui_app.ui, q, &first, &low);
    CHECK_EQ(first, 0);                                                  // stopped: the cursor's page
    ev_tap(CTL_PLAY);
    ui_stub_seq_pos = 3; ev_idle(1);
    CHECK(ui_app.ui.seq_follow);
    synth_ui_seq_view(&ui_app.ui, q, &first, &low);
    CHECK_EQ(first, 0);
    ui_stub_seq_pos = 17; ev_idle(1);                                    // the playhead on the second page: the roll goes there
    synth_ui_seq_view(&ui_app.ui, q, &first, &low);
    CHECK_EQ(first, 16);
    CHECK_EQ(low, 96);                                                   // ... and to the octave of what that page holds
    ui_stub_seq_pos = 35; ev_idle(1);
    synth_ui_seq_view(&ui_app.ui, q, &first, &low);
    CHECK_EQ(first, 32);
    CHECK_EQ(low, 24);
    ui_stub_seq_pos = 36; ev_idle(1);                                    // a step whose top note is above the window: up to it
    synth_ui_seq_view(&ui_app.ui, q, &first, &low);
    CHECK_EQ(low, 72);
    CHECK(84 >= low && 84 < low + SEQ_ROLL_NOTES);
    // the cursor moved by hand: the roll shows it, whatever plays
    joy(CTL_JOY_RIGHT, 2);
    CHECK_EQ(ui_app.ui.cursor, 2);
    CHECK(!ui_app.ui.seq_follow);
    ui_stub_seq_pos = 37; ev_idle(1);
    synth_ui_seq_view(&ui_app.ui, q, &first, &low);
    CHECK_EQ(first, 0);
    ev_idle(420);                                                        // left alone (4 s): it follows again
    CHECK(ui_app.ui.seq_follow);
    synth_ui_seq_view(&ui_app.ui, q, &first, &low);
    CHECK_EQ(first, 32);
    // a column knob that writes a step value holds it as well; one that only rests does not
    ev_knob(CTL_COL_KNOB_1, 100);
    ev_idle(1);
    CHECK(ui_app.ui.seq_follow);
    ev_knob(CTL_COL_KNOB_1, 600);
    CHECK(!ui_app.ui.seq_follow);
    // a tool, a live recording are not edits at the cursor
    ev_idle(420);
    ui_app.ui.seq_open = SEQ_TOOLS; ui_app.ui.seq_item = 0; ev_tap(CTL_JOY_SW);   // (the scope, a tool)
    ev_idle(1);
    CHECK(ui_app.ui.seq_follow);
    ev_tap(CTL_PLAY);                                                    // stopped: the cursor's page again
    CHECK(!ui_app.ui.seq_follow);
    synth_ui_seq_view(&ui_app.ui, q, &first, &low);
    CHECK_EQ(first, 0);
    ui_stub_seq_pos = -1;
}

// ADR-063 (user, 2026-12-19): a screen's settings are behind the rack's cog, in the header. Going up: the picture, the title, the cog, the view's badge.
TEST(the_sequencers_cog_opens_seq_setup_and_back_comes_back_to_it) {
    ui_fresh();
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SEQ);
    ui_app.ui.row = 0;
    ev_tap(CTL_JOY_UP);                                                 // up from the title: the cog
    CHECK(ui_app.ui.cog_sel && !ui_app.ui.view_sel && ui_app.ui.row == 0);
    ev_tap(CTL_JOY_UP);                                                 // up again: the view's badge
    CHECK(ui_app.ui.view_sel && !ui_app.ui.cog_sel);
    ev_tap(CTL_JOY_DOWN);                                               // and back down the same way
    CHECK(ui_app.ui.cog_sel && !ui_app.ui.view_sel);
    ev_tap(CTL_JOY_DOWN);
    CHECK(!ui_app.ui.cog_sel && ui_app.ui.row == 0);
    ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(ui_app.ui.row, SEQ_ROW_PIC);
    ui_app.ui.row = 0;
    ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_LEFT);                           // on the cog: left is the badge, beside it
    CHECK(ui_app.ui.view_sel);
    ev_tap(CTL_JOY_DOWN);
    const int cursor = ui_app.ui.cursor;
    ev_tap(CTL_JOY_SW);                                                 // a push on the cog: SEQ SETUP
    CHECK(synth_ui_where(&ui_app.ui, &ui_app.rack) == SYNTH_GO_SEQ_SETUP);
    CHECK_EQ(ui_app.ui.row, 1);
    CHECK(!ui_app.ui.cog_sel);
    CHECK_EQ(ui_app.ui.cursor, cursor);
    ui_app.ui.row = 0;
    ev_tap(CTL_JOY_RIGHT);                                              // not in the ring: the header stays on it
    CHECK(synth_ui_where(&ui_app.ui, &ui_app.rack) == SYNTH_GO_SEQ_SETUP);
    ev_tap(CTL_JOY_UP);                                                 // no cog on the cog's own page: the badge
    CHECK(ui_app.ui.view_sel && !ui_app.ui.cog_sel);
    ev_tap(CTL_JOY_DOWN);
    ui_app.ui.row = 2;
    ev_tap(CTL_BTN_2);                                                  // Back: the SEQUENCER page, on the cog
    CHECK(synth_ui_shows_seq(&ui_app.ui));
    CHECK(ui_app.ui.row == 0 && ui_app.ui.cog_sel);
    ev_tap(CTL_JOY_SW);                                                 // a push: SEQ SETUP
    CHECK(synth_ui_where(&ui_app.ui, &ui_app.rack) == SYNTH_GO_SEQ_SETUP);
    CHECK_EQ(ui_app.ui.row, 1);
    ui_app.ui.row = 0;
    ev_tap(CTL_JOY_RIGHT);                                              // not in the ring: the header stays on it
    CHECK(synth_ui_where(&ui_app.ui, &ui_app.rack) == SYNTH_GO_SEQ_SETUP);
    ui_app.ui.row = 2;
    ev_tap(CTL_BTN_2);                                                  // Back: the SEQUENCER page, on the cog
    CHECK(synth_ui_shows_seq(&ui_app.ui));
    CHECK(ui_app.ui.row == 0 && ui_app.ui.cog_sel);
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SEQ_SETUP);          // left by Menu: the SEQ view comes back on SEQUENCER
    ev_tap(CTL_BTN_1);
    CHECK(synth_ui_at_home(&ui_app.ui, &ui_app.rack));
    synth_ui_view_go(&ui_app.ui, &ui_app.rack, VIEW_SEQ);
    CHECK(synth_ui_shows_seq(&ui_app.ui));
}

// ADR-060: the step's menu and its page, one level closed at a time by Back; encoder A walks the steps, encoder B changes the note.
TEST(a_push_on_a_step_opens_its_menu_and_edit_opens_its_page) {
    ui_fresh(); ui_demo_pattern();
    CHECK(open_page("SEQUENCER"));
    seq_t *q = &ui_app.seq;
    synth_ui_t *ui = &ui_app.ui;
    const seq_t before = *q;
    ui->row = SEQ_ROW_PIC;
    ev_turn(CTL_ENC_A, 2);
    CHECK_EQ(ui->cursor, 2);
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui->seq_open, SEQ_MENU);
    CHECK(!memcmp(q->step, before.step, sizeof before.step));            // opening it changes nothing
    ev_tap(CTL_JOY_SW);                                                  // at the top: Edit
    CHECK_EQ(ui->seq_open, SEQ_EDIT);
    ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_DOWN);                          // Vel
    ev_tap(CTL_JOY_LEFT);
    CHECK_EQ(q->step[2].vel, 95);
    CHECK_EQ(ui->cursor, 2);
    ev_tap(CTL_BTN_2);                                                   // Back: the picture, on the same step
    CHECK_EQ(ui->seq_open, SEQ_WALK);
    CHECK(synth_ui_shows_seq(ui));
    const int n = q->step[2].note[0];
    ev_turn(CTL_ENC_B, 3);                                               // walking: encoder B is the note
    CHECK_EQ(q->step[2].note[0], n + 3);
    // Tools: the scope at the top (a push: the next one); Back from them is the menu, Back again the picture
    menu(SQM_TOOLS);
    CHECK_EQ(ui->seq_open, SEQ_TOOLS);
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui->seq_scope, SQS_PAGE);
    ev_tap(CTL_BTN_2);
    CHECK_EQ(ui->seq_open, SEQ_MENU);
    ev_tap(CTL_BTN_2);
    CHECK_EQ(ui->seq_open, SEQ_WALK);
    menu(SQM_SETUP);
    CHECK(synth_ui_where(ui, &ui_app.rack) == SYNTH_GO_SEQ_SETUP);
}
