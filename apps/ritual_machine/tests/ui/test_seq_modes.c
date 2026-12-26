// The sequencer's types in the application (core/seq.h seq_mode_t; ADR-057): each type has its own notes and its own page (SEQUENCER follows the
// type), the settings' ranges, the tree's nodes, a pattern's two files, and what the engine is handed.
#include "ui_test.h"
#include "core/card_layout.h"

#define KEY(n) ((control_id_t)CTL_KEY(4 - (n) / 4, (n) % 4))   // the keyboard, 4 a row: note 60 + n

extern seq_t ui_stub_seq;
extern int ui_stub_seq_pos;
extern uint32_t ui_stub_seq_nodes;

static void row_turn(int row, int detents) { ui_app.ui.row = row; ev_turn(CTL_ENC_B, detents); }
// A value of the selected step, on its page (the step's menu: Edit), with encoder B.
static void field_turn(seq_field_t field, int detents) {
    ui_app.ui.row = SEQ_ROW_PIC; ui_app.ui.seq_open = SEQ_EDIT; ui_app.ui.seq_item = (uint8_t)field;
    ev_turn(CTL_ENC_B, detents);
    ui_app.ui.seq_open = SEQ_WALK;
}
// An option of the step's pie, run: the push that opens it, then the push on the option.
static void menu(int which) {
    ui_app.ui.row = SEQ_ROW_PIC; ui_app.ui.seq_open = SEQ_WALK;
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_MENU);
    for (int more = 0; more < 2; more++) {
        uint8_t slot[PIE_SLOTS];
        seq_menu_pie(&ui_app.seq, more, slot);
        for (int k = 0; k < PIE_SLOTS; k++)
            if (slot[k] == which) {
                ui_app.ui.pie_more = (uint8_t)more; ui_app.ui.seq_item = (uint8_t)k; ev_tap(CTL_JOY_SW);
                if (popup_modal(&ui_app.popup)) { ev_tap(CTL_JOY_LEFT); ev_tap(CTL_JOY_SW); }   // (Delete node asks: Yes)
                return;
            }
    }
    CHECK(0);
}
// A setting of the type: its row of SEQ SETUP, with encoder B; then back on the SEQUENCER page.
static void setting(seq_param_id_t id, int detents) {
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SEQ_SETUP);
    page_t pg;
    get_page(&ui_app.ui, &ui_app.rack, ui_app.ui.page, &pg);
    for (int i = 0; i < pg.count; i++) if (pg.params[i] == (int)id) { row_turn(i + 1, detents); break; }
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SEQ);
    ui_app.ui.row = SEQ_ROW_PIC;
}

static const char *value(seq_param_id_t id) {
    static char v[16];
    seq_param_format(&ui_app.seq, id, v, sizeof v);
    return v;
}

static void on_type(int mode) {                                          // SEQUENCER, that type taken with encoder B
    setting(SQP_MODE, -SEQ_MODES);
    if (mode) setting(SQP_MODE, mode);
    CHECK_EQ(ui_app.seq.how.mode, mode);
}

TEST(seq_type_every_type_has_its_own_notes) {
    ui_fresh(); ui_demo_pattern();
    seq_t *q = &ui_app.seq;
    seq_step_t poly[SEQ_MAX_STEPS];
    memcpy(poly, q->step, sizeof poly);
    static const char *const name[SEQ_MODES] = {"Poly", "Euclid", "Snake", "Bounce", "Tree", "Classic"};
    static const uint8_t count[SEQ_MODES] = {16, 5, 16, 6, 1, 16}, first[SEQ_MODES] = {48, 48, 48, 48, 48, 36};
    for (int m = 0; m < SEQ_MODES; m++) {
        on_type(m);
        CHECK_STR(value(SQP_MODE), name[m]);
        CHECK_EQ(q->steps, count[m]); CHECK_EQ(q->step[0].note[0], first[m]);      // as new: no type is silent
        CHECK_EQ(ui_stub_seq.how.mode, m); CHECK_EQ(ui_stub_seq.steps, count[m]); // the engine has it at once
        if (m) { ui_app.ui.cursor = 0; q->step[0].note[0] = (uint8_t)(70 + m); }
    }
    setting(SQP_MODE, 1);
    CHECK_STR(value(SQP_MODE), "Classic");                               // the end of the list
    for (int m = SEQ_MODES - 1; m > 0; m--) { on_type(m); CHECK_EQ(q->step[0].note[0], 70 + m); }
    on_type(SEQ_MODE_LIST);
    CHECK(!memcmp(poly, q->step, sizeof poly));
    // another pattern has its own type and notes
    on_type(SEQ_MODE_BOUNCE);
    seq_bank_select(&ui_app.bank, q, 1);
    CHECK_EQ(q->how.mode, SEQ_MODE_LIST); CHECK(seq_step_is_rest(&q->step[0]));
    on_type(SEQ_MODE_EUCLID);
    CHECK_EQ(q->step[0].note[0], 48);
    seq_bank_select(&ui_app.bank, q, 0);
    CHECK_EQ(q->how.mode, SEQ_MODE_BOUNCE); CHECK_EQ(q->step[0].note[0], 73);
    on_type(SEQ_MODE_EUCLID);
    CHECK_EQ(q->step[0].note[0], 71);
}

