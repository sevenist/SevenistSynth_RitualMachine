// The card's import folder (app/app_import.c, ADR-056): when it converts by itself, when it asks, what it remembers, SETUP > MACHINE > Import.
#include "ui_test.h"
#include "core/card_layout.h"
#include "core/ui_screen.h"

extern int ui_stub_import_found, ui_stub_import_state, ui_stub_import_looks, ui_stub_import_starts, ui_stub_import_stops, ui_stub_import_cancels;
extern uint32_t ui_stub_import_hash;
extern audio_import_t ui_stub_import;                                      // what a run reports
extern uint32_t ui_stub_sd_gen;
extern int ui_stub_sd, ui_stub_dir_closes;

// A card with `found` files in its import folder, just put in.
static void card(int found, uint32_t hash) {
    ui_stub_import_found = found;
    ui_stub_import_hash = hash;
    ui_stub_import_state = IMPORT_IDLE;
    memset(&ui_stub_import, 0, sizeof ui_stub_import);
    ui_stub_sd_gen = ui_app.sd_gen + 1;
    ev_idle(6);
}
static void run_ends(int done, int failed, int why, const char *folder) {
    ui_stub_import.done = done; ui_stub_import.failed = failed; ui_stub_import.why = why;
    snprintf(ui_stub_import.folder, sizeof ui_stub_import.folder, "%s", folder);
    ui_stub_import_state = IMPORT_DONE;
    ev_idle(2);
}
static const char *said(void) { return popup_info_showing(&ui_app.popup) ? ui_app.popup.info.text : ""; }
static void fresh(void) {
    ui_fresh();
    ui_stub_ramcard(false);
    ui_stub_ramcard(true);
    ui_stub_sd = -1;
}
static void leave(void) { ui_stub_import_found = 0; ui_stub_import_state = IMPORT_IDLE; ui_stub_sd = -1; ui_stub_sd_gen = 0; ui_stub_ramcard(false); }

TEST(import_a_few_files_are_converted_without_a_question) {
    fresh();
    card(0, 1);
    CHECK_EQ(ui_app.import.stage, IMPORT_STAGE_NONE);
    CHECK_STR(said(), "");                                              // nothing new: nothing said
    const int starts = ui_stub_import_starts;
    card(10, 2);
    CHECK_EQ(ui_stub_import_starts, starts + 1);
    CHECK(!popup_modal(&ui_app.popup));
    CHECK_STR(said(), "Converting 10 new samples");
    const int closes = ui_stub_dir_closes;
    run_ends(10, 0, IMPORT_OK, "Import");
    CHECK_STR(said(), "10 new samples in Import");
    CHECK(ui_stub_dir_closes > closes);                                 // the browser reads its folder again
    CHECK(ui_app.import.stage == IMPORT_STAGE_NONE && ui_app.ui.import_new == 0 && ui_app.ui.import_n == 0);
    card(1, 3);
    CHECK_STR(said(), "Converting 1 new sample");
    run_ends(0, 1, IMPORT_OK, "");
    CHECK_STR(said(), "0 in the library. 1 not readable: see import/converted.txt");
    card(3, 4);
    run_ends(1, 0, IMPORT_CARD, "Import");                              // the card is full
    CHECK(popup_modal(&ui_app.popup) && ui_app.popup.queue[0].kind == POPUP_ERROR);
    CHECK_EQ(ui_app.ui.import_new, 2);
    ev_tap(CTL_JOY_SW);
    leave();
}

TEST(import_many_files_are_asked_about_once) {
    fresh();
    int starts = ui_stub_import_starts;
    card(11, 77);
    CHECK(popup_modal(&ui_app.popup) && ui_app.popup.queue[0].kind == POPUP_ASK);
    CHECK_STR(ui_app.popup.queue[0].text, "11 new samples on the card. Convert them now?");
    CHECK_EQ(ui_stub_import_starts, starts);
    popup_cancel(&ui_app.popup);                                        // No
    CHECK_STR(said(), "Later: SETUP > Machine > Import");
    card(11, 77);                                                       // the next start, the same files
    CHECK(!popup_modal(&ui_app.popup) && ui_stub_import_starts == starts);
    CHECK_EQ(ui_app.ui.import_new, 11);                                 // (the MACHINE tab says they wait)
    card(12, 78);                                                       // one more: asked again
    CHECK(popup_modal(&ui_app.popup));
    popup_confirm(&ui_app.popup);                                       // Yes is the focused one
    CHECK_EQ(ui_stub_import_starts, starts + 1);
    CHECK_EQ(ui_app.import.stage, IMPORT_STAGE_RUN);
    run_ends(12, 0, IMPORT_OK, "");
    CHECK_STR(said(), "12 new samples in the library");
    card(20, 80);                                                       // asked, and the card goes before the answer
    CHECK(popup_modal(&ui_app.popup));
    starts = ui_stub_import_starts;
    ui_stub_sd = SD_NONE;
    ui_stub_sd_gen++;
    ev_idle(2);
    popup_confirm(&ui_app.popup);
    CHECK_EQ(ui_stub_import_starts, starts);
    leave();
}

TEST(import_from_the_machine_tab_converts_stops_and_shows_how_far) {
    fresh();
    card(40, 5);
    popup_cancel(&ui_app.popup);
    CHECK(synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_MACHINE));
    ui_app.ui.row = 10;
    const int starts = ui_stub_import_starts, stops = ui_stub_import_stops;
    ev_tap(CTL_JOY_SW);                                                 // Import: no question, though it was No before
    ev_idle(3);
    CHECK(!popup_modal(&ui_app.popup));
    CHECK_EQ(ui_stub_import_starts, starts + 1);
    CHECK_EQ(ui_app.ui.import_n, 40);
    ui_stub_import.done = 6; ui_stub_import.failed = 1;
    ev_idle(2);
    CHECK_EQ(ui_app.ui.import_at, 7);
    CHECK_STR(screen_for_tab(TAB_MACHINE)->el[9].label_dyn(&(ui_ctx_t){.ui = &ui_app.ui}), "Stop");
    ev_tap(CTL_JOY_SW);                                                 // Stop
    CHECK_EQ(ui_stub_import_stops, stops + 1);
    run_ends(7, 1, IMPORT_STOPPED, "Drums");
    CHECK_STR(said(), "7 in Drums. 1 not readable: see import/converted.txt");
    CHECK_EQ(ui_app.ui.import_new, 32);
    ui_stub_import_found = 0;
    ev_tap(CTL_JOY_SW);
    ev_idle(3);
    CHECK_STR(said(), "Nothing new. Put .wav / .mp3 files in the card's import folder");
    leave();
}

TEST(import_stops_with_the_card_and_goes_on_when_it_is_back) {
    fresh();
    const int cancels = ui_stub_import_cancels;
    card(4, 9);
    CHECK_EQ(ui_app.import.stage, IMPORT_STAGE_RUN);
    ui_stub_sd_gen++;                                                   // the card's folders were made: the run goes on
    ev_idle(2);
    CHECK_EQ(ui_app.import.stage, IMPORT_STAGE_RUN);
    ui_stub_sd = SD_NONE;
    ui_stub_sd_gen++;
    ev_idle(2);
    CHECK_EQ(ui_stub_import_cancels, cancels + 1);
    CHECK(ui_app.import.stage == IMPORT_STAGE_LOOK && ui_app.ui.import_n == 0);
    const int starts = ui_stub_import_starts;
    ui_stub_sd = -1;
    card(4, 9);
    CHECK_EQ(ui_stub_import_starts, starts + 1);
    run_ends(4, 0, IMPORT_OK, "Import");
    leave();
}
