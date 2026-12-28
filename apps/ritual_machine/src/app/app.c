// The application: its start, one frame, and the step that the platform's main loop calls (app.h). The rest is in the other files of
// this folder (app_internal.h lists them).
#include "core/ui_theme.h"
#include "core/ui_widgets.h"
#include "app/app_internal.h"
#include "app/key_leds.h"
#include "ui/gui.h"
#include "core/keymap.h"
#include "core/modifiers.h"
#include "core/curves.h"
#include "core/led_roles.h"
#include "core/ui_settings.h"
#include "core/sprites.h"
#include "core/ui_sprites_gen.h"
#include "hal/hal_display.h"
#include <stdio.h>
#include <string.h>

/* ---------------- the start ---------------- */

void app_init(app_t *app, u8g2_t *display) {
    memset(&app->in, 0, sizeof app->in);
    app->in.axis_x = app->in.axis_y = INPUT_AXIS_CENTER;
    app->dirty = false;
    app->redraw_owed = false;
    app->frame_ms = audio_millis() - APP_FRAME_MIN_MS;             // (the first frame at once)
    app->sd_gen = audio_sd_generation();
    app->keys_notice = false;
    app->menu_open = false;
    app->boot_ms = audio_millis();
    app->act_ms = app->boot_ms;
    app->asleep = app->wake_audio = false;
    app->sleep_anim = GUI_ANIM_INVALID;
    app->boot_anim = GUI_ANIM_INVALID;
    app->started = false;
    app->start_pct = 0;
    app->status[0] = 0;
    popup_init(&app->popup);
    modifiers_init();                   // (before the keys: a key layout carries its modifier layers, core/keymap.h)
    keymap_init();
    curves_init();
    led_roles_init();
    app_keep_init(app);
    persist_load(&app->keep, KEEP_KEYS);    // the simulator has its card at once; the board's card shows up later (app_check_sd)
    app_songs_init(app);
    persist_load(&app->keep, KEEP_SONG);    // song.cfg: whose Pads files are read below
    app->keys_notice_ms = 0;
    app->display = display;
    synth_params_default(&app->params);
    seq_init(&app->seq);
    for (int i = 0; i < SEQ_MAX_STEPS; i++) seq_step_clear(&app->seq.step[i]);   // (blank, as every pattern the card does not have)
    seq_tools_reset();
    memset(&app->rec, 0, sizeof app->rec);
    app_seq_init(app);
    app_pseq_init(app);
    rack_init_startup(&app->rack);
    synth_ui_init(&app->ui, &app->rack);
    backtrack_clear(&app->track);
    app->track_from.index = -1;
    app->track_seen[0] = 0;
    app->ui.track = &app->track;
    app_sseq_init(app);
    pads_init(&app->pads);
    persist_load(&app->keep, KEEP_PADS);    // pads.cfg (the board's card shows up later: app_check_sd)
    app->lib_dirty = true;              // its files go into the catalog one per step (app_pads_resolve)
    app->lib_missing = 0;
    app->lib_tries = 0;
    app->rec_next = 0;
    app->lib_clock = 0;
    memset(app->lib_stamp, 0, sizeof app->lib_stamp);
    persist_load(&app->keep, KEEP_PADS_FX); // padsfx.cfg: the FX chains
    app->ui.pads = &app->pads;
    app->ui.bank = &app->bank;              // (synth_ui_init cleared them)
    app->ui.pattern = &app->seq;
    app->ui.pbank = &app->pbank;
    pads_ui_init(&app->ui);                 // no chop yet, the EDIT page's amounts
    history_init(&app->history);            // (empty: a sample's is read when its EDIT page is on show)
    app->ui.history = &app->history;
    memset(&app->render, 0, sizeof app->render);
    memset(&app->import, 0, sizeof app->import);
    app->import.stage = IMPORT_STAGE_LOOK;  // (the simulator has its card at once; the board's: app_check_sd)
    app->section = SECTION_SYNTH;
    app->sections = controls_board_name() && !strcmp(controls_board_name(), "hwv2");
    sections_default(&app->secmap);
    persist_load(&app->keep, KEEP_SECTIONS);   // sections.cfg: what the user changed in it
    ui_tabs_fkeys(app->sections);
    if (app->sections) app->ui.secmap = &app->secmap;
    for (int s = 0; s < SEC_COUNT; s++) app->sec_screen[s] = (uint8_t)sections_home((sec_t)s);
    app->sec_tab[0] = (int8_t)app->ui.menu_tab;                       // the synth starts home, on the map (synth_ui_init); Pads on its grid
    app->sec_tab[1] = -1;
    app->sec_row[0] = app->sec_row[1] = 0;
    app->pads_view_last = VIEW_RACK;
    app->pads_edit_keep = false;
    app->pads_shown = 0;
    app->pads_run = false;
    app->metronome = false;
    memset(&app->tap, 0, sizeof app->tap);
    app->clock_shown = 0;
    persist_load(&app->keep, KEEP_CURVES);  // before the sound and ui.cfg: their mappings name the user curves
    app_state_init(app);
    persist_load(&app->keep, KEEP_STATE);   // synth.cfg: the sound as it was left (the board's card shows up later: app_check_sd)
    persist_load(&app->keep, KEEP_SEQ);     // the sequencer's patterns
    persist_load(&app->keep, KEEP_TEMPO);   // the song's tempo
    persist_load(&app->keep, KEEP_TRACK);   // ... and its backtrack
    app->track_sent.index = -1;
    persist_load(&app->keep, KEEP_PSEQ);    // ... and the Pads section's
    persist_load(&app->keep, KEEP_SSEQ);    // ... and its samples'
    persist_load(&app->keep, KEEP_UI);      // ui.cfg (the board's card shows up later: app_check_sd)
    notice_battery_init(&app->batt, app->boot_ms);
    audio_build(&app->rack, &app->params);
    if (input_boot_reset()) {           // the reset key was held at power-on (read by the board before its key scan started)
        keymap_reset();
        keymap_save();                  // no card yet: saved when it shows up (app_check_sd)
        app->keys_notice = true;
        app->keys_notice_ms = app->boot_ms;
    }
    app_draw_frame(app);
}

