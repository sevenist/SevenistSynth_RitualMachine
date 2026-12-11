#include "core/keymap.h"
#include "core/keyboard.h"
#include "core/modifiers.h"
#include "core/controls.h"
#include "core/seq.h"
#include "core/card_layout.h"
#include <stdio.h>
#include <string.h>

/* ---------------- the keys ---------------- */

// The panel's buttons, what they do in every built-in layout (as before they were in the layouts) and their words in keys.cfg.
static const struct { control_id_t ctl; const char *tok; } btn[KEY_BUTTONS] = {{CTL_PLAY, "play"}, {CTL_BTN_1, "b1"}, {CTL_BTN_2, "b2"}, {CTL_BTN_3, "b3"}};

int keymap_key_of(control_id_t c) {
    if (c >= CTL_KEY_FIRST && c <= CTL_KEY_LAST) return c - CTL_KEY_FIRST;
    for (int i = 0; i < KEY_BUTTONS; i++) if (btn[i].ctl == c) return KEYMAP_BTN + i;
    return -1;
}

control_id_t keymap_ctl_of(int key) {
    if (key < 0 || key >= KEYMAP_KEYS) return CTL_NONE;
    return key < KEYMAP_BTN ? (control_id_t)(CTL_KEY_FIRST + key) : btn[key - KEYMAP_BTN].ctl;
}

/* ---------------- the functions a key can take ---------------- */

typedef struct { uint8_t act; int8_t arg; const char *name; const char *tok; } fn_def_t;     // tok: the word in keys.cfg

