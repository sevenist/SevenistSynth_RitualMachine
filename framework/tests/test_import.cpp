// The decoders of the sample import (engine/offline/import.h): .wav of every kind, .mp3, broken files, the note in a name.
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>
#include "rig.h"
#include "mp3_clip.h"
#include "engine/offline/import.h"
#include "engine/sampler/running_peaks.h"

using namespace tst;

namespace {

struct MemSource : sc::ByteSource {
    std::vector<uint8_t> d;
    uint32_t largest = 0;
    int fail_after = -1;                                                    // reads that still work, -1: all
    uint32_t size() override { return static_cast<uint32_t>(d.size()); }
    bool read(uint32_t pos, uint32_t n, uint8_t *dst) override {
        if (fail_after == 0) return false;
        if (fail_after > 0) fail_after--;
        if (pos > d.size() || n > d.size() - pos) return false;
        largest = std::max(largest, n);
        std::copy(d.begin() + pos, d.begin() + pos + n, dst);
        return true;
    }
};

void p16(std::vector<uint8_t> &v, uint32_t x) { v.push_back(static_cast<uint8_t>(x)); v.push_back(static_cast<uint8_t>(x >> 8)); }
void p32(std::vector<uint8_t> &v, uint32_t x) { p16(v, x & 0xFFFF); p16(v, x >> 16); }
void ptag(std::vector<uint8_t> &v, const char *t) { for (int i = 0; i < 4; i++) v.push_back(static_cast<uint8_t>(t[i])); }

// A .wav: `audio` as it is, the format given; optionally a 'smpl' chunk after it (the root note and a loop).
std::vector<uint8_t> wav(int tag, int ch, int bits, uint32_t rate, const std::vector<uint8_t> &audio, int root = -1, uint32_t ls = 0, uint32_t le = 0, bool ext = false) {
    std::vector<uint8_t> v;
    ptag(v, "RIFF"); p32(v, 0); ptag(v, "WAVE");
    ptag(v, "LIST"); p32(v, 3); v.insert(v.end(), {1, 2, 3, 0});            // an odd chunk first: it is padded
    ptag(v, "fmt "); p32(v, ext ? 40 : 16);
    p16(v, ext ? 0xFFFE : static_cast<uint32_t>(tag)); p16(v, static_cast<uint32_t>(ch)); p32(v, rate); p32(v, rate * static_cast<uint32_t>(ch * bits / 8));
    p16(v, static_cast<uint32_t>(ch * bits / 8)); p16(v, static_cast<uint32_t>(bits));
    if (ext) { p16(v, 22); p16(v, static_cast<uint32_t>(bits)); p32(v, 3); p16(v, static_cast<uint32_t>(tag)); v.insert(v.end(), 14, 0); }
    ptag(v, "data"); p32(v, static_cast<uint32_t>(audio.size()));
    v.insert(v.end(), audio.begin(), audio.end());
    if (audio.size() & 1) v.push_back(0);
    if (root >= 0) {
        ptag(v, "smpl"); p32(v, 60);
        for (uint32_t x : {0u, 0u, 0u, static_cast<uint32_t>(root), 0u, 0u, 0u, 1u, 0u, 0u, 0u, ls, le - 1, 0u, 0u}) p32(v, x);
    }
    return v;
}

std::vector<int16_t> decode(sc::ImportDecoder &dec, MemSource &src, sc::ImportInfo &info, uint32_t max = 1000) {
    std::vector<int16_t> out;
    if (!dec.open(src, info)) return out;
    std::vector<sc::q15> b(max);
    while (const uint32_t n = dec.decode(src, b.data(), max)) { CHECK(n <= max); out.insert(out.end(), b.begin(), b.begin() + n); }
    return out;
}

double sine(size_t i) { return 0.7 * std::sin(0.031 * static_cast<double>(i)); }

}  // namespace

