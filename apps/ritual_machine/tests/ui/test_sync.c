// The tempo Sync of the Rates and of the delay's Time, the chorus' Rate and Depth, the saturator's Auto and its new curves (ADR-092): what the knobs do,
// what they show, what a file keeps.
#include "ui_test.h"
#include "core/patch.h"
#include "core/ui_internal.h"

static char txt[STORAGE_FILE_MAX];

static rack_slot_t *put(module_type_t t) {                             // the module alone, after the oscillator (a modulator: in row M)
    rack_t *r = &ui_app.rack;
    rack_clear(r);
    CHECK(rack_insert_row(r, 0, 0, MOD_OSC));
    const int k = rack_add(r, t);
    CHECK(k >= 0);
    return &r->slot[k < 0 ? 0 : k];
}
static const char *text(const rack_slot_t *s, int i) {
    static char b[24];
    rack_mparam_format(s, i, b, sizeof b);
    return b;
}

TEST(sync_the_rate_knob_steps_through_the_note_lengths_and_keeps_its_hz) {
    ui_fresh();
    ui_set_type(SYNTH_MODULAR);
    static const struct { module_type_t t; int rate, sync; } c[] = {{MOD_LFO, MP_LF_RATE, MP_LF_SYNC}, {MOD_RANDOM, MP_RN_RATE, MP_RN_SYNC},
        {MOD_TREM, MP_TR_RATE, MP_TR_SYNC}, {MOD_PHASER, MP_PH_RATE, MP_PH_SYNC}, {MOD_FLANGER, MP_PH_RATE, MP_PH_SYNC}};
    for (int k = 0; k < 5; k++) {
        rack_slot_t *s = put(c[k].t);
        CHECK_EQ(rack_sync_index(c[k].t, c[k].rate), c[k].sync);
        CHECK_EQ(rack_sync_index(c[k].t, c[k].sync), -1);
        CHECK_STR(text(s, c[k].sync), "Off");
        CHECK_EQ(rack_sync_len(s), 0);
        s->v[c[k].rate] = 1.5f;
        char hz[24];
        snprintf(hz, sizeof hz, "%s", text(s, c[k].rate));
        for (int i = 0; i < 9; i++) CHECK(rack_mparam_adjust(s, c[k].sync, 1));
        CHECK_STR(text(s, c[k].sync), "1/4");
        CHECK_STR(text(s, c[k].rate), "1/4");                                      // the Rate shows the length ...
        CHECK_EQ(rack_sync_len(s), 9);
        CHECK(rack_sync_beats(s) == 1.0f);
        CHECK(rack_mparam_adjust(s, c[k].rate, 1));                                // ... and turned up it goes faster
        CHECK_STR(text(s, c[k].rate), "1/8D");
        CHECK(rack_sync_beats(s) == 0.75f);
        CHECK(s->v[c[k].rate] == 1.5f);
        CHECK(rack_mparam_set_norm(s, c[k].rate, 1.0f));                           // a knob over its whole way, never to Off
        CHECK_STR(text(s, c[k].rate), "1/32T");
        CHECK(!rack_mparam_adjust(s, c[k].rate, 1));
        CHECK(rack_mparam_set_norm(s, c[k].rate, 0.0f));
        CHECK_STR(text(s, c[k].rate), "8 bars");
        CHECK(!rack_mparam_adjust(s, c[k].rate, -1));
        for (int i = 1; i <= 18; i++) {                                            // where a knob is and what it sets agree
            s->v[c[k].sync] = (float)i;
            const float n = rack_mparam_norm(s, c[k].rate);
            rack_mparam_set_norm(s, c[k].rate, n);
            CHECK_EQ((int)s->v[c[k].sync], i);
        }
        s->v[c[k].sync] = 0;
        CHECK_STR(text(s, c[k].rate), hz);                                         // Off: its Hz are back
        s->v[c[k].sync] = 5;
        CHECK(rack_mparam_reset(s, c[k].rate));                                    // the Rate reset: free, at its default
        CHECK_EQ((int)s->v[c[k].sync], 0);
    }
    CHECK_EQ(rack_sync_index(MOD_CHORUS, MP_CH_RATE), -1);                         // (a detune, not a rhythm)
    ui_fresh();
}