static const fn_def_t fns[] = {
    {ACT_NONE,         0,         "-",      "none"},
    {ACT_SHIFT,        0,         "Shift",  "shift"},
    {ACT_MENU,         0,         "Menu",   "menu"},
    {ACT_BACK,         0,         "Back",   "back"},
    {ACT_PLAY,         0,         "Play",   "play"},
    {ACT_OCTAVE,       -1,        "Oct -",  "oct-"},
    {ACT_OCTAVE,       +1,        "Oct +",  "oct+"},
    {ACT_NAV,          NAV_UP,    "Up",     "up"},
    {ACT_NAV,          NAV_DOWN,  "Down",   "down"},
    {ACT_NAV,          NAV_LEFT,  "Left",   "left"},
    {ACT_NAV,          NAV_RIGHT, "Right",  "right"},
    {ACT_LATCH,        0,         "Latch",  "latch"},
    {ACT_SELECT,       0,         "Select", "select"},
    {ACT_ROW_TOP,      0,         "Top",    "top"},
    {ACT_ROW_MOVE,     -1,        "Row -",  "row-"},
    {ACT_ROW_MOVE,     +1,        "Row +",  "row+"},
    {ACT_PAGE_MOVE,    -1,        "Page -", "page-"},
    {ACT_PAGE_MOVE,    +1,        "Page +", "page+"},
    {ACT_VALUE_ADJUST, -1,        "Val -",  "val-"},
    {ACT_VALUE_ADJUST, +1,        "Val +",  "val+"},
    {ACT_JUMP,         0,         "Jump 1", "jump1"},
    {ACT_JUMP,         1,         "Jump 2", "jump2"},
    {ACT_JUMP,         2,         "Jump 3", "jump3"},
    {ACT_JUMP,         3,         "Jump 4", "jump4"},
    {ACT_JUMP,         4,         "Jump 5", "jump5"},
    {ACT_JUMP,         5,         "Jump 6", "jump6"},
    {ACT_JUMP,         6,         "Jump 7", "jump7"},
    {ACT_JUMP,         7,         "Jump 8", "jump8"},
    {ACT_MOD,          0,         "Mod",    "mod"},
    {ACT_JOY_MODE,     0,         "Joy XY", "joyxy"},
    {ACT_VALUE_FINE,   -1,        "Fine -", "fine-"},
    {ACT_VALUE_FINE,   +1,        "Fine +", "fine+"},
    {ACT_SECTION,      0,         "Sectn",  "section"},
    {ACT_PAD_BANK,     0,         "Bank A", "banka"},
    {ACT_PAD_BANK,     1,         "Bank B", "bankb"},
    {ACT_PAD_BANK,     2,         "Bank C", "bankc"},
    {ACT_PAD_BANK,     3,         "Bank D", "bankd"},
    {ACT_PAD_STOP,     0,         "Stop",   "padstop"},
    {ACT_PAD_SELECT,   0,         "PSel",   "padsel"},
    {ACT_PAD_MUTE,     0,         "PMute",  "padmute"},
    {ACT_PAD,          0,  "Pad 1",  "pad1"},  {ACT_PAD, 1,  "Pad 2",  "pad2"},  {ACT_PAD, 2,  "Pad 3",  "pad3"},  {ACT_PAD, 3,  "Pad 4",  "pad4"},
    {ACT_PAD,          4,  "Pad 5",  "pad5"},  {ACT_PAD, 5,  "Pad 6",  "pad6"},  {ACT_PAD, 6,  "Pad 7",  "pad7"},  {ACT_PAD, 7,  "Pad 8",  "pad8"},
    {ACT_PAD,          8,  "Pad 9",  "pad9"},  {ACT_PAD, 9,  "Pad 10", "pad10"}, {ACT_PAD, 10, "Pad 11", "pad11"}, {ACT_PAD, 11, "Pad 12", "pad12"},
    {ACT_PAD,          12, "Pad 13", "pad13"}, {ACT_PAD, 13, "Pad 14", "pad14"}, {ACT_PAD, 14, "Pad 15", "pad15"}, {ACT_PAD, 15, "Pad 16", "pad16"},
    {ACT_TEMPO,        -1,        "BPM -1", "bpm-1"},
    {ACT_TEMPO,        +1,        "BPM +1", "bpm+1"},
    {ACT_TEMPO,        -5,        "BPM -5", "bpm-5"},
    {ACT_TEMPO,        +5,        "BPM +5", "bpm+5"},
    {ACT_TAP,          0,         "Tap",    "tap"},
    {ACT_METRONOME,    0,         "Click",  "click"},
    {ACT_PAD_REC,      0,         "Rec",    "padrec"},
    {ACT_VALUE_RESET,  0,         "Reset",  "reset"},         // (appended: the F_* indexes below stay)
    {ACT_ZOOM,         -1,        "Zoom -", "zoom-"},         // the RACK map (synth_ui_map_zoom)
    {ACT_ZOOM,         +1,        "Zoom +", "zoom+"},
    {ACT_KEY_PAGE,     0,         "KPg 1", "kpage1"},       // a page of the layout (core/keymap.h)
    {ACT_KEY_PAGE,     1,         "KPg 2", "kpage2"},
    {ACT_KEY_PAGE,     2,         "KPg 3", "kpage3"},
    {ACT_KEY_PAGE,     3,         "KPg 4", "kpage4"},
    {ACT_KEY_PAGE,     KEYMAP_PAGES, "KPg +", "kpage+"},    // ... the next one
    {ACT_KEYS,         0,         "Keys",    "keys"},         // the keyboard (core/keyboard.h), and its octaves
    {ACT_KEYS,         1,         "Keys +1", "keys+1"},
    {ACT_KEYS,         2,         "Keys +2", "keys+2"},
    {ACT_KEYS,         3,         "Keys +3", "keys+3"},
    {ACT_KEYS,         -1,        "Keys -1", "keys-1"},
    {ACT_KEYS,         -2,        "Keys -2", "keys-2"},
};
#define N_FNS ((int)(sizeof fns / sizeof fns[0]))

int keymap_fn_count(void) { return N_FNS + KEYMAP_NOTE_MAX + 1; }

key_fn_t keymap_fn_at(int i) {
    if (i < 0 || i >= keymap_fn_count()) return (key_fn_t){ACT_NONE, 0};
    if (i < N_FNS) return (key_fn_t){fns[i].act, fns[i].arg};
    return (key_fn_t){ACT_NOTE, (int8_t)(i - N_FNS)};
}

int keymap_fn_index(key_fn_t f) {
    if (f.act == ACT_NOTE) return f.arg >= 0 && f.arg <= KEYMAP_NOTE_MAX ? N_FNS + f.arg : 0;
    for (int i = 0; i < N_FNS; i++) if (fns[i].act == f.act && fns[i].arg == f.arg) return i;
    return 0;
}

void keymap_fn_name(key_fn_t f, char *out, int n) {
    if (f.act == ACT_NOTE) { seq_note_name(KEYBOARD_BASE_NOTE + f.arg, out, n); return; }
    snprintf(out, (size_t)n, "%s", fns[keymap_fn_index(f)].name);
}

