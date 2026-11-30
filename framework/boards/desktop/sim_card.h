#pragma once
// The simulator's TF card (storage_sim.c): the folder sdcard/, F12 pulls it out and puts it back.
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void     sim_card_path(const char *name, char *out, int n);   // path on the PC of `name` ("system/samples") on the card
// The card's folder on the PC, set by a program that does not run from the app's folder (the Studio: the Ritual Machine's sdcard/),
// before anything looks at the card. Without it: sdcard/ next to samples/ (storage_sim.c).
void     sim_card_set_root(const char *dir);
void     sim_card_toggle(void);                               // pull the card out / put it back (queues the card event)
bool     sim_card_present(void);
unsigned sim_card_generation(void);                           // +1 on every insertion, removal and folder change
void     sim_card_on_folders(void (*fn)(void));               // called when the card's folders were made (an app's library looks again)

#ifdef __cplusplus
}
#endif