TEST(sync_the_delays_time_turned_up_is_longer) {
    ui_fresh();
    ui_set_type(SYNTH_MODULAR);
    rack_slot_t *s = put(MOD_DELAY);
    s->v[MP_DL_TIME] = 333;
    CHECK(rack_mparam_adjust(s, MP_DL_SYNC, 1));
    CHECK_STR(text(s, MP_DL_SYNC), "1/2");                                         // (its list starts there: the line is a second)
    CHECK(rack_sync_beats(s) == 2.0f);
    CHECK_EQ(rack_sync_len(s), 6);                                                 // tempo_sync.h's SYNC_2
    CHECK(!rack_mparam_adjust(s, MP_DL_TIME, 1));
    CHECK(rack_mparam_adjust(s, MP_DL_TIME, -1));
    CHECK_STR(text(s, MP_DL_TIME), "1/4D");
    CHECK(rack_mparam_set_norm(s, MP_DL_TIME, 0));
    CHECK_STR(text(s, MP_DL_TIME), "1/32T");
    CHECK_EQ(rack_sync_len(s), 18);
    CHECK(rack_mparam_norm(s, MP_DL_TIME) == 0.0f);
    CHECK((int)s->v[MP_DL_TIME] == 333);
    ui_fresh();
}

TEST(chorus_rate_shows_its_speed_and_the_pages_list_the_new_values) {
    ui_fresh();
    ui_set_type(SYNTH_MODULAR);
    rack_slot_t *s = put(MOD_CHORUS);
    s->v[MP_CH_MODE] = 1;
    CHECK_STR(text(s, MP_CH_RATE), "x1.0 0.51Hz");
    s->v[MP_CH_RATE] = 10;
    CHECK_STR(text(s, MP_CH_RATE), "x10.0 5.13Hz");
    s->v[MP_CH_RATE] = 0.5f;
    CHECK_STR(text(s, MP_CH_RATE), "x0.50 0.26Hz");
    s->v[MP_CH_MODE] = 0;
    CHECK_STR(text(s, MP_CH_RATE), "x0.50");
    CHECK_STR(text(s, MP_CH_DEPTH), "100%");
    CHECK_EQ(rack_param_count(MOD_CHORUS), 3);
    CHECK_STR(rack_param_name(MOD_CHORUS, 0), "Mix");                              // (saved cables aim at it by its number)
    CHECK_STR(rack_param_name(MOD_CHORUS, 1), "Rate");
    CHECK_STR(rack_param_name(MOD_CHORUS, 2), "Dpth");
    CHECK_STR(rack_depth_unit(MOD_CHORUS, 1)->unit, "oct");
    CHECK_STR(rack_depth_unit(MOD_CHORUS, 2)->unit, "%");

    static const struct { module_type_t t; int page, n; int p[6]; } want[] = {
        {MOD_CHORUS, 0, 4, {MP_CH_MODE, MP_CH_RATE, MP_CH_DEPTH, MP_CH_MIX}},
        {MOD_SAT, 0, 5, {MP_SA_MODE, MP_SA_DRIVE, MP_SA_AUTO, MP_SA_OUT, MP_SA_MIX}},
        {MOD_SAT, 1, 2, {MP_SA_BITS, MP_SA_RATE}},
        {MOD_DELAY, 0, 5, {MP_DL_TIME, MP_DL_SYNC, MP_DL_FB, MP_DL_MIX, MP_DL_PONG}},
        {MOD_LFO, 0, 4, {MP_LF_SHAPE, MP_LF_RATE, MP_LF_SYNC, MP_LF_DEPTH}}};
    for (int k = 0; k < 5; k++) {
        put(want[k].t);
        synth_ui_rebuild_pages(&ui_app.ui, &ui_app.rack);
        CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, 1, want[k].page));
        page_t pg;
        ui_node_page_now(&pg);
        CHECK_EQ(pg.count, want[k].n);
        for (int i = 0; i < want[k].n && i < pg.count; i++) CHECK_EQ(pg.params[i], want[k].p[i]);
        for (int sy = 0; sy < 2; sy++) {                                           // it draws, synced too
            const int m = want[k].t == MOD_DELAY ? MP_DL_SYNC : want[k].t == MOD_LFO ? MP_LF_SYNC : -1;
            if (m >= 0) ui_app.rack.slot[1].v[m] = sy ? 5.0f : 0.0f;
            ev_idle(2);
        }
    }
    ui_fresh();
}