void app_boot_animation(app_t *app) {
    const gui_sprite_t *sp = ui_sprite("64/boot");
    if (!sp || sp->frames < 2 || app->keys_notice || app->boot_anim != GUI_ANIM_INVALID) return;
    app->boot_anim = gui_anim_add(sp, 0, sp->frames - 1, BOOT_FRAME_MS, false);
    if (app->boot_anim != GUI_ANIM_INVALID) app_draw_frame(app);
}

void app_boot_draw_text(u8g2_t *g) {
    const int w = u8g2_GetDisplayWidth(g), h = u8g2_GetDisplayHeight(g);
    if (h < 112) return;
    u8g2_SetFont(g, u8g2_font_7x13B_tr);
    u8g2_DrawStr(g, (w - u8g2_GetStrWidth(g, BOOT_TITLE)) / 2, 22, BOOT_TITLE);
    u8g2_SetFont(g, u8g2_font_5x7_tr);
    u8g2_DrawStr(g, (w - u8g2_GetStrWidth(g, BOOT_VERSION)) / 2, h - 3, BOOT_VERSION);
}

static void boot_anim_end(app_t *app) {
    gui_anim_remove(app->boot_anim);
    app->boot_anim = GUI_ANIM_INVALID;
    app->dirty = true;
}

// The start is over (app.h): told to the platform once, whose boot animation then ends and lets the screen show. Until then the UI
// runs unseen: the card shows up a moment after power-on, its settings replace the defaults and the pads' files are read one by one.
// Its progress (display_boot_progress, a loading bar on the board): START_SETTINGS_PCT once the card's settings are read (the step
// that reads them reports nothing: it is one call), the rest by the pads' files that are in the catalog or known to be missing;
// without a card, the wait for one.
#define START_SETTINGS_PCT 30
static void start_poll(app_t *app, uint32_t now) {
    if (app->started) return;
    const uint32_t t = now - app->boot_ms;
    const bool card = audio_sd_state() == SD_OK;
    const bool loading = card ? app->lib_dirty : t < START_CARD_WAIT_MS;
    if (loading && t < START_MAX_MS) {
        int pct = (int)(t * START_SETTINGS_PCT / START_CARD_WAIT_MS);
        if (card) {
            int files = 0, in = 0;
            for (int k = 0; k < PAD_COUNT; k++) {
                if (!app->pads.pad[k].file[0]) continue;
                files++;
                if ((app->lib_missing >> k & 1) || app_lib_index(app->pads.pad[k].file) >= 0) in++;
            }
            pct = START_SETTINGS_PCT + (files ? (100 - START_SETTINGS_PCT) * in / files : 0);
        }
        if (pct > app->start_pct) { app->start_pct = (uint8_t)pct; display_boot_progress(pct); }
        return;
    }
    app->started = true;
    app->dirty = true;
    display_boot_progress(100);
    display_boot_end();
}

/* ---------------- notices: the key layout was reset ---------------- */

#define KEYS_NOTICE_MS 3000

