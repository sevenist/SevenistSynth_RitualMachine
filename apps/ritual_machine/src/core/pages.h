#pragma once
// The quick pages (ADR-065): three pages of values a sound, three a pad kit, up to eight a page. A value is a target (control/macro.h
// ctl_target_t): one of the sound's (core/synth_ui.h macro_kind_t), or one of the kit's, below. Plain data and its text; the screen and
// the knobs are core/scr_qpage.c.
#include <stdbool.h>
#include <stdint.h>
#include "control/macro.h"

#ifdef __cplusplus
extern "C" {
#endif

#define QPAGES      3
#define QPAGE_ITEMS 8

enum { QP_KIND_PAD = 32,        // id: the pad, prm: pad_param_t
       QP_KIND_PSEQ = 33,       // prm: pseq_param_t, of the pattern on show
       QP_KIND_PFX = 34 };      // id: a module of the pads' FX chains, prm: its value (rack_mparam_*)

typedef struct {
    uint8_t      n[QPAGES];
    ctl_target_t item[QPAGES][QPAGE_ITEMS];
} qpages_t;

static inline bool qpage_kit_kind(int kind) { return kind >= QP_KIND_PAD && kind <= QP_KIND_PFX; }

bool qpage_add(qpages_t *q, int page, ctl_target_t t);        // false: the page is full, or has it
void qpage_remove(qpages_t *q, int page, int i);
int  qpage_move(qpages_t *q, int page, int i, int dir);       // where item i now is

// "page <1..3> <target>" lines, appended at n (the new length); from_line: true when the line was one (taken, or dropped as unreadable).
int  qpages_to_text(const qpages_t *q, char *buf, int cap, int n);
bool qpages_from_line(qpages_t *q, const char *line);

#ifdef __cplusplus
}
#endif
