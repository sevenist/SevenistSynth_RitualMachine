// The card's import folder (platform/engine/import_job.cpp, ADR-056): a folder on the PC plays the card; .wav / .mp3 files in import/
// become .smp files of the library; the sources stay, listed in import/converted.txt.
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "rig.h"
#include "mp3_clip.h"
#include "core/audio.h"
#include "core/card_layout.h"
#include "engine/sampler/smp_format.h"
#include "platform/engine/engine_synth.h"

using namespace tst;
namespace fs = std::filesystem;

namespace {

void put(std::vector<uint8_t> &v, uint32_t x, int bytes) { for (int i = 0; i < bytes; i++) v.push_back(static_cast<uint8_t>(x >> (8 * i))); }

void write(const fs::path &p, const std::vector<uint8_t> &d) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char *>(d.data()), static_cast<std::streamsize>(d.size()));
}

std::vector<uint8_t> read(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// 16-bit stereo, both channels the same ramp, so the mix is the ramp.
std::vector<uint8_t> wav(uint32_t frames, int step = 7, uint32_t rate = 44100) {
    std::vector<uint8_t> v = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' '};
    put(v, 16, 4); put(v, 1, 2); put(v, 2, 2); put(v, rate, 4); put(v, rate * 4, 4); put(v, 4, 2); put(v, 16, 2);
    v.insert(v.end(), {'d', 'a', 't', 'a'});
    put(v, frames * 4, 4);
    for (uint32_t i = 0; i < frames; i++) { const uint32_t x = (i * static_cast<uint32_t>(step)) & 0x7FFF; put(v, x, 2); put(v, x, 2); }
    return v;
}

struct Card {
    fs::path root = fs::temp_directory_path() / "sc_import_test";
    Card() { fs::remove_all(root); fs::create_directories(root / STORAGE_DIR_IMPORT); engine_synth_set_card_root(root.string().c_str()); }
    ~Card() { fs::remove_all(root); }
    fs::path in(const char *n) const { return root / STORAGE_DIR_IMPORT / n; }
    fs::path lib(const char *n) const { return root / STORAGE_DIR_SAMPLES / n; }
    std::string list() const { const std::vector<uint8_t> d = read(root / IMPORT_LIST_FILE); return std::string(d.begin(), d.end()); }
    audio_import_t look() {
        audio_import_t s;
        CHECK(engine_synth_import_look());
        while (engine_synth_import_step()) {}
        CHECK_EQ(engine_synth_import_poll(&s), IMPORT_DONE);
        engine_synth_import_done();
        return s;
    }
    audio_import_t run() {
        audio_import_t s;
        CHECK(engine_synth_import_start());
        while (engine_synth_import_step()) {}
        CHECK_EQ(engine_synth_import_poll(&s), IMPORT_DONE);
        engine_synth_import_done();
        CHECK_EQ(engine_synth_import_poll(nullptr), IMPORT_IDLE);
        return s;
    }
    sc::SmpHeader header(const char *n) const {
        sc::SmpHeader h;
        const std::vector<uint8_t> d = read(lib(n));
        CHECK(d.size() >= sc::kSmpBlockBytes && sc::smp_parse_header(d.data(), static_cast<uint32_t>(d.size()), h));
        CHECK_EQ(d.size(), h.file_bytes());                                 // whole blocks
        return h;
    }
    int smp_files() const {
        int n = 0;
        for (const auto &e : fs::recursive_directory_iterator(root / STORAGE_DIR_SAMPLES)) n += e.is_regular_file();
        return n;
    }
};

}  // namespace

