// The battery: its warnings (framework/ui/notices.h) and the header's icon (ADR-046).
#include "app/app_internal.h"

static const notice_battery_def_t BATTERY = {.low_pct = 15, .empty_pct = 5, .rearm_pct = 25, .every_ms = 5000};

void app_power_poll(app_t *app, uint32_t now) {
    if (notice_battery(&app->batt, &BATTERY, &app->popup, now)) app->dirty = true;
    app->ui.batt_pct = app->batt.pct;               // (every step: a UI that was reset has none)
}
