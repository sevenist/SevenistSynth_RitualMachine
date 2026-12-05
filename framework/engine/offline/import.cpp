// The .wav decoder of the sample import, and the note in a file's name (import.h).
#include "engine/offline/import.h"
#include <cstdlib>
#include <cstring>
#include "engine/sampler/smp_format.h"

namespace sc {

bool WavDecoder::open(ByteSource &src, ImportInfo &info) {
    err_ = ImportError::None;
    info = {};
    left_ = 0;
    const auto fail = [this](ImportError e) { err_ = e; return false; };
    const uint32_t size = src.size();
    uint8_t h[60];
    if (size < 44) return fail(ImportError::Format);
    if (!src.read(0, 12, h)) return fail(ImportError::Read);
    if (std::memcmp(h, "RIFF", 4) != 0 || std::memcmp(h + 8, "WAVE", 4) != 0) return fail(ImportError::Format);
    uint32_t tag = 0, bits = 0, data = 0, data_bytes = 0;
    for (uint32_t pos = 12; size - pos >= 8;) {                             // every chunk: 'smpl' often comes after the audio
        if (!src.read(pos, 8, h)) return fail(ImportError::Read);
        const uint32_t bytes = get32(h + 4), body = pos + 8;
        const uint32_t avail = bytes < size - body ? bytes : size - body;   // (a cut file, or a length nobody filled in: what is there)
        if (!std::memcmp(h, "fmt ", 4) && avail >= 16) {
            if (!src.read(body, avail < 26 ? 16 : 26, h)) return fail(ImportError::Read);
            tag = get16(h);
            ch_ = get16(h + 2);
            info.rate = get32(h + 4);
            bits = get16(h + 14);
            if (tag == 0xFFFE && avail >= 26) tag = get16(h + 24);          // WAVE_FORMAT_EXTENSIBLE: the sub-format
        } else if (!std::memcmp(h, "data", 4) && !data) {
            data = body;
            data_bytes = avail;
        } else if (!std::memcmp(h, "smpl", 4) && avail >= 36) {
            const bool loop = avail >= 60;
            if (!src.read(body, loop ? 60 : 36, h)) return fail(ImportError::Read);
            const uint32_t unity = get32(h + 12);
            if (unity >= 1 && unity <= 127) info.root = static_cast<int>(unity);
            if (loop && get32(h + 28) >= 1) { info.loop_start = get32(h + 44); info.loop_end = get32(h + 48) + 1; }
        }
        if (bytes >= size - body) break;                                    // the last chunk
        pos = body + bytes + (bytes & 1u);
        if (pos >= size) break;
    }
    bytes_ = bits / 8;
    float_ = tag == 3;
    if (!data || ch_ < 1 || ch_ > 8 || !info.rate || (bits != 8 && bits != 16 && bits != 24 && bits != 32)) return fail(ImportError::Format);
    if (tag != 1 && !(float_ && bits == 32)) return fail(ImportError::Format);   // (compressed: ADPCM, A-law ...)
    pos_ = data;
    left_ = info.frames = data_bytes / (bytes_ * ch_);
    if (!left_) return fail(ImportError::Format);
    if (info.loop_end <= info.loop_start + 1 || info.loop_end > info.frames) info.loop_start = info.loop_end = 0;
    return true;
}

uint32_t WavDecoder::decode(ByteSource &src, q15 *out, uint32_t max) {
    const uint32_t fb = bytes_ * ch_;
    uint32_t n = kRaw / fb;
    if (n > max) n = max;
    if (n > left_) n = left_;
    if (!n) return 0;
    if (!src.read(pos_, n * fb, raw_)) { err_ = ImportError::Read; return 0; }
    pos_ += n * fb;
    left_ -= n;
    const uint8_t *p = raw_;
    if (float_) {
        const float g = 32767.0f / static_cast<float>(ch_);
        for (uint32_t i = 0; i < n; i++) {
            float a = 0.0f;
            for (uint32_t c = 0; c < ch_; c++, p += 4) { float f; std::memcpy(&f, p, 4); a += f; }
            a *= g;
            if (!(a == a)) a = 0.0f;                                        // (a file can hold a NaN)
            out[i] = static_cast<q15>(a >= 32767.0f ? 32767 : a <= -32768.0f ? -32768 : static_cast<int>(a < 0.0f ? a - 0.5f : a + 0.5f));
        }
        return n;
    }
    const int64_t half = static_cast<int64_t>(ch_) * 32768;                 // integers: the sum of 32-bit samples, divided once, rounded
    const int64_t div = 2 * half;
    for (uint32_t i = 0; i < n; i++) {
        int64_t a = 0;
        for (uint32_t c = 0; c < ch_; c++, p += bytes_) {
            uint32_t v;                                                     // the sample in the top bits of a 32-bit word
            switch (bytes_) {
                case 1:  v = static_cast<uint32_t>(p[0] ^ 0x80) << 24; break;   // (8 bits are unsigned in a .wav)
                case 2:  v = get16(p) << 16; break;
                case 3:  v = (static_cast<uint32_t>(p[0]) << 8) | (static_cast<uint32_t>(p[1]) << 16) | (static_cast<uint32_t>(p[2]) << 24); break;
                default: v = get32(p); break;
            }
            a += static_cast<int32_t>(v);
        }
        a = (a >= 0 ? a + half : a - half) / div;
        out[i] = static_cast<q15>(a > 32767 ? 32767 : a < -32768 ? -32768 : a);
    }
    return n;
}

int note_from_name(const char *stem) {
    const char *us = std::strrchr(stem, '_');
    if (!us) return -1;
    static const signed char base[7] = {9, 11, 0, 2, 4, 5, 7};              // a b c d e f g
    const char *p = us + 1;
    const char l = static_cast<char>(*p | 0x20);
    if (l < 'a' || l > 'g') return -1;
    int semi = base[l - 'a'];
    p++;
    if (*p == '#' || *p == 's' || *p == 'S') { semi++; p++; }
    else if ((*p == 'b' || *p == 'B') && ((p[1] >= '0' && p[1] <= '9') || p[1] == '-')) { semi--; p++; }
    if (!((*p >= '0' && *p <= '9') || (*p == '-' && p[1] >= '0' && p[1] <= '9'))) return -1;
    char *end = nullptr;
    const long oct = std::strtol(p, &end, 10);
    if (*end || oct < -1 || oct > 9) return -1;
    const long midi = 12 * (oct + 1) + semi;
    return midi >= 0 && midi <= 127 ? static_cast<int>(midi) : -1;
}

}  // namespace sc