TEST(seq_type_seq_setup_has_the_types_settings) {
    ui_fresh();
    static const char *const want[SEQ_MODES] = {"Type BPM Trsp Swing Rate Steps Dir View ", "Type BPM Trsp Swing Rate Color Len Hits Rot Bars ", "Type BPM Trsp Swing Rate Steps Way ",
                                                "Type BPM Trsp Swing Rate Walls Cross Angle Bars ", "Type BPM Trsp Swing Rate Len Hits Rot Bars Life ",
                                                "Type BPM Trsp Swing Rate Steps "};
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SEQ_SETUP);
    for (int m = 0; m < SEQ_MODES; m++) {
        if (m) row_turn(1, 1);
        page_t pg;
        char rows[96] = "";
        get_page(&ui_app.ui, &ui_app.rack, ui_app.ui.page, &pg);
        for (int i = 0; i < pg.count; i++) { strncat(rows, seq_param_label_of(&ui_app.seq, (seq_param_id_t)pg.params[i]), 20); strcat(rows, " "); }
        CHECK_STR(rows, want[m]);
        ui_app.ui.row = pg.count;                                        // the last row: there, drawn, and the next type may have fewer
        ev_turn(CTL_ENC_B, 1);
    }
    row_turn(1, -1);                                                     // back to the Tree (Classic is after it)
    CHECK_STR(value(SQP_LIFE), "17");                                    // how far a beat goes: 1 .. 64 nodes, or without end (16 as new, the turn above)
    CHECK(seq_param_adjust(&ui_app.seq, SQP_LIFE, -16)); CHECK(seq_param_adjust(&ui_app.seq, SQP_LIFE, -16)); CHECK_STR(value(SQP_LIFE), "Off");
    for (int i = 0; i < 9; i++) seq_param_adjust(&ui_app.seq, SQP_LIFE, 16);
    CHECK_STR(value(SQP_LIFE), "64");
    ev_idle(1); CHECK_EQ(ui_stub_seq.how.life, 64);
    CHECK(!seq_param_adjust(&ui_app.seq, SQP_STEPS, 1));                 // a setting of another type does not move, and says so
    CHECK_STR(value(SQP_STEPS), "--");
    char v[16];                                                          // (the pads' patterns have their direction whatever the synth's type is)
    pseq_param_format(&ui_app.pbank.pat[0], PSP_DIR, v, sizeof v);
    CHECK_STR(v, "Fwd");
}

TEST(seq_type_euclid_has_its_hits_and_its_color_apart) {
    ui_fresh();
    seq_t *q = &ui_app.seq;
    on_type(SEQ_MODE_EUCLID);
    enum { LEN = SQP_PULSE, HITS = SQP_HITS, ROT = SQP_ROT, BARS = SQP_BARS, COLOR = SQP_STEPS };   // its settings, on SEQ SETUP
    CHECK_STR(value(SQP_PULSE), "16"); CHECK_STR(value(SQP_HITS), "5"); CHECK_STR(value(SQP_ROT), "0"); CHECK_STR(value(SQP_BARS), "1");
    CHECK_STR(value(SQP_STEPS), "5"); CHECK_STR(seq_param_label_of(q, SQP_STEPS), "Color");
    // the joystick goes from note to note of the color, around; up and down leave the ring
    ui_app.ui.cursor = 0; ui_app.ui.row = SEQ_ROW_PIC;
    ev_tap(CTL_JOY_RIGHT); ev_tap(CTL_JOY_RIGHT);
    CHECK_EQ(ui_app.ui.cursor, 2);
    ev_turn(CTL_ENC_B, 7);
    CHECK_EQ(q->step[2].note[0], 55); CHECK_EQ(ui_stub_seq.step[2].note[0], 55);
    ev_tap(CTL_JOY_LEFT); ev_tap(CTL_JOY_LEFT); ev_tap(CTL_JOY_LEFT);
    CHECK_EQ(ui_app.ui.cursor, 4);                                       // around
    ev_tap(CTL_JOY_DOWN); CHECK_EQ(ui_app.ui.row, SEQ_ROW_PIC); CHECK_EQ(ui_app.ui.cursor, 4);   // nothing below: it stays
    // the color grows and shrinks without the hits; a new note is the last one entered; taken off and put back: it comes back
    setting(COLOR, 1);
    CHECK_EQ(q->steps, 6); CHECK_EQ(q->step[5].note[0], 55); CHECK_STR(value(SQP_HITS), "5");
    setting(COLOR, -4);
    CHECK_EQ(q->steps, 2); CHECK_EQ(ui_app.ui.cursor, 1);
    setting(COLOR, 4);
    CHECK_EQ(q->step[2].note[0], 55);
    menu(SQM_NOTE);                                                      // a note of the color can be a silence
    CHECK(seq_step_is_rest(&q->step[1]));
    // the hits: at most the pulse's slots, the color untouched
    setting(HITS, 16); setting(HITS, 16);
    CHECK_STR(value(SQP_HITS), "16"); CHECK_EQ(q->steps, 6);
    setting(ROT, 16); setting(ROT, 16);
    CHECK_STR(value(SQP_ROT), "15");
    setting(LEN, -8);
    CHECK_STR(value(SQP_PULSE), "8"); CHECK_STR(value(SQP_HITS), "8"); CHECK_STR(value(SQP_ROT), "7");
    setting(HITS, -16);
    CHECK_STR(value(SQP_HITS), "1"); CHECK_EQ(q->steps, 6);
    setting(COLOR, 16); setting(COLOR, 16);
    CHECK_EQ(q->steps, 38);                                              // the color may be longer than the pulse
    static const char *const bars[] = {"2", "4", "8", "8"};
    for (int i = 0; i < 4; i++) { setting(BARS, 1); CHECK_STR(value(SQP_BARS), bars[i]); }
    setting(BARS, -9);
    CHECK_STR(value(SQP_BARS), "Free");
    CHECK_EQ(seq_pass_steps(q), 8);
    q->how.euclid.bars = 2;
    CHECK_EQ(seq_pass_steps(q), 32);
    // the tools work on the color
    char msg[28];
    CHECK(seq_tool_apply(q, SQT_DOUBLE, SQS_ALL, 0, msg, sizeof msg));
    CHECK_EQ(q->steps, 64);
    CHECK_STR(value(SQP_HITS), "1");
    // a pattern that never set its hits has one a note, and keeps them when the color changes
    q->how.euclid = (seq_pulse_t){16, 0, 0, 1};
    q->steps = 3;
    CHECK_STR(value(SQP_HITS), "3");
    setting(COLOR, 2);
    CHECK_EQ(q->steps, 5); CHECK_STR(value(SQP_HITS), "3");
}

TEST(seq_type_poly_has_two_pictures) {
    static char text[STORAGE_FILE_MAX];
    ui_stub_ramcard(true);
    ui_fresh();
    CHECK_STR(value(SQP_VIEW), "Roll");
    setting(SQP_VIEW, 1);
    CHECK_STR(value(SQP_VIEW), "Lanes");
    ev_idle(900);
    CHECK(storage_read("system/config/pattern1.cfg", text, sizeof text) > 0 && strstr(text, "\nmode poly ") != NULL);
    ui_fresh();                                                          // power off, power on
    CHECK_STR(value(SQP_VIEW), "Lanes");
    // the joystick and the encoders do the same in both
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SEQ);
    ui_app.ui.row = SEQ_ROW_PIC; ui_app.ui.cursor = 0;
    ev_tap(CTL_JOY_RIGHT); CHECK_EQ(ui_app.ui.cursor, 1);
    ev_turn(CTL_ENC_B, 1); CHECK(ui_app.seq.step[1].note[0] > 0);
    ui_stub_ramcard(false);
}

