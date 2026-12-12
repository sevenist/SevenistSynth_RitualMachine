// The sequencer's types in the application (core/seq.h seq_mode_t; ADR-057): each type has its own notes and its own page (SEQUENCER follows the
// type), the settings' ranges, the tree's nodes, a pattern's two files, and what the engine is handed.
#include "ui_test.h"
#include "core/card_layout.h"

#define KEY(n) ((control_id_t)CTL_KEY(4 - (n) / 4, (n) % 4))   // the keyboard, 4 a row: note 60 + n

extern seq_t ui_stub_seq;
extern int ui_stub_seq_pos;
extern uint32_t ui_stub_seq_nodes;

static void row_turn(int row, int detents) { ui_app.ui.row = row; ev_turn(CTL_ENC_B, detents); }
static void push(int row) { ui_app.ui.row = row; ev_tap(CTL_JOY_SW); }

static const char *value(seq_param_id_t id) {
    static char v[16];
    seq_param_format(&ui_app.seq, id, v, sizeof v);
    return v;
}

static void on_type(int mode) {                                          // SEQUENCER, that type taken with encoder B
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SEQ);
    row_turn(SEQ_ROW_MODE, -SEQ_MODES);
    if (mode) row_turn(SEQ_ROW_MODE, mode);
    CHECK_EQ(ui_app.seq.how.mode, mode);
}

TEST(seq_type_every_type_has_its_own_notes) {
    ui_fresh(); ui_demo_pattern();
    seq_t *q = &ui_app.seq;
    seq_step_t poly[SEQ_MAX_STEPS];
    memcpy(poly, q->step, sizeof poly);
    static const char *const name[SEQ_MODES] = {"Poly", "Euclid", "Snake", "Chess", "Tree"};
    static const uint8_t count[SEQ_MODES] = {16, 5, 16, 16, 1}, first[SEQ_MODES] = {48, 48, 48, 48, 48};
    for (int m = 0; m < SEQ_MODES; m++) {
        on_type(m);
        CHECK_STR(value(SQP_MODE), name[m]);
        CHECK_EQ(q->steps, count[m]); CHECK_EQ(q->step[0].note[0], first[m]);      // as new: no type is silent
        CHECK_EQ(ui_stub_seq.how.mode, m); CHECK_EQ(ui_stub_seq.steps, count[m]); // the engine has it at once
        if (m) { ui_app.ui.cursor = 0; q->step[0].note[0] = (uint8_t)(70 + m); }
    }
    row_turn(SEQ_ROW_MODE, 1);
    CHECK_STR(value(SQP_MODE), "Tree");                                  // the end of the list
    for (int m = SEQ_MODES - 1; m > 0; m--) { on_type(m); CHECK_EQ(q->step[0].note[0], 70 + m); }
    on_type(SEQ_MODE_LIST);
    CHECK(!memcmp(poly, q->step, sizeof poly));
    // another pattern has its own type and notes
    on_type(SEQ_MODE_CHESS);
    seq_bank_select(&ui_app.bank, q, 1);
    CHECK_EQ(q->how.mode, SEQ_MODE_LIST); CHECK(seq_step_is_rest(&q->step[0]));
    on_type(SEQ_MODE_EUCLID);
    CHECK_EQ(q->step[0].note[0], 48);
    seq_bank_select(&ui_app.bank, q, 0);
    CHECK_EQ(q->how.mode, SEQ_MODE_CHESS); CHECK_EQ(q->step[0].note[0], 73);
    on_type(SEQ_MODE_EUCLID);
    CHECK_EQ(q->step[0].note[0], 71);
}

