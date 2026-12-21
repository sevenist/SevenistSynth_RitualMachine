// The sections' factory key maps (core/sections.h).
#include "core/sections.h"
#include <stdio.h>
#include <string.h>

#define K(layer, key) ((layer) * SEC_SLOTS + (key))

void sections_default(sec_map_t *m) {
    memset(m, TGT_INHERIT, sizeof *m);
    for (int i = 0; i < SEC_KEYS; i++) m->global[i] = TGT_NONE;
    m->global[K(SEC_PLAIN, SEC_PUSH)] = TGT_LAYOUT_NEXT;
    m->global[K(SEC_SHIFT, SEC_PUSH)] = TGT_LAYOUT_PREV;
    m->layouts[SEC_SYNTH] = 1 << LAY_PLAY | 1 << LAY_STEPS;
    m->layouts[SEC_PADS] = 1 << LAY_PLAY | 1 << LAY_STEPS | 1 << LAY_CHROMA | 1 << LAY_PUNCH;
    m->layouts[SEC_SYNTH2] = 1 << LAY_PLAY;                     // (playing live: no step edited by accident)
    m->layouts[SEC_PADS2] = 1 << LAY_PLAY | 1 << LAY_PUNCH;     // (the punch keys are PADS 2's; chosen by me, to confirm)
    for (int k = 0; k < SEC_FKEYS; k++) m->global[K(SEC_SHIFT, k)] = (uint8_t)(TGT_GO_SYNTH + k);
    for (int k = 0; k < 3; k++) {
        m->global[K(SEC_MOD, k)] = (uint8_t)(TGT_SOUND_PAGE1 + k);
        m->sec[SEC_PADS][K(SEC_MOD, k)] = m->sec[SEC_PADS2][K(SEC_MOD, k)] = (uint8_t)(TGT_KIT_PAGE1 + k);
    }
    m->global[K(SEC_MOD, 3)] = TGT_KEYS_NEXT;
    static const uint8_t plain[SEC_COUNT][SEC_FKEYS] = {
        [SEC_SYNTH]  = {TGT_MAP, TGT_SOUND, TGT_SEQ, TGT_PATTERNS},
        [SEC_SYNTH2] = {TGT_MACROS, TGT_JOY, TGT_SOUND_PAGE1, TGT_NONE},
        [SEC_PADS]   = {TGT_GRID, TGT_PAD_FX, TGT_STEPS, TGT_PAD_PATTERNS},
        [SEC_PADS2]  = {TGT_KIT_PAGE1, TGT_NONE, TGT_NONE, TGT_PAD_JOY},
    };
    for (int s = 0; s < SEC_COUNT; s++)
        for (int k = 0; k < SEC_FKEYS; k++) m->sec[s][K(SEC_PLAIN, k)] = plain[s][k];
}

sec_target_t sections_resolve(const sec_map_t *m, sec_t s, int key, int layer) {
    if (s < 0 || s >= SEC_COUNT || key < 0 || key >= SEC_SLOTS || layer < 0 || layer >= SEC_LAYERS) return TGT_NONE;
    const uint8_t own = m->sec[s][K(layer, key)];
    const uint8_t t = own != TGT_INHERIT ? own : m->global[K(layer, key)];
    return t > TGT_INHERIT && t < TGT_COUNT ? (sec_target_t)t : TGT_NONE;
}

int sections_of(sec_target_t t) {
    if (t >= TGT_GO_SYNTH && t <= TGT_GO_PADS2) return t - TGT_GO_SYNTH;
    if ((t >= TGT_MAP && t <= TGT_PATTERNS) || t == TGT_PRESETS || t == TGT_SEQ_SETUP) return SEC_SYNTH;
    if ((t >= TGT_GRID && t <= TGT_PAD_PATTERNS) || t == TGT_FILES) return SEC_PADS;
    if (t == TGT_MACROS || t == TGT_JOY || t == TGT_GLOBAL) return SEC_SYNTH2;
    if (t == TGT_PAD_JOY) return SEC_PADS2;
    return -1;
}