void keymap_fn_token(key_fn_t f, char *out, int n) {
    if (f.act == ACT_NOTE) snprintf(out, (size_t)n, "note %d", f.arg);
    else                   snprintf(out, (size_t)n, "%s", fns[keymap_fn_index(f)].tok);
}

bool keymap_fn_parse(const char *s, key_fn_t *out) {
    char w[16];
    int note;
    if (sscanf(s, "%15s", w) != 1) return false;
    if (!strcmp(w, "note")) {
        if (sscanf(s, "%*s %d", &note) != 1 || note < 0 || note > KEYMAP_NOTE_MAX) return false;
        *out = (key_fn_t){ACT_NOTE, (int8_t)note};
        return true;
    }
    for (int i = 0; i < N_FNS; i++) if (!strcmp(w, fns[i].tok)) { *out = (key_fn_t){fns[i].act, fns[i].arg}; return true; }
    return false;
}

/* ---------------- the built-in layouts ---------------- */

#define FN(i)   ((key_fn_t){fns[i].act, fns[i].arg})
enum { F_NONE, F_SHIFT, F_MENU, F_BACK, F_PLAY, F_SECTION = 32, F_BANK_A, F_BANK_B, F_BANK_C, F_BANK_D, F_PAD_STOP, F_PAD_SEL, F_PAD_MUTE, F_PAD_1,
       F_BPM_DN = F_PAD_1 + 16, F_BPM_UP, F_BPM_DN5, F_BPM_UP5, F_TAP, F_CLICK, F_REC };    // (fns[] order)

// A layout's text (layout1.cfg ..; the Default ones are such texts):
//   keylayout                 it is one
//   page 1                    then each page: the keys that differ from a plain page (Shift, Mod, Back, nothing, then the keyboard on the 16
//   key 0.3 kpage2            others; Play, Menu, Back, Shift on the buttons), row.col (0.0 .. 4.3) and the function word
//   key 1.* keys+1            a whole row (read only)
//   key b1 zoom+              a button of the panel: play, b1, b2, b3
//   mod c1 act jump5          its layers: the entries that differ from the defaults (core/modifiers.h)
// Lines that are not understood are skipped.

// Default 1: pages 1 and 2 are the user's own (User 1 and 2 of their card, 2026-12-04), F4 goes from one to the other; Shift + F4 and Mod + F4
// to page 3 (the keyboard an octave up) and 4 (navigation and the clock). Default 2: the keyboard on every page, F4 the next one.
static const char default1[] =
    "keylayout\n"
    "page 1\nkey 0.3 kpage2\nshift f4 act kpage3\nmod f4 act kpage4\n"
    "page 2\nkey 0.3 kpage1\nshift f4 act kpage3\nmod f4 act kpage4\n"
    "key 1.0 zoom+\nkey 1.1 zoom-\nkey 1.2 oct-\nkey 1.3 oct+\nkey 2.* none\n"
    "key 3.0 jump1\nkey 3.1 jump2\nkey 3.2 jump3\nkey 3.3 jump4\nkey 4.* none\nkey 4.0 note 12\n"
    "mod c1 act jump5\nmod c2 act jump6\nmod c3 act jump7\nmod c4 act jump8\n"
    "page 3\nkey 0.3 kpage1\nshift f4 act kpage2\nmod f4 act kpage4\n"
    "key 1.* keys+1\nkey 2.* keys+1\nkey 3.* keys+1\nkey 4.* keys+1\n"
    "page 4\nkey 0.3 kpage1\nshift f4 act kpage3\nmod f4 act kpage2\n"
    "key 1.0 page-\nkey 1.1 up\nkey 1.2 page+\nkey 1.3 top\n"
    "key 2.0 left\nkey 2.1 latch\nkey 2.2 right\nkey 2.3 select\n"
    "key 3.0 val-\nkey 3.1 down\nkey 3.2 val+\nkey 3.3 reset\n"
    "key 4.0 tap\nkey 4.1 click\nkey 4.2 bpm-1\nkey 4.3 bpm+1\n";