TEST(seq_type_the_joystick_walks_over_what_is_drawn) {
    ui_fresh();
    on_type(SEQ_MODE_SNAKE);
    ui_app.ui.cursor = 5; ui_app.ui.row = SEQ_ROW_PIC;
    ev_tap(CTL_JOY_DOWN);  CHECK_EQ(ui_app.ui.cursor, 9);                // the board: a row is four squares
    ev_tap(CTL_JOY_RIGHT); CHECK_EQ(ui_app.ui.cursor, 10);
    ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_UP); CHECK_EQ(ui_app.ui.cursor, 2);
    ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(ui_app.ui.cursor, 14); CHECK_EQ(ui_app.ui.row, SEQ_ROW_PIC);   // past the bottom: it stays
    ui_app.ui.cursor = 2;
    ev_tap(CTL_JOY_UP);                                                  // past the top: the header, and back
    CHECK_EQ(ui_app.ui.row, 0);
    ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(ui_app.ui.row, SEQ_ROW_PIC); CHECK_EQ(ui_app.ui.cursor, 2);
    setting(SQP_STEPS, 16);
    CHECK_EQ(ui_app.seq.steps, SEQ_BOARD);                               // a board is 16 squares at most
}

TEST(seq_type_tree_is_made_node_by_node) {
    ui_fresh();
    seq_t *q = &ui_app.seq;
    synth_ui_t *ui = &ui_app.ui;
    enum { ADD = SQM_ADD_NODE, DEL = SQM_DEL_NODE };
    on_type(SEQ_MODE_TREE);
    CHECK_EQ(q->steps, 1); CHECK_EQ(ui->cursor, 0);
    menu(ADD);                                                           // a node on the root: selected, its chance next under encoder B
    CHECK_EQ(q->steps, 2); CHECK_EQ(ui->cursor, 1); CHECK_EQ(ui->seq_open, SEQ_EDIT); CHECK_EQ(ui->seq_item, SQF_PROB);
    CHECK_EQ(q->step[1].note[0], 48); CHECK_EQ(q->step[1].prob, 50);
    ev_turn(CTL_ENC_B, 4);
    CHECK_EQ(q->step[1].prob, 70);
    menu(ADD); menu(ADD);                                                // 0 -> 1 -> 2 -> 3
    CHECK_EQ(q->how.node[2].from, 1); CHECK_EQ(q->how.node[3].from, 2);
    ui->cursor = 1; menu(ADD);                                           // 1 -> 4
    ui->cursor = 0; menu(ADD);                                           // 0 -> 5
    CHECK_EQ(q->how.node[4].from, 1); CHECK_EQ(q->how.node[5].from, 0); CHECK_EQ(q->steps, 6);
    CHECK_EQ(ui_stub_seq.how.node[5].from, 0); CHECK_EQ(ui_stub_seq.steps, 6);
    // how its wires onward are drawn
    ui->cursor = 1;
    field_turn(SQF_ROLL, 1); CHECK_EQ(q->how.node[1].roll, SEQ_ROLL_EACH);
    field_turn(SQF_ROLL, 1); CHECK_EQ(q->how.node[1].roll, SEQ_ROLL_ONE);
    // a wire back: to any node, itself and those after it too
    ui->cursor = 3;
    field_turn(SQF_BACK_PROB, 1); CHECK_EQ(q->how.node[3].back_prob, 0);           // (no wire: no chance)
    for (int i = 1; i < 9; i++) { field_turn(SQF_BACK, 1); CHECK_EQ(q->how.node[3].back, i < 6 ? i : 6); }
    field_turn(SQF_BACK, -4); CHECK_EQ(q->how.node[3].back, 2);
    field_turn(SQF_BACK_PROB, 2); CHECK_EQ(q->how.node[3].back_prob, 60);
    field_turn(SQF_BACK, -9); CHECK_EQ(q->how.node[3].back, 0); CHECK_EQ(q->how.node[3].back_prob, 0);
    field_turn(SQF_BACK, 2);
    ui->cursor = 0; field_turn(SQF_BACK, 1); CHECK_EQ(q->how.node[0].back, 1); // the root onto itself
    field_turn(SQF_BACK, -1);
    // the joystick on the outline (the lines: 0 1 2 3 4 5): up / down a line, left to the node it comes from, right to the first it goes on to
    ui->row = SEQ_ROW_PIC; ui->seq_open = SEQ_WALK;
    ui->cursor = 4;
    ev_tap(CTL_JOY_UP);    CHECK_EQ(ui->cursor, 3);
    ev_tap(CTL_JOY_RIGHT); CHECK_EQ(ui->cursor, 3);
    ev_tap(CTL_JOY_LEFT); ev_tap(CTL_JOY_LEFT); CHECK_EQ(ui->cursor, 1);
    ev_tap(CTL_JOY_DOWN);  CHECK_EQ(ui->cursor, 2);
    ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_DOWN); CHECK_EQ(ui->cursor, 5);
    ev_tap(CTL_JOY_DOWN);  CHECK_EQ(ui->row, SEQ_ROW_PIC); CHECK_EQ(ui->cursor, 5);    // past the last line: it stays
    ev_tap(CTL_JOY_LEFT); CHECK_EQ(ui->cursor, 0);
    CHECK_EQ(seq_walk(q, 3, 1), 4); CHECK_EQ(seq_walk(q, 5, 1), 0); CHECK_EQ(seq_walk(q, 0, -1), 5);
    // a node emptied of its note keeps the chance of the wire into it, also under the tools
    ui->cursor = 1; menu(SQM_NOTE);
    CHECK(seq_step_is_rest(&q->step[1])); CHECK_EQ(q->step[1].prob, 70);
    char msg[28];
    const seq_mode_t wired = q->how;
    CHECK(seq_tool_apply(q, SQT_REVERSE, SQS_ALL, 0, msg, sizeof msg));
    CHECK_EQ(q->step[1].prob, 70); CHECK(!memcmp(&wired, &q->how, sizeof wired));
    CHECK(!seq_tool_apply(q, SQT_DOUBLE, SQS_ALL, 0, msg, sizeof msg));
    // a node removed goes with all that grows from it; the others keep their wires; Undo brings it back
    q->step[5].note[0] = 72; q->step[4].note[0] = 71;
    q->how.node[1].back = 6; q->how.node[1].back_prob = 35;             // (to a node after it: the wire follows its new number)
    q->how.node[5].back = 4; q->how.node[5].back_prob = 45;             // (to a node that goes: the wire goes)
    const seq_t before = *q;
    ui->cursor = 2; menu(DEL);                                           // 2 and 3 go: 0 -> 1 -> (4) 2, 0 -> (5) 3
    CHECK_EQ(q->steps, 4); CHECK_EQ(ui->cursor, 1);
    CHECK_EQ(q->step[2].note[0], 71); CHECK_EQ(q->how.node[2].from, 1);
    CHECK_EQ(q->step[3].note[0], 72); CHECK_EQ(q->how.node[3].from, 0);
    CHECK_EQ(q->how.node[1].back, 4); CHECK_EQ(q->how.node[1].back_prob, 35); CHECK_EQ(q->how.node[3].back, 0); CHECK_EQ(q->how.node[3].back_prob, 0);
    seq_tool_apply(q, SQT_UNDO, SQS_ALL, 0, msg, sizeof msg);
    CHECK_EQ(q->steps, 6); CHECK(!memcmp(&before.how, &q->how, sizeof q->how)); CHECK(!memcmp(before.step, q->step, sizeof q->step));
    ui->cursor = 0; menu(DEL);
    CHECK_EQ(q->steps, 6); CHECK(popup_info_showing(&ui_app.popup));     // the root stays, and it says so
    while (q->steps < SEQ_NODES) { ui->cursor = q->steps - 1; menu(ADD); }
    menu(ADD);
    CHECK_EQ(q->steps, SEQ_NODES);                                       // full
    ui->cursor = 1; menu(DEL);
    CHECK_EQ(q->steps, 1 + 1 + 10);                                      // (5 and the ten that grew from it stay)
    seq_mode_set(q, SEQ_MODE_EUCLID);
    CHECK(!seq_tool_apply(q, SQT_UNDO, SQS_ALL, 0, msg, sizeof msg));    // what another type had is not this one's to undo
}

