#include "ui/popup.h"
#include <stdio.h>
#include <string.h>

#define POPUP_LINES   5            // wrapped text lines at most (fewer on a short screen)
#define POPUP_ARROW   3            // INFO arrow size in pixels

static void msg_set(popup_msg_t *m, popup_kind_t kind, const char *title, const char *text) {
    memset(m, 0, sizeof *m);
    m->kind = (uint8_t)kind;
    snprintf(m->title, sizeof m->title, "%s", title ? title : "");
    snprintf(m->text, sizeof m->text, "%s", text ? text : "");
}

void popup_init(popup_t *p) { memset(p, 0, sizeof *p); }

void popup_info(popup_t *p, const char *title, const char *text, int arrow, uint32_t now_ms, uint32_t ms) {
    msg_set(&p->info, POPUP_INFO, title, text);
    p->info.arrow = (int8_t)(arrow < 0 ? -1 : arrow > 0 ? 1 : 0);
    p->info_until = now_ms + ms;
}

static popup_msg_t *queue_add(popup_t *p) { return p->count < POPUP_QUEUE ? &p->queue[p->count++] : NULL; }

bool popup_error(popup_t *p, const char *title, const char *text, popup_answer_fn answer, void *ctx) {
    popup_msg_t *m = queue_add(p);
    if (!m) return false;
    msg_set(m, POPUP_ERROR, title ? title : "ERROR", text);
    m->answer = answer; m->ctx = ctx;
    return true;
}

bool popup_ask(popup_t *p, const char *title, const char *text, bool default_yes, popup_answer_fn answer, void *ctx) {
    popup_msg_t *m = queue_add(p);
    if (!m) return false;
    msg_set(m, POPUP_ASK, title, text);
    m->yes = default_yes;
    m->answer = answer; m->ctx = ctx;
    return true;
}

// Option i's text into out (a caller's string or its label); true when it is a heading.
static bool option_text(const popup_msg_t *m, int i, char *out, int n) {
    out[0] = 0;
    if (m->label) return m->label(m->ctx, i, out, n);
    snprintf(out, (size_t)n, "%s", m->options && m->options[i] ? m->options[i] : "");
    return false;
}

static bool is_heading(const popup_msg_t *m, int i) {
    char t[POPUP_LABEL_LEN];
    return option_text(m, i, t, (int)sizeof t);
}

// From `from`, the first option that is not a heading going `dir` (+1 / -1) around the list; `from` itself when all are headings.
static int focusable(const popup_msg_t *m, int from, int dir) {
    const int n = m->n_options;
    for (int k = 0, i = from; k < n; k++, i = (i + dir + n) % n)
        if (!is_heading(m, i)) return i;
    return from;
}

static bool choose_add(popup_t *p, const char *title, const char *const *options, popup_label_fn label, int count, int focus,
                       popup_choice_fn choose, void *ctx) {
    if ((!options && !label) || count < 1) return false;
    popup_msg_t *m = queue_add(p);
    if (!m) return false;
    msg_set(m, POPUP_CHOOSE, title, NULL);
    m->options = options;
    m->label = label;
    m->choose = choose; m->ctx = ctx;
    m->n_options = (uint8_t)(count > POPUP_CHOICES ? POPUP_CHOICES : count);
    m->focus = (uint8_t)focusable(m, focus < 0 ? 0 : focus >= m->n_options ? m->n_options - 1 : focus, 1);
    return true;
}

bool popup_choose(popup_t *p, const char *title, const char *const *options, int count, int focus, popup_choice_fn choose, void *ctx) {
    return choose_add(p, title, options, NULL, count, focus, choose, ctx);
}

bool popup_choose_labels(popup_t *p, const char *title, int count, int focus, popup_label_fn label, popup_choice_fn choose, void *ctx) {
    return choose_add(p, title, NULL, label, count, focus, choose, ctx);
}

/* ---------------- pies ---------------- */

int pie_next(unsigned mask, int from, int dir) {
    const int d = dir < 0 ? PIE_SLOTS - 1 : 1;
    for (int k = 1, i = (from + d) % PIE_SLOTS; k <= PIE_SLOTS; k++, i = (i + d) % PIE_SLOTS)
        if (mask >> i & 1u) return i;
    return from;
}

static unsigned pie_mask(const popup_msg_t *m) {
    unsigned mask = 0;
    for (int i = 0; i < PIE_SLOTS; i++) {
        char t[POPUP_LABEL_LEN];
        option_text(m, i, t, (int)sizeof t);
        if (t[0]) mask |= 1u << i;
    }
    return mask;
}

