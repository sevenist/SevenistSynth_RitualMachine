// Sleep mode (ADR-086; app/app_sleep.c): MACHINE > Sleep is the idle time (Off, 1, 2, 5, 10, 15, 30, 60 min, default 10, saved in ui.cfg), Sleep now
// goes at once. Asleep, the codec and the speaker are off (power_audio_sleep) and the screen shows the logo; a key, a push, an encoder step, a knob that
// really moves or a MIDI message wakes it, and that event is not acted on. Playing, a held note or a question on the screen keep it awake.
#include "ui_test.h"
#include "core/ui_screen.h"
#include <string.h>

extern bool ui_stub_audio_asleep;
extern int ui_stub_sleep_calls;

// Steps without input until the machine sleeps (at most `max`); how many it took, -1 for never.
static int idle_until_asleep(int max) {
    for (int i = 0; i < max; i++) {
        ev_idle(1);
        if (ui_app.asleep) return i + 1;
    }
    return -1;
}

static void fresh(int minutes) {
    ui_fresh();
    popup_cancel(&ui_app.popup);
    ui_app.rack.cfg.sleep_min = (uint8_t)minutes;
    ui_stub_sleep_calls = 0;
    ui_stub_audio_asleep = false;
    ui_app.act_ms = audio_millis();
}

TEST(sleep_setting_steps_through_its_times_and_is_saved_in_ui_cfg) {
    ui_fresh();
    CHECK_EQ(ui_app.rack.cfg.sleep_min, SYNTH_SLEEP_DEFAULT_MIN);
    CHECK_EQ(SYNTH_SLEEP_DEFAULT_MIN, 10);
    CHECK_STR(synth_config_label(CFGP_SLEEP), "Sleep");
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_MACHINE);
    CHECK_EQ(scr_machine_setting(8), CFGP_SLEEP);
    ui_app.ui.row = 8;
    char v[16];
    synth_config_format(&ui_app.rack.cfg, CFGP_SLEEP, v, sizeof v);
    CHECK_STR(v, "10 min");
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.rack.cfg.sleep_min, 15);
    for (int i = 0; i < 5; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_SLEEP, 1);
    CHECK_EQ(ui_app.rack.cfg.sleep_min, 60);                                   // (the most)
    for (int i = 0; i < 12; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_SLEEP, -1);
    CHECK_EQ(ui_app.rack.cfg.sleep_min, 0);
    synth_config_format(&ui_app.rack.cfg, CFGP_SLEEP, v, sizeof v);
    CHECK_STR(v, "Off");
    static const int steps[] = {1, 2, 5, 10, 15, 30, 60};
    for (int i = 0; i < 7; i++) { synth_config_adjust(&ui_app.rack.cfg, CFGP_SLEEP, 1); CHECK_EQ(ui_app.rack.cfg.sleep_min, steps[i]); }

    static char txt[STORAGE_FILE_MAX];
    ui_app.rack.cfg.sleep_min = 5;
    ui_settings_to_text(&ui_app.ui, &ui_app.rack, txt, sizeof txt);
    CHECK(strstr(txt, "\nsleep 5\n") != NULL);
    ui_app.rack.cfg.sleep_min = 30;
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, txt));
    CHECK_EQ(ui_app.rack.cfg.sleep_min, 5);
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, "knob catch\nsleep 7\n"));     // between the steps: the one under it
    CHECK_EQ(ui_app.rack.cfg.sleep_min, 5);
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, "knob catch\nsleep 0\n"));
    CHECK_EQ(ui_app.rack.cfg.sleep_min, 0);
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, "knob catch\n"));            // an older file has no line: it stays as it is
    CHECK_EQ(ui_app.rack.cfg.sleep_min, 0);
}

TEST(sleep_comes_after_the_idle_time_and_a_key_wakes_it_without_playing) {
    fresh(1);
    const int took = idle_until_asleep(20000);
    CHECK(took > 0);
    CHECK(ui_app.asleep);
    CHECK_EQ(ui_stub_sleep_calls, 1);
    CHECK(ui_stub_audio_asleep);
    ev_idle(5);
    CHECK_EQ(ui_stub_sleep_calls, 1);                                          // (once)
    ev_idle(150);                                                              // past the grace time
    ev_press((control_id_t)CTL_KEY(2, 0));                                     // a note key: wakes the machine, plays nothing
    CHECK(!ui_app.asleep);
    CHECK_EQ(ui_stub_sleep_calls, 2);
    CHECK(!ui_stub_audio_asleep);                                              // the codec back, after the frame
    for (int i = 0; i < CTL_COUNT; i++) CHECK_EQ(ui_app.in.held[i], 0);
    ev_release((control_id_t)CTL_KEY(2, 0));
    CHECK(!ui_app.asleep);
    ev_idle(20);
    CHECK(!ui_app.asleep);                                                     // the idle time starts over
}

TEST(sleep_does_not_come_while_a_key_is_held_or_a_question_is_up_and_off_means_never) {
    fresh(1);
    ev_press((control_id_t)CTL_KEY(2, 0));
    CHECK_EQ(idle_until_asleep(4000), -1);                                     // a held note: the machine is in use
    ev_release((control_id_t)CTL_KEY(2, 0));
    const int took = idle_until_asleep(20000);
    CHECK(took > 0);                                                           // ... and a minute after the release it sleeps
    ev_idle(150);
    ev_tap(CTL_ENC_B_SW);
    CHECK(!ui_app.asleep);

    fresh(0);
    CHECK_EQ(idle_until_asleep(20000), -1);                                    // Off

    fresh(1);
    popup_ask(&ui_app.popup, "TEST", "A question?", false, NULL, NULL);
    CHECK_EQ(idle_until_asleep(4000), -1);                                     // a question waits for its answer
    popup_cancel(&ui_app.popup);
}

TEST(sleep_now_sleeps_at_once_and_its_own_release_does_not_wake_it) {
    fresh(10);
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_MACHINE);
    CHECK_STR(screen_for_tab(TAB_MACHINE)->el[8].label, "Sleep now");
    ui_app.ui.row = 9;
    ev_press(CTL_JOY_SW);
    ev_idle(2);
    CHECK(ui_app.asleep);
    ev_release(CTL_JOY_SW);                                                    // (the push's own release)
    ev_idle(3);
    CHECK(ui_app.asleep);
    ev_knob(CTL_COL_KNOB_0, 10);                                                  // a knob that barely moves: asleep still
    ev_knob(CTL_COL_KNOB_0, 14);
    CHECK(ui_app.asleep);
    ev_idle(150);
    ev_knob(CTL_COL_KNOB_0, 900);                                                 // one that really does
    CHECK(!ui_app.asleep);
}

TEST(sleep_draws_the_logo_and_runs_the_light_show) {
    fresh(10);
    ui_app.ui.sleep_req = true;
    ev_idle(2);
    CHECK(ui_app.asleep);
    for (int i = 0; i < 30; i++) { ui_app.dirty = true; ev_idle(1); }          // frames and LED frames without trouble
    CHECK(ui_app.asleep);
}