static void on_erase(void *ctx, bool yes) {
    app_t *app = ctx;
    if (yes) keymap_erase();
    app->dirty = true;
}

static void draw_keys_notice(app_t *app) {
    u8g2_t *g = app->display;
    ui_clear(g);
    u8g2_SetFont(g, u8g2_font_5x7_tr);
    u8g2_DrawFrame(g, 0, 0, u8g2_GetDisplayWidth(g), u8g2_GetDisplayHeight(g));
    u8g2_DrawBox(g, 0, 0, u8g2_GetDisplayWidth(g), 10);
    u8g2_SetDrawColor(g, 0);
    u8g2_DrawStr(g, 4, 8, "KEYS RESET");
    u8g2_SetDrawColor(g, 1);
    u8g2_DrawStr(g, 4, 21, "The keys are back to");
    char l[32];
    snprintf(l, sizeof l, "the layout %s.", keymap_layout_name(0));
    u8g2_DrawStr(g, 4, 30, l);
    u8g2_DrawStr(g, 4, 42, "Release the key.");
}

/* ---------------- one frame ---------------- */

// The header's recording mark (ADR-046): the synth's notes into the pattern (armed = Rec on and stopped), its pattern into a sample, the
// erase under the playhead; the Pads' capture and their sequencer's live record.
static int rec_mark(const app_t *app) {
    if (in_pads(app)) {
        const int cs = app->ui.cap_state;
        if (cs == CAPTURE_ST_RECORDING || cs == CAPTURE_ST_FINISHING || (app->ui.pseq_rec && app->pads_run)) return REC_MARK_ON;
        return cs == CAPTURE_ST_ARMED || app->ui.pseq_rec ? REC_MARK_ARMED : REC_MARK_NONE;
    }
    if (app->ui.seq_erase) return REC_MARK_ERASE;
    if (app->ui.seq_audio) return REC_MARK_ON;
    if (!app->ui.seq_rec) return REC_MARK_NONE;
    return app->seq.running ? REC_MARK_ON : REC_MARK_ARMED;
}

// One frame: the full-screen notice or the UI, the popup on top, then the buffer goes to the display.
#ifdef DEV_PERF_STREAM
// dev only (the profiling build): the CPU cycles of each part of the last frames, summed (serial `volsweep` prints and clears them):
// 0 the screen, 1 the knob legend, 2 the popups, 3 the frame handed to the display. dev_cycles(): the platform's cycle counter.
uint32_t dev_cycles(void);
uint64_t g_draw_cycles[4];
uint32_t g_draw_frames;
#define DRAW_MARK(k) do { const uint32_t t_ = dev_cycles(); g_draw_cycles[k] += t_ - draw_t; draw_t = t_; } while (0)
#else
#define DRAW_MARK(k) do { } while (0)
#endif

void app_draw_frame(app_t *app) {
    u8g2_t *g = app->display;
#ifdef DEV_PERF_STREAM
    uint32_t draw_t = dev_cycles();
    g_draw_frames++;
#endif
    if (app->asleep) app_sleep_draw(app, g);       // sleep mode: the logo alone
    else if (app->keys_notice) draw_keys_notice(app);   // the full-screen notice hides the popups until it goes (they wait in their queue)
    else if (app->boot_anim != GUI_ANIM_INVALID) {  // the boot animation, alone on the screen (popups wait too)
        ui_clear(g);
        gui_anim_draw_centered(g, app->boot_anim, gui_rect(0, 0, u8g2_GetDisplayWidth(g), u8g2_GetDisplayHeight(g)));
        app_boot_draw_text(g);
    } else {
        app->ui.layer_held = (int8_t)app_active_layer(app);             // (the layers act in both sections)
        app->ui.now_ms = audio_millis();                                  // (the map's animation)
        app->ui.rec_mark = (uint8_t)rec_mark(app);
        if (app->sections) app_sections_note(app);                       // (the header's tabs)
        if (app->ui.br_open) browse_ui_draw(&app->ui, g);
        else if (app->ui.smp_ed && !app->ui.qp_open) pads_ui_smp_edit_draw(&app->ui, &app->rack, g);
        else {
            const bool pads_screen = in_pads(app) && !app->ui.in_rack;   // (a synth tab over the pads: the synth's screen)
            if (app->ui.qp_open) qpage_ui_draw(&app->ui, &app->params, &app->seq, &app->rack, g);
            else if (pads_screen) pads_ui_draw(&app->ui, &app->rack, g, app->pads_shown, app->seq.bpm);
            else synth_ui_draw(&app->ui, &app->params, &app->seq, &app->rack, g);
            DRAW_MARK(0);
            if (app->ui.qp_open || ui_legend_shown(&app->ui, &app->rack, pads_screen)) {      // the knob legend (ADR-046): what the column knobs drive now
                knob_drive_t pot[APP_POTS];
                legend_cell_t cell[SYNTH_UI_COL_KNOBS];
                app_knobs_resolve(app, pot);
                for (int k = 0; k < SYNTH_UI_COL_KNOBS; k++) cell[k] = pot[k].cell;
                ui_legend_draw(g, cell);
            }
            DRAW_MARK(1);
        }
        gui_style_t st;
        gui_style_init(&st, u8g2_GetDisplayWidth(g), u8g2_GetDisplayHeight(g));
        st.ink = ui_style_ink;
        st.shade = ui_style_shade;
        popup_draw(&app->popup, g, &st);
        DRAW_MARK(2);
    }
    ui_frame_send(g);                               // (the colour canvas on a colour board: core/ui_theme.h)
    DRAW_MARK(3);
}

