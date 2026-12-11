// What an app keeps on the card (control/persist.h): when an item is written, again after a failed write, what a card that shows up does.
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include "control/persist.h"
#include "test.h"

namespace {
std::map<std::string, std::string> card;
bool card_in = true, card_fails = false;
int writes = 0;

// An app with a number of each kind: touched at its edits, counted, a set of two files.
struct App {
    int touched = 0, counted = 0;
    uint32_t edits = 0;
    int pair[2] = {0, 0}, pair_saved[2] = {0, 0};
    bool held = false;
    persist_t keep;
    persist_item_t item[3];
    char buf[64];
};
enum { TOUCHED, COUNTED, PAIR, KEEP_COUNT };
App &of(void *ctx) { return *static_cast<App *>(ctx); }

int  touched_text(void *ctx, char *b, int n) { return std::snprintf(b, (size_t)n, "touched %d\n", of(ctx).touched); }
bool touched_parse(void *ctx, const char *s) { return std::sscanf(s, "touched %d", &of(ctx).touched) == 1; }
bool held(void *ctx) { return of(ctx).held; }
int  counted_text(void *ctx, char *b, int n) { return of(ctx).counted < 0 ? -1 : std::snprintf(b, (size_t)n, "counted %d\n", of(ctx).counted); }
bool counted_parse(void *ctx, const char *s) { of(ctx).edits++; return std::sscanf(s, "counted %d", &of(ctx).counted) == 1; }
uint32_t counted_rev(void *ctx) { return of(ctx).edits; }

const char *const kPair[2] = {"a.cfg", "b.cfg"};
bool pair_load(void *ctx) {
    bool any = false;
    for (int k = 0; k < 2; k++) {
        if (storage_read(kPair[k], of(ctx).buf, 64) >= 0) any = std::sscanf(of(ctx).buf, "%d", &of(ctx).pair[k]) == 1;
        of(ctx).pair_saved[k] = of(ctx).pair[k];
    }
    return any;
}
int pair_save(void *ctx) {
    App &a = of(ctx);
    for (int k = 0; k < 2; k++) {
        if (a.pair[k] == a.pair_saved[k]) continue;
        const int n = std::snprintf(a.buf, 64, "%d\n", a.pair[k]);
        if (!storage_write(kPair[k], a.buf, n)) return PERSIST_FAILED;
        a.pair_saved[k] = a.pair[k];
        return PERSIST_MORE;
    }
    return PERSIST_DONE;
}
bool pair_changed(void *ctx) { return of(ctx).pair[0] != of(ctx).pair_saved[0] || of(ctx).pair[1] != of(ctx).pair_saved[1]; }
uint32_t pair_rev(void *ctx) { return (uint32_t)(of(ctx).pair[0] * 1000 + of(ctx).pair[1]); }

const persist_def_t *const *defs() {
    static persist_def_t t{}, c{}, p{};
    t.path = "touched.cfg"; t.to_text = touched_text; t.from_text = touched_parse; t.hold = held; t.delay_ms = 2000;
    c.path = "counted.cfg"; c.to_text = counted_text; c.from_text = counted_parse; c.rev = counted_rev; c.delay_ms = 2000;
    p.load = pair_load; p.save = pair_save; p.changed = pair_changed; p.rev = pair_rev; p.delay_ms = 1000; p.look_ms = 100; p.settle = true;
    static const persist_def_t *const d[KEEP_COUNT] = {&t, &c, &p};
    return d;
}
void start(App &a) {                                                       // power-on
    card_in = true; card_fails = false; writes = 0;
    persist_init(&a.keep, defs(), a.item, KEEP_COUNT, &a, a.buf, sizeof a.buf);
    persist_load_all(&a.keep);
}
void run(App &a, uint32_t from, uint32_t to) { for (uint32_t t = from; t <= to; t += 10) persist_poll(&a.keep, t, card_in); }
void touch(App &a, int v, uint32_t now) { a.touched = v; persist_touch(&a.keep, TOUCHED, now); }
void count(App &a, int v) { a.counted = v; a.edits++; }
}  // namespace

extern "C" int storage_read(const char *name, char *buf, int cap) {
    const auto it = card.find(name);
    return !card_in || it == card.end() ? -1 : std::snprintf(buf, (size_t)cap, "%s", it->second.c_str());
}
extern "C" bool storage_write(const char *name, const char *data, int len) {
    if (!card_in || card_fails) return false;
    card[name].assign(data, (size_t)len);
    writes++;
    return true;
}

