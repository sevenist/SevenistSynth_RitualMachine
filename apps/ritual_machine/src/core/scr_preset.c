// The PRESETS tab of the menu: the sound that plays is a working copy (it is saved by itself and comes back at power-on); a preset is a
// file of the card's presets folder (core/patch.h). Load opens the browser on that folder (the highlighted preset plays under the keys,
// a push keeps it, Back brings the sound back); Save writes the sound to the preset it came from; Save as makes a new one next to it
// ("Preset N": rename and sort the files on a computer); Init starts a new sound. The box on the right names the preset and says
// whether the sound was edited since. Seq is the sequencer pattern the sound is linked to (the user, 2026-12-04): loading the sound goes to it,
// as choosing it here does; the patterns themselves live apart (PATTERNS), a missing one is blank; "--": the sequencer is left alone.
// The app does the work (app/app_preset.c): a button only raises ui->preset_req. The SOUND tab has the same rows on top (scr_sound.c).
// A tall screen (ADR-073) shows a name card and its facts instead of the box, with the buttons two by two under it.
// A declarative screen (see ui_screen.h).
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include "hal/hal_display.h"
#include <stdio.h>
#include <string.h>

void scr_preset_request(const ui_ctx_t *c) { c->ui->preset_req = (uint8_t)c->arg; }
#define request scr_preset_request

static void info_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t box, bool focused, bool latched);

void scr_preset_seq_value(const ui_ctx_t *c, char *out, int n) {
    if (c->ui->seq_link) snprintf(out, (size_t)n, "Pat %d", c->ui->seq_link); else snprintf(out, (size_t)n, "--");
}
bool scr_preset_seq_adjust(const ui_ctx_t *c, int dir) {
    c->ui->seq_link = (uint8_t)((c->ui->seq_link + dir + SEQ_PATTERNS + 1) % (SEQ_PATTERNS + 1));
    c->ui->seq_link_req = true;
    return false;
}

// (row, column: the buttons two by two, which only a tall screen draws so: move())
static const el_def_t elements[] = {
    {"Load",    EL_BUTTON, 0, 0, 1, NULL, NULL, request, NULL, NULL, NULL, PRESET_REQ_LOAD,    0},
    {"Save",    EL_BUTTON, 0, 1, 1, NULL, NULL, request, NULL, NULL, NULL, PRESET_REQ_SAVE,    0},
    {"Save as", EL_BUTTON, 1, 0, 1, NULL, NULL, request, NULL, NULL, NULL, PRESET_REQ_SAVE_AS, 0},
    {"Init",    EL_BUTTON, 1, 1, 1, NULL, NULL, request, NULL, NULL, NULL, PRESET_REQ_INIT,    0},
    {"Seq",     EL_VALUE,  2, 0, 2, scr_preset_seq_value, scr_preset_seq_adjust, NULL, NULL, NULL, NULL, 0, 0},
    {"",        EL_VALUE,  0, 0, 1, NULL, NULL, NULL,    info_draw, NULL, NULL, 0, EF_STATIC},
};
#define N_ELEMENTS ((int)(sizeof elements / sizeof elements[0]))

// One line of the box, cut at its edges (a long name shows its start).
static void box_line(u8g2_t *g, gui_rect_t box, int y, const char *s) {
    const int w = u8g2_GetStrWidth(g, s);
    u8g2_SetClipWindow(g, box.x + 2, box.y + 1, box.x + box.w - 2, box.y + box.h - 1);
    u8g2_DrawStr(g, w <= box.w - 4 ? box.x + (box.w - w) / 2 : box.x + 2, y, s);
    u8g2_SetMaxClipWindow(g);
}

