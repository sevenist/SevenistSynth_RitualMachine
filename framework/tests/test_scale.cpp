// Scales and a block of keys that plays them (control/scale.h).
#include <cstring>
#include "control/scale.h"
#include "test.h"

TEST(scale_every_scale_plays_its_notes_rising_from_the_root) {
    for (int s = 0; s < SCL_SCALES; s++)
        for (int root = 0; root < 12; root++) {
            const scl_keys_t k = {(uint8_t)s, (uint8_t)root, 0, 0};
            CHECK(scl_is_root(&k, scl_semis(&k, 0)));
            int in = 0;
            for (int i = 0; i < 24; i++) CHECK(scl_in_key(&k, scl_semis(&k, i)) && (i == 0 || scl_semis(&k, i) > scl_semis(&k, i - 1)));
            for (int n = -12; n < 0; n++) in += scl_in_key(&k, n);          // (below C too)
            CHECK(scl_semis(&k, in) == scl_semis(&k, 0) + 12);              // an octave: as many keys as the scale has notes
        }
    const scl_keys_t minor = {2, 9, 0, 0};                                  // A minor
    static const int want[8] = {9, 11, 12, 14, 16, 17, 19, 21};
    for (int i = 0; i < 8; i++) CHECK_EQ(scl_semis(&minor, i), want[i]);
    const scl_keys_t chromatic = {2, 9, 1, 0};                              // every semitone, the scale only shown
    CHECK(scl_semis(&chromatic, 1) == 1 && !scl_in_key(&chromatic, 1) && scl_is_root(&chromatic, 21));
    CHECK(!std::strcmp(scl_name(2), "Minor") && !std::strcmp(scl_note_name(-3), "A") && !std::strcmp(scl_name(99), "Off"));
}

TEST(scale_keys_go_where_the_orientation_says) {
    scl_keys_t k = {};
    CHECK(scl_key_index(&k, 3, 0, 4, 8) == 0 && scl_key_index(&k, 3, 7, 4, 8) == 7 && scl_key_index(&k, 0, 0, 4, 8) == 24);
    k.orient = SCL_TOP;
    CHECK(scl_key_index(&k, 0, 0, 4, 8) == 0 && scl_key_index(&k, 1, 0, 4, 8) == 8);
    k.orient = SCL_VERTICAL;
    CHECK(scl_key_index(&k, 3, 0, 4, 8) == 0 && scl_key_index(&k, 0, 0, 4, 8) == 3 && scl_key_index(&k, 3, 1, 4, 8) == 4);
    k = {SCL_SCALES, 12, 7, SCL_ORIENTS};
    k = scl_keys_fit(k);
    CHECK(k.scale == 0 && k.root == 0 && k.chromatic == 1 && k.orient == 0);
}

TEST(scale_as_words_round_trips) {
    char t[64];
    for (int s = 0; s < SCL_SCALES; s++)
        for (int o = 0; o < SCL_ORIENTS; o++) {
            const scl_keys_t k = {(uint8_t)s, (uint8_t)(s % 12), (uint8_t)(s & 1), (uint8_t)o};
            scl_keys_t back = {};
            scl_to_text(&k, t, sizeof t);
            CHECK(scl_from_line(&back, t) && !std::memcmp(&back, &k, sizeof k));
        }
    scl_keys_t k = {2, 9, 0, SCL_TOP};
    scl_to_text(&k, t, sizeof t);
    CHECK(!std::strcmp(t, "keyboard minor 9 inkey top\n"));
    CHECK(!scl_from_line(&k, "knob catch"));                                // another line
    CHECK(scl_from_line(&k, "keyboard major") && k.scale == 2);             // cut short: nothing changed
    CHECK(scl_from_line(&k, "keyboard nope 14 inkey sideways"));            // words it does not know: the defaults
    CHECK(k.scale == 0 && k.root == 0 && k.orient == SCL_STRAIGHT);
}
