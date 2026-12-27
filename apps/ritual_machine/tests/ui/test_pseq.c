// The Pads section's sequencer (core/pad_seq.h, app/app_pseq.c, the STEPS screen of scr_pads.c; ADR-042 stage 3): the pattern as a
// list of bit-field hits, step mode (Select + Play: the pad keys are steps), the hand-over to the engine, patterns and chain, live
// record (Select + Rec), the files.
#include "ui_test.h"
#include "core/ui_internal.h"
#include "app/app_internal.h"
#include "core/led_roles.h"
#include "hal/hal_leds.h"
#include "core/card_layout.h"

extern pseq_pattern_t ui_stub_pseq, ui_stub_pseq_next;      // tools/host/ui_stubs.c: what the app handed to the "engine"
extern int ui_stub_pseq_run, ui_stub_pseq_pos, ui_stub_pseq_frac, ui_stub_pseq_queued, ui_stub_pad_pushes, ui_stub_cap_state, ui_stub_clock_run;
extern uint32_t ui_stub_pseq_count;
extern uint64_t ui_stub_pseq_mutes, ui_stub_pseq_next_mutes, ui_stub_pads_flip;
extern led_color_t ui_stub_led[CTL_COUNT];
void ui_stub_pseq_take(void);

#define PADK(k)  ((control_id_t)CTL_KEY(1 + (k) / 4, (k) % 4))   // the Pads layout: the left 4 x 4 block
#define SELECT   ((control_id_t)CTL_KEY(2, 4))
#define REC      ((control_id_t)CTL_KEY(2, 6))
#define PLAY     ((control_id_t)CTL_KEY(0, 3))
#define BACK     ((control_id_t)CTL_KEY(0, 2))
#define BANK_B   ((control_id_t)CTL_KEY(1, 5))
#define MUTE     ((control_id_t)CTL_KEY(2, 5))