bool popup_pie(popup_t *p, const char *title, popup_label_fn label, int focus, popup_choice_fn choose, void *ctx) {
    if (!label) return false;
    popup_msg_t *m = queue_add(p);
    if (!m) return false;
    msg_set(m, POPUP_PIE, title, NULL);
    m->label = label;
    m->choose = choose; m->ctx = ctx;
    m->n_options = PIE_SLOTS;
    const unsigned mask = pie_mask(m);
    focus = focus < 0 || focus >= PIE_SLOTS ? 0 : focus;
    m->focus = (uint8_t)(mask >> focus & 1u ? focus : pie_next(mask, focus, 1));
    return true;
}

void popup_point(popup_t *p, int slot) {
    if (!popup_pie_open(p) || slot < 0 || slot >= PIE_SLOTS) return;
    if (pie_mask(&p->queue[0]) >> slot & 1u) p->queue[0].focus = (uint8_t)slot;
}

bool popup_pie_open(const popup_t *p) { return p->count > 0 && p->queue[0].kind == POPUP_PIE; }

// The eight directions, ten long.
static const int8_t k_ux[PIE_SLOTS] = {0, 7, 10, 7, 0, -7, -10, -7}, k_uy[PIE_SLOTS] = {-10, -7, 0, 7, 10, 7, 0, -7};

int pie_nearest(unsigned mask, int x, int y) {
    int best = -1, most = 0;
    if (!x && !y) return -1;
    for (int i = 0; i < PIE_SLOTS; i++) {
        if (!(mask >> i & 1u)) continue;
        const int d = x * k_ux[i] + y * k_uy[i];
        if (best < 0 || d > most) { best = i; most = d; }
    }
    return best;
}

void popup_stick(popup_t *p, int x, int y) { p->stick_x = (int8_t)x; p->stick_y = (int8_t)y; }

void popup_fx(popup_t *p, int fx) { p->fx = (int8_t)fx; }

void popup_point_near(popup_t *p, int x, int y) {
    if (!popup_pie_open(p)) return;
    const int slot = pie_nearest(pie_mask(&p->queue[0]), x, y);
    if (slot >= 0) p->queue[0].focus = (uint8_t)slot;
}

// A rounded box: its inside the background, or filled with the ink; a border in the ink.
static void pie_box(u8g2_t *g, int x, int y, int w, int h, int r, bool filled) {
    u8g2_SetDrawColor(g, filled ? 1 : 0);
    u8g2_DrawRBox(g, (u8g2_uint_t)x, (u8g2_uint_t)y, (u8g2_uint_t)w, (u8g2_uint_t)h, (u8g2_uint_t)r);
    u8g2_SetDrawColor(g, 1);
    u8g2_DrawRFrame(g, (u8g2_uint_t)x, (u8g2_uint_t)y, (u8g2_uint_t)w, (u8g2_uint_t)h, (u8g2_uint_t)r);
}