TEST(sync_and_the_new_values_are_saved_and_an_older_file_plays_as_before) {
    ui_fresh();
    ui_set_type(SYNTH_MODULAR);
    rack_t *r = &ui_app.rack;
    rack_clear(r);
    CHECK(rack_insert_row(r, 0, 0, MOD_OSC));
    const module_type_t t[4] = {MOD_SAT, MOD_CHORUS, MOD_DELAY, MOD_LFO};
    const int nold[4] = {MP_SA_AUTO, MP_CH_RATE, MP_DL_SYNC, MP_LF_SYNC};           // how many values their files had
    int k[4];
    for (int i = 0; i < 4; i++) { k[i] = rack_add(r, t[i]); CHECK(k[i] > 0); if (k[i] < 0) return; }
    r->slot[k[0]].v[MP_SA_MODE] = 12; r->slot[k[0]].v[MP_SA_AUTO] = 1;
    r->slot[k[1]].v[MP_CH_RATE] = 2.5f; r->slot[k[1]].v[MP_CH_DEPTH] = 40;
    r->slot[k[2]].v[MP_DL_SYNC] = 7; r->slot[k[2]].v[MP_DL_TIME] = 222;
    r->slot[k[3]].v[MP_LF_SYNC] = 4;
    CHECK(patch_to_text(r, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    rack_init(r);
    CHECK(patch_from_text(r, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK_EQ((int)r->slot[k[0]].v[MP_SA_MODE], 12); CHECK_EQ((int)r->slot[k[0]].v[MP_SA_AUTO], 1);
    CHECK((int)(r->slot[k[1]].v[MP_CH_RATE] * 10 + 0.5f) == 25); CHECK_EQ((int)r->slot[k[1]].v[MP_CH_DEPTH], 40);
    CHECK_EQ((int)r->slot[k[2]].v[MP_DL_SYNC], 7); CHECK_EQ((int)r->slot[k[2]].v[MP_DL_TIME], 222);
    CHECK_EQ((int)r->slot[k[3]].v[MP_LF_SYNC], 4);

    // the same file as it was written before: each module's line without its last values
    static char old[STORAGE_FILE_MAX];
    int o = 0, cut = 0;
    for (const char *p = txt; *p;) {
        const char *e = strchr(p, '\n');
        const int len = e ? (int)(e - p) : (int)strlen(p);
        char line[512];
        snprintf(line, sizeof line, "%.*s", len, p);
        for (int i = 0; i < 4; i++) {
            char *v = strncmp(line, "mod ", 4) || !strstr(line, rack_type_code(t[i])) ? NULL : strstr(line, " : ");
            if (!v) continue;
            v += 2;                                                             // (at the space before the first value)
            for (int n = 0; n < nold[i] && v; n++) v = strchr(v + 1, ' ');
            if (v) { *v = 0; cut++; }
        }
        o += snprintf(old + o, sizeof old - (size_t)o, "%s\n", line);
        p += len + (e ? 1 : 0);
    }
    if (cut != 4) printf("%s", txt);
    CHECK_EQ(cut, 4);
    CHECK(patch_from_text(r, &ui_app.params, &ui_app.ui, NULL, NULL, old));
    CHECK_EQ((int)r->slot[k[0]].v[MP_SA_AUTO], 0);
    CHECK(r->slot[k[1]].v[MP_CH_RATE] == 1.0f); CHECK_EQ((int)r->slot[k[1]].v[MP_CH_DEPTH], 100);
    CHECK_EQ((int)r->slot[k[2]].v[MP_DL_SYNC], 0); CHECK_EQ((int)r->slot[k[2]].v[MP_DL_TIME], 222);
    CHECK_EQ((int)r->slot[k[3]].v[MP_LF_SYNC], 0);
    ui_fresh();
}