static void pads_section(void) { ui_fresh(); app_set_section(&ui_app, true); ev_idle(1); }
static void steps_mode(void) { ev_press(SELECT); ev_tap(PLAY); ev_release(SELECT); }
static pseq_pattern_t *pat(void) { return &ui_app.pbank.pat[ui_app.pbank.cur]; }
// STEPS' song list, as its cog's List field opens it; and the engine going on to the queued pattern.
static void song_list(void) { ui_app.ui.pseq_setup = true; ui_app.ui.pseq_song = false; ui_app.ui.pseq_row = 6; ev_tap(CTL_JOY_SW); }
static void song_col(int col) { while (ui_app.ui.pseq_col != col) ev_tap(CTL_JOY_RIGHT); }
enum { C_PAT, C_REP, C_LOOP, C_ADD, C_DEL };
static void took(void) { ui_stub_pseq_take(); ev_idle(1); }
// A field: Lvl, Prob, Rtch, Len, Pit, Pat, Rec on the steps; Steps, Rate, Swing, Dir, Seq, Song behind the cog.
enum { F_LVL, F_PROB, F_RTCH, F_LEN, F_PIT, F_NUD, F_PAT, F_REC, F_STEPS, F_RATE, F_SWING, F_DIR, F_SEQ, F_SONG };
static void field_turn(int field, int detents) {
    ui_app.ui.pseq_setup = field >= F_STEPS;
    ui_app.ui.pseq_row = (uint8_t)(ui_app.ui.pseq_setup ? field - F_STEPS : field);
    ev_turn(CTL_ENC_B, detents);
    ui_app.ui.pseq_setup = false; ui_app.ui.pseq_row = 0;
}
static bool same(led_color_t a, led_color_t b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

TEST(pseq_pattern_is_a_compact_list_of_hits) {
    pseq_pattern_t p;
    CHECK_EQ(sizeof(pseq_hit_t), 6);                                     // bit-fields and the pitch
    CHECK(sizeof p <= 1030);                                             // (160 hits of 6 bytes, the settings, and 64 lane lengths)
    pseq_clear(&p);
    CHECK_EQ(p.n, 0); CHECK_EQ(p.steps, 16);
    CHECK(pseq_toggle(&p, 3, 0) && pseq_toggle(&p, 3, 4) && pseq_toggle(&p, 63, 63));
    CHECK_EQ(p.n, 3);
    CHECK(pseq_find(&p, 3, 4) >= 0 && pseq_find(&p, 3, 5) < 0 && pseq_find(&p, 4, 4) < 0);
    CHECK(pseq_track(&p, 3) == ((1ull << 0) | (1ull << 4)));
    CHECK(pseq_used(&p) == (1ull << 3));                                 // pad 64's hit is past the pattern's 16 steps
    const pseq_hit_t *h = &p.hit[pseq_find(&p, 3, 4)];
    CHECK_EQ(h->level, PSEQ_LEVEL_MAX); CHECK_EQ(h->prob, PSEQ_PROB_MAX); CHECK_EQ(h->ratchet, 0); CHECK_EQ(h->len, 0);
    CHECK(pseq_put(&p, 3, 4, 5, 60, 3, 12));                             // the same hit: its values replaced
    CHECK_EQ(p.n, 3);
    h = &p.hit[pseq_find(&p, 3, 4)];
    CHECK_EQ(h->level, 4); CHECK_EQ(h->prob, 6); CHECK_EQ(h->ratchet, 2); CHECK_EQ(h->len, 11);
    char v[12];
    pseq_hit_format(h, PSH_LEVEL, v, sizeof v); CHECK_STR(v, "5/16");
    pseq_hit_format(h, PSH_PROB, v, sizeof v);  CHECK_STR(v, "60%");
    pseq_hit_format(h, PSH_RATCHET, v, sizeof v); CHECK_STR(v, "x3");
    pseq_hit_format(h, PSH_LEN, v, sizeof v);   CHECK_STR(v, "12");
    CHECK(pseq_toggle(&p, 3, 0));                                        // again: taken away
    CHECK_EQ(p.n, 2);
    CHECK(pseq_find(&p, 3, 0) < 0 && pseq_find(&p, 63, 63) >= 0);
    CHECK_EQ(pseq_clear_pad(&p, 3), 1);
    CHECK_EQ(p.n, 1);
    // full: 160 hits, the next one is refused, the pattern still fits its file
    pseq_clear(&p);
    p.steps = 64;
    for (int i = 0; i < PSEQ_HITS; i++) CHECK(pseq_put(&p, i % 64, i / 64 * 7 + i % 5, 1 + i % 16, 50, 1 + i % 4, 1 + i % 64));
    CHECK_EQ(p.n, PSEQ_HITS);
    CHECK(!pseq_toggle(&p, 0, 63) || p.n == PSEQ_HITS);
    static char txt[STORAGE_FILE_MAX];
    const int n = pseq_to_text(&p, txt, sizeof txt);
    printf("    a full pads pattern (%d hits): %d bytes in memory, %d characters of %d on the card\n", PSEQ_HITS, (int)sizeof p, n, STORAGE_FILE_MAX);
    CHECK(n > 0);
    pseq_pattern_t back;
    CHECK(pseq_from_text(&back, txt));
    CHECK_EQ(pseq_hash(&back), pseq_hash(&p));
    CHECK(!pseq_from_text(&back, "pattern 16 0 0 2 0\nstep 0 60\n"));    // the synth sequencer's file is not one
}

TEST(pseq_select_play_turns_the_pad_keys_into_steps) {
    pads_section();
    CHECK(ui_app.pbank.pat != NULL);
    const int pushes = ui_stub_pad_pushes;
    steps_mode();
    CHECK(ui_app.ui.pad_steps);
    CHECK(!ui_app.pads_run);                                             // Select + Play is not Play
    ev_tap(PADK(5));                                                     // pad A1 (selected): its step 6
    ev_tap(PADK(0));
    CHECK_EQ(pat()->n, 2);
    CHECK(pseq_find(pat(), 0, 5) >= 0 && pseq_find(pat(), 0, 0) >= 0);
    CHECK_EQ(ui_stub_pad_pushes, pushes);                                // no pad sounded
    CHECK_EQ(ui_app.ui.pad_cur, 0);                                      // and the selected pad did not move
    CHECK_EQ(ui_app.ui.pseq_step, 0);                                    // the cursor is on the step last pushed
    ev_tap(PADK(5));                                                     // again: off
    CHECK(pseq_find(pat(), 0, 5) < 0);
    // Select + pad: another track (pad A3); its steps are its own
    ev_press(SELECT); ev_tap(PADK(2)); ev_release(SELECT);
    CHECK_EQ(ui_app.ui.pad_cur, 2);
    CHECK(ui_app.ui.pad_steps && !ui_app.ui.pad_edit);
    ev_tap(PADK(4));
    CHECK(pseq_find(pat(), 2, 4) >= 0 && pseq_find(pat(), 0, 4) < 0);
    // another bank: the track of that bank's pad
    ev_tap(BANK_B);
    ev_tap(PADK(1));
    CHECK(pseq_find(pat(), 16 + 2, 1) >= 0);
    CHECK_EQ(ui_stub_pseq.n, pat()->n);                                  // the engine has the pattern as it is
    // the LEDs: a hit bright, a free step dim, the playhead in Play's colour
    ev_idle(3);
    CHECK(same(ui_stub_led[PADK(1)], led_role_rgb(LR_PAD, true)));
    CHECK(same(ui_stub_led[PADK(3)], led_role_rgb(LR_PAD, false)));
    ev_tap(PLAY);
    CHECK(ui_app.pads_run && ui_stub_pseq_run && ui_stub_clock_run);
    ui_stub_pseq_pos = 3;
    ev_idle(3);
    CHECK_EQ(ui_app.ui.pseq_pos, 3);
    CHECK(same(ui_stub_led[PADK(3)], led_role_rgb(LR_PLAY, true)));
    ev_tap(PLAY);
    ui_stub_pseq_pos = -1;
    // Back leaves step mode: the keys are pads again
    ev_tap(BACK);
    CHECK(!ui_app.ui.pad_steps);
    // Shift + Play: the Pads Rec list, Steps in it (a board without the right block, the simulator), and Shift + pad picks the track
    ev_press(CTL_BTN_3); ev_tap(PLAY); ev_release(CTL_BTN_3);
    CHECK(ui_list_pick("Steps on"));
    CHECK(ui_app.ui.pad_steps && !ui_app.pads_run);
    ev_press(CTL_BTN_3); ev_tap(PADK(7)); ev_release(CTL_BTN_3);
    CHECK_EQ(ui_app.ui.pad_cur, 7);
    field_turn(F_REC, 1);                                                   // the Rec field arms the live record (no Rec key needed)
    CHECK(ui_app.prec.armed && ui_app.ui.pseq_rec);
    field_turn(F_REC, 1);
    CHECK(!ui_app.prec.armed);
    ev_press(CTL_BTN_3); ev_tap(PLAY); ev_release(CTL_BTN_3);
    CHECK(ui_list_pick("Steps off"));
    CHECK(!ui_app.ui.pad_steps);
    ev_press(CTL_BTN_3); ev_tap(PADK(0)); ev_release(CTL_BTN_3);
    ev_tap(PADK(5));
    CHECK_EQ(ui_stub_pad_pushes, pushes + 1);
    CHECK(pseq_find(pat(), 16 + 5, 5) < 0);
}

TEST(pseq_steps_screen_edits_a_hit_and_the_pattern) {
    pads_section();
    steps_mode();
    ev_tap(PADK(2));                                                     // a hit on step 3: the cursor is there
    const pseq_hit_t *h = &pat()->hit[pseq_find(pat(), 0, 2)];
    field_turn(F_LVL, -3);                                                   // Lvl
    CHECK_EQ(h->level, PSEQ_LEVEL_MAX - 3);
    field_turn(F_PROB, -4);                                                   // Prob
    CHECK_EQ(h->prob, 6);
    field_turn(F_RTCH, 2);                                                    // Rtch
    CHECK_EQ(h->ratchet, 2);
    field_turn(F_LEN, 5);                                                    // Len
    CHECK_EQ(h->len, 5);
    ev_tap(CTL_JOY_RIGHT);                                               // the cursor on step 4: no hit there, the values have nothing to move
    CHECK_EQ(ui_app.ui.pseq_step, 3);
    const int n = pat()->n;
    field_turn(F_LVL, -3);
    CHECK_EQ(pat()->n, n);
    ev_tap(CTL_JOY_SW);                                                  // the joystick's push: a hit there
    CHECK(pseq_find(pat(), 0, 3) >= 0);
    ev_tap(CTL_JOY_SW);
    CHECK(pseq_find(pat(), 0, 3) < 0);
    ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(ui_app.ui.pseq_step, 7);
    ev_tap(CTL_JOY_LEFT); ev_tap(CTL_JOY_UP);
    CHECK_EQ(ui_app.ui.pseq_step, 2);
    // the pattern's settings: 40 steps, three pages; the keys follow the page of the cursor
    field_turn(F_STEPS, 16); field_turn(F_STEPS, 8);                                 // Steps 16 -> 40
    CHECK_EQ(pat()->steps, 40);
    field_turn(F_RATE, 1);                                                    // Rate
    CHECK_EQ(pat()->rate, SQR_16T);
    field_turn(F_SWING, 2);                                                    // Swing
    CHECK_EQ(pat()->swing, 10);
    field_turn(F_DIR, 1);                                                    // Dir
    CHECK_EQ(pat()->dir, SQD_REVERSE);
    ev_press(CTL_BTN_3); ev_turn(CTL_ENC_A, 1); ev_release(CTL_BTN_3);   // Page + (Shift + encoder A): steps 17..32
    CHECK_EQ(ui_app.ui.pseq_step, 18);
    ev_tap(PADK(0));
    CHECK(pseq_find(pat(), 0, 16) >= 0);
    ev_press(CTL_BTN_3); ev_turn(CTL_ENC_A, 1); ev_release(CTL_BTN_3);   // the last page: steps 33..40
    ev_tap(PADK(7));
    CHECK(pseq_find(pat(), 0, 39) >= 0);
    const int before = pat()->n;
    ev_tap(PADK(8));                                                     // step 41: past the pattern's end
    CHECK_EQ(pat()->n, before);
    CHECK_EQ(ui_stub_pseq.steps, 40);
    CHECK_EQ(ui_stub_pseq.dir, SQD_REVERSE);
    // the sequencer switched off: the clock runs without it
    field_turn(F_SEQ, 1);
    CHECK(!ui_app.pbank.on);
    ev_tap(PLAY);
    CHECK(ui_app.pads_run && !ui_stub_pseq_run && ui_stub_clock_run);
    ev_tap(PLAY);
}

TEST(pseq_patterns_stopped_at_once_running_at_the_patterns_end) {
    pads_section();
    steps_mode();
    pseq_bank_t *b = &ui_app.pbank;
    ev_tap(PADK(0));                                                     // pattern 1: a hit
    field_turn(F_PAT, 1);                                                // Pat: stopped, taken at once
    CHECK_EQ(b->cur, 1);
    CHECK_EQ(pat()->n, 0);
    ev_tap(PADK(3));                                                     // pattern 2: its own hit
    CHECK_EQ(b->pat[0].n, 1); CHECK_EQ(b->pat[1].n, 1);
    CHECK_EQ(ui_stub_pseq.hit[0].step, 3);
    field_turn(F_PAT, -1);
    CHECK_EQ(b->cur, 0);
    field_turn(F_PAT, -1);                                               // 16 patterns: before the first is the last
    CHECK_EQ(b->cur, PSEQ_PATTERNS - 1);
    field_turn(F_PAT, 1);
    // running: the picked pattern is handed over as the next one and taken when the engine went on to it
    ev_tap(PLAY);
    field_turn(F_PAT, 1);
    CHECK_EQ(b->cur, 0); CHECK_EQ(b->next, 1);
    CHECK_EQ(ui_stub_pseq_queued, 1);
    CHECK_EQ(ui_stub_pseq_next.hit[0].step, 3);
    took();
    CHECK_EQ(b->cur, 1); CHECK_EQ(b->next, -1);
    CHECK_EQ(ui_stub_pseq.hit[0].step, 3);
    CHECK_EQ(ui_stub_pseq_queued, -1);
    ev_tap(PLAY);
}

TEST(pseq_the_song_list_edits_entries) {
    pads_section();
    steps_mode();
    pseq_bank_t *b = &ui_app.pbank;
    song_list();
    CHECK(pads_ui_song_shown(&ui_app.ui));
    CHECK_EQ(b->len, 1); CHECK_EQ(b->sel, 0);
    song_col(C_ADD);
    ev_tap(CTL_JOY_SW); ev_tap(CTL_JOY_SW);                              // two copies after it: the cursor follows
    CHECK_EQ(b->len, 3); CHECK_EQ(b->sel, 2);
    song_col(C_PAT); ev_turn(CTL_ENC_B, 2);
    CHECK_EQ(b->song[2].pat, 2); CHECK_EQ(b->cur, 2);                    // stopped: STEPS shows the entry's pattern
    ev_tap(CTL_JOY_UP);
    CHECK_EQ(b->sel, 1); CHECK_EQ(b->cur, 0);
    song_col(C_REP); ev_turn(CTL_ENC_B, 3);
    CHECK_EQ(b->song[1].rep, 4);
    ev_turn(CTL_ENC_B, -10);
    CHECK_EQ(b->song[1].rep, 1);
    ev_turn(CTL_ENC_B, 1);
    // Mute + pad: the entry's mutes, not the pad's own
    ev_press(MUTE); ev_tap(PADK(2)); ev_release(MUTE);
    CHECK(b->song[1].mutes == (1ull << 2)); CHECK(!ui_app.pads.pad[2].mute);
    // the loop: on this entry, grown to another, off
    song_col(C_LOOP); ev_tap(CTL_JOY_SW);
    CHECK(b->loop_on && b->loop_a == 1 && b->loop_b == 1);
    ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_SW);
    CHECK(b->loop_on && b->loop_a == 1 && b->loop_b == 2);
    ev_tap(CTL_JOY_SW);
    CHECK(!b->loop_on);
    ev_tap(CTL_JOY_SW);                                                  // on entry 3 again ...
    song_col(C_DEL); ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_SW);   // ... and entry 1 goes: it moves down with it
    CHECK_EQ(b->len, 2); CHECK(b->loop_on && b->loop_a == 1 && b->loop_b == 1);
    CHECK_EQ(b->song[0].rep, 2); CHECK_EQ(b->song[1].pat, 2);
    ev_tap(CTL_JOY_SW); ev_tap(CTL_JOY_SW);
    CHECK_EQ(b->len, 1);                                                 // the only entry stays
    for (int i = 0; i < 70; i++) { song_col(C_ADD); ev_tap(CTL_JOY_SW); }
    CHECK_EQ(b->len, PSEQ_SONG);
    CHECK_EQ(b->sel, PSEQ_SONG - 1);
    ev_tap(BACK);                                                        // the settings, on List
    CHECK(ui_app.ui.pseq_setup && !ui_app.ui.pseq_song && ui_app.ui.pseq_row == 6);
}