TEST(seq_type_a_pattern_with_every_type_goes_into_its_two_files) {
    static char text[STORAGE_FILE_MAX], notes[STORAGE_FILE_MAX];
    ui_fresh();
    seq_t *q = &ui_app.seq;
    static seq_pattern_t p, back;
    seq_pattern_get(q, &p);
    CHECK(seq_pattern_to_text(&p, text, sizeof text) > 0);
    CHECK(strstr(text, "mode") == NULL);                                 // Poly as new: the file is what it always was
    CHECK(seq_notes_to_text(&p, notes, sizeof notes) > 0);
    CHECK(strstr(notes, "notes ") == NULL);
    // every type's notes as long as they get: both files still fit
    for (int m = 0; m < SEQ_MODES; m++) {
        seq_mode_set(q, m);
        if (m == SEQ_MODE_EUCLID) q->how.euclid = (seq_pulse_t){64, 0, 63, 4};
        for (int k = 1; m == SEQ_MODE_TREE && k < SEQ_NODES; k++) q->how.node[k] = (seq_node_t){(uint8_t)(k - 1), SEQ_ROLL_EACH, (uint8_t)(k > 1 ? k - 1 : 0), (uint8_t)(k > 1 ? 100 : 0)};
        q->steps = seq_steps_max(m);
        for (int k = 0; k < q->steps; k++) q->step[k] = (seq_step_t){{(uint8_t)(100 + m), 108, 107, (uint8_t)(100 + k % 8)}, 64, 127, 100, 4, 0, SEQ_EVERY_COUNT - 1, 0};
        for (int k = 0; m == SEQ_MODE_CLASSIC && k < q->steps; k++)          // (what a Classic step holds)
            q->step[k] = (seq_step_t){{105}, 1, SEQ_VEL_DEFAULT, 95, 1, 0, SEQ_EVERY_COUNT - 1, SEQ_ACCENT | SEQ_SLIDE};
    }
    seq_mode_set(q, SEQ_MODE_TREE);                                      // (the files are checked with the Tree in use)
    q->how.beat = (seq_pulse_t){64, 64, 63, 4}; q->how.life = 64;
    seq_pattern_get(q, &p);
    const int n = seq_pattern_to_text(&p, text, sizeof text), n2 = seq_notes_to_text(&p, notes, sizeof notes);
    CHECK(n > 0); CHECK(n2 > 0);
    memset(&back, 0, sizeof back);
    CHECK(seq_pattern_from_text(&back, text)); CHECK(seq_notes_from_text(&back, notes));
    CHECK(!memcmp(&back, &p, sizeof p));
    for (int f = 0; f < SEQ_FILES; f++) CHECK_EQ(seq_pattern_hash(&back, (seq_file_t)f), seq_pattern_hash(&p, (seq_file_t)f));
    // each file's hash moves with what it holds only
    const uint32_t h0 = seq_pattern_hash(&p, SEQ_FILE_PATTERN), h1 = seq_pattern_hash(&p, SEQ_FILE_NOTES);
    p.step[3].vel = 5;                                                   // (the Tree is in use)
    CHECK_EQ(seq_pattern_hash(&p, SEQ_FILE_PATTERN), h0); CHECK(seq_pattern_hash(&p, SEQ_FILE_NOTES) != h1);
    p.step[3].vel = 127; p.shelf.poly[9].vel = 5;
    CHECK(seq_pattern_hash(&p, SEQ_FILE_PATTERN) != h0); CHECK_EQ(seq_pattern_hash(&p, SEQ_FILE_NOTES), h1);
    // an old file, an unknown type, values out of range, a line cut short
    CHECK(seq_pattern_from_text(&back, "pattern 16 0 0 2 0\nstep 0 60\n"));
    CHECK_EQ(back.how.mode, SEQ_MODE_LIST); CHECK_EQ(back.how.euclid.len, 16); CHECK_EQ(back.shelf.steps[SEQ_MODE_EUCLID], 5); CHECK_EQ(back.step[0].note[0], 60);
    CHECK(seq_pattern_from_text(&back, "pattern 16 0 0 2 0\nmode spiral 9 9 9 0 99 99 2 99 99 9\nstep 0 60\n"));
    CHECK_EQ(back.how.mode, SEQ_MODE_LIST); CHECK_EQ(back.how.way, SEQ_WAY_WANDER); CHECK_EQ(back.how.cross, 8); CHECK_EQ(back.how.angle, 22);   // (a line from before Bounce)
    CHECK_EQ(back.how.euclid.len, 1); CHECK_EQ(back.how.euclid.rot, 0); CHECK_EQ(back.how.euclid.bars, SEQ_BARS_COUNT - 1); CHECK_EQ(back.shelf.steps[SEQ_MODE_EUCLID], 5);
    CHECK_EQ(back.how.beat.hits, 2); CHECK_EQ(back.how.beat.rot, 1); CHECK_EQ(back.how.life, 16);
    CHECK(seq_pattern_from_text(&back, "pattern 16 0 0 2 0\nmode tree 0 4 0 16 0 1 16 4 0 1 99\n")); CHECK_EQ(back.how.life, SEQ_LIFE_MAX);
    CHECK(seq_pattern_from_text(&back, "pattern 16 0 0 2 0\nmode snake 1\nstep 0 60\n"));
    CHECK_EQ(back.how.mode, SEQ_MODE_SNAKE); CHECK_EQ(back.how.way, SEQ_WAY_WANDER); CHECK_EQ(back.how.cross, 8);
    CHECK_EQ(back.step[0].note[0], 48); CHECK_EQ(back.shelf.poly[0].note[0], 60);          // (the file's notes are Poly's; the board is as new)
    CHECK(!seq_notes_from_text(&back, "step 0 60\n"));
    // Bounce's values out of range; a file from when its place was Chess
    CHECK(seq_pattern_from_text(&back, "pattern 16 0 0 2 0\nmode bounce 0 99 99 16 0 1 16 4 0 1 16 0 0 99\n"));
    CHECK_EQ(back.how.mode, SEQ_MODE_BOUNCE); CHECK_EQ(back.how.cross, SEQ_CROSS_MAX); CHECK_EQ(back.how.angle, SEQ_ANGLES - 1); CHECK_EQ(back.how.loop, SEQ_BARS_COUNT - 1);
    CHECK(seq_pattern_from_text(&back, "pattern 6 0 0 2 0\nmode chess 0 4 1 16 0 1 16 4 0 1 16 0 0\nstep 0 60\n"));
    CHECK_EQ(back.how.mode, SEQ_MODE_BOUNCE); CHECK_EQ(back.how.cross, 8); CHECK_EQ(back.how.angle, 22);
    CHECK(seq_notes_from_text(&back, "notes chess 6\n0 62\nwall 1 9 9\nwall 2 2 0\nwall 99 2 2\n"));
    CHECK_EQ(back.how.wall[1].wide + 1, SEQ_WIDTHS); CHECK_STR(seq_bounce_name(back.how.wall[1]), "x4");
    CHECK_EQ(back.how.wall[2].wide, 1); CHECK_STR(seq_bounce_name(back.how.wall[2]), "x.5");
    // a tree no tree can be: a node on a later one, a wire back to a node there is not, nodes there are not
    CHECK(seq_notes_from_text(&back, "notes tree 4\n0 60\n1 61\n9 62\n99 62\nnode 1 7 0 0 0\nnode 2 1 5 5 50\nnode 3 2 0 2 999\nnode 9 2 0 0 0\nnotes ghost 3\n0 99\n"));
    CHECK_EQ(back.shelf.steps[SEQ_MODE_TREE], 4); CHECK_EQ(back.shelf.tree[0].note[0], 60);
    CHECK_EQ(back.how.node[1].from, 0); CHECK_EQ(back.how.node[2].roll, SEQ_ROLL_EACH); CHECK_EQ(back.how.node[2].back, 0);
    CHECK_EQ(back.how.node[3].back, 2); CHECK_EQ(back.how.node[3].back_prob, 100); CHECK_EQ(back.how.node[9].from, 0);
}