static const char default2[] =
    "keylayout\n"
    "page 1\nkey 0.3 kpage+\n"
    "page 2\nkey 0.3 kpage+\nkey 1.* keys+1\nkey 2.* keys+1\nkey 3.* keys+1\nkey 4.* keys+1\n"
    "page 3\nkey 0.3 kpage+\nkey 1.* keys+2\nkey 2.* keys+2\nkey 3.* keys+2\nkey 4.* keys+2\n"
    "page 4\nkey 0.3 kpage+\nkey 1.* keys-1\nkey 2.* keys-1\nkey 3.* keys-1\nkey 4.* keys-1\n";
static const char *const defaults[KEYMAP_DEFAULTS] = {default1, default2};

static const char *const layout_names[KEYMAP_LAYOUTS] = {"Default 1", "Default 2", "User 1", "User 2", "User 3", "User 4"};
static const char *const layout_toks[KEYMAP_LAYOUTS]  = {"default1", "default2", "user1", "user2", "user3", "user4"};

static void preset_buttons(key_fn_t out[KEY_BUTTONS]) {
    static const uint8_t fn[KEY_BUTTONS] = {F_PLAY, F_MENU, F_BACK, F_SHIFT};
    for (int i = 0; i < KEY_BUTTONS; i++) out[i] = FN(fn[i]);
}

// The Pads section's layout (ADR-041 decision 18-19): the function row as everywhere, the left 4 x 4 block = pads 1..16 (top left = 1, in
// reading order, as on the screen's grid), the right block = Bank A-D on its top row, then Select, Mute and Stop all, then Tap, Click (the
// metronome), BPM -1 / +1. A board with only
// the 4 left columns gets the pads; its functions are Shift + pad (app/app_pads.c) and the encoders.
static void preset_pads(key_fn_t out[KEYMAP_KEYS]) {
    static const uint8_t fn_row[KEY_COLS] = {F_SHIFT, F_MENU, F_BACK, F_PLAY, F_NONE, F_NONE, F_NONE, F_NONE};
    static const uint8_t right[4][4] = {
        {F_BANK_A,  F_BANK_B,   F_BANK_C, F_BANK_D},
        {F_PAD_SEL, F_PAD_MUTE, F_REC,    F_PAD_STOP},
        {F_TAP,     F_CLICK,    F_BPM_DN, F_BPM_UP},
        {F_NONE,    F_NONE,     F_NONE,   F_NONE},
    };
    preset_buttons(&out[KEYMAP_BTN]);
    for (int c = 0; c < KEY_COLS; c++) out[c] = FN(fn_row[c]);
    for (int r = 1; r < KEY_ROWS; r++)
        for (int c = 0; c < KEY_COLS; c++)
            out[r * KEY_COLS + c] = c < 4 ? FN(F_PAD_1 + (r - 1) * 4 + c) : FN(right[r - 1][c - 4]);
}

/* ---------------- state ---------------- */

// A page's keys: row * KEYMAP_PAGE_COLS + col, then the buttons.
#define PAGE_BTN  (KEY_ROWS * KEYMAP_PAGE_COLS)
#define PAGE_KEYS (PAGE_BTN + KEY_BUTTONS)

static bool     g_pads;                     // the Pads section is on: its layout replaces the chosen one (not editable yet)
static int      g_layout;                   // the layout in use ...
static key_fn_t g_pg[KEYMAP_PAGES][PAGE_KEYS];   // ... its pages
static int      g_page;                     // the page shown (two shown: the left one, 0 or 2)
static key_fn_t g_active[KEYMAP_KEYS];      // the keys as the board shows them
static uint8_t  g_used;                     // bit u: User layout u + 1 exists (its file, or edits not saved yet)
static bool     g_fresh;                    // the User layout in use was made from a Default one and is not on the card yet
static bool     g_sel_dirty, g_keys_dirty;  // the choice (keys.cfg), the keys of the User layout in use (its file)
static unsigned g_mods_rev;                 // the layers' edits at the last load / save
static char     g_notice[28];

bool keymap_is_user(int l) { return l >= KEYMAP_DEFAULTS && l < KEYMAP_LAYOUTS; }
static bool mods_edited(void) { return modifiers_edits() != g_mods_rev; }

bool keymap_two_pages(void) {
    for (int r = 0; r < KEY_ROWS; r++) for (int c = KEYMAP_PAGE_COLS; c < KEY_COLS; c++) if (controls_key_present(r, c)) return true;
    return false;
}