TEST(import_wav_of_every_kind_gives_the_same_sound) {
    constexpr size_t n = 5000;
    struct K { int tag, ch, bits; bool ext; } kinds[] = {{1, 1, 8, false}, {1, 1, 16, false}, {1, 2, 16, false}, {1, 1, 24, false}, {1, 2, 24, true}, {1, 2, 32, false},
                                                         {3, 1, 32, false}, {3, 2, 32, true}, {1, 6, 24, true}, {1, 8, 32, false}};
    for (const K &k : kinds) {
        std::vector<uint8_t> a;
        for (size_t i = 0; i < n; i++)
            for (int c = 0; c < k.ch; c++) {
                const double v = sine(i) * (k.ch == 1 ? 1.0 : c & 1 ? 0.5 : 1.0);   // the channels differ: the mix is checked too
                if (k.tag == 3) { const float f = static_cast<float>(v); uint32_t u; std::memcpy(&u, &f, 4); p32(a, u); }
                else if (k.bits == 8) a.push_back(static_cast<uint8_t>(std::lround(v * 127.0) + 128));
                else if (k.bits == 16) p16(a, static_cast<uint32_t>(std::lround(v * 32767.0)) & 0xFFFF);
                else if (k.bits == 24) { const uint32_t u = static_cast<uint32_t>(std::lround(v * 8388607.0)); a.push_back(static_cast<uint8_t>(u)); p16(a, (u >> 8) & 0xFFFF); }
                else p32(a, static_cast<uint32_t>(static_cast<int32_t>(std::llround(v * 2147483647.0))));
            }
        MemSource src;
        src.d = wav(k.tag, k.ch, k.bits, 44100, a, 57, 100, 4000, k.ext);
        auto dec = std::make_unique<sc::WavDecoder>();
        sc::ImportInfo info;
        const std::vector<int16_t> y = decode(*dec, src, info, 777);
        CHECK_EQ(y.size(), n);
        CHECK(info.rate == 44100 && info.frames == n && info.root == 57 && info.loop_start == 100 && info.loop_end == 4000);
        CHECK(dec->error() == sc::ImportError::None);
        CHECK(src.largest <= 4096);                                         // a little at a time
        double worst = 0;
        for (size_t i = 0; i < y.size(); i++) worst = std::max(worst, std::fabs(y[i] - sine(i) * (k.ch == 1 ? 1.0 : 0.75) * 32767.0));
        CHECK(worst <= (k.bits == 8 ? 320.0 : 2.0));
    }
}

TEST(import_wav_16_bit_mono_is_bit_exact_and_full_scale_holds) {
    std::vector<uint8_t> a, f;
    for (int x : {0, 1, -1, 32767, -32768, 12345, -12345}) p16(a, static_cast<uint32_t>(x) & 0xFFFF);
    MemSource src;
    src.d = wav(1, 1, 16, 48000, a);
    auto dec = std::make_unique<sc::WavDecoder>();
    sc::ImportInfo info;
    CHECK(decode(*dec, src, info) == (std::vector<int16_t>{0, 1, -1, 32767, -32768, 12345, -12345}));
    CHECK(info.root == -1 && info.loop_end == 0);
    for (float x : {2.0f, -2.0f, 1.0f, NAN}) { uint32_t u; std::memcpy(&u, &x, 4); p32(f, u); }
    src.d = wav(3, 1, 32, 48000, f);
    CHECK(decode(*dec, src, info) == (std::vector<int16_t>{32767, -32768, 32767, 0}));
}

TEST(import_broken_files_are_refused_and_cut_ones_give_what_is_there) {
    auto dec = std::make_unique<sc::WavDecoder>();
    sc::ImportInfo info;
    MemSource src;
    const std::vector<uint8_t> audio(4000, 1);
    const auto refused = [&](const std::vector<uint8_t> &d, sc::ImportError e) { src.d = d; return !dec->open(src, info) && dec->error() == e; };
    CHECK(refused({}, sc::ImportError::Format));
    CHECK(refused(std::vector<uint8_t>(5000, 0x55), sc::ImportError::Format));
    CHECK(refused(wav(2, 1, 16, 44100, audio), sc::ImportError::Format));                  // ADPCM
    CHECK(refused(wav(1, 0, 16, 44100, audio), sc::ImportError::Format));
    CHECK(refused(wav(1, 1, 12, 44100, audio), sc::ImportError::Format));
    CHECK(refused(wav(1, 1, 16, 44100, {}), sc::ImportError::Format));                     // no audio
    std::vector<uint8_t> w = wav(1, 1, 16, 44100, audio);
    w.resize(w.size() - 1001);                                              // cut short: the length in the file is more than there is
    src.d = w;
    CHECK_EQ(decode(*dec, src, info).size(), (4000u - 1001) / 2);
    src.d = wav(1, 1, 16, 44100, audio, 60, 100, 999999);                   // a loop that ends after the sample: none
    CHECK_EQ(decode(*dec, src, info).size(), 2000u);
    CHECK_EQ(info.loop_end, 0u);
    src.d = wav(1, 1, 16, 44100, std::vector<uint8_t>(20000, 1));
    src.fail_after = 8;                                                     // the card goes
    CHECK(decode(*dec, src, info).size() < 10000);
    CHECK(dec->error() == sc::ImportError::Read);
    uint32_t seed = 1;                                                      // noise behind a good start: never a read outside, always an end
    for (int t = 0; t < 300; t++) {
        src.fail_after = -1;
        src.d = wav(1, 2, 24, 44100, audio, 60, 1, 50);
        for (int k = 0; k < 6; k++) { seed = seed * 1664525u + 1013904223u; src.d[12 + (seed >> 8) % 80] = static_cast<uint8_t>(seed >> 24); }
        CHECK(decode(*dec, src, info).size() <= 8000);
    }
}