TEST(seq_type_is_saved_with_its_pattern) {
    static char text[STORAGE_FILE_MAX];
    ui_stub_ramcard(true);
    ui_fresh();
    on_type(SEQ_MODE_TREE);
    menu(SQM_ADD_NODE);
    ui_app.seq.step[1].note[0] = 65;
    setting(SQP_MODE, -SEQ_MODES);                                       // back in Poly, which has nothing: only the types' file is written
    ev_idle(900);
    CHECK(storage_read("system/config/pattern1.cfg", text, sizeof text) < 0);
    CHECK(storage_read("system/config/pattern1_types.cfg", text, sizeof text) > 0 && strstr(text, "notes tree 2\n0 48\n1 65 1 100 50\nnode 0 0 0 0 0\nnode 1 0 0 0 0\n") != NULL);
    ui_fresh();                                                          // power off, power on
    CHECK_EQ(ui_app.seq.how.mode, SEQ_MODE_LIST); CHECK_EQ(ui_app.seq.steps, 16);
    on_type(SEQ_MODE_TREE);
    CHECK_EQ(ui_app.seq.steps, 2); CHECK_EQ(ui_app.seq.step[1].note[0], 65); CHECK_EQ(ui_app.seq.step[1].prob, 50);
    ev_idle(900);
    CHECK(storage_read("system/config/pattern1.cfg", text, sizeof text) > 0 && strstr(text, "\nmode tree ") != NULL);
    ui_fresh();
    CHECK_EQ(ui_app.seq.how.mode, SEQ_MODE_TREE); CHECK_EQ(ui_app.seq.step[1].note[0], 65);
    CHECK(!persist_changed(&ui_app.keep, KEEP_SEQ));
    ui_stub_ramcard(false);
}

TEST(seq_type_a_new_board_has_notes_and_a_cleared_one_stays_empty) {
    static char text[STORAGE_FILE_MAX];
    static const uint8_t mode[1] = {SEQ_MODE_SNAKE};
    for (int m = 0; m < 1; m++) {
        ui_stub_ramcard(true);
        ui_fresh();
        on_type(mode[m]);
        for (int k = 0; k < SEQ_BOARD; k++) CHECK_EQ(seq_step_is_rest(&ui_app.seq.step[k]), k % 5 != 0);
        ui_fresh();
        on_type(mode[m]);
        for (int k = 0; k < SEQ_BOARD; k++) seq_step_empty(&ui_app.seq, k);
        ev_idle(900);
        CHECK(storage_read("system/config/pattern1_types.cfg", text, sizeof text) > 0 && strstr(text, "notes snake 16\n") != NULL);
        ui_fresh();                                                      // power off, power on
        CHECK_EQ(ui_app.seq.how.mode, mode[m]);
        for (int k = 0; k < SEQ_BOARD; k++) CHECK(seq_step_is_rest(&ui_app.seq.step[k]));
        ui_stub_ramcard(false);
    }
}

