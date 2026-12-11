#include "core/keyboard.h"

static scl_keys_t g_k;

const scl_keys_t *keyboard(void) { return &g_k; }
void keyboard_set(scl_keys_t k) { g_k = scl_keys_fit(k); }