TEST(pseq_the_song_plays_from_the_selected_entry_and_stops_at_the_end) {
    pads_section();
    steps_mode();
    pseq_bank_t *b = &ui_app.pbank;
    ev_tap(PADK(0));                                                     // pattern 1: step 1
    field_turn(F_PAT, 1);
    ev_tap(PADK(3));                                                     // pattern 2: step 4
    b->len = 3;
    b->song[0] = (pseq_entry_t){0, 0, 1};
    b->song[1] = (pseq_entry_t){1ull << 5, 1, 2};                        // pattern 2 twice, pad A6 silent
    b->song[2] = (pseq_entry_t){0, 0, 1};
    b->sel = 1;
    field_turn(F_SONG, 1);                                               // Song On
    CHECK(b->song_on);
    ev_tap(PLAY);
    CHECK_EQ(b->pos, 1); CHECK_EQ(b->pass, 0); CHECK_EQ(b->cur, 1);
    CHECK(ui_stub_pseq_mutes == (1ull << 5));
    CHECK_EQ(ui_stub_pseq_queued, 1);                                    // its second time
    // a hand mute while it plays: that pad turned round until the next entry, the pad's own setting untouched
    ev_press(MUTE); ev_tap(PADK(0)); ev_tap(PADK(5)); ev_release(MUTE);
    ev_idle(1);
    CHECK(b->flip == ((1ull << 0) | (1ull << 5)));
    CHECK(ui_stub_pads_flip == b->flip);
    CHECK(!ui_app.pads.pad[0].mute);
    CHECK(pseq_pad_muted(b, 0, false) && !pseq_pad_muted(b, 5, false));
    took();
    CHECK_EQ(b->pos, 1); CHECK_EQ(b->pass, 1);
    CHECK(b->flip != 0);                                                 // the same entry: it stays
    CHECK_EQ(ui_stub_pseq_queued, 0);                                    // then entry 3, pattern 1
    CHECK(ui_stub_pseq_next_mutes == 0);
    took();
    CHECK_EQ(b->pos, 2); CHECK_EQ(b->cur, 0);
    CHECK(b->flip == 0 && ui_stub_pads_flip == 0 && ui_stub_pseq_mutes == 0);
    CHECK_EQ(ui_stub_pseq_queued, PSEQ_END);                             // after the last: nothing
    took();
    CHECK(!ui_app.pads_run && !ui_stub_pseq_run && !ui_stub_clock_run);
    CHECK_EQ(b->pos, PSEQ_NONE); CHECK_EQ(b->cur, 1);                    // ready to play from the selected entry again
    CHECK_EQ(ui_stub_pseq_queued, -1);
    // the loop: entry 3 round and round
    b->sel = 2; b->loop_on = 1; b->loop_a = b->loop_b = 2;
    ev_tap(PLAY);
    CHECK_EQ(b->pos, 2);
    for (int i = 0; i < 3; i++) { CHECK_EQ(ui_stub_pseq_queued, 0); took(); CHECK_EQ(b->pos, 2); CHECK(ui_app.pads_run); }
    // Song off while it runs: the playing pattern loops, nothing follows; on again: the selected entry after this pass
    field_turn(F_SONG, -1);
    ev_idle(1);
    CHECK_EQ(ui_stub_pseq_queued, -1); CHECK_EQ(b->pos, PSEQ_NONE);
    b->sel = 1;
    field_turn(F_SONG, 1);
    ev_idle(1);
    CHECK_EQ(ui_stub_pseq_queued, 1);
    took();
    CHECK_EQ(b->pos, 1); CHECK_EQ(b->pass, 0);
    // an entry changed while its pattern is the queued one: handed over again
    b->song[1].mutes = 1ull << 9;
    ev_idle(1);
    CHECK(ui_stub_pseq_next_mutes == (1ull << 9) && ui_stub_pseq_mutes == (1ull << 9));
    ev_tap(PLAY);
    // stopped: Mute + pad is the pad's own setting again
    ev_press(MUTE); ev_tap(PADK(1)); ev_release(MUTE);
    CHECK(ui_app.pads.pad[1].mute);
}

