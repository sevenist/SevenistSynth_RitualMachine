#pragma once
// Response curves and knob mappings (synth_ui.h: mapping_t). The curves are the library's (framework/control/curve.h: Lin, Exp, Log, S
// built in; user curves U1..U8, ids CURVE_USER_FIRST + k, 2..16 points each, linear or stepped segments); the Ritual Machine has one
// bank of them (curves.c), edited in the CURVES menu tab (scr_curves.c), saved in CURVES_FILE on the card.
// A mapping whose user curve was deleted reads it as linear.
#include <stdbool.h>
#include <stdint.h>
#include "core/synth_ui.h"
#include "core/card_layout.h"
#include "control/curve.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CURVE_LUT CRV_LUT
enum { CURVE_LIN = CRV_LIN, CURVE_EXP = CRV_EXP, CURVE_LOG = CRV_LOG, CURVE_S = CRV_S, CURVE_BUILTIN = CRV_BUILTIN, CURVE_USER_FIRST = CRV_USER_FIRST };

float       curve_eval(int id, float x);            // x 0..1 -> 0..1 (an unknown id or a deleted user curve is linear)
const char *curve_name(int id);                     // "Lin", "Exp", "Log", "S", "U1".."U8"
int         curve_by_name(const char *name);        // case-insensitive; -1 when unknown
// The curves a mapping can choose: the built-ins, then the user curves that exist. step: the next / previous one from `id`.
int         curve_count(void);
int         curve_step(int id, int dir);

/* ---- user curves ---- */
#define CURVE_USER_MAX   CRV_USER_MAX
#define CURVE_POINTS_MAX CRV_POINTS_MAX
#define CURVE_USER_LUT   CRV_USER_LUT
#define CURVES_FILE      STORAGE_DIR_CONFIG "/curves.cfg"
enum { CURVE_PT_LIN = CRV_PT_LIN, CURVE_PT_STEP = CRV_PT_STEP };
typedef crv_point_t curve_point_t;                              // x, y 0..100; mode: the segment from this point to the next
typedef crv_user_t user_curve_t;

void                 curves_init(void);                     // no user curves
const user_curve_t  *curve_user(int k);                     // k 0..CURVE_USER_MAX-1
int   curve_user_new(int k);                                // makes slot k a curve (0,0) -> (100,100) linear; returns k, -1 when it exists
void  curve_user_delete(int k);
int   curve_user_add_point(int k, int after);               // a point halfway to the next one (or after the last); returns its index, -1 when full
void  curve_user_remove_point(int k, int i);                // a curve keeps at least 2 points
void  curve_user_set_point(int k, int i, int x, int y);     // x stays between the neighbours (the points keep their order)
void  curve_user_set_mode(int k, int i, int mode);

// curves.cfg: "curve 1" then "point X Y lin|step" lines. from_text replaces every user curve (false: not a curve file, nothing changed).
int  curves_to_text(char *buf, int cap);
bool curves_from_text(const char *txt);
unsigned curves_rev(void);                                  // another number after every edit (the app saves them: app/app_card.c)

const crv_bank_t *curves_bank(void);                       // the user curves (what the library's mappings and macros read)

// A mapping (framework/control/macro.h): knob 0..1 -> the curve -> onto Min..Max of the target's range -> the target's value 0..1.
float mapping_apply(const mapping_t *m, float knob);
// The first knob position 0..MAPPING_POSITIONS-1 whose output is nearest `v` (the catch compares knob positions with it).
#define MAPPING_POSITIONS 256
int   mapping_inverse(const mapping_t *m, float v);
bool  mapping_is_plain(const mapping_t *m);         // full range, linear
// A mapping as file words (the library's, control/macro.h), shared by the patches' macros and joystick and the layouts' Shift / Mod
// entries: "mod 3 12 range 10 90 curve exp", "glob 4", "seq 2", "fm 1 7", "cfg vol", "mac 2". parse reads them from the start of `line`;
// false when they are not a target.
int   mapping_to_text(const mapping_t *m, char *out, int n);
bool  mapping_parse(const char *line, mapping_t *out);
int   target_to_line(const ctl_target_t *t, char *out, int n);    // a target's words ("mod 3 1", "cfg glide"); 0: none
bool  target_from_line(const char *s, ctl_target_t *t);

#ifdef __cplusplus
}
#endif