/* ---------------- the step ---------------- */

// The VOICES tab's processor numbers: while it is on show, twice a second (the live load, the sound's edits) and at once for another
// voice count.
static void cpu_poll(app_t *app, uint32_t now) {
    synth_ui_t *ui = &app->ui;
    if (!ui->in_rack || in_pads(app) || synth_ui_where(ui, &app->rack) != SYNTH_GO_PRESETS) { ui->cpu_ms = 0; return; }
    if (ui->cpu_ms && now - ui->cpu_ms < 500 && ui->cpu.voices == synth_config_voices(&app->rack.cfg)) return;
    ui->cpu_ms = now ? now : 1;
    audio_cpu_t c = ui->cpu;
    audio_cpu_estimate(&app->rack, &app->params, &c);
    audio_cpu_live(&c);
    if (memcmp(&c, &ui->cpu, sizeof c)) { ui->cpu = c; app->dirty = true; }
}

// The machine clock (ADR-041 decision 24) runs with the Pads section's Play, or with the synth's sequencer.
static bool clock_running(const app_t *app) { return in_pads(app) ? app->pads_run : app->seq.running; }

bool app_step(app_t *app, input_event_t e) {
    if (e.quit) return false;
    app->dirty = false;
    const uint32_t now = audio_millis();

    app_sleep_step(app, &e, now);
    app_check_sd(app);
    app_card_events(app);
    if (app->keys_notice && (e.kind == IN_PRESS || e.kind == IN_RELEASE || now - app->keys_notice_ms > KEYS_NOTICE_MS)) {
        app->keys_notice = false;                                       // a key (the reset key let go) or a few seconds
        app->dirty = true;
    }

    if (app->boot_anim != GUI_ANIM_INVALID && (e.kind == IN_PRESS || e.kind == IN_DELTA || gui_anim_finished(app->boot_anim) || app->keys_notice))
        boot_anim_end(app);                                              // played, or skipped by a key, a push or an encoder (not by a knob's noise)

    if (e.kind != IN_NONE) app_input_event(app, e, now);
    app_input_poll(app, now);
    app_midi_poll(app);
    if (app->sections && e.kind != IN_NONE) app_sections_note(app);
    app_autosave(app, now);
    app_power_poll(app, now);
    app_preset_poll(app, now);
    app_browse_poll(app, now);
    app_pads_resolve(app);
    start_poll(app, now);
    app_import_poll(app);
    app_clean_poll(app);
    app_pads_poll(app, now);
    app_history_sync(app);

    const bool keys_tab = synth_ui_on_keys_tab(&app->ui, &app->rack) || synth_ui_on_mods_tab(&app->ui, &app->rack);
    if (app->menu_open && !keys_tab && keymap_dirty() && !keymap_save())       // the KEYS / MODIFIERS tab was left: the layouts go to the card
        snprintf(app->status, sizeof app->status, "Keys not saved (no card)");
    app->menu_open = keys_tab;

    char note[28];
    if (keymap_notice(note, sizeof note)) {                            // (an edit made a Default layout a User one, or could not)
        popup_info(&app->popup, "KEYS", note, 0, now, POPUP_INFO_MS);
        app->dirty = true;
    }
    if (app->ui.key_erase) {                                           // (the KEYS tab's Erase)
        app->ui.key_erase = false;
        char t[POPUP_TEXT_LEN];
        snprintf(t, sizeof t, "Erase %s? The keys go to Default 1.", keymap_layout_name(keymap_layout()));
        popup_ask(&app->popup, "KEYS", t, false, on_erase, app);
        app->dirty = true;
    }
    if (synth_ui_map_watch(&app->ui, &app->rack)) app->dirty = true;   // (the map left with a module being placed: taken out again)
    if (app->ui.rebuild && in_pads(app)) app->ui.rebuild = false;      // (the synth is built again when its section comes back)
    if (app->ui.rebuild) {              // the rack's structure was edited: the synth is built from it
        app->ui.rebuild = false;
        audio_build(&app->rack, &app->params);
        app->dirty = true;
    }

    app_learn_poll(app, now);
    app_catch_poll(app);
    if (popup_tick(&app->popup, now)) app->dirty = true;
    cpu_poll(app, now);
    if (synth_ui_map_info_tick(&app->ui, now)) app->dirty = true;        // a knob's value in the map's strip: the cables again

    audio_update();

    // Run indicator animation: created when the sequencer starts, deleted when it stops.
    if (app->seq.running && app->ui.run_anim == GUI_ANIM_INVALID)
        app->ui.run_anim = gui_anim_add(&spr_eq, 0, 3, 120, true);
    else if (!app->seq.running && app->ui.run_anim != GUI_ANIM_INVALID) {
        gui_anim_remove(app->ui.run_anim);
        app->ui.run_anim = GUI_ANIM_INVALID;
    }
    bool animated = gui_anim_tick(audio_millis());

    // The sequencer plays in the engine, on the machine clock (ADR-042): it gets the pattern as it is now, then the clock, in this
    // order, so that a Play starts both on the same beat. What comes back is the step that plays, for the screen.
    app_capture_synth_poll(app, now);   // (before the sequencer's step: a pass to record may start it)
    app_overdub_poll(app, now);         // (... an overdub too)
    app_pseq_step(app);
    app_sseq_step(app);
    app_track_step(app);
    app_seq_step(app, clock_running(app));
    app_seq_poll(app);
    app_pseq_poll(app);
    const int pos = app->seq.running ? audio_seq_pos() : -1;
    const uint32_t nodes = pos >= 0 ? audio_seq_nodes() : 0;
    const bool stepped = pos != app->seq.pos || nodes != app->seq.nodes;
    app->seq.pos = pos;
    app->seq.nodes = nodes;
    app_seq_view(app, now);
    app->ui.seq_classic = app->seq.how.mode == SEQ_MODE_CLASSIC;          // (the SEQUENCER page's knob legend and Slide field)
    app->ui.seq_poly = !synth_config_is_mono(&app->rack.cfg);
    app->ui.menu_list = app->rack.cfg.menu_list;

    // Redraw only when something visible changed. Notes and the modifier do not change the screen. While more input is queued the redraw
    // is owed, not done: every pending note and knob turn is handled first and the screen is drawn once after them.
    static uint32_t map_frame_ms;       // the map zoomed out settling, a text sliding (ui_widgets.h): a frame every 40 ms while they move
    const bool map_moves = (synth_ui_map_animating(&app->ui) || uw_marquee_moving()) && now - map_frame_ms >= 40;
    // the Input type's page: its meter, 8 frames a second (a frame costs HWV2's core 0 about 25 ms)
    static uint32_t meter_frame_ms;
    const bool meter = synth_ui_shows_input_meter(&app->ui, &app->rack) && !in_pads(app) && now - meter_frame_ms >= 125;
    const bool scope = synth_ui_scope_tick(&app->ui, &app->rack, !in_pads(app), now);   // an oscillator's page: live while it plays
    const bool want = app->dirty || app->redraw_owed || ((stepped || animated) && synth_ui_shows_playhead(&app->ui, &app->rack)) ||
                      (animated && app->boot_anim != GUI_ANIM_INVALID) || map_moves || meter || scope;
    if (map_moves) map_frame_ms = now;
    if (meter) meter_frame_ms = now;
    // At most a frame every APP_FRAME_MIN_MS: a control turned fast (the volume knob, a detent every few ms) asked for a redraw at every
    // step, and on HWV2 a redraw is 25 ms of core 0 whose PSRAM traffic slows the audio core (+20k cycles a block, measured 2026-11-19).
    // The first frame after a pause is drawn at once; what changes meanwhile is drawn by the next frame.
    // Queued input is waited for only so long: a knob that keeps turning keeps the queue from ever running empty (the screen then froze).
    if (want && (now - app->frame_ms < APP_FRAME_MIN_MS || (input_pending() && now - app->frame_ms < APP_FRAME_DEFER_MS))) {
        app->redraw_owed = true;
    } else if (want) {
        app->redraw_owed = false;
        app->frame_ms = now;
        app_draw_frame(app);
    }
    key_leds_update(app, e.kind != IN_NONE, now);
    app_sleep_after_frame(app);
    return true;
}