void pie_draw(u8g2_t *g, const gui_style_t *st, gui_rect_t area, const char *title, const char labels[PIE_SLOTS][PIE_LABEL], int focus,
              int stick_x, int stick_y, int fx) {
    if (fx == PIE_FX_PLAIN) focus = -1;
    if (st && st->shade) st->shade(g);                           // the screen behind, darker: the whole of it, not only `area`
    const int text_h = gui_text_h(g);
    int tile_h = (area.h - 4) / 6;                               // the boxes: roomy, less on a low screen
    if (tile_h > text_h + 8) tile_h = text_h + 8;
    if (tile_h < text_h + 2) tile_h = text_h + 2;
    const int bar_h = title && title[0] && area.h >= 5 * tile_h + text_h + 8 ? tile_h + 1 : 0;   // (a low box: the five rows come first)
    // five rows: up; up-left and up-right; left, the ring, right; down-left and down-right; down
    const int top = area.y + bar_h + 1, room = area.y + area.h - 1 - top;
    int pitch = (room - tile_h) / 4;
    if (pitch > 3 * text_h) pitch = 3 * text_h;                  // (a tall screen: still round)
    const int cx = area.x + area.w / 2, cy = top + room / 2;
    static const int8_t row[PIE_SLOTS] = {-2, -1, 0, 1, 2, 1, 0, -1};
    static const int8_t side[PIE_SLOTS] = {0, 1, 2, 1, 0, -1, -2, -1};
    int box_x[PIE_SLOTS] = {0}, box_w[PIE_SLOTS] = {0};
    for (int i = 0; i < PIE_SLOTS; i++) {
        if (!labels[i][0]) continue;
        const int need = gui_text_w(g, labels[i]);
        int tw = need + 14;
        // (no wider than its half: the left and right ones also leave the ring its room in the middle)
        const int most = side[i] == 2 || side[i] == -2 ? area.w / 2 - 12 : side[i] ? area.w / 2 - 1 : area.w - 2;
        if (tw > most) tw = most > need + 6 ? most : need + 6;
        int x;
        if (side[i] == 2) x = area.x + area.w - 1 - tw;
        else if (side[i] == -2) x = area.x + 1;
        else x = cx + side[i] * (area.w / 4 + 1) - tw / 2;
        if (side[i] == 1 && x < cx + 1) x = cx + 1;              // (the two of a row stay apart)
        if (side[i] == -1 && x + tw > cx - 1) x = cx - 1 - tw;
        if (x + tw > area.x + area.w - 1) x = area.x + area.w - 1 - tw;
        if (x < area.x + 1) x = area.x + 1;
        box_x[i] = x;
        box_w[i] = tw;
    }
    int r = pitch - 1;                                           // the ring: the stick's room, between the left and right boxes
    if (r > 14) r = 14;
    if (box_w[2] && r > box_x[2] - cx - 2) r = box_x[2] - cx - 2;
    if (box_w[6] && r > cx - (box_x[6] + box_w[6]) - 2) r = cx - (box_x[6] + box_w[6]) - 2;
    if (r < 6) r = 6;
    if (bar_h) {
        const int tw = gui_text_w(g, title) + 14;
        const gui_rect_t bar = gui_rect(cx - tw / 2, area.y, tw, tile_h);
        gui_ink(g, st, GUI_INK_DIM);
        pie_box(g, bar.x, bar.y, bar.w, bar.h, 4, false);
        gui_ink(g, st, GUI_INK_ACCENT);
        gui_draw_text_centered(g, bar, title);
    }
    u8g2_SetDrawColor(g, 0);
    u8g2_DrawDisc(g, (u8g2_uint_t)cx, (u8g2_uint_t)cy, (u8g2_uint_t)r, U8G2_DRAW_ALL);
    u8g2_SetDrawColor(g, 1);
    gui_ink(g, st, GUI_INK_DIM);
    u8g2_DrawCircle(g, (u8g2_uint_t)cx, (u8g2_uint_t)cy, (u8g2_uint_t)r, U8G2_DRAW_ALL);
    u8g2_DrawPixel(g, (u8g2_uint_t)cx, (u8g2_uint_t)cy);
    {   // the joystick where it is: the ring is its full throw
        int x = stick_x, y = stick_y;
        while (x * x + y * y > 100 * 100) { x = x * 7 / 8; y = y * 7 / 8; }      // (a corner: kept in the ring)
        gui_ink(g, st, GUI_INK_ACCENT);
        u8g2_DrawDisc(g, (u8g2_uint_t)(cx + x * (r - 2) / 100), (u8g2_uint_t)(cy + y * (r - 2) / 100), 2, U8G2_DRAW_ALL);
    }
    for (int i = 0; i < PIE_SLOTS; i++) {
        if (!box_w[i]) continue;
        const int x = box_x[i], y = cy + row[i] * pitch - tile_h / 2;
        if (i == focus) {                                        // (a black edge round the filled box: it stands off what is under it)
            u8g2_SetDrawColor(g, 0);
            u8g2_DrawRBox(g, (u8g2_uint_t)(x - 1), (u8g2_uint_t)(y - 1), (u8g2_uint_t)(box_w[i] + 2), (u8g2_uint_t)(tile_h + 2), 5);
            u8g2_SetDrawColor(g, 1);
        }
        const bool lit = i == focus && fx == PIE_FX_NONE;        // (a charge starts from the unlit box)
        const int tx = x + (box_w[i] - gui_text_w(g, labels[i])) / 2, ty = y + (tile_h - text_h + 1) / 2 + u8g2_GetAscent(g);   // (centred)
        gui_ink(g, st, i == focus ? GUI_INK_ACCENT : GUI_INK_DIM);
        pie_box(g, x, y, box_w[i], tile_h, 4, lit);
        if (lit) u8g2_SetDrawColor(g, 0);
        else gui_ink(g, st, i == focus ? GUI_INK_ACCENT : GUI_INK_TEXT);
        u8g2_DrawStr(g, (u8g2_uint_t)tx, (u8g2_uint_t)ty, labels[i]);
        if (i == focus && fx > 0) {                              // the charge: the lit box, as far as it has come
            u8g2_SetClipWindow(g, (u8g2_uint_t)x, (u8g2_uint_t)y, (u8g2_uint_t)(x + box_w[i] * (fx > 100 ? 100 : fx) / 100), (u8g2_uint_t)(y + tile_h));
            gui_ink(g, st, GUI_INK_ACCENT);
            pie_box(g, x, y, box_w[i], tile_h, 4, true);
            u8g2_SetDrawColor(g, 0);
            u8g2_DrawStr(g, (u8g2_uint_t)tx, (u8g2_uint_t)ty, labels[i]);
            u8g2_SetMaxClipWindow(g);
        }
        u8g2_SetDrawColor(g, 1);
    }
    gui_ink(g, st, GUI_INK_TEXT);
}