TEST(pseq_a_hit_has_a_pitch_and_the_song_has_a_text) {
    pads_section();
    steps_mode();
    ev_tap(PADK(2));
    const pseq_hit_t *h = &pat()->hit[pseq_find(pat(), 0, 2)];
    field_turn(F_PIT, 7);
    CHECK_EQ(h->pitch, 7);
    ev_idle(1);
    CHECK_EQ(ui_stub_pseq.hit[0].pitch, 7);
    for (int i = 0; i < 6; i++) field_turn(F_PIT, -16);                  // (a turn gives 16 steps at most)
    CHECK_EQ(h->pitch, -PSEQ_PITCH_MAX);
    static char txt[STORAGE_FILE_MAX];
    CHECK(pseq_to_text(pat(), txt, sizeof txt) > 0 && strstr(txt, "hit 0 2 16 100 1 1 -48\n") != NULL);
    pseq_pattern_t back;
    CHECK(pseq_from_text(&back, txt));
    CHECK_EQ(pseq_hash(&back), pseq_hash(pat()));
    CHECK(pseq_from_text(&back, "padpattern 16 0 2 0\nhit 1 2\nhit 3 4 8\nh 5 6 16 100 1 1 12\n"));   // no pitch: 0; "h" is "hit"
    CHECK_EQ(back.n, 3);
    CHECK_EQ(back.hit[pseq_find(&back, 1, 2)].pitch, 0);
    CHECK_EQ(back.hit[pseq_find(&back, 3, 4)].level, 7);
    CHECK_EQ(back.hit[pseq_find(&back, 5, 6)].pitch, 12);
    // a pattern with every value of every hit set still fits its file
    pseq_clear(&back);
    back.steps = 64; back.swing = 50; back.rate = SQR_COUNT - 1; back.dir = SQD_COUNT - 1;
    for (int i = 0; i < PSEQ_HITS; i++) {
        CHECK(pseq_put(&back, 63 - i / 50, 10 + i % 50, 16, 100, 4, 64));   // (two figures each: the longest lines)
        back.hit[i].pitch = -PSEQ_PITCH_MAX;
        if (i % 3 == 0) back.hit[i].nudge = PSEQ_NUDGE_MAX;                   // (a nudge on every hit as well would not fit a card file any more: 160 hits of 27 characters)
    }
    const int n = pseq_to_text(&back, txt, sizeof txt);
    printf("    %d hits with every value: %d characters of %d\n", PSEQ_HITS, n, STORAGE_FILE_MAX);
    CHECK(n > 0 && strstr(txt, "\nh 63 10 ") != NULL);
    pseq_pattern_t again;
    CHECK(pseq_from_text(&again, txt));
    CHECK_EQ(pseq_hash(&again), pseq_hash(&back));
    // the song: entries, times, mutes and the loop; the files of before read as they are
    static pseq_pattern_t pats[PSEQ_PATTERNS];
    static pseq_entry_t song[PSEQ_SONG], song2[PSEQ_SONG];
    pseq_bank_t a, c;
    pseq_bank_init(&a, pats, song);
    a.len = 3; a.song_on = 1; a.loop_on = 1; a.loop_a = 1; a.loop_b = 2;
    a.song[0] = (pseq_entry_t){0, 15, 1};
    a.song[1] = (pseq_entry_t){0x8000000000000001ull, 3, 64};
    a.song[2] = (pseq_entry_t){0xFF00ull, 0, 2};
    CHECK(pseq_bank_to_text(&a, txt, sizeof txt) > 0);
    CHECK(strstr(txt, "padseq 1 1 1 1 2 3\nchain 16 4x64:8000000000000001 1x2:ff00\n") != NULL);
    pseq_bank_init(&c, pats, song2);
    CHECK(pseq_bank_from_text(&c, txt));
    CHECK_EQ(c.len, 3); CHECK(c.song_on && c.loop_on && c.loop_a == 1 && c.loop_b == 2);
    CHECK(c.song[1].mutes == 0x8000000000000001ull && c.song[1].rep == 64 && c.song[1].pat == 3);
    CHECK(c.song[0].pat == 15 && c.song[2].mutes == 0xFF00ull);
    CHECK(pseq_bank_from_text(&c, "padseq 1 3 1\nchain 2 2 1\n"));
    CHECK_EQ(c.len, 3); CHECK(!c.loop_on);
    CHECK(c.song[0].pat == 1 && c.song[0].rep == 1 && c.song[0].mutes == 0 && c.song[2].pat == 0);
    // every entry at its longest
    a.len = PSEQ_SONG; a.loop_b = PSEQ_SONG - 1;
    for (int i = 0; i < PSEQ_SONG; i++) a.song[i] = (pseq_entry_t){0xFFFFFFFFFFFFFFFFull, 15, 64};
    CHECK(pseq_bank_to_text(&a, txt, sizeof txt) > 0);
}

TEST(pseq_a_hit_has_a_nudge_that_is_saved_and_sent) {
    pads_section();
    steps_mode();
    ev_tap(PADK(2));
    const pseq_hit_t *h = &pat()->hit[pseq_find(pat(), 0, 2)];
    CHECK_EQ(h->nudge, 0);
    field_turn(F_NUD, 4);
    CHECK_EQ(h->nudge, 4);
    ev_idle(1);
    CHECK_EQ(ui_stub_pseq.hit[0].nudge, 4);
    for (int i = 0; i < 3; i++) field_turn(F_NUD, 16);
    CHECK_EQ(h->nudge, PSEQ_NUDGE_MAX);
    char s[24];
    pseq_hit_format(h, PSH_NUDGE, s, (int)sizeof s);
    CHECK_STR(s, "+45%");
    field_turn(F_NUD, -64);
    pseq_hit_format(h, PSH_NUDGE, s, (int)sizeof s);
    CHECK_STR(s, "On time");
    field_turn(F_NUD, 2);
    static char txt[STORAGE_FILE_MAX];
    CHECK(pseq_to_text(pat(), txt, sizeof txt) > 0 && strstr(txt, "hit 0 2 16 100 1 1 0 2\n") != NULL);   // (the pitch before it is written out)
    pseq_pattern_t back;
    CHECK(pseq_from_text(&back, txt));
    CHECK_EQ(back.hit[pseq_find(&back, 0, 2)].nudge, 2);
    CHECK_EQ(pseq_hash(&back), pseq_hash(pat()));
    CHECK(pseq_from_text(&back, "padpattern 16 0 2 0\nhit 1 2 16 100 1 1 12\n"));                // a file of before: on time
    CHECK_EQ(back.hit[pseq_find(&back, 1, 2)].nudge, 0);
}

TEST(pseq_live_record_writes_the_pads_played_to_the_nearest_step) {
    pads_section();
    ui_app.pads.pad[1].mode = PAD_GATE;
    ev_press(SELECT); ev_tap(REC); ev_release(SELECT);                   // Select + Rec: the pattern's record, not the audio capture
    CHECK(ui_app.prec.armed && ui_app.ui.pseq_rec);
    CHECK_EQ(ui_stub_cap_state, CAPTURE_ST_IDLE);
    ev_tap(PADK(0));                                                     // the clock does not run: a pad only plays
    CHECK_EQ(pat()->n, 0);
    ev_tap(PLAY);
    const int pushes = ui_stub_pad_pushes;
    ui_stub_pseq_pos = 4; ui_stub_pseq_frac = 40; ui_stub_pseq_count = 4;
    ev_tap(PADK(0));                                                     // early in step 5: step 5
    ev_idle(1);
    CHECK_EQ(ui_stub_pad_pushes, pushes + 1);                            // it sounded under the finger
    CHECK(pseq_find(pat(), 0, 4) >= 0);
    ui_stub_pseq_pos = 8; ui_stub_pseq_frac = 220; ui_stub_pseq_count = 8;
    ev_press(PADK(1));                                                   // the gate pad, late in step 9: step 10 ...
    ev_idle(2);
    CHECK(pseq_find(pat(), 1, 9) < 0);                                   // ... written only once the playhead is there
    ui_stub_pseq_pos = 12; ui_stub_pseq_frac = 30; ui_stub_pseq_count = 12;
    ev_release(PADK(1));
    ev_idle(1);
    const int at = pseq_find(pat(), 1, 9);
    CHECK(at >= 0);
    if (at >= 0) CHECK_EQ(pat()->hit[at].len, 3 - 1);                    // held from step 10 into step 13: three steps
    // late on the last step: the first one
    ui_stub_pseq_pos = 15; ui_stub_pseq_frac = 250; ui_stub_pseq_count = 31;
    ev_tap(PADK(2));
    ui_stub_pseq_pos = 0; ui_stub_pseq_frac = 5; ui_stub_pseq_count = 32;
    ev_idle(1);
    CHECK(pseq_find(pat(), 2, 0) >= 0);
    ev_idle(1);                                                          // (the engine gets it at the next step)
    CHECK_EQ(ui_stub_pseq.n, pat()->n);
    ev_press(SELECT); ev_tap(REC); ev_release(SELECT);
    CHECK(!ui_app.prec.armed);
    const int n = pat()->n;
    ev_tap(PADK(3));
    ev_idle(1);
    CHECK_EQ(pat()->n, n);
    ev_tap(REC);                                                         // Rec alone is still the capture
    CHECK(ui_stub_cap_state != CAPTURE_ST_IDLE);
    ev_tap(REC);
    ev_tap(PLAY);
    ui_stub_pseq_pos = -1;
}

