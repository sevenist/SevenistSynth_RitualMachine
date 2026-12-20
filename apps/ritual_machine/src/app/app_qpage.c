// The quick pages in the application (ADR-065, core/scr_qpage.c): events and knobs to the page on show, what they changed sent on and
// saved, and Mod + push: on a value, add it to a page; on a page's tile, move or remove it.
#include "app/app_internal.h"
#include <stdio.h>

#define QP_INFO_MS 1500

static void note(app_t *app, const char *title, const char *text) {
    popup_info(&app->popup, title, text, 0, audio_millis(), QP_INFO_MS);
    app->dirty = true;
}

// The page on show is a kit's: its list changed, pads.cfg is saved a moment later (a sound's is part of the sound: saved as it is).
static void list_changed(app_t *app, bool kit) {
    if (kit) persist_touch(&app->keep, KEEP_PADS, audio_millis());
    app_catch_stale = true;
    app->dirty = true;
}

/* ---------------- "+ add": a group, then one of its values ---------------- */

static void open_groups(app_t *app, int focus);

static bool group_label(void *ctx, int i, char *out, int n) {
    app_t *app = ctx;
    if (i < app->qp_group_n) qpage_ui_group_name(&app->ui, &app->rack, app->qp_group[i], out, n);
    return false;
}

static bool value_label(void *ctx, int i, char *out, int n) {
    app_t *app = ctx;
    if (i < app->qp_val_n) qpage_ui_value_label(&app->ui, &app->params, &app->seq, &app->rack, &app->qp_val[i], out, n);
    return false;
}

static void on_value(void *ctx, int i) {
    app_t *app = ctx;
    synth_ui_t *ui = &app->ui;
    app->dirty = true;
    if (!ui->qp_open) return;
    if (i < 0) { open_groups(app, app->qp_group_at); return; }     // Back: the groups again
    if (i >= app->qp_val_n) return;
    const bool kit = ui->qp_open > QPAGES;
    qpages_t *q = kit ? &ui->qp_kit : &ui->qp_sound;
    const int page = (ui->qp_open - 1) % QPAGES;
    ui->qp_latched = false;
    for (int k = 0; k < q->n[page]; k++)                          // one the page has (the cross): the cursor on its tile
        if (ctl_target_same(&q->item[page][k], &app->qp_val[i])) { ui->qp_sel = (uint8_t)k; return; }
    if (!qpage_add(q, page, app->qp_val[i])) return;
    ui->qp_sel = (uint8_t)(q->n[page] - 1);                       // the cursor on the new tile
    list_changed(app, kit);
}

static void on_group(void *ctx, int i) {
    app_t *app = ctx;
    app->dirty = true;
    if (i < 0 || i >= app->qp_group_n || !app->ui.qp_open) return;
    app->qp_group_at = (uint8_t)i;
    app->qp_val_n = (uint8_t)qpage_ui_values(&app->ui, &app->params, &app->seq, &app->rack, app->qp_group[i], app->qp_val, QP_LIST);
    char title[16];
    qpage_ui_group_name(&app->ui, &app->rack, app->qp_group[i], title, sizeof title);
    popup_choose_labels(&app->popup, title, app->qp_val_n, 0, value_label, on_value, app);
}

static void open_groups(app_t *app, int focus) {
    app->qp_group_n = (uint8_t)qpage_ui_groups(&app->ui, &app->params, &app->seq, &app->rack, app->qp_group, QP_LIST);
    if (!app->qp_group_n) { note(app, "ADD A VALUE", "Nothing to add"); return; }
    popup_choose_labels(&app->popup, "ADD A VALUE", app->qp_group_n, focus, group_label, on_group, app);
    app->dirty = true;
}

static void apply(app_t *app, int flags) {
    if (flags & QP_SOUND) { audio_set_params(&app->rack, &app->params); app_catch_stale = true; }
    if (flags & QP_PAD) app_pad_changed(app, app->ui.qp_pad);
    if (flags & QP_FX) app_fx_changed(app);
    if (flags & QP_ADD) {
        app->qp_last = app->ui.qp_open;                          // (the page offered first when a value is added elsewhere)
        open_groups(app, 0);
    }
    if (flags & QP_CLOSE) app_sections_close_page(app);
    app->dirty = true;
}