static void draw_pie(const popup_msg_t *m, u8g2_t *g, const gui_style_t *st, int stick_x, int stick_y, int fx) {
    const gui_rect_t scr = gui_screen(g);
    char labels[PIE_SLOTS][PIE_LABEL];
    for (int i = 0; i < PIE_SLOTS; i++) {
        char t[POPUP_LABEL_LEN];
        option_text(m, i, t, (int)sizeof t);
        snprintf(labels[i], PIE_LABEL, "%.*s", PIE_LABEL - 1, t);
    }
    const int h = scr.h - 4 > 128 ? 128 : scr.h - 2;
    pie_draw(g, st, gui_center_box(scr, scr.w - 2, h), m->title, (const char (*)[PIE_LABEL])labels, m->focus, stick_x, stick_y, fx);
}

bool popup_modal(const popup_t *p) { return p->count > 0; }

bool popup_tick(popup_t *p, uint32_t now_ms) {
    if (p->info.kind == POPUP_NONE || (int32_t)(now_ms - p->info_until) < 0) return false;
    p->info.kind = POPUP_NONE;
    return p->count == 0;                                   // under a modal popup it was not visible anyway
}

void popup_move(popup_t *p, int dir) {
    if (!p->count || !dir) return;
    popup_msg_t *m = &p->queue[0];
    if (m->kind == POPUP_PIE) m->focus = (uint8_t)pie_next(pie_mask(m), m->focus, dir);
    if (m->kind == POPUP_ASK) m->yes = dir < 0;
    if (m->kind == POPUP_CHOOSE) {                          // around the list, one option per step whatever the turn (headings skipped)
        const int n = m->n_options, d = dir < 0 ? -1 : 1;
        m->focus = (uint8_t)focusable(m, (m->focus + d + n) % n, d);
    }
}

// Closes the popup on screen, then answers: the callback may raise the next popup. A list answers its focused option, or -1.
static void close_top(popup_t *p, bool yes) {
    if (!p->count) return;
    const popup_msg_t m = p->queue[0];
    memmove(&p->queue[0], &p->queue[1], (size_t)(p->count - 1) * sizeof p->queue[0]);
    p->count--;
    if (m.kind == POPUP_CHOOSE || m.kind == POPUP_PIE) { if (m.choose) m.choose(m.ctx, yes ? m.focus : -1); return; }
    if (m.answer) m.answer(m.ctx, yes);
}

void popup_confirm(popup_t *p) { if (p->count) close_top(p, p->queue[0].kind == POPUP_ERROR || p->queue[0].kind == POPUP_CHOOSE || p->queue[0].kind == POPUP_PIE || p->queue[0].yes); }
void popup_cancel(popup_t *p)  { if (p->count) close_top(p, p->queue[0].kind == POPUP_ERROR); }

/* ---------------- drawing ---------------- */

