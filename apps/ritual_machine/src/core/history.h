#pragma once
// The version history of the sample library (ADR-041 decision 37). Every processing (the pads' EDIT page) writes a new file, a child version
// of the one it came from; the file it all started from is the root (any library file without a parent here). Version files are named
// <stem>~<n> (the stem: the root's name, cut so that this fits a library name; n counts up). Undo = the parent, Redo = the newest child;
// processing an older version makes a branch. Nothing is deleted by itself (ADR-068): old versions stay until a Clean up. A version also
// remembers the pad's trim points (Start, End, loop start) around its making: what they were on its parent and what they became on it
// (a crop, a stretch or a reverse moves them), so that Undo / Redo / Ver put them back.
//
// A history_t holds the history of one stem: history_open() reads it when another sample's is asked for. It is saved as text next to the
// samples, <stem>.hist:   v <seq> |<name>|<parent or ->| <3 trim points on the parent> <3 on the version> <what was done>
// with "~<n>" for a version of the stem. history.cfg (one file for every sample, up to 2026-12-20) is read for a stem that has no .hist yet.
#include <stdbool.h>
#include <stdint.h>
#include "core/card_layout.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HISTORY_MAX   32                        // versions of one sample (its .hist must also fit STORAGE_FILE_MAX)
#define HISTORY_NAME  48                        // = audio_sample_info_t.name (AUDIO_NAME_MAX)
#define HISTORY_STEM  (HISTORY_NAME - 5)        // a root's name as its versions and its history file carry it, the 0 included
#define HISTORY_EXT   ".hist"
#define HISTORY_OLD_FILE STORAGE_DIR_SAMPLES "/history.cfg"

typedef struct {
    char     name[HISTORY_NAME];
    char     parent[HISTORY_NAME];
    char     what[16];                          // "Norm -0.3dB"
    uint32_t seq;                               // creation order
    uint32_t ptrim[3], ctrim[3];                // the pad's Start, End, loop start: on the parent when this was made / on this version
} hist_ver_t;

typedef struct {
    hist_ver_t v[HISTORY_MAX];
    int        n;
    uint32_t   seq;
    char       stem[HISTORY_STEM];              // whose history this is ("": nobody's yet)
    bool       open;                            // read from the card (or found missing): history_open does not read it again
} history_t;

void history_init(history_t *h);
void history_stem(const char *name, char *out);                              // a root's or a version's: HISTORY_STEM chars at most
// The history that `name` (a root or a version) belongs to: read from the card unless it is the one held. Without a card, or without
// a file, it is empty. history_close: the next open reads again (another card).
void history_open(history_t *h, const char *name);
void history_close(history_t *h);
bool history_room(const history_t *h);                                       // one more version fits: in the table and in the file
const hist_ver_t *history_find(const history_t *h, const char *name);         // NULL: a root (or not a version)
void history_root(const history_t *h, const char *name, char *out);           // the file the chain started from
// The name for a new version of `root` (<root>~<n>, n one past the highest used for that root).
void history_new_name(const history_t *h, const char *root, char *out);
// False when the history is full, holds that name already, or is another stem's (one with no stem takes the name's).
bool history_add(history_t *h, const char *name, const char *parent, const char *what);
void history_set_trim(history_t *h, const char *name, const uint32_t ptrim[3], const uint32_t ctrim[3]);
// A version whose file is gone leaves the history: its children hang on its parent. False: it was not in it.
bool history_remove(history_t *h, const char *name);
// The trim points for a pad that goes from version `from` to version `to`: what `to` had when the step away from it was made (`to` an
// ancestor of `from`), else what `to` started with. False (and zeros = the whole file) when nothing is known: a root that is no ancestor.
bool history_trim_for(const history_t *h, const char *from, const char *to, uint32_t out[3]);
// Undo / Redo: the parent ("" for a root) / the newest child ("" when none).
void history_parent(const history_t *h, const char *name, char *out);
void history_newest_child(const history_t *h, const char *name, char *out);
// The versions of a root in creation order, the root first: how many were written to out (at most max). The pointers are `root` and
// names inside the history: good until it changes.
int  history_versions(const history_t *h, const char *root, const char **out, int max);

int  history_to_text(const history_t *h, char *buf, int cap);
bool history_from_text(history_t *h, const char *txt);                        // (a text that names no stem keeps h's)
bool history_save(const history_t *h);                                       // <stem>.hist; false: no stem, no card, or it does not fit

#ifdef __cplusplus
}
#endif