sec_target_t sections_home(sec_t s) { return s == SEC_PADS ? TGT_GRID : s == SEC_SYNTH2 ? TGT_MACROS : s == SEC_PADS2 ? TGT_KIT_PAGE1 : TGT_MAP; }

const char *sections_name(sec_t s) { return s == SEC_PADS ? "PADS" : s == SEC_PADS2 ? "PADS 2" : s == SEC_SYNTH2 ? "SYNTH 2" : "SYNTH"; }

bool sections_pads(sec_t s) { return s == SEC_PADS || s == SEC_PADS2; }

const char *sections_tab(sec_target_t t) {
    static const char *const s[TGT_COUNT] = {
        "-", "-", "SYNTH", "SYN2", "PADS", "PAD2",
        "MAP", "SOUND", "SEQ", "PAT",
        "GRID", "FX", "STEPS", "PPAT",
        "MACRO", "JOY",
        "PRE", "FILES",
        "PG1", "PG2", "PG3", "KP1", "KP2", "KP3",
        "KB1", "KB2", "KB3", "KB4", "KB>",
        "LAY>", "<LAY",
        "SSET", "GLOB", "JOY",
    };
    return (unsigned)t < TGT_COUNT ? s[t] : "-";
}

const char *sections_target_name(sec_target_t t) {
    static const char *const s[TGT_COUNT] = {
        "=", "-", "Go synth", "Go synth 2", "Go pads", "Go pads 2",
        "Map", "Sound", "Sequencer", "Patterns",
        "Pad grid", "Pad FX", "Pad steps", "Pad patt.",
        "Macros", "Joystick",
        "Presets", "Samples",
        "Sound pg 1", "Sound pg 2", "Sound pg 3", "Kit pg 1", "Kit pg 2", "Kit pg 3",
        "Keys pg 1", "Keys pg 2", "Keys pg 3", "Keys pg 4", "Keys next",
        "Layout +", "Layout -",
        "Seq setup", "Global mac.", "Pad joy",
    };
    return (unsigned)t < TGT_COUNT ? s[t] : "-";
}

int sections_layout_step(const sec_map_t *m, sec_t s, int cur, int dir) {
    for (int i = 1; i <= LAY_COUNT; i++) {
        const int lay = ((cur + (dir < 0 ? -i : i)) % LAY_COUNT + LAY_COUNT) % LAY_COUNT;
        if (m->layouts[s] >> lay & 1) return lay;
    }
    return LAY_PLAY;
}

bool sections_layout_toggle(sec_map_t *m, sec_t s, int lay) {
    const uint8_t next = (uint8_t)(m->layouts[s] ^ 1 << lay);
    if (!next) return false;
    m->layouts[s] = next;
    return true;
}

const char *sections_layout_name(sec_t s, int lay) {
    return lay == LAY_PUNCH ? "PUNCH" : lay == LAY_CHROMA ? "CHROMA" : lay == LAY_STEPS ? "STEPS" : sections_pads(s) ? "PADS" : "NOTES";
}

/* ---------------- sections.cfg ----------------
 *   sections
 *   key <global|synth|synth2|pads|pads2> <plain|shift|mod> <f1..f4|enc> <target>      ("perform" is read as synth2)
 *   layouts <synth|synth2|pads|pads2> [play] [steps] [chroma] [punch]   (chroma, punch: pads only)                              */

static const char *const k_scope[SEC_COUNT + 1] = {"global", "synth", "synth2", "pads", "pads2"};
static const char *const k_layer[SEC_LAYERS] = {"plain", "shift", "mod"};
static const char *const k_slot[SEC_SLOTS] = {"f1", "f2", "f3", "f4", "enc"};
static const char *const k_target[TGT_COUNT] = {
    "inherit", "none", "synth", "synth2", "pads", "pads2", "map", "sound", "seq", "patterns", "grid", "fx", "steps", "ppat", "macros", "joy",
    "presets", "files", "sp1", "sp2", "sp3", "kp1", "kp2", "kp3", "kb1", "kb2", "kb3", "kb4", "kb+", "layout+", "layout-", "seqsetup", "global", "padjoy",
};