// Splits `text` into lines no wider than `w` pixels, at spaces and '\n' (a word wider than a line is cut). Returns the line count.
static int wrap(u8g2_t *g, const char *text, int w, char lines[][POPUP_TEXT_LEN], int max_lines) {
    int n = 0;
    const char *s = text;
    while (*s && n < max_lines) {
        char *l = lines[n];
        int fit = -1;                                       // length of the line up to the last word end that fits
        for (int i = 0; ; ) {
            int j = i;
            while (s[j] && s[j] != ' ' && s[j] != '\n') j++;   // end of the next word
            memcpy(l, s, (size_t)j); l[j] = 0;
            if (gui_text_w(g, l) > w) break;
            fit = j;
            if (s[j] != ' ') break;                         // end of the text or of the paragraph
            i = j + 1;
        }
        if (fit < 0) {                                      // the first word is wider than the line: cut it where it stops fitting
            fit = 1;
            while (s[fit] && s[fit] != ' ' && s[fit] != '\n') {
                memcpy(l, s, (size_t)fit + 1); l[fit + 1] = 0;
                if (gui_text_w(g, l) > w) break;
                fit++;
            }
        }
        memcpy(l, s, (size_t)fit); l[fit] = 0;
        n++;
        s += fit;
        if (*s == ' ' || *s == '\n') s++;
    }
    return n;
}

// A list: the title bar, then one row per option, the focused one inverted, a heading centred between two short lines; as many
// rows as the screen holds, around the focus.
static void draw_choose(const popup_msg_t *m, u8g2_t *g, const gui_style_t *st) {
    const gui_rect_t scr = gui_screen(g);
    const int row_h = gui_row_h(g, st);
    const bool titled = m->title[0] != 0;
    const int w = scr.w > 96 ? scr.w - 16 : scr.w - 4;
    const int fixed = 2 + (titled ? row_h + 1 : 1) + 2;
    int rows = (scr.h - 4 - fixed) / row_h;
    if (rows > m->n_options) rows = m->n_options;
    if (rows < 1) rows = 1;
    int first = m->focus - rows / 2;                        // the window of rows shown keeps the focus in it
    if (first > m->n_options - rows) first = m->n_options - rows;
    if (first < 0) first = 0;
    const gui_rect_t box = gui_center_box(scr, w, fixed + rows * row_h);
    u8g2_SetDrawColor(g, 0);
    u8g2_DrawBox(g, box.x - 1, box.y - 1, box.w + 2, box.h + 2);
    u8g2_SetDrawColor(g, 1);
    gui_ink(g, st, GUI_INK_ACCENT);
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    int y = box.y + 1;
    if (titled) {
        const gui_rect_t bar = gui_rect(box.x, box.y, box.w, row_h + 1);
        u8g2_DrawBox(g, bar.x, bar.y, bar.w, bar.h);
        u8g2_SetDrawColor(g, 0);
        gui_draw_text_centered(g, bar, m->title);
        u8g2_SetDrawColor(g, 1);
        y = gui_bottom(bar);
    }
    y += 2;
    for (int i = first; i < first + rows; i++, y += row_h) {
        const gui_rect_t r = gui_rect(box.x + 2, y, box.w - 4, row_h);
        char t[POPUP_LABEL_LEN];
        if (option_text(m, i, t, (int)sizeof t)) {
            const int tw = gui_text_w(g, t), mid = r.y + r.h / 2;
            gui_ink(g, st, GUI_INK_DIM);
            gui_draw_text_centered(g, r, t);
            if (r.w - tw > 16) {
                u8g2_DrawHLine(g, r.x + 2, mid, (r.w - tw) / 2 - 5);
                u8g2_DrawHLine(g, r.x + (r.w + tw) / 2 + 3, mid, (r.w - tw) / 2 - 5);
            }
            continue;
        }
        gui_ink(g, st, i == m->focus ? GUI_INK_ACCENT : GUI_INK_TEXT);
        if (i == m->focus) { u8g2_DrawBox(g, r.x, r.y, r.w, r.h); u8g2_SetDrawColor(g, 0); }
        const int base = r.y + (r.h - gui_text_h(g)) / 2 + u8g2_GetAscent(g);
        char *mark = strchr(t, '\t');
        if (mark) *mark++ = 0;
        u8g2_DrawStr(g, r.x + st->padding + 2, base, t);
        if (mark) {                                         // at the row's end, over a label too long for both
            const int mw = gui_text_w(g, mark), mx = gui_right(r) - st->padding - 2 - mw;
            u8g2_SetDrawColor(g, i == m->focus ? 1 : 0);
            u8g2_DrawBox(g, mx - 2, r.y, mw + 3, r.h);
            u8g2_SetDrawColor(g, i == m->focus ? 0 : 1);
            u8g2_DrawStr(g, mx, base, mark);
        }
        u8g2_SetDrawColor(g, 1);
    }
    gui_ink(g, st, GUI_INK_ACCENT);
    if (first > 0) gui_draw_arrow(g, gui_right(box) - 5, box.y + fixed - 1, 'u', 2);                    // more above / below
    if (first + rows < m->n_options) gui_draw_arrow(g, gui_right(box) - 5, gui_bottom(box) - 4, 'd', 2);
    gui_ink(g, st, GUI_INK_TEXT);
}