control_id_t keymap_page_ctl(control_id_t c, int *half) {
    *half = 0;
    static const control_id_t fn_btn[KEYMAP_PAGE_COLS] = {CTL_BTN_3, CTL_BTN_1, CTL_BTN_2, CTL_PLAY};
    const int k = c - CTL_KEY_FIRST, col = k % KEY_COLS;
    if (c < CTL_KEY_FIRST || c > CTL_KEY_LAST) return c;
    if (k < KEYMAP_PAGE_COLS && !controls_present(CTL_BTN_1)) return fn_btn[k];                     // (a board with no buttons: F1..F4)
    if (col < KEYMAP_PAGE_COLS) return c;
    if (!keymap_two_pages()) { *half = -1; return c; }
    *half = 1;
    return (control_id_t)(c - KEYMAP_PAGE_COLS);
}

// A key's place in the pages shown (NULL: a column this board does not show).
static key_fn_t *place(int key) {
    int half;
    const int own = keymap_key_of(keymap_page_ctl(keymap_ctl_of(key), &half));
    if (half < 0) return NULL;
    return &g_pg[g_page + half][own >= KEYMAP_BTN ? PAGE_BTN + own - KEYMAP_BTN : own / KEY_COLS * KEYMAP_PAGE_COLS + own % KEY_COLS];
}

static void expand(void) {
    const bool two = keymap_two_pages();
    if (two) g_page &= ~1;
    if (g_pads) preset_pads(g_active);
    else for (int k = 0; k < KEYMAP_KEYS; k++) { const key_fn_t *f = place(k); g_active[k] = f ? *f : (key_fn_t){ACT_NONE, 0}; }
    modifiers_view(g_page, two ? g_page + 1 : -1);
}

static void read_default(int l) { keymap_layout_from_text(defaults[l]); }

void keymap_init(void) {
    g_pads = false;
    g_layout = g_page = 0;
    g_used = 0;
    g_fresh = false;
    g_notice[0] = 0;
    read_default(0);
    g_sel_dirty = g_keys_dirty = false;
}

int keymap_layout(void) { return g_layout; }
int keymap_page(void) { return g_page; }
bool keymap_shows(int p) { return p == g_page || (keymap_two_pages() && p == g_page + 1); }

void keymap_go_page(int p) {
    if (p == KEYMAP_PAGES) p = (g_page + (keymap_two_pages() ? 2 : 1)) % KEYMAP_PAGES;
    if (p < 0 || p >= KEYMAP_PAGES || keymap_shows(p)) return;
    g_page = p;
    expand();
}

void keymap_set_pads(bool on) { if (on != g_pads) { g_pads = on; expand(); } }
const char *keymap_layout_name(int l) { return l >= 0 && l < KEYMAP_LAYOUTS ? layout_names[l] : "?"; }

key_fn_t keymap_fn(int key) { return key >= 0 && key < KEYMAP_KEYS ? g_active[key] : (key_fn_t){ACT_NONE, 0}; }

// The note a "Keys" key plays: its place in the block of the keys shown that have the same function (itself in it).
key_fn_t keymap_resolve(int key, key_fn_t f) {
    if (f.act != ACT_KEYS) return f;
    int index = 0;
    if (key >= 0 && key < KEYMAP_BTN) {                          // (a button: the first note)
        const int row = key / KEY_COLS, col = key % KEY_COLS;
        int r0 = row, r1 = row, c0 = col, c1 = col;
        for (int k = 0; k < KEYMAP_BTN; k++) {
            if (g_active[k].act != ACT_KEYS || g_active[k].arg != f.arg || !controls_key_present(k / KEY_COLS, k % KEY_COLS)) continue;
            const int r = k / KEY_COLS, c = k % KEY_COLS;
            if (r < r0) r0 = r;
            if (r > r1) r1 = r;
            if (c < c0) c0 = c;
            if (c > c1) c1 = c;
        }
        index = scl_key_index(keyboard(), row - r0, col - c0, r1 - r0 + 1, c1 - c0 + 1);
    }
    return (key_fn_t){ACT_NOTE, (int8_t)(scl_semis(keyboard(), index) + 12 * f.arg)};
}

key_fn_t keymap_get(int key) { return keymap_resolve(key, keymap_fn(key)); }