static int word_of(const char *w, const char *const *list, int n) {
    for (int i = 0; i < n; i++) if (!strcmp(w, list[i])) return i;
    return -1;
}
static int scope_of(const char *w) { return !strcmp(w, "perform") ? SEC_SYNTH2 + 1 : word_of(w, k_scope, SEC_COUNT + 1); }   // (the old name)

int sections_to_text(const sec_map_t *m, char *buf, int cap) {
    sec_map_t f;
    sections_default(&f);
    int n = snprintf(buf, (size_t)cap, "sections\n");
    for (int sc = 0; sc <= SEC_COUNT; sc++) {
        const uint8_t *own = sc ? m->sec[sc - 1] : m->global, *was = sc ? f.sec[sc - 1] : f.global;
        for (int i = 0; i < SEC_KEYS && n < cap; i++)
            if (own[i] != was[i] && own[i] < TGT_COUNT)
                n += snprintf(buf + n, (size_t)(cap - n), "key %s %s %s %s\n", k_scope[sc], k_layer[i / SEC_SLOTS], k_slot[i % SEC_SLOTS], k_target[own[i]]);
    }
    for (int s = 0; s < SEC_COUNT && n < cap; s++)
        if (m->layouts[s] != f.layouts[s])
            n += snprintf(buf + n, (size_t)(cap - n), "layouts %s%s%s%s%s\n", k_scope[s + 1], m->layouts[s] >> LAY_PLAY & 1 ? " play" : "",
                          m->layouts[s] >> LAY_STEPS & 1 ? " steps" : "", m->layouts[s] >> LAY_CHROMA & 1 ? " chroma" : "",
                          m->layouts[s] >> LAY_PUNCH & 1 ? " punch" : "");
    return n < cap ? n : cap - 1;
}

bool sections_from_text(sec_map_t *m, const char *txt) {
    if (strncmp(txt, "sections", 8)) return false;
    sections_default(m);
    for (const char *line = txt; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL) {
        char a[12] = "", b[12] = "", c[12] = "", d[12] = "", e[12] = "";
        int len = 0;
        char l[64];
        while (line[len] && line[len] != '\n' && line[len] != '\r' && len < (int)sizeof l - 1) { l[len] = line[len]; len++; }
        l[len] = 0;
        if (sscanf(l, "key %11s %11s %11s %11s", a, b, c, d) == 4) {
            const int sc = scope_of(a), layer = word_of(b, k_layer, SEC_LAYERS), slot = word_of(c, k_slot, SEC_SLOTS),
                      t = !strcmp(d, "perform") ? TGT_GO_SYNTH2 : word_of(d, k_target, TGT_COUNT);
            if (sc < 0 || layer < 0 || slot < 0 || t < 0 || (!sc && t == TGT_INHERIT)) continue;
            (sc ? m->sec[sc - 1] : m->global)[K(layer, slot)] = (uint8_t)t;
        } else if (sscanf(l, "layouts %11s %11s %11s %11s %11s", a, b, c, d, e) >= 2) {
            static const char *const k_lay[LAY_COUNT] = {"play", "steps", "chroma", "punch"};
            const int sc = scope_of(a);
            const char *const word[LAY_COUNT] = {b, c, d, e};
            int bits = 0;
            for (int i = 0; i < LAY_COUNT; i++) { const int lay = word_of(word[i], k_lay, LAY_COUNT); if (lay >= 0) bits |= 1 << lay; }
            if (sc > 0 && !sections_pads((sec_t)(sc - 1))) bits &= ~(1 << LAY_CHROMA | 1 << LAY_PUNCH);
            if (sc > 0 && bits) m->layouts[sc - 1] = (uint8_t)bits;
        }
    }
    return true;
}