void popup_draw(const popup_t *p, u8g2_t *g, const gui_style_t *st) {
    const popup_msg_t *m = p->count ? &p->queue[0] : p->info.kind != POPUP_NONE ? &p->info : NULL;
    if (!m) return;
    gui_begin(g, st);
    if (m->kind == POPUP_CHOOSE) { draw_choose(m, g, st); return; }
    if (m->kind == POPUP_PIE) { draw_pie(m, g, st, p->stick_x, p->stick_y, p->fx); return; }
    const gui_rect_t scr = gui_screen(g);
    const int row_h = gui_row_h(g, st);
    const int line_h = gui_text_h(g) + 1;
    const bool titled = m->title[0] != 0;
    const bool buttons = m->kind != POPUP_INFO;
    const int w = scr.w > 96 ? scr.w - 16 : scr.w - 4;
    const int text_w = w - 2 * (st->padding + 2) - (m->arrow ? POPUP_ARROW + 2 : 0);
    const int fixed = 2 + (titled ? row_h + 1 : 1) + 2 + (buttons ? row_h + 3 : 0);
    int max_lines = (scr.h - 4 - fixed) / line_h;
    if (max_lines > POPUP_LINES) max_lines = POPUP_LINES;
    if (max_lines < 1) max_lines = 1;
    char lines[POPUP_LINES][POPUP_TEXT_LEN];
    const int n = wrap(g, m->text, text_w, lines, max_lines);
    const gui_rect_t box = gui_center_box(scr, w, fixed + n * line_h);

    u8g2_SetDrawColor(g, 0);                                // clear the screen behind, one pixel around the frame
    u8g2_DrawBox(g, box.x - 1, box.y - 1, box.w + 2, box.h + 2);
    u8g2_SetDrawColor(g, 1);
    gui_ink(g, st, GUI_INK_ACCENT);
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);

    int y = box.y + 1;
    if (titled) {                                           // title bar: filled, text dark, like the full-screen notices
        const gui_rect_t bar = gui_rect(box.x, box.y, box.w, row_h + 1);
        u8g2_DrawBox(g, bar.x, bar.y, bar.w, bar.h);
        u8g2_SetDrawColor(g, 0);
        gui_draw_text_centered(g, bar, m->title);
        u8g2_SetDrawColor(g, 1);
        y = gui_bottom(bar);
    }
    y += 2;
    gui_ink(g, st, GUI_INK_TEXT);
    for (int i = 0; i < n; i++, y += line_h) {
        const int tw = gui_text_w(g, lines[i]);
        const int aw = m->arrow && i == n - 1 ? POPUP_ARROW + 2 : 0;   // the arrow follows the last line
        const int x = box.x + (box.w - tw - aw) / 2;
        u8g2_DrawStr(g, x, y + u8g2_GetAscent(g), lines[i]);
        if (aw) {
            const int ay = y + u8g2_GetAscent(g) / 2;
            if (m->arrow > 0) gui_draw_arrow(g, x + tw + aw - 1, ay, 'r', POPUP_ARROW);
            else              gui_draw_arrow(g, x + tw + 2, ay, 'l', POPUP_ARROW);
        }
    }
    if (buttons) {
        const gui_rect_t area = gui_rect(box.x + 4, gui_bottom(box) - row_h - 3, box.w - 8, row_h);
        if (m->kind == POPUP_ASK) {
            gui_draw_button(g, st, gui_center_box(gui_grid_cell(area, 2, 1, 0, 4), 30, row_h), "Yes", m->yes ? GUI_FOCUSED : GUI_PLAIN);
            gui_draw_button(g, st, gui_center_box(gui_grid_cell(area, 2, 1, 1, 4), 30, row_h), "No", m->yes ? GUI_PLAIN : GUI_FOCUSED);
        } else {
            gui_draw_button(g, st, gui_center_box(area, 30, row_h), "OK", GUI_FOCUSED);
        }
    }
}

bool popup_info_showing(const popup_t *p) { return p->info.kind != POPUP_NONE; }