TEST(seq_type_seq_setup_has_the_types_settings) {
    ui_fresh();
    static const char *const want[SEQ_MODES] = {"Type BPM Trsp Swing Rate Steps Dir ", "Type BPM Trsp Swing Rate Len Hits Rot Bars ", "Type BPM Trsp Swing Rate Steps Way ",
                                                "Type BPM Trsp Swing Rate Steps Piece Order ", "Type BPM Trsp Swing Rate Len Hits Rot Bars Life "};
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SEQ_SETUP);
    for (int m = 0; m < SEQ_MODES; m++) {
        if (m) row_turn(1, 1);
        page_t pg;
        char rows[96] = "";
        get_page(&ui_app.ui, &ui_app.rack, ui_app.ui.page, &pg);
        for (int i = 0; i < pg.count; i++) { strncat(rows, seq_param_label((seq_param_id_t)pg.params[i]), 20); strcat(rows, " "); }
        CHECK_STR(rows, want[m]);
        ui_app.ui.row = pg.count;                                        // the last row: there, drawn, and the next type may have fewer
        ev_turn(CTL_ENC_B, 1);
    }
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

TEST(seq_type_euclid_a_hit_is_a_note) {
    ui_fresh();
    seq_t *q = &ui_app.seq;
    on_type(SEQ_MODE_EUCLID);
    enum { LEN = SEQ_ROW_OWN, HITS, ROT, BARS };                         // the page's own line
    CHECK_STR(value(SQP_PULSE), "16"); CHECK_STR(value(SQP_HITS), "5"); CHECK_STR(value(SQP_ROT), "0"); CHECK_STR(value(SQP_BARS), "1");
    // the joystick goes from hit to hit; the selected one's note is edited as a step's
    ui_app.ui.cursor = 0; ui_app.ui.row = SEQ_ROW_NOTE;
    ev_tap(CTL_JOY_RIGHT); ev_tap(CTL_JOY_RIGHT);
    CHECK_EQ(ui_app.ui.cursor, 2);
    ev_turn(CTL_ENC_B, 7);
    CHECK_EQ(q->step[2].note[0], 55); CHECK_EQ(ui_stub_seq.step[2].note[0], 55);
    ev_tap(CTL_JOY_LEFT); ev_tap(CTL_JOY_LEFT); ev_tap(CTL_JOY_LEFT);
    CHECK_EQ(ui_app.ui.cursor, 4);                                       // around
    // a new hit has a note: the last one entered; fewer, then more: they come back
    row_turn(HITS, 1);
    CHECK_EQ(q->steps, 6); CHECK_EQ(q->step[5].note[0], 55);
    row_turn(HITS, -4);
    CHECK_EQ(q->steps, 2); CHECK_EQ(ui_app.ui.cursor, 1);
    row_turn(HITS, 4);
    CHECK_EQ(q->step[2].note[0], 55);
    push(SEQ_ROW_NOTE);                                                  // a hit can be silent
    CHECK(seq_step_is_rest(&q->step[1]));
    // as many as the pulse is long; a shorter pulse: no more than that
    row_turn(HITS, 16); row_turn(HITS, 16);
    CHECK_EQ(q->steps, 16);
    row_turn(ROT, 16); row_turn(ROT, 16);
    CHECK_STR(value(SQP_ROT), "15");
    row_turn(LEN, -8);
    CHECK_STR(value(SQP_PULSE), "8"); CHECK_STR(value(SQP_HITS), "8"); CHECK_STR(value(SQP_ROT), "7");
    row_turn(HITS, -16);
    CHECK_STR(value(SQP_HITS), "1");
    static const char *const bars[] = {"2", "4", "8", "8"};
    for (int i = 0; i < 4; i++) { row_turn(BARS, 1); CHECK_STR(value(SQP_BARS), bars[i]); }
    row_turn(BARS, -9);
    CHECK_STR(value(SQP_BARS), "Free");
    CHECK_EQ(seq_pass_steps(q), 8);
    q->how.euclid.bars = 2;
    CHECK_EQ(seq_pass_steps(q), 32);
    // the tools work on the hits: no more than the pulse takes
    row_turn(HITS, 4);
    char msg[28];
    CHECK(seq_tool_apply(q, SQT_DOUBLE, SQS_ALL, 0, msg, sizeof msg));
    CHECK_EQ(q->steps, 8);
}