TEST(seq_type_bounce_walls_have_a_width_and_a_bounce_and_are_saved) {
    static char text[STORAGE_FILE_MAX];
    ui_stub_ramcard(true);
    ui_fresh();
    seq_t *q = &ui_app.seq;
    on_type(SEQ_MODE_BOUNCE);
    for (int k = 0; k < q->steps; k++) CHECK(!seq_step_is_rest(&q->step[k]));      // a new box: every wall is heard
    ui_app.ui.cursor = 2;
    menu(SQM_EDIT);
    CHECK_EQ(seq_fields(q), 9);
    CHECK_EQ(seq_field_at(q, 1), SQF_BOUNCE); CHECK_EQ(seq_field_at(q, 2), SQF_WIDTH); CHECK_EQ(seq_field_at(q, 7), SQF_EVERY); CHECK_EQ(seq_field_at(q, 8), SQF_NUDGE);
    CHECK(seq_adjust_width(q, 2, 1)); CHECK(seq_adjust_bounce(q, 2, 1)); CHECK(seq_adjust_bounce(q, 4, -1)); CHECK(!seq_adjust_bounce(q, 4, -1));
    ev_tap(CTL_BTN_2);
    ev_idle(900);
    CHECK(storage_read("system/config/pattern1_types.cfg", text, sizeof text) > 0 && strstr(text, "notes bounce 6\n") != NULL && strstr(text, "wall 2 2 2\nwall 4 1 0\n") != NULL);
    ui_fresh();                                                          // power off, power on
    q = &ui_app.seq;
    CHECK_EQ(q->how.mode, SEQ_MODE_BOUNCE); CHECK_EQ(q->how.wall[2].wide, 1); CHECK_STR(seq_bounce_name(q->how.wall[2]), "x1.5"); CHECK_STR(seq_bounce_name(q->how.wall[4]), "x.5");
    // three walls at least, sixteen at most; a wall added has a note
    setting(SQP_STEPS, -20); CHECK_EQ(q->steps, SEQ_WALL_MIN);
    setting(SQP_STEPS, 20);  CHECK_EQ(q->steps, SEQ_WALLS);
    for (int k = 0; k < SEQ_WALLS; k++) CHECK(!seq_step_is_rest(&q->step[k]));
    ui_stub_ramcard(false);
}

TEST(seq_type_notes_from_the_keys_go_to_the_selected_hit_and_on) {
    ui_fresh();
    on_type(SEQ_MODE_EUCLID);
    ui_app.ui.cursor = 3;
    ev_press(CTL_BTN_3); ev_tap(CTL_PLAY); ev_release(CTL_BTN_3); ev_tap(CTL_JOY_SW);   // Shift + Play, Rec Notes
    ev_tap(KEY(2)); ev_tap(KEY(4));
    CHECK(ui_app.seq.step[3].note[0] != 48 && ui_app.seq.step[4].note[0] != ui_app.seq.step[3].note[0]);
    CHECK_EQ(ui_app.ui.cursor, 0);                                       // around the five hits
    ev_press(CTL_BTN_3); ev_tap(CTL_PLAY); ev_release(CTL_BTN_3);
}

TEST(seq_type_every_page_draws_stopped_and_playing) {
    ui_fresh();
    seq_t *q = &ui_app.seq;
    for (int m = 0; m < SEQ_MODES; m++) {
        on_type(m);
        ev_tap(CTL_PLAY);
        for (int steps = 1; steps <= seq_steps_max(m); steps += 5) for (int o = 0; o < 2; o++) {
            q->how.view = (uint8_t)o; q->how.euclid.hits = (uint8_t)(o ? steps : 3);
            q->how.way = (uint8_t)o; q->how.cross = (uint8_t)(o ? 16 : 1); q->how.angle = (uint8_t)(steps % SEQ_ANGLES);
            q->how.wall[steps % SEQ_WALLS] = (seq_wall_t){(uint8_t)(steps % 4), (uint8_t)(steps % 6)};
            q->how.euclid.len = (uint8_t)(o ? 64 : steps);
            if (m == SEQ_MODE_TREE) while (q->steps < steps) seq_tree_add(q, o ? q->steps - 1 : 0);       // (a comb, then a chain)
            else q->steps = steps;
            for (int k = 0; k < steps; k += 2) q->step[k].note[0] = (uint8_t)(40 + k);
            ui_stub_seq_pos = steps - 1; ui_stub_seq_nodes = 0x5555;
            for (int open = SEQ_WALK; open <= SEQ_EDIT; open++) { ui_app.ui.cursor = steps - 1; ui_app.ui.row = SEQ_ROW_PIC; ui_app.ui.seq_open = (uint8_t)open; ui_app.ui.seq_item = 0; ev_idle(40); }
            ui_app.ui.seq_open = SEQ_WALK;
            if (m == SEQ_MODE_TREE) CHECK_EQ(q->nodes, 0x5555);
        }
        ev_tap(CTL_PLAY);
        ui_stub_seq_pos = -1; ui_stub_seq_nodes = 0;
        ev_idle(1);
        CHECK_EQ(q->nodes, 0);
    }
}

// No note moves between the types' pools on the card: every type with notes of its own (chords, lengths), each in turn the one in use.
TEST(seq_type_every_types_notes_survive_the_card_whichever_is_in_use) {
    static seq_pattern_t p, back;
    static seq_t q;
    static char text[STORAGE_FILE_MAX], notes[STORAGE_FILE_MAX];
    for (int in_use = 0; in_use < SEQ_MODES; in_use++) {
        seq_pattern_clear(&p);
        seq_init(&q);
        seq_pattern_put(&q, &p);
        q.shelf = &p.shelf;
        for (int m = 0; m < SEQ_MODES; m++) {
            seq_mode_set(&q, m);
            if (m == SEQ_MODE_TREE) while (q.steps < 9) seq_tree_add(&q, q.steps / 2);
            for (int k = 0; k < q.steps; k++) {
                if (m == SEQ_MODE_CLASSIC) { q.step[k].note[0] = (uint8_t)(24 + k); q.step[k].flags = (uint8_t)(k % 4); continue; }
                for (int v = 0; v < 1 + k % SEQ_CHORD; v++) q.step[k].note[v] = (uint8_t)(36 + 12 * m + k % 12 + v);
                q.step[k].len = (uint8_t)(1 + k % 3);
            }
        }
        seq_mode_set(&q, in_use);
        seq_pattern_get(&q, &p);
        CHECK(seq_pattern_to_text(&p, text, sizeof text) > 0);
        CHECK(seq_notes_to_text(&p, notes, sizeof notes) > 0);
        memset(&back, 0, sizeof back);
        CHECK(seq_pattern_from_text(&back, text));
        CHECK(seq_notes_from_text(&back, notes));
        CHECK_EQ(back.how.mode, in_use);
        CHECK_EQ(back.steps, p.steps);
        CHECK(!memcmp(back.step, p.step, sizeof p.step));
        CHECK(!memcmp(&back.shelf, &p.shelf, sizeof p.shelf));
    }
}

