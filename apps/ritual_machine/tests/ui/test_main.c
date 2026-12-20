// Runs the UI tests: tests\ui\*.c on the core (src/core) and the platform stubs (tools/host/ui_stubs.c). Build and run: tools/host/build_ui_tests.ps1.
//   ui_tests.exe            every test
//   ui_tests.exe fm         only the tests whose name contains "fm"
#include "ui_test.h"
#include <stdlib.h>

#define MAX_TESTS 1024
static struct { const char *name; ui_test_fn fn; } tests[MAX_TESTS];
static int n_tests, n_dropped;
int ui_test_failures;

void ui_test_register(const char *name, ui_test_fn fn) {
    if (n_tests < MAX_TESTS) { tests[n_tests].name = name; tests[n_tests].fn = fn; n_tests++; }
    else n_dropped++;                                   // (counted as failures in main: a test that does not run must not pass)
}

app_t ui_app;
static u8g2_t disp;

void ui_board(bool prototype) { putenv(prototype ? "UI_DUMP_BOARD=hwv1" : "UI_DUMP_BOARD="); }

void ui_stub_library_reset(void);           // tools/host/ui_stubs.c

void ui_fresh(void) {
    ui_stub_library_reset();
    memset(&ui_app, 0, sizeof ui_app);
    app_init(&ui_app, &disp);
    ui_app.sections = false;                // (the sections are HWV2's: test_sections.c turns them on)
    ev_idle(1);
}

void ui_demo_pattern(void) {
    seq_shelf_t *shelf = ui_app.seq.shelf;                               // (the pattern's other types keep their place)
    seq_init(&ui_app.seq);
    ui_app.seq.shelf = shelf;
    ev_idle(1);
}

static void send(input_event_t e) { app_step(&ui_app, e); }
void ev_press(control_id_t c)   { send((input_event_t){c, IN_PRESS, 0, false}); }
void ev_release(control_id_t c) { send((input_event_t){c, IN_RELEASE, 0, false}); }
void ev_tap(control_id_t c)     { ev_press(c); ev_release(c); }
void ev_knob(control_id_t c, int value)   { send((input_event_t){c, IN_VALUE, value, false}); }
void ev_turn(control_id_t c, int detents) { send((input_event_t){c, IN_DELTA, detents, false}); }
void ev_idle(int steps) { for (int i = 0; i < steps; i++) send((input_event_t){CTL_NONE, IN_NONE, 0, false}); }

void ui_set_type(int synth_type) {
    ui_app.rack.cfg.type = (uint8_t)synth_type;
    synth_ui_rebuild_pages(&ui_app.ui, &ui_app.rack);
    ui_app.ui.page = 0; ui_app.ui.row = 0;
    ev_idle(1);
}

int ui_find_page(int slot, int def) {
    if (slot != GLOBAL_PAGE) return -1;                 // (a module's pages are its node page's: ui_open_node_row)
    for (int p = 0; p < ui_app.ui.page_count; p++) if (ui_app.ui.pg_def[p] == def) return p;
    return -1;
}

int ui_open_node_row(int node, int param) {
    int defs[UI_NODE_PAGES];
    const int n = ui_node_page_list(&ui_app.rack, node, defs);
    for (int k = 0; k < n; k++) {
        page_t pg;
        ui_node_page(&ui_app.rack, node, defs[k], &pg);
        for (int i = 0; i < pg.count; i++) {
            macro_t t;
            const bool own = pg.slot == GLOBAL_PAGE && !graph_is_fm(pg.graph) ? pg.params[i] == param
                           : graph_is_fm(pg.graph) ? ui_page_row_target(&ui_app.ui, &ui_app.rack, &pg, i + 1, &t) && t.kind == MACRO_FM && t.prm == param
                           : pg.params[i] == param;
            if (!own) continue;
            synth_ui_open_node(&ui_app.ui, &ui_app.rack, node, defs[k]);
            ui_app.ui.row = 5 + i;
            return ui_app.ui.row;
        }
    }
    return 0;
}

void ui_node_page_now(page_t *pg) {
    ui_node_page_shown(&ui_app.ui, &ui_app.rack, ui_app.ui.map_at - 1, pg);
}

void ui_page_title(char *out, int n) {
    page_t pg;
    get_page(&ui_app.ui, &ui_app.rack, ui_app.ui.page, &pg);
    snprintf(out, (size_t)n, "%s", pg.title);
}

// The list popup on screen: the joystick down to the option named `name`, then its push. False (nothing pushed) when it has none.
// A pie: the joystick pointing at it, and behind More when the first page has not got it.
bool ui_list_pick(const char *name) {
    for (int page = 0; page < 2 && popup_pie_open(&ui_app.popup); page++) {
        const popup_msg_t *m = &ui_app.popup.queue[0];
        int more = -1;
        for (int s = 0; s < PIE_SLOTS; s++) {
            char t[POPUP_LABEL_LEN];
            m->label(m->ctx, s, t, (int)sizeof t);
            if (!strcmp(t, name)) { popup_point(&ui_app.popup, s); ev_tap(CTL_JOY_SW); return true; }
            if (!strcmp(t, "More")) more = s;
        }
        if (page || more < 0) return false;
        popup_point(&ui_app.popup, more);
        ev_tap(CTL_JOY_SW);
    }
    for (int k = 0; k < POPUP_CHOICES && popup_modal(&ui_app.popup); k++) {
        const popup_msg_t *m = &ui_app.popup.queue[0];
        char t[POPUP_LABEL_LEN];
        if (m->label) m->label(m->ctx, m->focus, t, (int)sizeof t);
        else snprintf(t, sizeof t, "%s", m->options[m->focus]);
        if (!strcmp(t, name)) { ev_tap(CTL_JOY_SW); return true; }
        ev_tap(CTL_JOY_DOWN);
    }
    return false;
}

void ui_stub_display_setup(u8g2_t *g);   // tools/host/ui_stubs.c: the size the tests are built for

int main(int argc, char **argv) {
    ui_stub_display_setup(&disp);
    u8g2_SetFont(&disp, u8g2_font_5x7_tr);
    int run = 0, failed_tests = 0;
    for (int i = 0; i < n_tests; i++) {
        if (argc > 1 && !strstr(tests[i].name, argv[1])) continue;
        ui_board(false);
        ui_stub_ramcard(false);
        const int before = ui_test_failures;
        printf("  %s\n", tests[i].name);
        tests[i].fn();
        run++;
        if (ui_test_failures != before) failed_tests++;
    }
    printf("%d UI tests, %d failed (%d failed checks)\n", run, failed_tests, ui_test_failures);
    if (n_dropped) printf("FAIL: %d tests were not registered (MAX_TESTS %d in test_main.c is too small)\n", n_dropped, MAX_TESTS);
    return ui_test_failures != 0 || n_dropped != 0;
}