static char buf[STORAGE_FILE_MAX];

TEST(pseq_patterns_are_saved_by_themselves_and_come_back) {
    ui_stub_ramcard(true);
    pads_section();
    CHECK(storage_read("system/config/padseq.cfg", buf, sizeof buf) < 0);
    steps_mode();
    ev_tap(PADK(0)); ev_tap(PADK(6));
    field_turn(F_RTCH, 1);                                                    // step 7: a ratchet of 2
    field_turn(F_PAT, 2);                                                    // pattern 3
    ev_tap(PADK(9));
    field_turn(F_STEPS, -4);
    ev_idle(20);
    CHECK(storage_read("system/config/padpat1.cfg", buf, sizeof buf) < 0);    // not at once
    ev_idle(900);
    CHECK(storage_read("system/config/padseq.cfg", buf, sizeof buf) > 0 && strstr(buf, "padseq 1 3 0 0 1 1\nchain 1\n") != NULL);
    CHECK(storage_read("system/config/padpat1.cfg", buf, sizeof buf) > 0);
    CHECK(strstr(buf, "hit 0 0\n") != NULL && strstr(buf, "hit 0 6 16 100 2\n") != NULL);
    CHECK(storage_read("system/config/padpat3.cfg", buf, sizeof buf) > 0 && strstr(buf, "padpattern 12 0 2 0\n") != NULL);
    CHECK(storage_read("system/config/padpat2.cfg", buf, sizeof buf) < 0);
    CHECK(!persist_changed(&ui_app.keep, KEEP_PSEQ));
    ui_fresh();                                                          // power off, power on
    CHECK_EQ(ui_app.pbank.cur, 2);
    CHECK_EQ(pat()->steps, 12);
    CHECK(pseq_find(pat(), 0, 9) >= 0);
    CHECK_EQ(ui_app.pbank.pat[0].n, 2);
    CHECK(pseq_find(&ui_app.pbank.pat[0], 0, 6) >= 0 && ui_app.pbank.pat[0].hit[pseq_find(&ui_app.pbank.pat[0], 0, 6)].ratchet == 1);
    CHECK(!persist_changed(&ui_app.keep, KEEP_PSEQ));
    ui_stub_ramcard(false);
}

// The user, 2026-12-05: the pattern's settings behind a cog on STEPS, as SEQ SETUP behind the SEQUENCER page's.
TEST(the_steps_cog_opens_the_patterns_settings_and_back_comes_back_to_it) {
    pads_section();
    steps_mode();
    CHECK(ui_app.ui.pad_steps);
    ev_tap(CTL_JOY_UP);                                                  // from the first row of steps: the header's cog (ADR-063)
    CHECK(ui_app.ui.cog_sel && !ui_app.ui.view_sel);
    ev_tap(CTL_JOY_UP);
    CHECK(ui_app.ui.view_sel && !ui_app.ui.cog_sel);
    ev_tap(CTL_JOY_DOWN);
    CHECK(ui_app.ui.cog_sel);
    ev_tap(CTL_JOY_SW);                                                  // its push: the settings, on Steps
    CHECK(ui_app.ui.pseq_setup && ui_app.ui.pseq_row == 0);
    const int steps = pat()->steps;
    ev_turn(CTL_ENC_B, 1);
    CHECK(pat()->steps != steps);
    ev_tap(CTL_JOY_DOWN);                                                // two columns: down = Swing
    CHECK_EQ(ui_app.ui.pseq_row, 2);
    ev_tap(BACK);                                                        // Back: the steps, on the cog
    CHECK(!ui_app.ui.pseq_setup && ui_app.ui.cog_sel && ui_app.ui.pad_steps);
    ev_tap(BACK);                                                        // then out of step mode
    CHECK(!ui_app.ui.pad_steps);
}

/* ---------------- the sample sequencer (ADR-060 stage 3): the SEQUENCER page on 7 samples, inside STEPS ---------------- */

extern seq_t ui_stub_sseq;
extern int ui_stub_sseq_sets;

static seq_t *smp(void) { return &ui_app.sseq; }
static void smp_page(void) { pads_section(); steps_mode(); ui_app.ui.pseq_row = 8; ev_tap(CTL_JOY_SW); }      // STEPS' Samples field
static void smp_menu(int item) {                                          // the step's pie: that option (SQM_*, on its first page)
    ev_tap(CTL_JOY_SW);
    uint8_t slot[PIE_SLOTS];
    seq_menu_pie(&ui_app.sseq, false, slot);
    for (int k = 0; k < PIE_SLOTS; k++) if (slot[k] == item) ui_app.ui.smp_item = (uint8_t)k;
    ev_tap(CTL_JOY_SW);
}

TEST(the_samples_field_opens_the_sample_sequencer_and_back_comes_back_to_steps) {
    smp_page();
    CHECK(ui_app.ui.pad_smp && ui_app.ui.pad_steps);
    CHECK(smp()->samples == 1);
    ev_tap(BACK);
    CHECK(!ui_app.ui.pad_smp && ui_app.ui.pad_steps);
    ev_tap(BACK);
    CHECK(!ui_app.ui.pad_steps);
    steps_mode(); ui_app.ui.pseq_row = 8; ev_tap(CTL_JOY_SW);              // in again; step mode off and on: STEPS first
    ev_tap(BACK);
    ev_tap(BACK);
    steps_mode();
    CHECK(!ui_app.ui.pad_smp);
}

TEST(the_sample_sequencers_notes_are_its_seven_samples) {
    smp_page();
    seq_t *q = smp();
    CHECK(seq_step_is_rest(&q->step[0]));                                 // it starts blank
    smp_menu(SQM_NOTE);                                                          // Add sample
    CHECK(!seq_step_is_rest(&q->step[0]));
    CHECK_EQ(q->step[0].note[0], SEQ_NOTE_MIN);
    ev_turn(CTL_ENC_B, 40);                                               // encoder B: up through the samples, no further
    CHECK_EQ(q->step[0].note[0], SEQ_NOTE_MIN + SEQ_SAMPLES - 1);
    char t[8];
    seq_note_label(q, q->step[0].note[0], t, sizeof t);
    CHECK_STR(t, "A7");                                                   // the first pad is A1: sample 7 is pad 7
    ev_turn(CTL_ENC_B, -40);
    CHECK_EQ(q->step[0].note[0], 0);                                      // below the first: none
    CHECK(!ui_app.ui.pad_edit && ui_app.sseq.pos < 0);
    // the synth's sequencer is where it was
    CHECK(!ui_app.seq.samples);
}

