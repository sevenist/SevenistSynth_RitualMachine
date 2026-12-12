// The card's events told with popups (hal/hal_storage.h, framework/ui/notices.h, app/app_card.c: app_card_events): in, out, too slow, folders to make.
#include "ui_test.h"
#include "hal/hal_storage.h"

extern storage_event_t ui_stub_card_event;  // tools/host/ui_stubs.c: the next event the card sends
extern int ui_stub_made_folders;            // ... storage_make_folders calls

static const popup_t *pop(void) { return &ui_app.popup; }
static void card(storage_event_t e) { ui_app.popup.info.kind = POPUP_NONE; ui_stub_card_event = e; ev_idle(1); }
static void wait_ms(uint32_t ms) { for (const uint32_t t0 = audio_millis(); audio_millis() - t0 < ms;) ev_idle(1); }

TEST(card_in_and_out_are_notes_but_not_the_one_there_at_the_start) {
    ui_fresh();
    card((storage_event_t){.kind = STORAGE_EV_INSERTED});
    CHECK(!popup_info_showing(pop()) && !popup_modal(pop()));            // in at power-on: no news
    card((storage_event_t){.kind = STORAGE_EV_REMOVED});
    CHECK(popup_info_showing(pop()) && !popup_modal(pop()));
    CHECK_STR(pop()->info.title, "SD CARD");
    CHECK_STR(pop()->info.text, "Card removed");
    wait_ms(5200);
    CHECK(!popup_info_showing(pop()));                                   // it goes by itself
    card((storage_event_t){.kind = STORAGE_EV_INSERTED});
    CHECK(popup_info_showing(pop()) && !popup_modal(pop()));
    CHECK_STR(pop()->info.text, "Card inserted");
}

TEST(card_too_slow_is_told_even_at_the_start) {
    ui_fresh();
    card((storage_event_t){.kind = STORAGE_EV_INSERTED, .slow = true, .read_us = 80600, .read_limit_us = 15000, .missing = 1u << 4});
    CHECK_EQ(pop()->count, 2);                                           // the error, then the question
    CHECK_EQ(pop()->queue[0].kind, POPUP_ERROR);
    CHECK_STR(pop()->queue[0].title, "SD CARD TOO SLOW");
    CHECK_STR(pop()->queue[0].text, "A read takes 81 ms (max 15). Samples are off for this card.");
    CHECK_EQ(pop()->queue[1].kind, POPUP_ASK);
    CHECK(!popup_info_showing(pop()));
}

TEST(card_without_its_folders_asks_before_making_them) {
    ui_fresh();
    const int made = ui_stub_made_folders;
    card((storage_event_t){.kind = STORAGE_EV_INSERTED, .missing = 0x1f});
    CHECK_EQ(pop()->queue[0].kind, POPUP_ASK);
    CHECK_STR(pop()->queue[0].title, "SD CARD");
    CHECK_STR(pop()->queue[0].text, "No SynthCore folders on this card. Create them?");
    ev_tap(CTL_JOY_SW);                                                  // No is focused
    CHECK(!popup_modal(pop()) && ui_stub_made_folders == made);
    card((storage_event_t){.kind = STORAGE_EV_INSERTED, .missing = 1u << 1 | 1u << 4});
    CHECK_STR(pop()->queue[0].text, "Missing: system/samples presets. Create?");
    ev_tap(CTL_JOY_LEFT);
    ev_tap(CTL_JOY_SW);
    CHECK(!popup_modal(pop()) && ui_stub_made_folders == made + 1);
    card((storage_event_t){.kind = STORAGE_EV_FOLDERS_DONE, .ok = true});
    CHECK_STR(pop()->info.text, "Folders created");
    card((storage_event_t){.kind = STORAGE_EV_FOLDERS_DONE, .ok = true, .moved = true});
    CHECK_STR(pop()->info.text, "Folders created, old files moved to /system");
    CHECK(!popup_modal(pop()));
    card((storage_event_t){.kind = STORAGE_EV_FOLDERS_DONE});
    CHECK_EQ(pop()->queue[0].kind, POPUP_ERROR);
    CHECK_STR(pop()->queue[0].text, "The folders could not be created on the card.");
}
