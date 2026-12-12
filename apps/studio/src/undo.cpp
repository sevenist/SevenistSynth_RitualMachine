// Undo / Redo (undo.h).
#include "undo.h"
#include <map>
#include <vector>

namespace studio {

namespace {
constexpr int kSteps = 200;                         // the oldest goes past that many
constexpr int kSettleFrames = 20;                   // the frames after the last wheel turn or key before an edit counts as done

struct Doc {
    std::vector<std::string> undo, redo;
    std::string now;                                // the state kept last
    bool known = false;
};
UndoHooks g_h;
std::map<int, Doc> g_docs;
unsigned g_edits = 0;
int g_wait = -1;                                    // frames left before a settle (-1: nothing to settle)

Doc *current() {
    if (!g_h.doc) return nullptr;
    return &g_docs[g_h.doc()];
}
}  // namespace

void undo_hooks(const UndoHooks &h) { g_h = h; }

void undo_settle() {
    g_wait = -1;
    Doc *d = current();
    if (!d) return;
    std::string t = g_h.text(g_h.doc());
    if (!d->known) { d->now = std::move(t); d->known = true; return; }
    if (t == d->now) return;
    d->undo.push_back(std::move(d->now));
    if (static_cast<int>(d->undo.size()) > kSteps) d->undo.erase(d->undo.begin());
    d->redo.clear();
    d->now = std::move(t);
    g_edits++;
}

void undo_input(const wg_input_t &in, bool busy) {
    Doc *d = current();
    if (d && !d->known) { d->now = g_h.text(g_h.doc()); d->known = true; }   // (a document's first state: when it is first shown)
    if (in.pressed || in.released || in.wheel || in.nkeys || in.text[0]) g_wait = kSettleFrames;
    if (busy || in.buttons) return;                                          // (a drag goes on: one step when it ends)
    if (in.released) { undo_settle(); return; }
    if (g_wait > 0) g_wait--;
    if (g_wait == 0) undo_settle();
}

bool undo() {
    undo_settle();
    Doc *d = current();
    if (!d || d->undo.empty()) return false;
    d->redo.push_back(d->now);
    d->now = d->undo.back();
    d->undo.pop_back();
    g_h.restore(g_h.doc(), d->now);
    g_edits++;
    d->now = g_h.text(g_h.doc());                   // (what the restored state writes: the same text, or what reading it rounded)
    return true;
}

bool redo() {
    undo_settle();
    Doc *d = current();
    if (!d || d->redo.empty()) return false;
    d->undo.push_back(d->now);
    d->now = d->redo.back();
    d->redo.pop_back();
    g_h.restore(g_h.doc(), d->now);
    g_edits++;
    d->now = g_h.text(g_h.doc());
    return true;
}

unsigned undo_edits() { return g_edits; }

bool undo_settled() {
    const Doc *d = current();
    return !d || !d->known || g_h.text(g_h.doc()) == d->now;
}

void undo_rebase() {
    Doc *d = current();
    if (d && d->known) d->now = g_h.text(g_h.doc());
}

int undo_steps() { Doc *d = current(); return d ? static_cast<int>(d->undo.size()) : 0; }
int redo_steps() { Doc *d = current(); return d ? static_cast<int>(d->redo.size()) : 0; }
void undo_clear() { g_docs.clear(); g_wait = -1; }

}  // namespace studio