TEST(the_sample_sequencers_setup_is_a_list_and_its_first_pad_moves_the_samples) {
    smp_page();
    seq_t *q = smp();
    ev_tap(CTL_JOY_UP);                                                   // past the top: the header's cog
    CHECK(ui_app.ui.cog_sel);
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.smp_open, SEQ_SETUP);
    uint8_t id[SQP_COUNT];
    const int n = seq_setup_ids(q, id);
    int at = 0;
    while (at < n && id[at] != SQP_TRANSPOSE) at++;
    CHECK(at < n);
    ui_app.ui.smp_item = (uint8_t)at;
    ev_turn(CTL_ENC_B, 3);
    CHECK_EQ(q->transpose, 3);
    char v[12];
    seq_param_format(q, SQP_TRANSPOSE, v, sizeof v); CHECK_STR(v, "A4");
    for (int i = 0; i < 5; i++) ev_turn(CTL_ENC_B, 16);
    CHECK_EQ(q->transpose, SEQ_FIRST_PAD_MAX);                            // its 7 samples end on the last pad
    ev_tap(BACK);
    CHECK_EQ(ui_app.ui.smp_open, SEQ_WALK);
    CHECK(smp()->how.mode == SEQ_MODE_LIST);
}

TEST(a_type_other_than_poly_keeps_the_sample_sequencers_notes_among_its_samples) {
    smp_page();
    seq_t *q = smp();
    for (int m = 1; m < SEQ_MODES; m++) {
        seq_mode_set(q, m);
        for (int k = 0; k < SEQ_MAX_STEPS; k++)
            for (int v = 0; v < SEQ_CHORD; v++) {
                const int n = q->step[k].note[v];
                if (n) CHECK(n >= SEQ_NOTE_MIN && n < SEQ_NOTE_MIN + SEQ_SAMPLES);
            }
    }
    char msg[32];
    seq_mode_set(q, SEQ_MODE_LIST);
    q->step[0].note[0] = SEQ_NOTE_MIN + 3;
    seq_tool_apply(q, SQT_RND_NOTE, SQS_ALL, 0, msg, sizeof msg);
    CHECK(q->step[0].note[0] >= SEQ_NOTE_MIN && q->step[0].note[0] < SEQ_NOTE_MIN + SEQ_SAMPLES);
    q->last_note = 90;
    seq_step_clear(&q->step[1]);
    seq_note_toggle(q, 1, 0);                                             // a new note: a sample, whatever was entered last
    CHECK(q->step[1].note[0] >= SEQ_NOTE_MIN && q->step[1].note[0] < SEQ_NOTE_MIN + SEQ_SAMPLES);
}

TEST(the_sample_sequencer_plays_with_the_pads_clock_and_only_there) {
    smp_page();
    seq_t *q = smp();
    q->step[0].note[0] = SEQ_NOTE_MIN + 2; q->transpose = 8;
    ev_idle(2);
    CHECK(!ui_stub_sseq.running);                                         // the clock is stopped
    ev_tap(BACK); ev_tap(BACK);
    ev_tap(PLAY);                                                         // the Pads clock runs
    ev_idle(2);
    CHECK(ui_stub_sseq.running && ui_stub_sseq.samples);
    CHECK_EQ(ui_stub_sseq.transpose, 8);                                  // the first pad goes over as the transpose (the bridge makes it the engine's)
    CHECK_EQ(ui_stub_sseq.step[0].note[0], SEQ_NOTE_MIN + 2);
    app_set_section(&ui_app, false);                                      // the synth section: it stops
    ev_idle(2);
    CHECK(!ui_stub_sseq.running);
}

TEST(the_sample_sequencers_pattern_is_kept_on_the_card_and_comes_back) {
    static char buf[STORAGE_FILE_MAX];
    ui_stub_ramcard(true);
    smp_page();
    seq_t *q = smp();
    smp_menu(SQM_NOTE);
    ev_turn(CTL_ENC_B, 2);                                                // sample 3 on step 1
    q->transpose = 16;
    seq_mode_set(q, SEQ_MODE_EUCLID);
    q->steps = 3;
    ev_idle(20);
    CHECK(storage_read("system/config/smpseq.cfg", buf, sizeof buf) < 0); // not at once
    ev_idle(900);
    CHECK(storage_read("system/config/smpseq.cfg", buf, sizeof buf) > 0 && strstr(buf, "mode euclid") != NULL);
    CHECK(!persist_changed(&ui_app.keep, KEEP_SSEQ));
    ui_fresh();                                                           // power off, power on
    q = smp();
    CHECK(q->samples == 1);
    CHECK_EQ(q->transpose, 16);
    CHECK_EQ(q->how.mode, SEQ_MODE_EUCLID);
    CHECK_EQ(q->steps, 3);
    CHECK(!persist_changed(&ui_app.keep, KEEP_SSEQ));
    ui_stub_ramcard(false);
}

extern int ui_stub_sseq_pos, ui_stub_sseq_frac;
extern uint32_t ui_stub_sseq_count;

TEST(the_sample_sequencer_is_switched_off_in_its_setup_and_stays_off) {
    ui_stub_ramcard(true);
    smp_page();
    seq_t *q = smp();
    ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_SW);                               // the header's cog: the setup list, on Seq
    ev_turn(CTL_ENC_B, -1);
    CHECK_EQ(q->off, 1);
    char v[8];
    seq_param_format(q, SQP_ON, v, sizeof v); CHECK_STR(v, "Off");
    ev_tap(BACK); ev_tap(BACK); ev_tap(BACK);
    ev_tap(PLAY); ev_idle(2);
    CHECK(!ui_stub_sseq.running);                                         // the clock runs, it does not
    ev_idle(900);
    ui_fresh();
    CHECK_EQ(smp()->off, 1);
    CHECK(!persist_changed(&ui_app.keep, KEEP_SSEQ));
    CHECK(seq_param_adjust(smp(), SQP_ON, 1));
    CHECK_EQ(smp()->off, 0);
    seq_param_format(&ui_app.seq, SQP_ON, v, sizeof v); CHECK_STR(v, "--");   // the synth's sequencer has no such setting
    CHECK(!seq_param_adjust(&ui_app.seq, SQP_ON, -1));
    ui_stub_ramcard(false);
}

TEST(a_pad_played_on_the_samples_page_is_recorded_as_its_sample) {
    smp_page();
    seq_t *q = smp();
    ev_tap(PLAY); ev_idle(2);
    ev_press(SELECT); ev_tap(REC); ev_release(SELECT);
    CHECK(ui_app.prec.armed);
    ui_stub_sseq_pos = 4; ui_stub_sseq_frac = 10; ui_stub_sseq_count = 4; ev_idle(1);
    ev_press(PADK(2));                                                    // pad 3: sample 3, near step 5
    ev_release(PADK(2));
    ev_idle(2);
    CHECK_EQ(q->step[4].note[0], SEQ_NOTE_MIN + 2);
    CHECK_EQ(q->step[4].len, 1);
    CHECK_EQ(pat()->n, 0);                                                // not into the pads' STEPS
    q->transpose = 4;                                                     // the first pad is 5: pad 1 is not one of the 7
    ev_press(PADK(0)); ev_release(PADK(0));
    ev_idle(2);
    CHECK_EQ(q->step[4].note[1], 0);
    ui_stub_sseq_pos = 7; ui_stub_sseq_frac = 200; ui_stub_sseq_count = 7; ev_idle(1);
    ev_press(PADK(5)); ev_release(PADK(5));                               // late in step 8: the next one, written when it comes
    ev_idle(2);
    CHECK(seq_step_is_rest(&q->step[8]));
    ui_stub_sseq_pos = 8; ui_stub_sseq_frac = 0; ui_stub_sseq_count = 8; ev_idle(2);
    CHECK_EQ(q->step[8].note[0], SEQ_NOTE_MIN + 1);
    ui_stub_sseq_pos = -1;
}