void app_qpage_event(app_t *app, ui_event_t ev) {
    app->ui.clock_bpm = app->seq.bpm;
    apply(app, qpage_ui_event(&app->ui, &app->params, &app->seq, &app->rack, ev));
}

void app_qpage_knob(app_t *app, int k, int value) {
    app->ui.clock_bpm = app->seq.bpm;
    apply(app, qpage_ui_knob(&app->ui, &app->params, &app->seq, &app->rack, k, value));
}

/* ---------------- Mod + push ---------------- */

// The value under the cursor: a pads screen's, the macro on the MACROS tab, else the synth's.
static bool value_here(app_t *app, ctl_target_t *t) {
    const synth_ui_t *ui = &app->ui;
    if (ui->br_open) return false;
    if (in_pads(app) && !ui->in_rack) return pads_ui_target_at_cursor(ui, t);
    if (synth_ui_where(ui, &app->rack) == SYNTH_GO_MACROS) { *t = (ctl_target_t){MACRO_MACRO, 0, (uint16_t)ui->macro_cur}; return true; }
    return synth_ui_target_at_cursor(ui, &app->rack, t);
}

static void add_answer(void *ctx, int choice) {
    app_t *app = (app_t *)ctx;
    if (choice == QPAGES) {                                      // a module page's value: on / off the map's wide tile (R1..R3)
        char msg[32];
        if (synth_ui_node_show_toggle(&app->ui, &app->rack, msg, sizeof msg)) note(app, "MAP", msg);
        return;
    }
    if (choice < 0 || choice >= QPAGES) return;
    const bool kit = qpage_kit_kind(app->qp_adding.kind);
    qpages_t *q = kit ? &app->ui.qp_kit : &app->ui.qp_sound;
    char t[40];
    if (qpage_add(q, choice, app->qp_adding)) {
        snprintf(t, sizeof t, "On %s page %d", kit ? "kit" : "sound", choice + 1);
        list_changed(app, kit);
    } else snprintf(t, sizeof t, q->n[choice] >= QPAGE_ITEMS ? "Page %d is full" : "Already on page %d", choice + 1);
    note(app, "PAGES", t);
}

static void tile_answer(void *ctx, int choice) {
    app_t *app = (app_t *)ctx;
    synth_ui_t *ui = &app->ui;
    if (!ui->qp_open || choice < 0) return;
    const bool kit = ui->qp_open > QPAGES;
    qpages_t *q = kit ? &ui->qp_kit : &ui->qp_sound;
    const int page = (ui->qp_open - 1) % QPAGES;
    if (choice == 0) qpage_remove(q, page, ui->qp_sel);
    else ui->qp_sel = (uint8_t)qpage_move(q, page, ui->qp_sel, choice == 1 ? -1 : 1);
    ui->qp_latched = false;
    list_changed(app, kit);
}

bool app_qpage_mod_push(app_t *app) {
    synth_ui_t *ui = &app->ui;
    if (ui->qp_open) {
        const qpages_t *q = ui->qp_open > QPAGES ? &ui->qp_kit : &ui->qp_sound;
        static const char *const tile[3] = {"Remove", "Move earlier", "Move later"};
        if (ui->qp_sel < q->n[(ui->qp_open - 1) % QPAGES]) popup_choose(&app->popup, "VALUE", tile, 3, 0, tile_answer, app);
        app->dirty = true;
        return true;
    }
    if (!value_here(app, &app->qp_adding)) return false;
    static const char *const sound[QPAGES + 1] = {"Sound page 1", "Sound page 2", "Sound page 3", "Map tile on/off"};
    static const char *const kit[QPAGES] = {"Kit page 1", "Kit page 2", "Kit page 3"};
    const bool k = qpage_kit_kind(app->qp_adding.kind);
    macro_t m;
    const bool node = !k && !in_pads(app) && ui->in_rack && synth_ui_node_target(ui, &app->rack, &m);
    const int last = app->qp_last ? (app->qp_last - 1) % QPAGES : 0;
    popup_choose(&app->popup, "ADD TO", k ? kit : sound, QPAGES + (node ? 1 : 0), last, add_answer, app);
    app->dirty = true;
    return true;
}
