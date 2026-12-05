#pragma once
// Audio files into mono q15, a piece at a time (the sample import: an app's card job reads a .wav / .mp3 from the card and writes the
// .smp the engine streams, engine/sampler/smp_format.h). Nothing the size of the file is in memory: a decoder asks a ByteSource for the
// bytes it needs and hands out frames until the end. All channels are mixed to one. The desktop's converter (host/sample_convert.h)
// reads a whole file at once and gives the same sound.
#include <cstdint>
#include "engine/dsp/q.h"

namespace sc {

// The file: `n` bytes at `pos` into dst. False when they cannot be read. (Requests are small and mostly in order; an implementation
// that reads a card keeps one block.)
struct ByteSource {
    virtual ~ByteSource() = default;
    virtual uint32_t size() = 0;
    virtual bool read(uint32_t pos, uint32_t n, uint8_t *dst) = 0;
};

struct ImportInfo {
    uint32_t rate = 0;
    uint32_t frames = 0;                        // 0: known at the end only
    int root = -1;                              // MIDI note, -1: the file does not say
    uint32_t loop_start = 0, loop_end = 0;      // loop_end exclusive; loop_end <= loop_start + 1: none
};

enum class ImportError : uint8_t { None, Read, Format };   // Read: the source failed; Format: not a file this decoder reads

// One file: open(), then decode() until it returns 0.
class ImportDecoder {
public:
    virtual ~ImportDecoder() = default;
    virtual bool open(ByteSource &src, ImportInfo &info) = 0;
    // The next frames into out, at most `max` (>= 1). 0: the end, or error(). One call reads and decodes little (a few KB).
    virtual uint32_t decode(ByteSource &src, q15 *out, uint32_t max) = 0;
    ImportError error() const { return err_; }
protected:
    ImportError err_ = ImportError::None;
};

// PCM of 8, 16, 24, 32 bits, 32-bit float; 1 to 8 channels; the root note and the first loop of its 'smpl' chunk.
class WavDecoder : public ImportDecoder {
public:
    bool open(ByteSource &src, ImportInfo &info) override;
    uint32_t decode(ByteSource &src, q15 *out, uint32_t max) override;
private:
    static constexpr uint32_t kRaw = 4096;
    uint32_t pos_ = 0, left_ = 0;               // the next frame's place in the file, the frames that are left
    uint32_t ch_ = 0, bytes_ = 0;               // channels, bytes per sample
    bool float_ = false;
    uint8_t raw_[kRaw];
};

// MPEG 1 / 2 / 2.5 layer 3, any bit rate (minimp3). The silence its encoder added (the Xing / LAME header says how much) is cut, so a
// loop stays one. 45 KB: the decoder's state and working memory, its input and one decoded frame.
class Mp3Decoder : public ImportDecoder {
public:
    bool open(ByteSource &src, ImportInfo &info) override;
    uint32_t decode(ByteSource &src, q15 *out, uint32_t max) override;
private:
    static constexpr uint32_t kBuf = 16384;     // 10 frames of the largest kind: what finding the first one looks at
    bool fill(ByteSource &src);                 // tops the input up when it runs low
    bool frame(ByteSource &src);                // decodes the next frame into pcm_; false: the end, or error()
    uint32_t pos_ = 0, end_ = 0;                // the next byte to read, where the audio ends
    uint32_t have_ = 0, at_ = 0;                // bytes in buf_, the next one to decode
    uint32_t pcm_n_ = 0, pcm_at_ = 0;           // frames in pcm_ (mixed), handed out so far
    uint32_t skip_ = 0, left_ = 0xFFFFFFFFu;    // frames still to drop at the start, to hand out at most
    alignas(8) uint8_t dec_[6672];              // mp3dec_t and mp3dec_scratch_t (import_mp3.cpp checks the sizes)
    alignas(8) uint8_t work_[16656];
    uint8_t buf_[kBuf];
    q15 pcm_[2 * 1152];
};

// The root note a file name ends in: "pad_c4", "bass_F#2", "lead_bb3", "sub_a-1" (C4 = 60; s = sharp too). -1: none.
int note_from_name(const char *stem);

}  // namespace sc
