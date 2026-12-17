#pragma once
// The plugins' clipboard on Linux (desk_clipboard_set / desk_clipboard_get, boards/desktop/desk_window.h), by X11 itself: the desktop's window, which
// does it with SDL, is not in the core. X11 keeps no text: the program that copied gives it to those that paste, as long as it runs.
// All of it is the control side's (core_api.h): one call at a time.
void clipboard_serve();         // often: gives our text to who asks for it
void clipboard_close();         // before the core is unloaded