bool keymap_own(void) {
    if (keymap_is_user(g_layout)) return true;
    for (int u = 0; u < KEYMAP_USERS; u++) {
        if (g_used >> u & 1) continue;
        g_layout = KEYMAP_DEFAULTS + u;
        g_used |= (uint8_t)(1 << u);
        g_fresh = g_sel_dirty = g_keys_dirty = true;
        snprintf(g_notice, sizeof g_notice, "Copied to %s", keymap_layout_name(g_layout));
        return true;
    }
    snprintf(g_notice, sizeof g_notice, "User 1-4 are all used");
    return false;
}

bool keymap_notice(char *out, int n) {
    if (!g_notice[0]) return false;
    snprintf(out, (size_t)n, "%s", g_notice);
    g_notice[0] = 0;
    return true;
}

bool keymap_set(int key, key_fn_t f) {
    if (key < 0 || key >= KEYMAP_KEYS || !place(key) || !keymap_own()) return false;
    *place(key) = f;
    g_keys_dirty = true;
    expand();
    return true;
}

static void user_file(int l, char *out, int n) { snprintf(out, (size_t)n, STORAGE_DIR_CONFIG "/layout%d.cfg", l - KEYMAP_DEFAULTS + 1); }

#define g_buf g_storage_buf                      // the shared settings buffer (hal_storage.h)

static bool user_exists(int l) {
    char file[40], head[8];
    user_file(l, file, sizeof file);
    return storage_read(file, head, sizeof head) >= 0;
}

// The layout `l` in memory and shown, on its page 1.
static void take(int l) {
    char file[40];
    g_layout = l;
    g_page = 0;
    if (!keymap_is_user(l)) read_default(l);
    else {
        user_file(l, file, sizeof file);
        if (storage_read(file, g_buf, STORAGE_FILE_MAX) < 0 || !keymap_layout_from_text(g_buf)) read_default(0);
    }
    g_keys_dirty = g_fresh = false;
    g_mods_rev = modifiers_edits();
}

bool keymap_select(int l) {
    if (l < 0 || l >= KEYMAP_LAYOUTS || l == g_layout) return true;
    if (g_keys_dirty || mods_edited()) {
        keymap_save();
        if (g_keys_dirty || mods_edited()) return false;
    }
    take(l);
    g_sel_dirty = true;
    return true;
}

void keymap_erase(void) {
    if (!keymap_is_user(g_layout)) return;
    char file[40];
    user_file(g_layout, file, sizeof file);
    storage_remove(file);
    g_used &= (uint8_t)~(1 << (g_layout - KEYMAP_DEFAULTS));
    take(0);
    g_sel_dirty = true;
}

void keymap_reset(void) {
    if (g_layout != 0) { keymap_save(); take(0); g_sel_dirty = true; }
    keymap_go_page(0);
}

bool keymap_dirty(void) { return g_sel_dirty || g_keys_dirty || mods_edited(); }

/* ---------------- a layout's text ---------------- */

static void plain_page(key_fn_t out[PAGE_KEYS]) {
    static const key_fn_t fn_row[KEYMAP_PAGE_COLS] = {{ACT_SHIFT, 0}, {ACT_MOD, 0}, {ACT_BACK, 0}, {ACT_NONE, 0}};
    for (int k = 0; k < PAGE_BTN; k++) out[k] = k < KEYMAP_PAGE_COLS ? fn_row[k] : (key_fn_t){ACT_KEYS, 0};
    preset_buttons(&out[PAGE_BTN]);
}

int keymap_layout_to_text(char *buf, int cap) {
    int n = snprintf(buf, (size_t)cap, "# Ritual Machine keyboard layout: 4 pages, the keys that differ from a plain one, their Shift / Mod layers\nkeylayout\n");
    key_fn_t base[PAGE_KEYS];
    plain_page(base);
    for (int p = 0; p < KEYMAP_PAGES; p++) {
        if (n < cap) n += snprintf(buf + n, (size_t)(cap - n), "page %d\n", p + 1);
        for (int k = 0; k < PAGE_KEYS && n < cap; k++) {
            const key_fn_t f = g_pg[p][k];
            if (f.act == base[k].act && f.arg == base[k].arg) continue;
            char at[8], fn[16];
            if (k < PAGE_BTN) snprintf(at, sizeof at, "%d.%d", k / KEYMAP_PAGE_COLS, k % KEYMAP_PAGE_COLS);
            else              snprintf(at, sizeof at, "%s", btn[k - PAGE_BTN].tok);
            keymap_fn_token(f, fn, sizeof fn);
            n += snprintf(buf + n, (size_t)(cap - n), "key %s %s\n", at, fn);
        }
        n = modifiers_page_to_text(p, buf, cap, n);
    }
    return n < cap ? n : -1;
}