TEST(import_job_converts_and_lists_the_sources) {
    Card c;
    write(c.in("kick.wav"), wav(10000));
    write(c.in("Drums/Kicks/808_c2.WAV"), wav(2048));                       // exactly one block
    write(c.in("Drums/tone.mp3"), std::vector<uint8_t>(kMp3Clip, kMp3Clip + sizeof kMp3Clip));
    write(c.in("Drums/broken.wav"), std::vector<uint8_t>(3000, 9));
    write(c.in("readme.txt"), {1, 2, 3});
    write(c.in("._kick.wav"), {1, 2, 3});                                   // a Mac's companion file: not a sample
    audio_import_t s = c.look();
    CHECK_EQ(s.found, 4);
    CHECK(!fs::exists(c.root / STORAGE_DIR_SAMPLES));                       // looking changes nothing
    s = c.run();
    CHECK(s.done == 3 && s.failed == 1 && s.why == IMPORT_OK);
    CHECK(!s.folder[0]);                                          // they went to several folders
    const sc::SmpHeader k = c.header("Import/kick.smp"), k8 = c.header("Drums/Kicks/808_c2.smp"), t = c.header("Drums/tone.smp");
    CHECK(k.frames == 10000 && k.sample_rate == 44100 && k.root_note == 60 && !k.has_loop() && k.has_peaks());
    CHECK(k8.frames == 2048 && k8.root_note == 36);                         // (C2, from the name)
    CHECK(t.frames == 6615);
    const std::vector<uint8_t> d = read(c.lib("Import/kick.smp"));
    bool same = true;
    for (uint32_t i = 0; i < 10000; i++) same &= sc::get16(&d[sc::kSmpBlockBytes + 2 * i]) == ((i * 7) & 0x7FFF);
    CHECK(same);
    for (size_t i = sc::kSmpBlockBytes + 20000; i < d.size(); i++) same &= d[i] == 0;
    CHECK(same);
    CHECK_EQ(c.smp_files(), 3);                                             // no .tmp left
    CHECK(fs::exists(c.in("kick.wav")) && fs::exists(c.in("Drums/broken.wav")));   // the sources stay
    const std::string l = c.list();
    std::printf("%s", l.c_str());
    CHECK(l.rfind("# ", 0) == 0);
    CHECK(l.find("\nkick.wav\tImport/kick\n") != std::string::npos && l.find("\nDrums/Kicks/808_c2.WAV\tDrums/Kicks/808_c2\n") != std::string::npos);
    CHECK(l.find("\nDrums/tone.mp3\tDrums/tone\n") != std::string::npos && l.find("\nDrums/broken.wav\t(not readable)\n") != std::string::npos);
    CHECK_EQ(c.look().found, 0);                                            // nothing new
    CHECK_EQ(c.run().done, 0);
    CHECK_EQ(c.smp_files(), 3);
}

TEST(import_job_list_follows_the_folder) {
    Card c;
    write(c.in("a.wav"), wav(100));
    write(c.in("Pack/b.wav"), wav(100));
    CHECK_EQ(c.run().done, 2);
    write(c.in("Pack/c.wav"), wav(100));
    CHECK_EQ(c.look().found, 1);                                            // only the one the list does not hold
    fs::remove(c.in("a.wav"));                                              // a source deleted: its line goes at the next look
    CHECK_EQ(c.look().found, 1);
    std::string l = c.list();
    CHECK(l.find("a.wav") == std::string::npos && l.find("Pack/b.wav\tPack/b") != std::string::npos && l.rfind("# ", 0) == 0);
    CHECK(fs::exists(c.lib("Import/a.smp")));                               // (its sample stays)
    CHECK(!fs::exists(c.root / (std::string(IMPORT_LIST_FILE) + ".tmp")));
    CHECK_EQ(c.run().done, 1);
    // a line deleted by hand (and the list written on a PC: CRLF, another case): that file again, as a new name
    write(c.root / IMPORT_LIST_FILE, std::vector<uint8_t>({'P', 'A', 'C', 'K', '/', 'C', '.', 'W', 'A', 'V', '\t', 'x', '\r', '\n'}));
    const audio_import_t s = c.look();
    CHECK_EQ(s.found, 1);
    CHECK_EQ(c.run().done, 1);
    CHECK(fs::exists(c.lib("Pack/b 2.smp")) && fs::exists(c.lib("Pack/c.smp")));
    // a rewrite cut after the old list was deleted: the new one is taken
    l = c.list();
    fs::rename(c.root / IMPORT_LIST_FILE, c.root / (std::string(IMPORT_LIST_FILE) + ".tmp"));
    CHECK_EQ(c.look().found, 0);
    CHECK(c.list() == l);
}