TEST(the_column_knobs_set_the_samples_page_step_once_they_have_moved) {
    smp_page();
    seq_t *q = smp();
    app_pads_knob(&ui_app, 3, INPUT_VALUE_MAX / 2);                       // Vel: first seen, nothing written
    CHECK_EQ(q->step[0].vel, SEQ_VEL_DEFAULT);
    app_pads_knob(&ui_app, 3, INPUT_VALUE_MAX);
    CHECK_EQ(q->step[0].vel, 127);
    app_pads_knob(&ui_app, 1, 0);                                         // Smp
    app_pads_knob(&ui_app, 1, INPUT_VALUE_MAX);
    CHECK_EQ(q->step[0].note[0], SEQ_NOTE_MIN + SEQ_SAMPLES - 1);
    CHECK_EQ(ui_app.seq.step[0].vel, SEQ_VEL_DEFAULT);                    // the synth's pattern is not touched
    legend_cell_t c;
    app_pads_knob_cell(&ui_app, 0, &c);
    CHECK_STR(c.label, "Smp");
    CHECK_EQ(c.state, 1);
}

/* ---------------- the pattern tools and Undo ---------------- */

// Back held, a pad pushed: that pad's track (the list opens at Back's release).
static void back_pad(control_id_t pad) { ev_press(BACK); ev_tap(pad); ev_release(BACK); }
// The pattern's tools: STEPS' settings, Tools.
static void tools_field(void) { ui_app.ui.pseq_setup = true; ui_app.ui.pseq_song = false; ui_app.ui.pseq_row = 7; ev_tap(CTL_JOY_SW); }
static bool tool(const char *name) { const bool ok = ui_list_pick(name); ev_idle(1); return ok; }
static uint64_t track(int pad) { return pseq_track(pat(), pad); }

TEST(pseq_tools_on_a_tracks_hits_and_on_the_patterns) {
    pseq_pattern_t p;
    pseq_clear(&p);
    static pseq_clip_t c;
    c.kind = PSC_NONE;
    CHECK_EQ(pseq_paste(&p, 0, &c), PSW_NOTHING);
    CHECK(pseq_put(&p, 0, 0, 16, 100, 1, 1) && pseq_put(&p, 0, 15, 8, 100, 1, 1) && pseq_put(&p, 5, 4, 16, 100, 1, 1));
    pseq_copy(&p, 0, &c);
    CHECK_EQ(c.p.n, 2); CHECK_EQ(c.kind, PSC_TRACK);
    CHECK_EQ(pseq_paste(&p, -1, &c), PSW_TRACK);                         // a track cannot replace a pattern
    CHECK_EQ(pseq_paste(&p, 7, &c), PSW_OK);                             // onto another pad
    CHECK(pseq_track(&p, 7) == (1ull | 1ull << 15) && p.n == 5);
    CHECK_EQ(p.hit[pseq_find(&p, 7, 15)].level, 7);
    pseq_shift(&p, 7, 1);
    CHECK(pseq_track(&p, 7) == (1ull << 1 | 1ull) && pseq_track(&p, 0) == (1ull | 1ull << 15));
    pseq_shift(&p, -1, -1);
    CHECK(pseq_track(&p, 5) == 1ull << 3 && pseq_track(&p, 0) == (1ull << 14 | 1ull << 15));
    CHECK(pseq_double(&p));
    CHECK(p.steps == 32 && p.n == 10 && pseq_track(&p, 5) == (1ull << 3 | 1ull << 19));
    CHECK(pseq_double(&p) && p.steps == 64 && !pseq_double(&p));
    pseq_wipe(&p, 5);
    CHECK(pseq_track(&p, 5) == 0 && p.n == 16);
    pseq_copy(&p, -1, &c);
    pseq_wipe(&p, -1);
    CHECK(p.n == 0 && p.steps == 64);
    CHECK_EQ(pseq_paste(&p, -1, &c), PSW_OK);
    CHECK_EQ(p.n, 16);
    CHECK_EQ(pseq_paste(&p, 9, &c), PSW_OK);                             // from a copied pattern: that pad's own (it has none)
    CHECK(pseq_track(&p, 9) == 0 && p.n == 16);
    // no room: nothing changes
    pseq_clear(&p);
    for (int i = 0; i < PSEQ_HITS - 1; i++) CHECK(pseq_put(&p, i / 16, i % 16, 16, 100, 1, 1));
    CHECK(!pseq_double(&p) && p.n == PSEQ_HITS - 1 && p.steps == 16);
    pseq_copy(&p, 0, &c);
    CHECK_EQ(pseq_paste(&p, 63, &c), PSW_FULL);
    CHECK_EQ(p.n, PSEQ_HITS - 1);
}

TEST(pseq_back_and_a_pad_open_its_tools_and_back_alone_is_still_back) {
    pads_section();
    steps_mode();
    ev_tap(PADK(0)); ev_tap(PADK(5));                                    // pad A1: steps 1 and 6
    back_pad(PADK(0));                                                   // ... its tools
    CHECK(ui_app.ui.pad_steps);
    CHECK_EQ(pat()->n, 2);                                               // (no step was set by that key)
    CHECK(tool("Copy"));
    back_pad(PADK(2));
    CHECK_EQ(ui_app.ui.pad_cur, 2);
    CHECK(tool("Paste"));
    CHECK(track(2) == (1ull | 1ull << 5));
    back_pad(PADK(2));
    CHECK(tool("Shift >"));
    CHECK(track(2) == (1ull << 1 | 1ull << 6));
    back_pad(PADK(2));
    CHECK(tool("Clear"));
    CHECK(track(2) == 0 && track(0) != 0);
    back_pad(PADK(0));
    CHECK(!ui_list_pick("Double"));                                      // a track's list has no Double
    ev_tap(BACK);                                                        // (the list closed)
    CHECK(ui_app.ui.pad_steps);
    // Back alone, let go: out of step mode
    ev_press(BACK);
    CHECK(ui_app.ui.pad_steps);
    ev_release(BACK);
    CHECK(!ui_app.ui.pad_steps);
    // over the grid too
    back_pad(PADK(0));
    CHECK(tool("Clear"));
    CHECK_EQ(pat()->n, 0);
}

TEST(pseq_the_patterns_tools_and_eight_levels_of_undo) {
    pads_section();
    steps_mode();
    ev_tap(PADK(0));
    tools_field();
    CHECK(tool("Double"));
    CHECK_EQ(pat()->steps, 32); CHECK_EQ(pat()->n, 2);
    tools_field(); CHECK(tool("Copy"));
    ui_app.ui.pseq_setup = false;
    field_turn(F_PAT, 1);
    tools_field(); CHECK(tool("Paste"));
    CHECK_EQ(pat()->steps, 32); CHECK_EQ(pat()->n, 2);
    tools_field(); CHECK(tool("Undo"));                                  // the paste: the empty pattern of before, its length too
    CHECK_EQ(pat()->n, 0); CHECK_EQ(pat()->steps, 16);
    tools_field(); CHECK(tool("Undo"));                                  // the double, in pattern 1
    CHECK_EQ(ui_app.pbank.pat[0].steps, 16); CHECK_EQ(ui_app.pbank.pat[0].n, 1);
    tools_field(); CHECK(tool("Undo"));                                  // the hit
    CHECK_EQ(ui_app.pbank.pat[0].n, 0);
    tools_field(); CHECK(tool("Undo"));                                  // nothing left
    CHECK_EQ(ui_app.pbank.pat[0].n, 0);
    ui_app.ui.pseq_setup = false;
    field_turn(F_PAT, -1);
    // eight levels: ten hits, eight come back
    for (int i = 0; i < 10; i++) ev_tap(PADK(i));
    for (int i = 0; i < 9; i++) { tools_field(); CHECK(tool("Undo")); }
    CHECK_EQ(pat()->n, 2);
    ui_app.ui.pseq_setup = false;
    // a value turned step by step is one level; another value another
    ui_app.ui.pseq_step = 0;
    for (int i = 0; i < 4; i++) field_turn(F_LVL, -1);
    field_turn(F_PIT, 1);
    tools_field(); CHECK(tool("Undo"));
    CHECK_EQ(pat()->hit[pseq_find(pat(), 0, 0)].pitch, 0); CHECK_EQ(pat()->hit[pseq_find(pat(), 0, 0)].level, PSEQ_LEVEL_MAX - 4);
    tools_field(); CHECK(tool("Undo"));
    CHECK_EQ(pat()->hit[pseq_find(pat(), 0, 0)].level, PSEQ_LEVEL_MAX);
    // a setting changed since stays when a hit edit is taken back
    ui_app.ui.pseq_setup = false;
    ev_tap(PADK(12));
    field_turn(F_SWING, 2);
    tools_field(); CHECK(tool("Undo"));
    CHECK(pseq_find(pat(), 0, 12) < 0 && pat()->swing == 10);
    CHECK_EQ(ui_stub_pseq.n, pat()->n);                                  // the engine has it too
}