bool keymap_layout_from_text(const char *txt) {
    bool is = false;
    int p = -1;
    for (const char *line = txt; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL) {
        char w1[16], w2[16];
        const int got = sscanf(line, "%15s %15s", w1, w2);
        if (!is) {                                                // (a comment, then the word that says what the file is)
            if (got < 1 || strcmp(w1, "keylayout")) continue;
            is = true;
            for (int k = 0; k < KEYMAP_PAGES; k++) plain_page(g_pg[k]);
            modifiers_clear();
        } else if (got == 2 && !strcmp(w1, "page")) {
            int v = 0;
            p = sscanf(w2, "%d", &v) == 1 && v >= 1 && v <= KEYMAP_PAGES ? v - 1 : -1;
        } else if (got == 2 && p >= 0 && !strcmp(w1, "key")) {
            int r = 0, c = 0, key = -1, count = 1, at = 0;
            key_fn_t f;
            if (sscanf(w2, "%d.%d", &r, &c) == 2) { if (r >= 0 && r < KEY_ROWS && c >= 0 && c < KEYMAP_PAGE_COLS) key = r * KEYMAP_PAGE_COLS + c; }
            else if (sscanf(w2, "%d.*", &r) == 1) { if (r >= 0 && r < KEY_ROWS) { key = r * KEYMAP_PAGE_COLS; count = KEYMAP_PAGE_COLS; } }
            else for (int i = 0; i < KEY_BUTTONS; i++) if (!strcmp(w2, btn[i].tok)) key = PAGE_BTN + i;
            sscanf(line, "%*s %*s %n", &at);
            if (key >= 0 && at > 0 && keymap_fn_parse(line + at, &f)) for (int i = 0; i < count; i++) g_pg[p][key + i] = f;
        } else if (p >= 0) modifiers_page_line(p, line);
    }
    if (!is) return false;
    expand();
    g_mods_rev = modifiers_edits();
    return true;
}

/* ---------------- the card ---------------- */

bool keymap_load(void) {
    char w[16] = "";
    uint8_t used = 0;
    for (int u = 0; u < KEYMAP_USERS; u++) if (user_exists(KEYMAP_DEFAULTS + u)) used |= (uint8_t)(1 << u);
    g_used = used;
    if (storage_read(KEYMAP_FILE, g_buf, STORAGE_FILE_MAX) < 0) return false;
    int l = 0;                                                    // (a file of before the pages: Default 1)
    for (const char *line = g_buf; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL)
        if (sscanf(line, "use %15s", w) == 1) for (int k = 0; k < KEYMAP_LAYOUTS; k++) if (!strcmp(w, layout_toks[k])) l = k;
    take(l);
    g_sel_dirty = false;
    return true;
}

// A layout made before the card showed up: not over one that is there.
static bool place_fresh(void) {
    if (!g_fresh || !user_exists(g_layout)) return true;
    for (int l = KEYMAP_DEFAULTS; l < KEYMAP_LAYOUTS; l++)
        if (!user_exists(l)) {
            g_layout = l;
            g_used |= (uint8_t)(1 << (l - KEYMAP_DEFAULTS));
            g_sel_dirty = true;
            return true;
        }
    return false;
}

bool keymap_save(void) {
    bool ok = true;
    if (keymap_is_user(g_layout) && (g_keys_dirty || mods_edited())) {
        char file[40];
        ok = place_fresh();
        const int n = ok ? keymap_layout_to_text(g_buf, STORAGE_FILE_MAX) : -1;
        user_file(g_layout, file, sizeof file);
        ok = n >= 0 && storage_write(file, g_buf, n);
        if (ok) { g_keys_dirty = g_fresh = false; g_mods_rev = modifiers_edits(); }
    }
    if (ok && g_sel_dirty) {
        const int n = snprintf(g_buf, STORAGE_FILE_MAX, "# Ritual Machine: the keyboard layout in use: default1 default2 user1 user2 user3 user4 (layout1.cfg ..)\nuse %s\n",
                               layout_toks[g_layout]);
        ok = storage_write(KEYMAP_FILE, g_buf, n);
        if (ok) g_sel_dirty = false;
    }
    return ok;
}
