#pragma once
// Undo / Redo for every tab (Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z). A document is what one file pair holds: a SynthLab synth's sound, layout
// and (the Modular synth) patch, or the Ritual Machine's preset. Its states are kept as text: when an edit has settled (the mouse let
// go, or a moment after the last wheel turn or key), the document's text is compared with the last state kept, and a different one
// becomes a step. So every edit is undoable without each one saying so, and a drag or a burst of wheel turns is one step.
#include <functional>
#include <string>
#include "ui/widgets.h"

namespace studio {

struct UndoHooks {
    std::function<int()> doc;                               // the document being edited now (an index the app chooses)
    std::function<std::string(int)> text;                   // its state as text
    std::function<void(int, const std::string &)> restore;  // ... and back
};
void undo_hooks(const UndoHooks &h);

void undo_input(const wg_input_t &in, bool busy);   // each frame, after it was handled; busy: an edit is under way (a name typed)
void undo_settle();                                 // compare now (before the document changes: a synth or tab switch, a save)
bool undo();                                        // false: nothing to undo
bool redo();
int  undo_steps();                                  // what can be undone / redone in the current document
int  redo_steps();
unsigned undo_edits();                               // counts the edits of every document: a step kept, undone or redone
// A change that is no edit (a DAW's automation) makes no step: ask undo_settled() before it (nothing edited since the last step), and if so
// call undo_rebase() after it: the state now is the one kept last.
bool undo_settled();
void undo_rebase();
void undo_clear();                                  // every document's history (tests)

}  // namespace studio
