// The output limiter's setting (MACHINE > Limit, cfg.limit_db; the user, 2026-12-08): Off, +3 .. +12 dB, default +6, saved in ui.cfg,
// the machine's (a sound loaded leaves it).
#include "ui_test.h"
#include "core/patch.h"
#include "core/ui_screen.h"
#include <string.h>

TEST(machine_limit_steps_by_3_db_and_is_saved_in_ui_cfg) {
    ui_fresh();
    CHECK_EQ(ui_app.rack.cfg.limit_db, SYNTH_LIMIT_DEFAULT_DB);
    CHECK_EQ(SYNTH_LIMIT_DEFAULT_DB, 6);
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_MACHINE);
    ui_app.ui.row = 5;
    CHECK_EQ(scr_machine_setting(5), CFGP_LIMIT);
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.rack.cfg.limit_db, 9);
    char v[16];
    synth_config_format(&ui_app.rack.cfg, CFGP_LIMIT, v, sizeof v);
    CHECK_STR(v, "+9 dB");
    CHECK_STR(synth_config_label(CFGP_LIMIT), "Limit");
    ev_turn(CTL_ENC_B, 1);
    ev_turn(CTL_ENC_B, 1);                                                      // (12 is the most)
    CHECK_EQ(ui_app.rack.cfg.limit_db, 12);
    for (int i = 0; i < 6; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_LIMIT, -1);
    CHECK_EQ(ui_app.rack.cfg.limit_db, 0);
    synth_config_format(&ui_app.rack.cfg, CFGP_LIMIT, v, sizeof v);
    CHECK_STR(v, "Off");

    static char txt[STORAGE_FILE_MAX];
    ui_app.rack.cfg.limit_db = 3;
    ui_settings_to_text(&ui_app.ui, &ui_app.rack, txt, sizeof txt);
    CHECK(strstr(txt, "\nlimit 3\n") != NULL);
    ui_app.rack.cfg.limit_db = 12;
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, txt));
    CHECK_EQ(ui_app.rack.cfg.limit_db, 3);
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, "knob catch\nlimit 13\n"));   // out of range: as it was
    CHECK_EQ(ui_app.rack.cfg.limit_db, 3);
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, "limit 7\n"));         // between the steps: the one under it
    CHECK_EQ(ui_app.rack.cfg.limit_db, 6);

    char preset[256] = "";                                                       // a sound loaded leaves it
    bool edited = false;
    ui_app.rack.cfg.limit_db = 9;
    patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, "", false, txt, sizeof txt);
    ui_app.rack.cfg.limit_db = 0;
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, preset, &edited, txt));
    CHECK_EQ(ui_app.rack.cfg.limit_db, 0);
}