void scr_preset_info(u8g2_t *g, const gui_style_t *st, const synth_ui_t *ui, gui_rect_t box) {
    const int rh = gui_row_h(g, st);
    uw_box(g, box);                                         // (the picture's frame: dim in colour)
    const char *name = ui->preset_name;
    if (!name[0]) {
        box_line(g, box, box.y + rh + 1, "new sound");
        box_line(g, box, box.y + 2 * rh + 3, "not saved");
        return;
    }
    char dir[PAD_NAME_MAX];
    const char *base = pad_file_base(name);
    snprintf(dir, sizeof dir, "%.*s", (int)(base > name ? base - name - 1 : 0), name);
    box_line(g, box, box.y + rh + 1, base);
    if (dir[0]) box_line(g, box, box.y + 2 * rh + 3, dir);
    box_line(g, box, box.y + 3 * rh + 5, ui->preset_edited ? "edited" : "saved");
}

void scr_preset_card(u8g2_t *g, const ui_ctx_t *c, gui_rect_t r) {
    const synth_ui_t *ui = c->ui;
    const rack_t *rack = c->rack;
    char title[PAD_NAME_MAX + 8], info[40];
    snprintf(title, sizeof title, "%s%s", ui->preset_name[0] ? ui->preset_name : "new sound",
             !ui->preset_name[0] || ui->preset_edited ? "  *" : "");                     // (*: not saved as it is)
    const synth_type_t type = (synth_type_t)rack->cfg.type;
    if (synth_type_is_fm(type)) snprintf(info, sizeof info, "%s, %s", synth_type_name(type), rack->cfg.fm.name);
    else if (synth_type_is_rack(type)) snprintf(info, sizeof info, "%s, %d module%s", synth_type_name(type), rack->count, rack->count == 1 ? "" : "s");
    else snprintf(info, sizeof info, "%s", synth_type_name(type));
    ui_card(g, r, title, info);
}

// A tall screen's line under the card: the voices, the sound's macros that drive something (its pattern: the Seq row).
static void facts(u8g2_t *g, const ui_ctx_t *c, gui_rect_t r) {
    char line[40], voices[16] = "no voices";
    int macros = 0;
    for (int i = 0; i < SYNTH_UI_SOUND_MACROS; i++) macros += c->ui->macro[i].n > 0;
    if (!synth_type_is_input((synth_type_t)c->rack->cfg.type)) {
        const int v = synth_config_is_mono(&c->rack->cfg) ? 1 : synth_config_voices(&c->rack->cfg);
        snprintf(voices, sizeof voices, "%d voice%s", v, v == 1 ? "" : "s");
    }
    snprintf(line, sizeof line, "%s, %d macro%s", voices, macros, macros == 1 ? "" : "s");
    ui_fill(g, r.x, r.y, r.w, r.h, UC_TILE);
    uw_marquee(g, r.x + 3, r.y + 7, r.w - 5, line, UC_UTL, true);
}

static void info_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t box, bool focused, bool latched) {
    (void)focused; (void)latched;
    if (!ui_tall(g)) { scr_preset_info(g, st, c->ui, box); return; }
    scr_preset_card(g, c, gui_rect(box.x, box.y, box.w, 20));
    facts(g, c, gui_rect(box.x, box.y + 22, box.w, 9));
}

// A tall screen (ADR-073): the card and its facts, the buttons two by two, Seq. A short one: the column on the left, the box on the right.
static void layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    (void)c;
    if (!ui_tall(g)) {
        ui_layout_column(g, st, area, N_ELEMENTS - 1, rect);
        rect[N_ELEMENTS - 1] = ui_picture_box(st);
        return;
    }
    rect[N_ELEMENTS - 1] = gui_rect(area.x, area.y, area.w, 31);
    for (int i = 0; i < 4; i++) rect[i] = gui_rect(area.x + (i & 1) * (area.w / 2 + 1), area.y + 35 + i / 2 * 12, area.w / 2 - 1, 11);
    rect[4] = gui_rect(area.x, area.y + 61, area.w, UI_ROW_H);
}

static int move(const ui_ctx_t *c, int cur, char dir) {
    return DISPLAY_HEIGHT >= UI_TALL_H ? screen_grid_move(&scr_preset_screen, c, cur, dir) : screen_list_move(&scr_preset_screen, c, cur, dir);
}

const screen_def_t scr_preset_screen = {elements, N_ELEMENTS, true, false, layout, NULL, NULL, NULL, move};