TEST(import_job_look_hash_tells_another_batch) {
    Card c;
    for (int i = 0; i < 40; i++) write(c.in(("pack/s" + std::to_string(i) + ".wav").c_str()), {1});     // more than a step looks at
    const audio_import_t a = c.look(), b = c.look();
    CHECK(a.found == 40 && b.found == 40 && a.hash == b.hash);
    write(c.in("pack/new.wav"), {1});
    CHECK(c.look().hash != a.hash);
    fs::rename(c.in("pack/s3.wav"), c.in("pack/s3b.wav"));
    fs::remove(c.in("pack/new.wav"));
    const audio_import_t d = c.look();
    CHECK(d.found == 40 && d.hash != a.hash);                               // as many, another name
    fs::remove_all(c.root / STORAGE_DIR_IMPORT);
    CHECK_EQ(c.look().found, 0);                                            // no import folder
}

TEST(import_job_names_never_replace_and_always_fit) {
    Card c;
    write(c.lib("Import/kick.smp"), {7});                                   // a library sample of that name (its content is not looked at)
    write(c.in("kick.wav"), wav(100));
    write(c.in("a~1.wav"), wav(100));                                       // '~' marks a version
    write(c.in("A very long sample pack name, volume 3/One Shots/Kicks/A kick with a name that is longer than the room there is 01.wav"), wav(100));
    write(c.in("A very long sample pack name, volume 3/One Shots/Kicks/A kick with a name that is longer than the room there is 02.wav"), wav(100));
    const audio_import_t s = c.run();
    CHECK(s.done == 4 && s.failed == 0);
    CHECK_EQ(read(c.lib("Import/kick.smp")).size(), 1u);                    // untouched
    CHECK_EQ(c.header("Import/kick 2.smp").frames, 100u);
    CHECK(fs::exists(c.lib("Import/a-1.smp")));
    int n = 0;
    for (const auto &e : fs::directory_iterator(c.lib("One Shots/Kicks"))) {
        const std::string name = "One Shots/Kicks/" + e.path().stem().string();
        std::printf("    %s\n", name.c_str());
        CHECK(name.size() < AUDIO_NAME_MAX);
        n++;
    }
    CHECK_EQ(n, 2);
}

TEST(import_job_stops_between_files_and_cancel_leaves_the_source) {
    Card c;
    write(c.in("a.wav"), wav(60000));
    write(c.in("b.wav"), wav(60000));
    CHECK(engine_synth_import_start());
    CHECK(!engine_synth_import_start() && !engine_synth_import_look());     // one at a time
    for (int i = 0; i < 5; i++) CHECK(engine_synth_import_step());
    engine_synth_import_stop();
    while (engine_synth_import_step()) {}
    audio_import_t s;
    CHECK_EQ(engine_synth_import_poll(&s), IMPORT_DONE);
    CHECK(s.done == 1 && s.why == IMPORT_STOPPED);                          // the one that was on is whole
    CHECK(std::string(s.folder) == "Import");
    engine_synth_import_done();
    CHECK_EQ(c.look().found, 1);
    CHECK(engine_synth_import_start());
    for (int i = 0; i < 5; i++) CHECK(engine_synth_import_step());
    engine_synth_import_cancel();                                           // the card goes
    CHECK(!engine_synth_import_step());
    CHECK_EQ(engine_synth_import_poll(nullptr), IMPORT_IDLE);
    CHECK_EQ(c.smp_files(), 1);                                             // nothing half done in the library
    CHECK_EQ(c.look().found, 1);
    CHECK_EQ(c.run().done, 1);
    CHECK_EQ(c.smp_files(), 2);
}

TEST(import_job_waits_for_a_processing_job) {
    Card c;
    write(c.in("a.wav"), wav(9000));
    CHECK_EQ(c.run().done, 1);
    write(c.in("b.wav"), wav(9000));
    CHECK(engine_synth_import_start());
    CHECK(engine_synth_render_start("Import/a", "Import/a~1", 5, 0, 0));    // Reverse
    CHECK(!engine_synth_import_step());
    CHECK_EQ(engine_synth_import_poll(nullptr), IMPORT_RUNNING);
    while (engine_synth_render_step()) {}
    CHECK_EQ(engine_synth_render_poll(nullptr), RENDER_DONE);
    engine_synth_render_done();
    while (engine_synth_import_step()) {}
    audio_import_t s;
    CHECK(engine_synth_import_poll(&s) == IMPORT_DONE && s.done == 1);
    engine_synth_import_done();
}