TEST(import_mp3_gives_the_tone_without_the_encoders_silence) {
    auto dec = std::make_unique<sc::Mp3Decoder>();
    sc::ImportInfo info;
    MemSource src;
    src.d.assign(kMp3Clip, kMp3Clip + sizeof kMp3Clip);
    const std::vector<int16_t> y = decode(*dec, src, info, 500);
    CHECK_EQ(y.size(), 6615u);                                              // 0.15 s to the sample: a loop stays one
    CHECK(info.rate == 44100 && info.frames == 6615 && info.root == -1);
    double s = 0, c = 0, e = 0;
    for (size_t i = 1000; i < 5410; i++) {                                  // 100 periods
        const double p = 6.283185307179586 * 1000.0 * static_cast<double>(i) / 44100.0, v = y[i] / 32768.0;
        s += v * std::sin(p); c += v * std::cos(p); e += v * v;
    }
    const double amp = 2.0 * std::hypot(s, c) / 4410.0, rest = std::sqrt(std::max(0.0, 2.0 * e / 4410.0 - amp * amp));
    std::printf("    mp3: amplitude %.3f, phase %.3f, the rest %.4f; %zu bytes of decoder\n", amp, std::atan2(c, s), rest, sizeof(sc::Mp3Decoder));
    CHECK(std::fabs(amp - 0.334) < 0.005);
    CHECK(std::fabs(std::atan2(c, s)) < 0.02);                              // its first sample is the source's first
    CHECK(rest < 0.01);

    std::vector<uint8_t> tagged = {'I', 'D', '3', 3, 0, 0, 0, 0, 0x7F, 0x7F};   // a tag of 16 KB before it, one of 128 bytes after it
    tagged.insert(tagged.end(), 0x3FFF, 0xFF);
    tagged.insert(tagged.end(), src.d.begin(), src.d.end());
    tagged.insert(tagged.end(), {'T', 'A', 'G'});
    tagged.insert(tagged.end(), 125, 0);
    src.d = tagged;
    CHECK(decode(*dec, src, info, 500) == y);

    src.d.assign(20000, 0);                                                 // nothing in it, noise in it
    CHECK(!dec->open(src, info) && dec->error() == sc::ImportError::Format);
    uint32_t seed = 7;
    for (int t = 0; t < 200; t++) {                                         // a damaged file: an end, no read outside
        src.d.assign(kMp3Clip, kMp3Clip + sizeof kMp3Clip);
        for (int k = 0; k < 20; k++) { seed = seed * 1664525u + 1013904223u; src.d[(seed >> 8) % src.d.size()] = static_cast<uint8_t>(seed >> 24); }
        CHECK(decode(*dec, src, info, 500).size() < 100000);
    }
}

TEST(import_note_from_a_name) {
    CHECK_EQ(sc::note_from_name("pad_c4"), 60);
    CHECK_EQ(sc::note_from_name("bass_F#2"), 42);
    CHECK_EQ(sc::note_from_name("bass_fs2"), 42);
    CHECK_EQ(sc::note_from_name("lead_bb3"), 58);
    CHECK_EQ(sc::note_from_name("lead_b3"), 59);
    CHECK_EQ(sc::note_from_name("sub_a-1"), 9);
    for (const char *s : {"kick", "kick_01", "snare_dry", "hat_c", "x_c44", "x_c4 loud", "_", "", "a_g9"}) CHECK_EQ(sc::note_from_name(s), s == std::string("a_g9") ? 127 : -1);
}

TEST(import_running_peaks_follow_the_sound) {
    sc::RunningPeaks p;
    uint8_t out[sc::kSmpPeaks];
    std::vector<int16_t> x(200000);                                         // silence, then a louder and louder half
    for (size_t i = 100000; i < x.size(); i++) x[i] = static_cast<int16_t>((i - 100000) * 32767 / 100000);
    for (size_t i = 0; i < x.size(); i += 4096) p.add(&x[i], static_cast<uint32_t>(std::min<size_t>(4096, x.size() - i)));
    p.finish(out);
    CHECK(out[0] == 1 && out[20] == 0 && out[40] > 40 && out[40] < 90 && out[63] > 235);
    for (int b = 34; b < 64; b++) CHECK(out[b] >= out[b - 1]);
    p.reset();
    p.finish(out);
    CHECK(out[0] == 1 && out[63] == 0);
}
