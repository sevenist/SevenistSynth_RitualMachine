// The Ritual Machine's curves (curves.h): one bank of user curves, the library's (framework/control/curve.h), and its file on the card.
#include "core/curves.h"
#include "core/dx7.h"
#include "core/synth_config.h"
#include "core/pages.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static crv_bank_t g_bank;

float       curve_eval(int id, float x) { return crv_eval(&g_bank, id, x); }
const char *curve_name(int id) { return crv_name(id); }
int         curve_by_name(const char *name) { return crv_by_name(name); }
int         curve_count(void) { return crv_count(&g_bank); }
int         curve_step(int id, int dir) { return crv_step(&g_bank, id, dir); }

const crv_bank_t *curves_bank(void) { return &g_bank; }

float mapping_apply(const mapping_t *m, float knob) { return ctl_map_apply(&g_bank, m, knob); }
int   mapping_inverse(const mapping_t *m, float v) { return ctl_map_inverse(&g_bank, m, v, MAPPING_POSITIONS); }
bool  mapping_is_plain(const mapping_t *m) { return ctl_map_is_plain(m); }

/* ---------------- a mapping as words ---------------- (the library's, control/macro.h; the targets' words are these)
 *   mod <module id> <param index>     glob <param id>     seq <param id>     fm <op> <value>     cfg <GENERAL setting, lower case>  */

static void cfg_token(int id, char *out, int n) {
    snprintf(out, (size_t)n, "%s", synth_config_label((cfg_param_id_t)id));
    for (char *c = out; *c; c++) *c = (char)tolower((unsigned char)*c);
}

static int target_to_text(void *ctx, const ctl_target_t *t, char *out, int n) {
    (void)ctx;
    switch (t->kind) {
        case MACRO_MODULE: return snprintf(out, (size_t)n, "mod %d %d", t->id, t->prm);
        case MACRO_GLOBAL: return snprintf(out, (size_t)n, "glob %d", t->prm);
        case MACRO_SEQ:    return snprintf(out, (size_t)n, "seq %d", t->prm);
        case MACRO_FM:     return snprintf(out, (size_t)n, "fm %d %d", t->id, t->prm);
        case MACRO_CFG: { char c[16]; cfg_token(t->prm, c, sizeof c); return snprintf(out, (size_t)n, "cfg %s", c); }
        case QP_KIND_PAD:  return snprintf(out, (size_t)n, "pad %d %d", t->id, t->prm);       // (the kit's: the joystick's on the pads)
        case QP_KIND_PSEQ: return snprintf(out, (size_t)n, "pseq %d", t->prm);
        case QP_KIND_PFX:  return snprintf(out, (size_t)n, "pfx %d %d", t->id, t->prm);
        default: return 0;
    }
}

static bool target_parse(void *ctx, const char *s, ctl_target_t *t) {
    (void)ctx;
    char kind[8], tok[16];
    int a = 0, b = 0;
    if (sscanf(s, "%7s", kind) != 1) return false;
    if (!strcmp(kind, "mod") && sscanf(s, "%*s %d %d", &a, &b) == 2 && a > 0 && a < 256 && b >= 0 && b < 256) *t = (macro_t){MACRO_MODULE, (uint8_t)a, (uint8_t)b};
    else if (!strcmp(kind, "glob") && sscanf(s, "%*s %d", &a) == 1 && a >= 0 && a < P_COUNT) *t = (macro_t){MACRO_GLOBAL, 0, (uint8_t)a};
    else if (!strcmp(kind, "pad") && sscanf(s, "%*s %d %d", &a, &b) == 2 && a >= 0 && a < 256 && b >= 0 && b < 256) *t = (ctl_target_t){QP_KIND_PAD, (uint8_t)a, (uint16_t)b};
    else if (!strcmp(kind, "pseq") && sscanf(s, "%*s %d", &a) == 1 && a >= 0 && a < 256) *t = (ctl_target_t){QP_KIND_PSEQ, 0, (uint16_t)a};
    else if (!strcmp(kind, "pfx") && sscanf(s, "%*s %d %d", &a, &b) == 2 && a >= 0 && a < 256 && b >= 0 && b < 256) *t = (ctl_target_t){QP_KIND_PFX, (uint8_t)a, (uint16_t)b};
    else if (!strcmp(kind, "seq") && sscanf(s, "%*s %d", &a) == 1 && a >= 0 && a < SQP_COUNT) *t = (macro_t){MACRO_SEQ, 0, (uint8_t)a};
    else if (!strcmp(kind, "fm") && sscanf(s, "%*s %d %d", &a, &b) == 2 && dx7_value_valid(a, b)) *t = (macro_t){MACRO_FM, (uint8_t)a, (uint8_t)b};
    else if (!strcmp(kind, "cfg") && sscanf(s, "%*s %15s", tok) == 1) {
        for (int id = 0; id < CFGP_COUNT; id++) { char c[16]; cfg_token(id, c, sizeof c); if (!strcmp(c, tok)) { *t = (macro_t){MACRO_CFG, 0, (uint8_t)id}; return true; } }
        return false;
    } else return false;
    return true;
}

int  target_to_line(const ctl_target_t *t, char *out, int n) { return target_to_text(NULL, t, out, n); }
bool target_from_line(const char *s, ctl_target_t *t) { return target_parse(NULL, s, t); }
int  mapping_to_text(const mapping_t *m, char *out, int n) { return ctl_map_to_text(m, target_to_text, NULL, out, n); }
bool mapping_parse(const char *line, mapping_t *out) { return ctl_map_parse(line, SYNTH_UI_MACROS, target_parse, NULL, out); }

/* ---------------- user curves ---------------- */

void                curves_init(void) { crv_init(&g_bank); }
const user_curve_t *curve_user(int k) { return k >= 0 && k < CURVE_USER_MAX ? &g_bank.user[k] : NULL; }
int      curve_user_new(int k) { return crv_user_new(&g_bank, k); }
void     curve_user_delete(int k) { crv_user_delete(&g_bank, k); }
int      curve_user_add_point(int k, int after) { return crv_user_add_point(&g_bank, k, after); }
void     curve_user_remove_point(int k, int i) { crv_user_remove_point(&g_bank, k, i); }
void     curve_user_set_point(int k, int i, int x, int y) { crv_user_set_point(&g_bank, k, i, x, y); }
void     curve_user_set_mode(int k, int i, int mode) { crv_user_set_mode(&g_bank, k, i, mode); }

/* ---------------- curves.cfg (the library's text, framework/control/curve.h) ---------------- */

int  curves_to_text(char *buf, int cap) { return crv_to_text(&g_bank, "# SynthCore user curves (curves.cfg)", buf, cap); }
bool curves_from_text(const char *txt) { return crv_from_text(&g_bank, txt); }

unsigned curves_rev(void) { return g_bank.rev; }
