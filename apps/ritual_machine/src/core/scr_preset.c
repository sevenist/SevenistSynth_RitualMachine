// The preset's rows, on top of the SOUND tab (scr_sound.c): the sound that plays is a working copy (it is saved by itself and comes back at
// power-on); a preset is a file of the card's presets folder (core/patch.h). Load opens the browser on that folder (the highlighted preset
// plays under the keys, a push keeps it, Back brings the sound back); Save writes the sound to the preset it came from; Save as makes a new
// one next to it ("Preset N": rename and sort the files on a computer); Init starts a new sound. The box or card names the preset and says
// whether the sound was edited since. Seq is the sequencer pattern the sound is linked to (the user, 2026-12-04): loading the sound goes to
// it, as choosing it here does; the patterns themselves live apart (PATTERNS), a missing one is blank; "--": the sequencer is left alone.
// The app does the work (app/app_preset.c): a button only raises ui->preset_req. 
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include <stdio.h>
#include <string.h>

void scr_preset_request(const ui_ctx_t *c) { c->ui->preset_req = (uint8_t)c->arg; }
#define request scr_preset_request

void scr_preset_seq_value(const ui_ctx_t *c, char *out, int n) {
    if (c->ui->seq_link) snprintf(out, (size_t)n, "Pat %d", c->ui->seq_link); else snprintf(out, (size_t)n, "--");
}
bool scr_preset_seq_adjust(const ui_ctx_t *c, int dir) {
    c->ui->seq_link = (uint8_t)((c->ui->seq_link + dir + SEQ_PATTERNS + 1) % (SEQ_PATTERNS + 1));
    c->ui->seq_link_req = true;
    return false;
}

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