TEST(seq_type_the_joystick_walks_over_what_is_drawn) {
    ui_fresh();
    on_type(SEQ_MODE_SNAKE);
    ui_app.ui.cursor = 5; ui_app.ui.row = SEQ_ROW_VEL;
    ev_tap(CTL_JOY_DOWN);  CHECK_EQ(ui_app.ui.cursor, 9);                // the board: a row is four squares
    ev_tap(CTL_JOY_RIGHT); CHECK_EQ(ui_app.ui.cursor, 10);
    ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_UP); CHECK_EQ(ui_app.ui.cursor, 2);
    ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(ui_app.ui.cursor, 14); CHECK_EQ(ui_app.ui.row, SEQ_ROW_VEL);
    ui_app.ui.cursor = 2;
    ev_tap(CTL_JOY_UP);                                                  // past the top: the header, and back
    CHECK_EQ(ui_app.ui.row, 0);
    ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(ui_app.ui.row, SEQ_ROW_VEL); CHECK_EQ(ui_app.ui.cursor, 2);
    row_turn(SEQ_ROW_OWN, 16);
    CHECK_EQ(ui_app.seq.steps, SEQ_BOARD);                               // a board is 16 squares at most
}

TEST(seq_type_tree_is_made_node_by_node) {
    ui_fresh();
    seq_t *q = &ui_app.seq;
    synth_ui_t *ui = &ui_app.ui;
    enum { ADD = SEQ_ROW_OWN + SEQ_TREE_ADD, ROLL = SEQ_ROW_OWN + SEQ_TREE_ROLL, BACK = SEQ_ROW_OWN + SEQ_TREE_BACK, BPROB = SEQ_ROW_OWN + SEQ_TREE_BACK_PROB, DEL = SEQ_ROW_OWN + SEQ_TREE_DEL };
    on_type(SEQ_MODE_TREE);
    CHECK_EQ(q->steps, 1); CHECK_EQ(ui->cursor, 0);
    push(ADD);                                                           // a node on the root: selected, its chance next under encoder B
    CHECK_EQ(q->steps, 2); CHECK_EQ(ui->cursor, 1); CHECK_EQ(ui->row, SEQ_ROW_PROB);
    CHECK_EQ(q->step[1].note[0], 48); CHECK_EQ(q->step[1].prob, 50);
    ev_turn(CTL_ENC_B, 4);
    CHECK_EQ(q->step[1].prob, 70);
    push(ADD); push(ADD);                                                // 0 -> 1 -> 2 -> 3
    CHECK_EQ(q->how.node[2].from, 1); CHECK_EQ(q->how.node[3].from, 2);
    ui->cursor = 1; push(ADD);                                           // 1 -> 4
    ui->cursor = 0; push(ADD);                                           // 0 -> 5
    CHECK_EQ(q->how.node[4].from, 1); CHECK_EQ(q->how.node[5].from, 0); CHECK_EQ(q->steps, 6);
    CHECK_EQ(ui_stub_seq.how.node[5].from, 0); CHECK_EQ(ui_stub_seq.steps, 6);
    // how its wires onward are drawn
    ui->cursor = 1;
    push(ROLL); CHECK_EQ(q->how.node[1].roll, SEQ_ROLL_EACH);
    row_turn(ROLL, 1); CHECK_EQ(q->how.node[1].roll, SEQ_ROLL_ONE);
    // a wire back: to any node, itself and those after it too
    ui->cursor = 3;
    row_turn(BPROB, 1); CHECK_EQ(q->how.node[3].back_prob, 0);           // (no wire: no chance)
    for (int i = 1; i < 9; i++) { row_turn(BACK, 1); CHECK_EQ(q->how.node[3].back, i < 6 ? i : 6); }
    row_turn(BACK, -4); CHECK_EQ(q->how.node[3].back, 2);
    row_turn(BPROB, 2); CHECK_EQ(q->how.node[3].back_prob, 60);
    row_turn(BACK, -9); CHECK_EQ(q->how.node[3].back, 0); CHECK_EQ(q->how.node[3].back_prob, 0);
    row_turn(BACK, 2);
    ui->cursor = 0; row_turn(BACK, 1); CHECK_EQ(q->how.node[0].back, 1); // the root onto itself
    row_turn(BACK, -1);
    // the joystick: left to the node it comes from, right to the first it goes on to, up / down among those beside it
    ui->row = SEQ_ROW_NOTE;
    ui->cursor = 4;
    ev_tap(CTL_JOY_UP);    CHECK_EQ(ui->cursor, 2);
    ev_tap(CTL_JOY_RIGHT); CHECK_EQ(ui->cursor, 3);
    ev_tap(CTL_JOY_RIGHT); CHECK_EQ(ui->cursor, 3);
    ev_tap(CTL_JOY_LEFT); ev_tap(CTL_JOY_LEFT); CHECK_EQ(ui->cursor, 1);
    ev_tap(CTL_JOY_DOWN);  CHECK_EQ(ui->cursor, 5);
    ev_tap(CTL_JOY_LEFT); ev_tap(CTL_JOY_LEFT); CHECK_EQ(ui->cursor, 0);
    // a node emptied of its note keeps the chance of the wire into it, also under the tools
    ui->cursor = 1; push(SEQ_ROW_NOTE);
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
    ui->cursor = 2; push(DEL);                                           // 2 and 3 go: 0 -> 1 -> (4) 2, 0 -> (5) 3
    CHECK_EQ(q->steps, 4); CHECK_EQ(ui->cursor, 1);
    CHECK_EQ(q->step[2].note[0], 71); CHECK_EQ(q->how.node[2].from, 1);
    CHECK_EQ(q->step[3].note[0], 72); CHECK_EQ(q->how.node[3].from, 0);
    CHECK_EQ(q->how.node[1].back, 4); CHECK_EQ(q->how.node[1].back_prob, 35); CHECK_EQ(q->how.node[3].back, 0); CHECK_EQ(q->how.node[3].back_prob, 0);
    seq_tool_apply(q, SQT_UNDO, SQS_ALL, 0, msg, sizeof msg);
    CHECK_EQ(q->steps, 6); CHECK(!memcmp(&before.how, &q->how, sizeof q->how)); CHECK(!memcmp(before.step, q->step, sizeof q->step));
    ui->cursor = 0; push(DEL);
    CHECK_EQ(q->steps, 6); CHECK(popup_info_showing(&ui_app.popup));     // the root stays, and it says so
    while (q->steps < SEQ_NODES) { ui->cursor = q->steps - 1; push(ADD); }
    push(ADD);
    CHECK_EQ(q->steps, SEQ_NODES);                                       // full
    ui->cursor = 1; push(DEL);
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
        for (int k = 0; k < q->steps; k++) q->step[k] = (seq_step_t){{(uint8_t)(100 + m), 108, 107, (uint8_t)(100 + k % 8)}, 64, 127, 100, 4};
    }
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
    CHECK_EQ(back.how.mode, SEQ_MODE_LIST); CHECK_EQ(back.how.way, SEQ_WAY_WANDER); CHECK_EQ(back.how.piece, SEQ_PIECE_PAWN); CHECK_EQ(back.how.order, SEQ_ORDER_TOUR);
    CHECK_EQ(back.how.euclid.len, 1); CHECK_EQ(back.how.euclid.rot, 0); CHECK_EQ(back.how.euclid.bars, SEQ_BARS_COUNT - 1); CHECK_EQ(back.shelf.steps[SEQ_MODE_EUCLID], 1);
    CHECK_EQ(back.how.beat.hits, 2); CHECK_EQ(back.how.beat.rot, 1); CHECK_EQ(back.how.life, 16);
    CHECK(seq_pattern_from_text(&back, "pattern 16 0 0 2 0\nmode tree 0 4 0 16 0 1 16 4 0 1 99\n")); CHECK_EQ(back.how.life, SEQ_LIFE_MAX);
    CHECK(seq_pattern_from_text(&back, "pattern 16 0 0 2 0\nmode snake 1\nstep 0 60\n"));
    CHECK_EQ(back.how.mode, SEQ_MODE_SNAKE); CHECK_EQ(back.how.way, SEQ_WAY_WANDER); CHECK_EQ(back.how.piece, SEQ_PIECE_KNIGHT);
    CHECK_EQ(back.step[0].note[0], 48); CHECK_EQ(back.shelf.poly[0].note[0], 60);          // (the file's notes are Poly's; the board is as new)
    CHECK(!seq_notes_from_text(&back, "step 0 60\n"));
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
    push(SEQ_ROW_OWN + SEQ_TREE_ADD);
    ui_app.seq.step[1].note[0] = 65;
    row_turn(SEQ_ROW_MODE, -SEQ_MODES);                                  // back in Poly, which has nothing: only the types' file is written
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
    static const uint8_t mode[2] = {SEQ_MODE_SNAKE, SEQ_MODE_CHESS};
    for (int m = 0; m < 2; m++) {
        ui_stub_ramcard(true);
        ui_fresh();
        on_type(mode[m]);
        for (int k = 0; k < SEQ_BOARD; k++) CHECK_EQ(seq_step_is_rest(&ui_app.seq.step[k]), k % 5 != 0);
        for (int piece = 0; m && piece < SEQ_PIECES; piece++) {          // every piece's round trip meets all four
            int count, met = 0;
            const uint8_t *const t = seq_tour(SEQ_MODE_CHESS, piece, &count);
            for (int i = 0; i < count; i++) met += t[i] % 5 == 0;
            CHECK_EQ(met, 4);
        }
        ui_fresh();
        on_type(mode[m]);
        for (int k = 0; k < SEQ_BOARD; k++) seq_step_empty(&ui_app.seq, k);
        ev_idle(900);
        CHECK(storage_read("system/config/pattern1_types.cfg", text, sizeof text) > 0 && strstr(text, m ? "notes chess 16\n" : "notes snake 16\n") != NULL);
        ui_fresh();                                                      // power off, power on
        CHECK_EQ(ui_app.seq.how.mode, mode[m]);
        for (int k = 0; k < SEQ_BOARD; k++) CHECK(seq_step_is_rest(&ui_app.seq.step[k]));
        ui_stub_ramcard(false);
    }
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
            q->how.way = (uint8_t)o; q->how.order = (uint8_t)o; q->how.piece = (uint8_t)(steps % SEQ_PIECES);
            q->how.euclid.len = (uint8_t)(o ? 64 : steps);
            if (m == SEQ_MODE_TREE) while (q->steps < steps) seq_tree_add(q, o ? q->steps - 1 : 0);       // (a comb, then a chain)
            else q->steps = steps;
            for (int k = 0; k < steps; k += 2) q->step[k].note[0] = (uint8_t)(40 + k);
            ui_stub_seq_pos = steps - 1; ui_stub_seq_nodes = 0x5555;
            for (int r = 0; r < SEQ_ROW_OWN + seq_own_rows(m); r += 3) { ui_app.ui.cursor = steps - 1; ui_app.ui.row = r; ev_idle(40); }
            if (m == SEQ_MODE_TREE) CHECK_EQ(q->nodes, 0x5555);
        }
        ev_tap(CTL_PLAY);
        ui_stub_seq_pos = -1; ui_stub_seq_nodes = 0;
        ev_idle(1);
        CHECK_EQ(q->nodes, 0);
    }
}