// A step's line leaves its defaults out: it must not take the next line's numbers for them (it did: extra chord notes, odd velocities).
TEST(seq_type_a_short_line_of_notes_takes_nothing_from_the_next_one) {
    static seq_pattern_t p;
    seq_pattern_clear(&p);
    CHECK(seq_notes_from_text(&p, "notes tree 3\r\n0 48\r\n1 49 2\r\n2 50 1 90 60 2 51 52 53\r\n"));
    const seq_step_t *const t = p.shelf.tree;
    for (int k = 0; k < 2; k++) {
        for (int v = 1; v < SEQ_CHORD; v++) CHECK_EQ(t[k].note[v], 0);
        CHECK_EQ(t[k].vel, SEQ_VEL_DEFAULT); CHECK_EQ(t[k].prob, 100); CHECK_EQ(t[k].ratchet, 1); CHECK_EQ(t[k].every, 0);
    }
    CHECK_EQ(t[0].note[0], 48); CHECK_EQ(t[0].len, 1);
    CHECK_EQ(t[1].note[0], 49); CHECK_EQ(t[1].len, 2);
    CHECK_EQ(t[2].note[3], 53); CHECK_EQ(t[2].vel, 90);
}

// The pictures show a step's first note only: one that holds more says so (a +), or notes are heard that are not seen.
static uint32_t seq_screen(void) {
    ui_app.dirty = true;
    ev_idle(40);
    const uint8_t *const b = u8g2_GetBufferPtr(ui_app.display);
    const int n = 8 * u8g2_GetBufferTileWidth(ui_app.display) * u8g2_GetBufferTileHeight(ui_app.display);
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}
TEST(seq_type_a_step_with_a_chord_is_marked_in_the_pictures) {
    static const int mode[4] = {SEQ_MODE_EUCLID, SEQ_MODE_SNAKE, SEQ_MODE_BOUNCE, SEQ_MODE_TREE};
    for (int m = 0; m < 4; m++) {
        ui_fresh();
        on_type(mode[m]);
        seq_t *const q = &ui_app.seq;
        if (mode[m] == SEQ_MODE_TREE) seq_tree_add(q, 0);
        const int k = mode[m] == SEQ_MODE_SNAKE ? 5 : 1;               // (not the selected step: the line under the picture stays)
        q->step[k].note[0] = 48;
        ui_app.ui.cursor = 0;
        ui_app.ui.row = SEQ_ROW_PIC;
        const uint32_t one = seq_screen();
        q->step[k].note[1] = 55;
        CHECK(seq_screen() != one);
        q->step[k].note[1] = 48;                                       // (the same note twice sounds once: no mark)
        CHECK_EQ(seq_screen(), one);
    }
}

// Chords as a step's entry (ADR-069).
TEST(seq_chord_entry_fills_a_poly_steps_notes) {
    ui_fresh();
    seq_t *q = &ui_app.seq;
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SEQ);
    ui_app.ui.cursor = 1;                                                // a rest
    q->last_note = 60;
    menu(SQM_CHORD);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_CHORDS);
    CHECK(seq_step_is_rest(&q->step[1]));                                // nothing until a value is turned or pushed
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_WALK);
    CHECK_EQ(q->step[1].note[0], 60); CHECK_EQ(q->step[1].note[1], 64); CHECK_EQ(q->step[1].note[2], 67); CHECK_EQ(q->step[1].note[3], 0);
    menu(SQM_CHORD);                                                     // opened again: what the step is
    CHECK_EQ(ui_app.ui.chord_root, 60); CHECK_EQ(ui_app.ui.chord_type, 0); CHECK_EQ(ui_app.ui.chord_inv, 0);
    ev_turn(CTL_ENC_B, 2);                                               // the root two up: D
    CHECK_EQ(q->step[1].note[0], 62);
    ev_tap(CTL_JOY_DOWN); ev_turn(CTL_ENC_B, 1);                         // Min
    CHECK_EQ(q->step[1].note[1], 65);
    ev_tap(CTL_JOY_DOWN); ev_turn(CTL_ENC_B, 1);                         // 1st inversion: F A D
    CHECK_EQ(q->step[1].note[0], 65); CHECK_EQ(q->step[1].note[1], 69); CHECK_EQ(q->step[1].note[2], 74);
    ev_tap(CTL_BTN_2);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_WALK);
    menu(SQM_CHORD);
    CHECK_EQ(ui_app.ui.chord_root, 62); CHECK_EQ(ui_app.ui.chord_type, 1); CHECK_EQ(ui_app.ui.chord_inv, 1);
    ev_tap(CTL_BTN_2);
    // every chord is found again as it was entered (or as another name of the same notes)
    for (int t = 0; t < SEQ_CHORD_TYPES; t++) for (int i = 0; i < seq_chord_tones(t); i++) {
        uint8_t a[SEQ_CHORD], b[SEQ_CHORD];
        int root = 0, type = 0, inv = 0;
        seq_chord_set(q, 2, 57, t, i);
        CHECK(seq_chord_find(&q->step[2], &root, &type, &inv));
        seq_chord_notes(57, t, i, a); seq_chord_notes(root, type, inv, b);
        CHECK(!memcmp(a, b, sizeof a));
    }
}

