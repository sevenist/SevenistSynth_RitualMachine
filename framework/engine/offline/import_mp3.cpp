// The .mp3 decoder of the sample import (import.h), on minimp3 (minimp3.h in this folder: CC0, its changes are named there).
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>
#include "engine/offline/import.h"
#include "engine/sampler/smp_format.h"

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3                        // layer 3 only
#define MINIMP3_NO_SIMD                         // the same code on every platform
namespace sc {
namespace mp3 {
#include "engine/offline/minimp3.h"
}  // namespace mp3

namespace {
constexpr uint32_t kLow = 6144;                 // the input is topped up below this: more than two frames of any kind

// The Xing / Info header an encoder puts in place of the first frame's audio: how many frames follow, and (LAME's part) how many samples
// of silence it added before and after. False: an ordinary frame.
bool vbr_tag(const uint8_t *f, uint32_t bytes, uint32_t &frames, uint32_t &delay, uint32_t &padding) {
    const bool mpeg1 = f[1] & 8, mono = (f[3] & 0xC0) == 0xC0;
    uint32_t at = 4 + ((f[1] & 1) ? 0 : 2) + (mpeg1 ? (mono ? 17 : 32) : (mono ? 9 : 17));   // the frame's header, its CRC, its side info
    frames = delay = padding = 0;
    if (at + 8 > bytes || (std::memcmp(f + at, "Xing", 4) != 0 && std::memcmp(f + at, "Info", 4) != 0)) return false;
    const uint8_t flags = f[at + 7];
    at += 8;
    if (flags & 1) {
        if (at + 4 > bytes) return true;
        frames = (static_cast<uint32_t>(f[at]) << 24) | (static_cast<uint32_t>(f[at + 1]) << 16) | (static_cast<uint32_t>(f[at + 2]) << 8) | f[at + 3];
        at += 4;
    }
    if (flags & 2) at += 4;
    if (flags & 4) at += 100;
    if (flags & 8) at += 4;
    if (at + 24 > bytes || !f[at]) return true;                             // no encoder's part
    delay = (static_cast<uint32_t>(f[at + 21]) << 4) | (f[at + 22] >> 4);
    padding = (static_cast<uint32_t>(f[at + 22] & 15) << 8) | f[at + 23];
    return true;
}
}  // namespace

bool Mp3Decoder::fill(ByteSource &src) {
    if (have_ - at_ >= kLow || pos_ >= end_) return true;
    std::memmove(buf_, buf_ + at_, have_ - at_);
    have_ -= at_;
    at_ = 0;
    uint32_t n = kBuf - have_;
    if (n > end_ - pos_) n = end_ - pos_;
    if (!src.read(pos_, n, buf_ + have_)) { err_ = ImportError::Read; return false; }
    pos_ += n;
    have_ += n;
    return true;
}

bool Mp3Decoder::open(ByteSource &src, ImportInfo &info) {
    static_assert(sizeof(mp3::mp3dec_t) <= sizeof dec_, "Mp3Decoder::dec_ is too small");
    static_assert(sizeof(mp3::mp3dec_scratch_t) <= sizeof work_, "Mp3Decoder::work_ is too small");
    err_ = ImportError::None;
    info = {};
    pos_ = have_ = at_ = pcm_n_ = pcm_at_ = skip_ = 0;
    left_ = 0xFFFFFFFFu;
    end_ = src.size();
    uint8_t h[10];
    if (end_ < 128) { err_ = ImportError::Format; return false; }
    if (!src.read(0, 10, h)) { err_ = ImportError::Read; return false; }
    if (!std::memcmp(h, "ID3", 3)) {                                        // the tags before the audio (a cover can be large): jumped over
        const uint32_t tag = 10 + ((h[5] & 16) ? 10 : 0) + ((h[6] & 0x7Fu) << 21 | (h[7] & 0x7Fu) << 14 | (h[8] & 0x7Fu) << 7 | (h[9] & 0x7Fu));
        pos_ = tag < end_ ? tag : end_;
    }
    if (end_ - pos_ >= 128) {                                               // ... and the one after it
        if (!src.read(end_ - 128, 3, h)) { err_ = ImportError::Read; return false; }
        if (!std::memcmp(h, "TAG", 3)) end_ -= 128;
    }
    mp3::mp3dec_t *d = new (dec_) mp3::mp3dec_t;
    mp3::mp3dec_init(d);
    // The first frame: what the file is, and whether it holds an encoder's header instead of audio. Looked at, not decoded.
    for (;;) {
        if (!fill(src)) return false;
        if (at_ >= have_) { err_ = ImportError::Format; return false; }
        int free_bytes = 0, bytes = 0;
        const int i = mp3::mp3d_find_frame(buf_ + at_, static_cast<int>(have_ - at_), &free_bytes, &bytes);
        at_ += static_cast<uint32_t>(i);
        if (!bytes) { if (i) continue; err_ = ImportError::Format; return false; }
        const uint8_t *f = buf_ + at_;
        if ((f[1] & 6) != 2) { err_ = ImportError::Format; return false; }  // (layer 1 or 2)
        info.rate = mp3::hdr_sample_rate_hz(f);
        uint32_t frames, delay, padding;
        if (vbr_tag(f, static_cast<uint32_t>(bytes), frames, delay, padding)) {
            const uint32_t per = mp3::hdr_frame_samples(f);
            at_ += static_cast<uint32_t>(bytes);                            // (no audio in it)
            if (delay || padding) skip_ = delay + 529;                      // 529: the decoder's own delay
            if (frames && frames < 0x7FFFFFFFu / per) {
                const uint32_t tail = padding > 529 ? padding - 529 : 0, all = frames * per;
                if (all > skip_ + tail) { left_ = all - skip_ - tail; info.frames = left_; }
            }
        }
        return true;
    }
}

bool Mp3Decoder::frame(ByteSource &src) {
    mp3::mp3dec_t *d = reinterpret_cast<mp3::mp3dec_t *>(dec_);
    mp3::mp3dec_scratch_t *work = reinterpret_cast<mp3::mp3dec_scratch_t *>(work_);
    for (;;) {
        if (!fill(src)) return false;
        if (at_ >= have_) return false;
        mp3::mp3dec_frame_info_t fi;
        std::memset(&fi, 0, sizeof fi);
        const int n = mp3::mp3dec_decode_frame(d, work, buf_ + at_, static_cast<int>(have_ - at_), pcm_, &fi);
        if (fi.frame_bytes <= 0) return false;                              // nothing more in what is left
        at_ += static_cast<uint32_t>(fi.frame_bytes);
        if (n <= 0) continue;                                               // skipped: not audio, or a frame whose data began before the file
        if (fi.channels == 2) for (int i = 0; i < n; i++) pcm_[i] = static_cast<q15>((pcm_[2 * i] + pcm_[2 * i + 1]) / 2);
        pcm_n_ = static_cast<uint32_t>(n);
        pcm_at_ = 0;
        return true;
    }
}

uint32_t Mp3Decoder::decode(ByteSource &src, q15 *out, uint32_t max) {
    while (left_) {
        if (pcm_at_ >= pcm_n_ && !frame(src)) return 0;
        uint32_t n = pcm_n_ - pcm_at_;
        if (skip_) {
            if (n > skip_) n = skip_;
            skip_ -= n;
            pcm_at_ += n;
            continue;
        }
        if (n > max) n = max;
        if (n > left_) n = left_;
        std::memcpy(out, pcm_ + pcm_at_, n * sizeof(q15));
        pcm_at_ += n;
        left_ -= n;
        return n;
    }
    return 0;
}

}  // namespace sc