// Polymeter: a pad's lane length, kept in the pattern's text, carried by the track tools, taken back by Undo.
TEST(pseq_a_pads_lane_of_its_own_length_is_kept_copied_shifted_and_undone) {
    pseq_pattern_t p, q;
    pseq_clear(&p);
    CHECK_EQ(pseq_lane_len(&p, 0), 16);
    pseq_lane_set(&p, 0, 16); CHECK_EQ(p.lane[0], 0);                    // the pattern's own length is no lane
    pseq_lane_set(&p, 0, 40); CHECK_EQ(p.lane[0], 0);                    // (longer than the pattern: none either)
    pseq_lane_set(&p, 0, 5);  CHECK_EQ(p.lane[0], 5); CHECK_EQ(pseq_lane_len(&p, 0), 5);
    CHECK_EQ(pseq_lane_len(&p, 1), 16);
    CHECK_EQ(pseq_lane_step(&p, 0, 7), 2);                               // slot 7 of a lane of 5
    CHECK_EQ(pseq_lane_step(&p, 1, 21), 5);                              // a pad without one: the pattern's 16 steps
    p.dir = SQD_REVERSE; CHECK_EQ(pseq_lane_step(&p, 0, 0), 4); CHECK_EQ(pseq_lane_step(&p, 0, 6), 3);
    p.dir = SQD_PINGPONG; pseq_lane_set(&p, 0, 3);
    const int want[6] = {0, 1, 2, 1, 0, 1};
    for (int k = 0; k < 6; k++) CHECK_EQ(pseq_lane_step(&p, 0, (uint32_t)k), want[k]);
    p.dir = SQD_FORWARD;
    // the text
    pseq_lane_set(&p, 9, 1);
    CHECK(pseq_put(&p, 0, 2, 16, 100, 1, 1) && pseq_put(&p, 9, 0, 16, 100, 1, 1));
    static char txt[4096];
    CHECK(pseq_to_text(&p, txt, sizeof txt) > 0);
    CHECK(strstr(txt, "lanes 0=3 9=1") != NULL);
    CHECK(pseq_from_text(&q, txt));
    CHECK(q.lane[0] == 3 && q.lane[9] == 1 && q.lane[1] == 0 && q.n == 2);
    CHECK(pseq_hash(&q) == pseq_hash(&p));
    pseq_clear(&q);
    CHECK(pseq_hash(&q) != pseq_hash(&p));
    // a track copied takes its lane; the pattern's settings stay under a wipe; a shift goes round the lane
    static pseq_clip_t c;
    pseq_copy(&p, 0, &c);
    CHECK_EQ(pseq_paste(&p, 4, &c), PSW_OK);
    CHECK_EQ(p.lane[4], 3);
    CHECK(pseq_put(&p, 4, 0, 16, 100, 1, 1) && pseq_put(&p, 4, 8, 16, 100, 1, 1));
    pseq_shift(&p, 4, -1);
    CHECK(pseq_track(&p, 4) == (1ull << 1 | 1ull << 2 | 1ull << 8));    // steps 3 and 1 moved earlier round the lane of 3 (to 2 and 3); step 9 is past the lane: it stays
    pseq_wipe(&p, -1);
    CHECK_EQ(p.lane[0], 3);
    // the tools on the screen
    pads_section();
    steps_mode();
    ev_tap(PADK(0));
    back_pad(PADK(0));
    CHECK(tool("Lane -"));
    CHECK_EQ(pat()->lane[0], 15);
    back_pad(PADK(0));
    CHECK(tool("Lane -"));
    CHECK_EQ(pat()->lane[0], 14);
    back_pad(PADK(0));
    CHECK(tool("Lane +"));
    CHECK_EQ(pat()->lane[0], 15);
    back_pad(PADK(0));
    CHECK(tool("Lane +"));
    CHECK_EQ(pat()->lane[0], 0);                                         // back to the pattern's own length
    CHECK_EQ(ui_stub_pseq.lane[0], 0);                                   // the engine has it
    back_pad(PADK(0));
    CHECK(tool("Lane -"));
    CHECK_EQ(ui_stub_pseq.lane[0], 15);
    tools_field(); CHECK(tool("Undo"));
    CHECK_EQ(pat()->lane[0], 0);                                         // the lane edit is one level
    tools_field();
    CHECK(!ui_list_pick("Lane -"));                                      // the pattern's list has no Lane
    ev_tap(BACK);
}

TEST(pseq_a_take_is_one_undo_and_back_and_a_pad_erase_while_it_records) {
    pads_section();
    steps_mode();
    ev_tap(PADK(2));                                                     // a hit set by hand, step 3
    ui_app.ui.pad_steps = false;
    ev_press(SELECT); ev_tap(REC); ev_release(SELECT);
    ev_tap(PLAY);
    ui_stub_pseq_pos = 4; ui_stub_pseq_frac = 0; ui_stub_pseq_count = 4;
    ev_tap(PADK(0)); ev_idle(1);
    ui_stub_pseq_pos = 8; ui_stub_pseq_count = 8;
    ev_tap(PADK(0)); ev_tap(PADK(1)); ev_idle(1);
    CHECK_EQ(pat()->n, 4);
    // Back held with pad A1: its hits go as the playhead passes them, and the pad stays silent
    const int pushes = ui_stub_pad_pushes;
    ui_stub_pseq_pos = 4; ui_stub_pseq_count = 20;                       // (the playhead on step 5)
    ev_press(BACK); ev_press(PADK(0));
    ev_idle(1);
    CHECK(pseq_find(pat(), 0, 4) < 0 && pseq_find(pat(), 0, 8) >= 0);
    ui_stub_pseq_pos = 8; ui_stub_pseq_count = 24; ev_idle(1);
    CHECK(track(0) == 1ull << 2 && track(1) == 1ull << 8);                // (the hit set by hand: not passed; the other pad's: not held)
    ev_release(PADK(0)); ev_release(BACK);
    CHECK_EQ(ui_stub_pad_pushes, pushes);
    CHECK(!ui_app.prec.erase && ui_app.prec.armed);
    CHECK(!popup_modal(&ui_app.popup));                                  // (no list while it records)
    // Undo: first the erasing, then the whole take; the hit set by hand stays
    ev_press(SELECT); ev_tap(REC); ev_release(SELECT);
    ev_tap(PLAY);
    ui_stub_pseq_pos = -1;
    back_pad(PADK(0)); CHECK(tool("Undo"));
    CHECK_EQ(pat()->n, 4);
    back_pad(PADK(0)); CHECK(tool("Undo"));
    CHECK_EQ(pat()->n, 1);
    CHECK(pseq_find(pat(), 0, 2) >= 0);
}
