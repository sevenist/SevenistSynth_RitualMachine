#pragma once
// What the board has to tell the player, as popups (ui/popup.h): the battery getting low (hal/hal_power.h), the card put in, pulled out,
// too slow or without the app's folders (hal/hal_storage.h). Portable C (header only: static inline, so an app that does not use it
// needs neither of the two), usable from C++. The app owns the popups and the states, and draws.
//
//   static const notice_battery_def_t BATTERY = {15, 5, 25, 5000};       // low at 15 %, almost empty at 5 %, due again at 25 %; every 5 s
//   notice_battery_init(&batt, now);                                      // once
//   if (notice_battery(&batt, &BATTERY, &popup, now)) redraw = true;      // every step; batt.pct: the charge, for an icon
//
//   storage_event_t ev;                                                   // every step
//   while (storage_poll_event(&ev)) {
//       notice_card(&popup, &ev, FOLDERS, FOLDER_COUNT, now, now < 5000); // FOLDERS: the list given to storage_set_folders
//       redraw = true;                                                    // (and what the app itself does with the card)
//   }
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "hal/hal_power.h"
#include "hal/hal_storage.h"
#include "ui/popup.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NOTICE_BATTERY_MS 3000              // how long the notes stay
#define NOTICE_CARD_MS    2000

/* ---------------- the battery ---------------- */

typedef struct {
    uint8_t  low_pct;                       // at or under it: a note
    uint8_t  empty_pct;                     // ... a message to confirm
    uint8_t  rearm_pct;                     // at or above it (charged): both are due again
    uint32_t every_ms;                      // how often the charge is looked at
} notice_battery_def_t;

typedef struct {
    int8_t   pct;                           // the charge as last looked at, 0..100, -1 = none measured
    uint8_t  warned;                        // the warning given so far: 0 none, 1 low, 2 almost empty
    uint32_t ms;                            // when it was last looked at
} notice_battery_t;

static inline void notice_battery_init(notice_battery_t *b, uint32_t now) { b->pct = -1; b->warned = 0; b->ms = now; }

// Each warning is given once, until the battery was charged. True: the charge changed or a popup came up (redraw).
static inline bool notice_battery(notice_battery_t *b, const notice_battery_def_t *d, popup_t *p, uint32_t now) {
    if (now - b->ms < d->every_ms) return false;
    b->ms = now;
    const int read = power_battery_percent(), pct = read < 0 ? -1 : read > 100 ? 100 : read;
    const bool changed = pct != b->pct;
    b->pct = (int8_t)pct;
    if (pct < 0) return changed;
    if (pct >= d->rearm_pct) { b->warned = 0; return changed; }
    const int level = pct <= d->empty_pct ? 2 : pct <= d->low_pct ? 1 : 0;
    if (level <= b->warned) return changed;
    b->warned = (uint8_t)level;
    if (level == 2) {
        popup_error(p, "BATTERY", "The battery is almost empty. Plug in the cable or switch off.", NULL, NULL);
    } else {
        char t[24];
        snprintf(t, sizeof t, "Low: %d %%", pct);
        popup_info(p, "BATTERY", t, 0, now, NOTICE_BATTERY_MS);
    }
    return true;
}

/* ---------------- the card ---------------- */

static inline void notice_make_folders(void *ctx, bool yes) {
    (void)ctx;
    if (yes) storage_make_folders();        // STORAGE_EV_FOLDERS_DONE follows
}

// One card event. folders, count: the app's list (storage_set_folders); missing ones are made only when the player says yes. quiet: no
// "Card inserted" (a card that was in at power-on is no news); an error or a question shows all the same.
static inline void notice_card(popup_t *p, const storage_event_t *ev, const char *const *folders, int count, uint32_t now, bool quiet) {
    char t[POPUP_TEXT_LEN];
    switch (ev->kind) {
    case STORAGE_EV_INSERTED:
        if (ev->slow) {
            snprintf(t, sizeof t, "A read takes %u ms (max %u). Samples are off for this card.",
                     (unsigned)((ev->read_us + 500) / 1000), (unsigned)(ev->read_limit_us / 1000));
            popup_error(p, "SD CARD TOO SLOW", t, NULL, NULL);
        } else if (!quiet) {
            popup_info(p, "SD CARD", "Card inserted", 0, now, NOTICE_CARD_MS);
        }
        if (ev->missing) {                  // the card is not set up (or only partly): ask before writing to it
            const int all = (1 << count) - 1;
            if ((ev->missing & all) == all) snprintf(t, sizeof t, "No SynthCore folders on this card. Create them?");
            else {
                int n = snprintf(t, sizeof t, "Missing:");
                for (int i = 0; i < count && n < (int)sizeof t; i++)
                    if (ev->missing & (1 << i)) n += snprintf(t + n, sizeof t - (size_t)n, " %s", folders[i]);
                if (n < (int)sizeof t) snprintf(t + n, sizeof t - (size_t)n, ". Create?");
            }
            popup_ask(p, "SD CARD", t, false, notice_make_folders, NULL);
        }
        break;
    case STORAGE_EV_REMOVED:
        popup_info(p, "SD CARD", "Card removed", 0, now, NOTICE_CARD_MS);
        break;
    case STORAGE_EV_FOLDERS_DONE:
        if (ev->ok) popup_info(p, "SD CARD", ev->moved ? "Folders created, old files moved to /system" : "Folders created", 0, now, NOTICE_CARD_MS);
        else popup_error(p, NULL, "The folders could not be created on the card.", NULL, NULL);
        break;
    default: break;
    }
}

#ifdef __cplusplus
}
#endif