TEST(seq_classic_accent_and_slide_are_set_by_the_knobs_and_the_step_page) {
    ui_fresh();
    seq_t *q = &ui_app.seq;
    on_type(SEQ_MODE_CLASSIC);
    CHECK_EQ(q->steps, 16);
    ui_app.ui.cursor = 2;
    field_turn((seq_field_t)1, 1);                                       // (line 1 of a Classic step's page: Accent)
    CHECK(q->step[2].flags & SEQ_ACCENT);
    field_turn((seq_field_t)2, 1);                                       // ... line 2: Slide
    CHECK(q->step[2].flags & SEQ_SLIDE);
    field_turn((seq_field_t)1, -1);
    CHECK_EQ(q->step[2].flags, SEQ_SLIDE);
    seq_set_norm(q, 2, 0, SQK_LEN, 1.0f);                                // the second knob: accent; the third: slide
    seq_set_norm(q, 2, 0, SQK_VEL, 0.0f);
    CHECK_EQ(q->step[2].flags, SEQ_ACCENT);
    seq_pattern_t p, back;
    seq_pattern_get(q, &p);
    static char text[STORAGE_FILE_MAX];
    CHECK(seq_pattern_to_text(&p, text, sizeof text) > 0);
    CHECK(strstr(text, "mode classic"));
    CHECK(seq_pattern_from_text(&back, text));
    CHECK_EQ(back.how.mode, SEQ_MODE_CLASSIC);
    CHECK(!memcmp(back.step, p.step, sizeof p.step));
    ev_idle(2);                                                          // drawn
}

TEST(seq_classic_notes_played_fill_the_steps_and_the_stick_ties_or_rests) {
    ui_fresh();
    seq_t *q = &ui_app.seq;
    on_type(SEQ_MODE_CLASSIC);
    ui_app.ui.cursor = 0;
    ev_press(CTL_BTN_3); ev_tap(CTL_PLAY); ev_release(CTL_BTN_3); ev_tap(CTL_JOY_SW);   // Shift + Play, Rec Notes
    CHECK(ui_app.ui.seq_rec);
    ev_tap(KEY(4));
    const int n = q->step[0].note[0];
    CHECK(n && !q->step[0].note[1]);
    CHECK_EQ(q->step[0].flags, 0);                                       // a new note is plain
    CHECK_EQ(ui_app.ui.cursor, 1);
    ev_tap(CTL_JOY_UP);                                                  // tie: the note goes on over this step
    CHECK_EQ(q->step[1].note[0], n);
    CHECK(q->step[0].flags & SEQ_SLIDE);
    CHECK_EQ(ui_app.ui.cursor, 2);
    ev_tap(CTL_JOY_DOWN);                                                // rest
    CHECK(seq_step_is_rest(&q->step[2]));
    CHECK_EQ(ui_app.ui.cursor, 3);
    ev_press(CTL_BTN_3); ev_tap(CTL_PLAY); ev_release(CTL_BTN_3);
}

// The step conditions that look around (2026-12-26): their names, the end of the list, and the Fill flag in the sequencer's setup.
TEST(seq_conditions_have_names_and_the_fill_flag_is_a_setting) {
    ui_fresh();
    seq_t *q = &ui_app.seq;
    CHECK_STR(seq_every_word(SEQ_C_FIRST), "1st");
    CHECK_STR(seq_every_word(SEQ_C_NOT_PRE), "Not pre");
    CHECK_STR(seq_every_word(SEQ_C_NOT_FILL), "Not fill");
    CHECK(seq_every_word(1) == NULL);
    q->step[0].every = 0;
    for (int i = 0; i < 40; i++) seq_adjust_every(q, 0, 1);              // up to the last, and no further
    CHECK_EQ(q->step[0].every, SEQ_EVERY_COUNT - 1);
    CHECK_EQ(SEQ_EVERY_COUNT - 1, SEQ_C_NOT_FILL);
    uint8_t ids[SQP_COUNT];
    const int n = seq_setup_ids(q, ids);
    CHECK_EQ(ids[n - 1], SQP_FILL);                                      // the last setting of every type
    char v[16];
    seq_param_format(q, SQP_FILL, v, sizeof v); CHECK_STR(v, "Off");
    CHECK(seq_param_adjust(q, SQP_FILL, 1));
    seq_param_format(q, SQP_FILL, v, sizeof v); CHECK_STR(v, "On");
    CHECK_EQ(q->fill, 1);
    CHECK(!seq_param_adjust(q, SQP_FILL, 1));
    CHECK(seq_param_adjust(q, SQP_FILL, -1));
    CHECK_EQ(q->fill, 0);
}

// The step's Nudge (2026-12-26): a field after Play on every type but the tree, in fives up to 50 %, saved with the step and handed to the engine.
TEST(seq_a_step_has_a_nudge_that_is_saved_and_sent) {
    ui_fresh();
    seq_t *q = &ui_app.seq;
    ui_app.ui.cursor = 3;
    CHECK_EQ(seq_field_at(q, SQF_EVERY + 1), SQF_NUDGE);
    CHECK_EQ(seq_fields(q), SQF_EVERY + 2);
    char v[16];
    CHECK_STR(seq_field_text(&ui_app.ui, q, SQF_NUDGE, v, sizeof v), "Nudge");
    CHECK_STR(v, "On time");
    CHECK(!seq_adjust_nudge(q, 3, -1));                                  // not earlier than the step
    for (int i = 0; i < 4; i++) CHECK(seq_adjust_nudge(q, 3, 1));
    seq_field_text(&ui_app.ui, q, SQF_NUDGE, v, sizeof v);
    CHECK_STR(v, "+20%");
    for (int i = 0; i < 20; i++) seq_adjust_nudge(q, 3, 1);
    CHECK_EQ(q->step[3].nudge, SEQ_NUDGE_MAX);
    q->step[3].note[0] = 60;
    q->step[3].nudge = 15;
    seq_pattern_t p;
    seq_pattern_get(q, &p);
    char text[4096];
    CHECK(seq_pattern_to_text(&p, text, sizeof text) > 0);
    seq_pattern_t back;
    seq_pattern_clear(&back);
    CHECK(seq_pattern_from_text(&back, text));
    CHECK_EQ(back.step[3].nudge, 15);
    CHECK_EQ(back.step[3].note[0], 60);
    q->how.mode = SEQ_MODE_CLASSIC;
    CHECK_EQ(seq_fields(q), 6);
    CHECK_EQ(seq_field_at(q, 5), SQF_NUDGE);
    q->how.mode = SEQ_MODE_TREE;
    CHECK(seq_field_at(q, SQF_EVERY + 1) != SQF_NUDGE);                 // (the tree's nodes have no clock of their own)
}