TEST(persist_writes_a_moment_after_the_first_change_and_reads_it_back) {
    card.clear();
    App a;
    start(a);
    run(a, 1000, 9000);
    CHECK_EQ(writes, 0);                                                   // nothing changed: nothing written, though the card has no files
    touch(a, 5, 10000);
    count(a, 7);
    run(a, 10000, 11500);
    touch(a, 6, 11500);                                                    // another edit does not put the write off
    run(a, 11510, 11990);
    CHECK_EQ(writes, 0);
    run(a, 12000, 12000);
    CHECK_EQ(writes, 2);
    CHECK(card["touched.cfg"] == "touched 6\n" && card["counted.cfg"] == "counted 7\n");
    run(a, 12010, 30000);
    CHECK_EQ(writes, 2);
    App b;
    start(b);
    CHECK(b.touched == 6 && b.counted == 7);
    run(b, 1000, 9000);
    CHECK_EQ(writes, 0);                                                   // (reading is an edit to the count: not one to save)
}

TEST(persist_settle_waits_until_it_is_still_and_writes_a_file_at_a_look) {
    card.clear();
    App a;
    start(a);
    for (int k = 0; k < 30; k++) { a.pair[0] = k + 1; run(a, 1000 + 100u * (unsigned)k, 1090 + 100u * (unsigned)k); }    // a knob that turns for 3 s
    CHECK_EQ(writes, 0);
    a.pair[1] = 9;
    run(a, 4000, 4990);
    CHECK_EQ(writes, 0);
    run(a, 5000, 5000);
    CHECK_EQ(writes, 1);                                                   // one file ...
    run(a, 5010, 5100);
    CHECK_EQ(writes, 2);                                                   // ... and the other at the next look
    run(a, 5110, 9000);
    CHECK_EQ(writes, 2);
    CHECK(card["a.cfg"] == "30\n" && card["b.cfg"] == "9\n" && !a.item[PAIR].waiting);
    a.pair[0] = 4;
    run(a, 10000, 10500);
    a.pair[0] = 30;                                                        // put back before it was written
    run(a, 10510, 15000);
    CHECK_EQ(writes, 2);
}

TEST(persist_tries_a_failed_write_again_and_waits_while_it_is_held) {
    card.clear();
    App a;
    start(a);
    card_fails = true;
    touch(a, 3, 1000);
    run(a, 1000, 6500);                                                    // refused at 3, 5 s
    card_fails = false;
    run(a, 6510, 6990);
    CHECK_EQ(writes, 0);
    run(a, 7000, 7000);
    CHECK_EQ(writes, 1);
    a.held = true;
    touch(a, 4, 10000);
    run(a, 10000, 20000);
    CHECK_EQ(writes, 1);
    persist_save_all(&a.keep, 20000);                                      // switching off does not wait
    CHECK(writes == 2 && card["touched.cfg"] == "touched 4\n");
    touch(a, 5, 21000);
    run(a, 21000, 23500);
    a.held = false;
    run(a, 23510, 25000);
    CHECK_EQ(writes, 3);
    count(a, -1);                                                          // a text that does not fit: never written, nothing lost
    run(a, 30000, 40000);
    CHECK(writes == 3 && persist_changed(&a.keep, COUNTED) && card.count("counted.cfg") == 0);
}

TEST(persist_card_writes_what_changed_here_and_reads_the_rest) {
    card.clear();
    App a;
    start(a);
    card_in = false;
    touch(a, 8, 1000);
    a.pair[0] = 2; a.pair[1] = 3;
    run(a, 1000, 20000);                                                   // no card: the changes wait
    CHECK(writes == 0 && a.item[TOUCHED].waiting && a.item[PAIR].waiting);
    card = {{"touched.cfg", "touched 1\n"}, {"counted.cfg", "counted 44\n"}, {"a.cfg", "70\n"}};
    card_in = true;
    persist_card(&a.keep, 20010);
    CHECK_EQ(writes, 3);                                                   // all the files of an item at once
    CHECK(card["touched.cfg"] == "touched 8\n" && card["a.cfg"] == "2\n" && card["b.cfg"] == "3\n");
    CHECK(a.touched == 8 && a.counted == 44 && a.pair[0] == 2);
    run(a, 20020, 30000);
    CHECK_EQ(writes, 3);
    card_fails = true;                                                     // a card that refuses: what is here stays, and is tried again
    touch(a, 9, 31000);
    persist_card(&a.keep, 31000);
    CHECK_EQ(a.touched, 9);
    CHECK(!persist_save(&a.keep, TOUCHED, 31000));
    card_fails = false;
    run(a, 31010, 33000);
    CHECK(card["touched.cfg"] == "touched 9\n");
}
