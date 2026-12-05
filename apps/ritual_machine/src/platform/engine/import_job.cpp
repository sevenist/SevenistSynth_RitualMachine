#if defined(PLATFORM_SIM) || defined(ARDUINO_ARCH_ESP32)
// The card's import folder (engine_synth.h: engine_synth_import_*; ADR-056): .wav / .mp3 files put in import/ become library samples.
// The thread that owns the card does it, a small step per call, as for the recordings (capture_job.cpp) and the EDIT page's jobs
// (render_job.cpp), and it waits while one of those runs.
// The sources stay where they are. import/converted.txt lists those already converted, one line each: its path below import/, a tab,
// the library sample it became ("(not readable)": it gave none). The user may delete a line to have that file converted again.
//   look    reads the list, then walks import/ and counts the files it does not hold, with a hash of their names. No sound file is
//           opened and nothing is compared with the library. Lines whose file has gone are then dropped from the list.
//   run     converts the files the list does not hold, one by one: engine/offline/import.h decodes, <name>.smp.tmp is written, the
//           header last, then renamed into place; then its line goes into the list. Cut at any moment, the file is not in the list
//           yet and the next run starts it again.
// Names: import/Drums/Kicks/808.wav -> Drums/Kicks/808; a file directly in import/ -> Import/<name>. No library file is replaced: a name
// that is taken gets " 2", " 3" ... A library name is at most AUDIO_NAME_MAX - 1 characters with its folders: the folders get 30 (the
// innermost ones that fit), the name is cut to the rest.
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <new>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef ARDUINO_ARCH_ESP32
#include <esp_heap_caps.h>
#endif
#ifdef _WIN32
#include <direct.h>
#endif
#include "engine/offline/import.h"
#include "engine/sampler/running_peaks.h"
#include "engine/sampler/smp_format.h"
#include "core/audio.h"
#include "core/card_layout.h"
#include "platform/engine/engine_synth.h"

using namespace sc;

namespace {

#ifndef O_BINARY
#define O_BINARY 0
#endif
#ifdef _WIN32
int make_dir(const char *p) { return _mkdir(p); }
#else
int make_dir(const char *p) { return mkdir(p, 0777); }
#endif

constexpr int kDepth = 5;                                                 // import/ and four folders below each other
constexpr int kPath = 320;
constexpr int kEntriesPerStep = 16;                                       // directory entries a step looks at (~0.4 ms each on the board)
constexpr uint32_t kInBytes = 4096;                                       // the source is read in aligned blocks of this ...
constexpr uint32_t kOutFrames = 4096;                                     // ... and the new file written 8 KB at a time
constexpr uint32_t kMaxSeconds = 300;                                     // longer files are cut, as by the desktop's converter
constexpr int kDirChars = 30;                                             // of a library name: its folders
constexpr int kLine = kPath + AUDIO_NAME_MAX + 8;                         // a line of the list (a longer one is cut)
const char kLoose[] = "Import", kUnreadable[] = "(not readable)";
const char kListHead[] = "# The files of this folder already converted into samples, and the sample each became.\n"
                         "# Delete a line to have its file converted again.\n";

// Memory of a run. In PSRAM on the board; what the card reads into and writes from in internal RAM its DMA can reach (with a buffer in
// PSRAM the driver goes sector by sector), or in PSRAM when there is none left.
void *mem_new(size_t bytes) {
#ifdef ARDUINO_ARCH_ESP32
    return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    return ::operator new(bytes, std::nothrow);
#endif
}
void *io_new(size_t bytes) {
#ifdef ARDUINO_ARCH_ESP32
    void *m = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
    return m ? m : mem_new(bytes);
#else
    return mem_new(bytes);
#endif
}
void mem_free(void *m) {
    if (!m) return;
#ifdef ARDUINO_ARCH_ESP32
    heap_caps_free(m);
#else
    ::operator delete(m);
#endif
}

bool is_dir(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISDIR(st.st_mode); }
bool exists(const char *p) { struct stat st; return stat(p, &st) == 0; }

char low(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
bool same_name(const char *a, const char *b) {
    while (*a && low(*a) == low(*b)) { a++; b++; }
    return !*a && !*b;
}
// 1: a .wav, 2: a .mp3, 0: something else
int kind_of(const char *name) {
    const char *dot = std::strrchr(name, '.');
    if (!dot || dot == name) return 0;
    return same_name(dot, ".wav") ? 1 : same_name(dot, ".mp3") ? 2 : 0;
}

// The folders that lead to the file `path`, from character `from` on (what is before exists).
void make_parents(char *path, size_t from) {
    for (char *p = path + from; *p; p++) {
        if (*p != '/') continue;
        *p = 0;
        if (!is_dir(path)) make_dir(path);
        *p = '/';
    }
}

// Walks import/ depth first, a few entries per call.
struct Walker {
    enum Result { File, More, End };
    DIR *dir[kDepth] = {};
    int len[kDepth] = {};                                                 // where path ends without the entry
    int depth = -1;
    char path[kPath];
    int rel = 0;                                                          // path + rel: below import/

    void close() { while (depth >= 0) { closedir(dir[depth]); dir[depth] = nullptr; depth--; } }
    bool push(int at) {
        DIR *d = opendir(path);
        if (!d) return false;
        depth++;
        dir[depth] = d;
        len[depth] = at;
        return true;
    }
    bool begin(const char *root) {
        close();
        rel = std::snprintf(path, sizeof path, "%s/%s", root, STORAGE_DIR_IMPORT) + 1;
        return rel < kPath / 2 && push(rel - 1);
    }
    const char *rel_path() const { return path + rel; }
    Result next() {
        for (int k = 0; k < kEntriesPerStep; k++) {
            if (depth < 0) return End;
            const dirent *e = readdir(dir[depth]);
            path[len[depth]] = 0;
            if (!e) {
                closedir(dir[depth]);
                dir[depth] = nullptr;
                depth--;
                continue;
            }
            if (e->d_name[0] == '.') continue;                            // (., .., and what a Mac leaves next to every file)
            const int n = std::snprintf(path + len[depth], static_cast<size_t>(kPath - len[depth]), "/%s", e->d_name);
            if (n >= kPath - len[depth]) { path[len[depth]] = 0; continue; }
#ifdef _WIN32
            const bool sub = is_dir(path);
#else
            const bool sub = e->d_type == DT_DIR;
#endif
            if (sub) {
                if (depth + 1 < kDepth) push(len[depth] + n);
                continue;
            }
            if (kind_of(e->d_name)) return File;
        }
        return depth < 0 ? End : More;
    }
};

// The source file, read through one aligned block.
struct FileSource : ByteSource {
    int fd = -1;
    uint32_t bytes = 0, at = 0xFFFFFFFFu, have = 0;
    uint8_t *block = nullptr;
    uint32_t size() override { return bytes; }
    bool read(uint32_t pos, uint32_t n, uint8_t *dst) override {
        if (fd < 0 || pos > bytes || n > bytes - pos) return false;
        while (n) {
            const uint32_t b = pos - pos % kInBytes;
            if (b != at) {
                at = 0xFFFFFFFFu;
                have = bytes - b < kInBytes ? bytes - b : kInBytes;
                if (lseek(fd, static_cast<off_t>(b), SEEK_SET) != static_cast<off_t>(b) || ::read(fd, block, have) != static_cast<int>(have)) return false;
                at = b;
            }
            uint32_t k = have - (pos - b);
            if (k > n) k = n;
            std::memcpy(dst, block + (pos - b), k);
            pos += k; dst += k; n -= k;
        }
        return true;
    }
    void close() { if (fd >= 0) ::close(fd); fd = -1; at = 0xFFFFFFFFu; }
};

// A path of the list: an FNV-1a hash of it, the case ignored (the card's FAT ignores it too).
uint64_t key_of(const char *s, size_t n) {
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++) h = (h ^ static_cast<uint8_t>(low(s[i]))) * 1099511628211ull;
    return h;
}

struct Job {
    enum Phase { Begin, Load, Walk, Compact };
    Phase phase = Begin;
    Walker walk;
    // the list (import/converted.txt): the hash of each line's path, sorted, and whether the walk met that file
    uint64_t *key = nullptr;
    uint8_t *seen = nullptr;
    int n_keys = 0, cap_keys = 0;
    int list_in = -1, list_out = -1;                                      // the list read (loading, compacting), the list rewritten
    bool list_ok = true;                                                  // the rewrite was written whole
    char line[kLine];                                                     // the line being read
    int line_len = 0;
    char list[kPath], list_tmp[kPath + 8];
    // the run
    FileSource src;                                                       // (its block also reads the list)
    int out = -1;                                                         // the file being written, -1: none (the next one is looked for)
    q15 *buf = nullptr;
    uint32_t fill = 0, frames = 0, limit = 0;                             // in buf, in the whole file, the 5 minutes
    int kind = 0;
    void *dec_mem[2] = {};                                                // the decoders, made when the first file of their kind comes
    ImportDecoder *dec = nullptr;
    ImportInfo info;
    RunningPeaks peaks;
    char name[AUDIO_NAME_MAX];                                            // the library name
    char dst[kPath], tmp[kPath];
};

Job *g_job = nullptr;                                                     // the UI makes it, the card thread has it while the state is LOOKING or RUNNING
std::atomic<int> g_state{IMPORT_IDLE};
std::atomic<bool> g_stop{false}, g_cancel{false};
std::atomic<int> g_found{0}, g_done{0}, g_failed{0}, g_why{IMPORT_OK};
std::atomic<uint32_t> g_hash{0};
char g_folder[AUDIO_NAME_MAX] = "";                                       // the library folder of the run's files, "" = several; read when DONE

void close_files(Job &j) {
    j.src.close();
    if (j.out >= 0) { ::close(j.out); j.out = -1; unlink(j.tmp); }
    if (j.list_in >= 0) { ::close(j.list_in); j.list_in = -1; }
    if (j.list_out >= 0) { ::close(j.list_out); j.list_out = -1; unlink(j.list_tmp); }
}

void job_free(Job *j) {
    if (!j) return;
    close_files(*j);
    j->walk.close();
    mem_free(j->src.block);
    mem_free(j->buf);
    mem_free(j->key);
    mem_free(j->seen);
    for (void *m : j->dec_mem) mem_free(m);                               // (the decoders own nothing)
    j->~Job();
    mem_free(j);
}

Job *job_new() {
    void *m = mem_new(sizeof(Job));
    return m ? new (m) Job : nullptr;
}

void end(int why) {
    job_free(g_job);
    g_job = nullptr;
    g_why.store(why);
    g_state.store(IMPORT_DONE);
}

bool write_all(int fd, const void *p, uint32_t bytes) { return ::write(fd, p, bytes) == static_cast<int>(bytes); }

/* ---------------- the list ---------------- */

size_t path_len(const Job &j) {
    const void *t = std::memchr(j.line, '\t', static_cast<size_t>(j.line_len));
    return t ? static_cast<size_t>(static_cast<const char *>(t) - j.line) : static_cast<size_t>(j.line_len);
}
bool is_entry(const Job &j) { return j.line_len && j.line[0] != '#' && path_len(j); }
int find(const Job &j, uint64_t k) {
    const uint64_t *p = std::lower_bound(j.key, j.key + j.n_keys, k);
    return p != j.key + j.n_keys && *p == k ? static_cast<int>(p - j.key) : -1;
}

void load_line(Job &j) { if (is_entry(j) && j.n_keys < j.cap_keys) j.key[j.n_keys++] = key_of(j.line, path_len(j)); }

// Rewriting: a comment stays, a line whose file the walk met stays, the others go.
void compact_line(Job &j) {
    if (!j.line_len || !j.list_ok) return;
    if (is_entry(j)) {
        const int i = find(j, key_of(j.line, path_len(j)));
        if (i < 0 || !j.seen[i]) return;
    }
    j.line[j.line_len] = '\n';
    j.list_ok = write_all(j.list_out, j.line, static_cast<uint32_t>(j.line_len) + 1);
}

// A piece of the list read, each whole line given to `take`. True at its end (list_in closed).
bool read_list(Job &j, void (*take)(Job &)) {
    const int r = static_cast<int>(::read(j.list_in, j.src.block, kInBytes));
    for (int i = 0; i < r; i++) {
        const char c = static_cast<char>(j.src.block[i]);
        if (c == '\n') { take(j); j.line_len = 0; }
        else if (c != '\r' && j.line_len < kLine - 1) j.line[j.line_len++] = c;
    }
    if (r > 0) return false;
    if (j.line_len) take(j);                                              // (the last line without its end)
    j.line_len = 0;
    ::close(j.list_in);
    j.list_in = -1;
    return true;
}

// The first step: import/ opened, the list opened and its memory taken. False: the run ended.
bool begin_job(Job &j) {
    const char *root = engine_synth_card_root();
    if (!j.walk.begin(root)) { end(IMPORT_OK); return false; }           // (no import folder: nothing in it)
    std::snprintf(j.list, sizeof j.list, "%s/%s", root, IMPORT_LIST_FILE);
    std::snprintf(j.list_tmp, sizeof j.list_tmp, "%s.tmp", j.list);
    if (exists(j.list_tmp)) {                                             // a rewrite was cut: whole when the old list is gone already
        if (exists(j.list)) unlink(j.list_tmp); else std::rename(j.list_tmp, j.list);
    }
    j.phase = Job::Walk;
    j.list_in = ::open(j.list, O_RDONLY | O_BINARY);
    if (j.list_in < 0) return true;
    const off_t size = lseek(j.list_in, 0, SEEK_END);
    lseek(j.list_in, 0, SEEK_SET);
    j.cap_keys = size > 0 ? static_cast<int>(size / 6) + 1 : 0;          // (a line holds "a.wav" and its end at least)
    if (!j.cap_keys) { ::close(j.list_in); j.list_in = -1; return true; }
    j.key = static_cast<uint64_t *>(mem_new(sizeof(uint64_t) * static_cast<size_t>(j.cap_keys)));
    j.seen = static_cast<uint8_t *>(mem_new(static_cast<size_t>(j.cap_keys)));
    if (!j.key || !j.seen) { end(IMPORT_MEMORY); return false; }
    j.phase = Job::Load;
    return true;
}

bool load_step(Job &j) {
    if (!read_list(j, load_line)) return true;
    std::sort(j.key, j.key + j.n_keys);
    j.n_keys = static_cast<int>(std::unique(j.key, j.key + j.n_keys) - j.key);
    std::memset(j.seen, 0, static_cast<size_t>(j.cap_keys));
    j.phase = Job::Walk;
    return true;
}

// The walk is over: when some lines name files that have gone, the list is rewritten without them.
bool end_look(Job &j) {
    bool stale = false;
    for (int i = 0; i < j.n_keys && !stale; i++) stale = !j.seen[i];
    if (stale) {
        j.list_in = ::open(j.list, O_RDONLY | O_BINARY);
        j.list_out = j.list_in >= 0 ? ::open(j.list_tmp, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0666) : -1;
        if (j.list_out >= 0) { j.list_ok = true; j.phase = Job::Compact; return true; }
    }
    end(IMPORT_OK);                                                       // (a list that cannot be rewritten stays as it is)
    return false;
}

bool compact_step(Job &j) {
    if (!read_list(j, compact_line)) return true;
    const bool written = ::close(j.list_out) == 0 && j.list_ok;
    j.list_out = -1;
    if (!written) unlink(j.list_tmp);
    else if (unlink(j.list) == 0) std::rename(j.list_tmp, j.list);        // (cut between the two: begin_job finishes it)
    end(IMPORT_OK);
    return false;
}

// The walker's file into the list, with the sample it became. False: the card cannot be written.
bool list_add(Job &j, const char *sample) {
    const bool fresh = !exists(j.list);
    const int fd = ::open(j.list, O_WRONLY | O_CREAT | O_APPEND | O_BINARY, 0666);
    if (fd < 0) return false;
    char t[kLine + 8];
    const int n = std::snprintf(t, sizeof t, "%s\t%s\n", j.walk.rel_path(), sample);
    bool ok = (!fresh || write_all(fd, kListHead, sizeof kListHead - 1)) && n > 0 && n < static_cast<int>(sizeof t) &&
              write_all(fd, t, static_cast<uint32_t>(n));
    ok = ::close(fd) == 0 && ok;
    return ok;
}

/* ---------------- a file converted ---------------- */

// Part of a library name: what a name must not hold replaced ('~' marks a version, the screen's font has no accents), the spaces and
// dots at its end gone. At most `max` characters. Returns the length.
int clean(const char *s, int n, char *out, int max) {
    int k = 0;
    for (int i = 0; i < n && k < max; i++) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c >= 0x80 && c < 0xC0) continue;                              // (the rest of a UTF-8 character: one '_' for it)
        if (c == ' ' && !k) continue;
        out[k++] = c >= 0xC0 ? '_' : c < 0x20 || c == '~' ? '-' : static_cast<char>(c);
    }
    while (k && (out[k - 1] == ' ' || out[k - 1] == '.')) k--;
    out[k] = 0;
    return k;
}

// The library name of import/<rel>, free on the card: j.name, j.dst, j.tmp.
bool choose_name(Job &j, const char *rel) {
    char dir[kDirChars + 1] = "", part[kDirChars + 1], stem[AUDIO_NAME_MAX];
    const char *file = std::strrchr(rel, '/');
    for (const char *e = file; e && e > rel;) {                           // the folders from the inside out, while they fit
        const char *s = e;
        while (s > rel && s[-1] != '/') s--;
        const int n = clean(s, static_cast<int>(e - s), part, kDirChars), have = static_cast<int>(std::strlen(dir));
        if (n && have + (have ? 1 : 0) + n > kDirChars) break;
        if (n) {
            char t[2 * kDirChars + 2];
            std::snprintf(t, sizeof t, "%s%s%s", part, have ? "/" : "", dir);
            std::memcpy(dir, t, sizeof dir);
            dir[kDirChars] = 0;
        }
        e = s > rel ? s - 1 : rel;
    }
    if (!dir[0]) std::snprintf(dir, sizeof dir, "%s", kLoose);
    file = file ? file + 1 : rel;
    const int room = AUDIO_NAME_MAX - 1 - static_cast<int>(std::strlen(dir)) - 1;
    if (!clean(file, static_cast<int>(std::strrchr(file, '.') - file), stem, room)) std::snprintf(stem, sizeof stem, "sample");
    const char *root = engine_synth_card_root();
    for (int k = 1; k < 1000; k++) {
        char num[8] = "";
        if (k > 1) std::snprintf(num, sizeof num, " %d", k);
        std::snprintf(j.name, sizeof j.name, "%s/%.*s%s", dir, room - static_cast<int>(std::strlen(num)), stem, num);
        const int n = std::snprintf(j.dst, sizeof j.dst, "%s/%s/%s.smp", root, STORAGE_DIR_SAMPLES, j.name);
        if (n + 5 >= kPath) return false;
        if (exists(j.dst)) continue;
        std::snprintf(j.tmp, sizeof j.tmp, "%s.tmp", j.dst);
        make_parents(j.tmp, std::strlen(root) + 1);
        return true;
    }
    return false;
}

// A file that gives no sample: in the list as such, the run goes on. When even that cannot be written the card is the trouble: the run ends.
bool give_up_file(Job &j) {
    close_files(j);
    if (!list_add(j, kUnreadable)) { end(IMPORT_CARD); return false; }
    g_failed.fetch_add(1);
    return true;
}

// The decoder of the file's kind. False: no memory.
bool take_decoder(Job &j) {
    void *&m = j.dec_mem[j.kind - 1];
    if (!m) m = mem_new(j.kind == 1 ? sizeof(WavDecoder) : sizeof(Mp3Decoder));
    if (!m) return false;
    if (j.kind == 1) j.dec = new (m) WavDecoder; else j.dec = new (m) Mp3Decoder;
    return true;
}

// The walker found a file: opened, its header read, the new file begun. False: the run ended.
bool begin_file(Job &j) {
    j.kind = kind_of(j.walk.path);
    if (!take_decoder(j)) { end(IMPORT_MEMORY); return false; }
    j.src.fd = ::open(j.walk.path, O_RDONLY | O_BINARY);
    const off_t size = j.src.fd >= 0 ? lseek(j.src.fd, 0, SEEK_END) : -1;
    j.src.bytes = size > 0 ? static_cast<uint32_t>(size) : 0;
    if (!j.dec->open(j.src, j.info)) return give_up_file(j);
    if (!choose_name(j, j.walk.rel_path())) return give_up_file(j);
    j.out = ::open(j.tmp, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0666);
    std::memset(j.buf, 0, kSmpBlockBytes);                                // the header is written last: a zero block holds its place
    if (j.out < 0 || !write_all(j.out, j.buf, kSmpBlockBytes)) { end(IMPORT_CARD); return false; }
    j.fill = j.frames = 0;
    j.limit = j.info.rate < 0xFFFFFFFFu / kMaxSeconds / 2 ? j.info.rate * kMaxSeconds : 0x7FFFFFFFu;
    j.peaks.reset();
    return true;
}

bool flush(Job &j) {
    if (!j.fill) return true;
    if (!write_all(j.out, j.buf, 2 * j.fill)) return false;
    j.peaks.add(j.buf, j.fill);
    j.frames += j.fill;
    j.fill = 0;
    return true;
}

// The last frames, the padding of the last block, the header; the file in its place, its source in the list. False: the run ended.
bool finish_file(Job &j) {
    if (!flush(j)) { end(IMPORT_CARD); return false; }
    if (!j.frames) return give_up_file(j);
    SmpHeader h;
    h.sample_rate = j.info.rate;
    h.frames = j.frames;
    int root = j.info.root;
    if (root < 0) {                                                       // the file does not say: its name may (pad_c4)
        const char *file = std::strrchr(j.walk.path, '/') + 1;
        char stem[64];
        const char *dot = std::strrchr(file, '.');
        const int n = static_cast<int>(dot - file), cut = n > 63 ? n - 63 : 0;
        std::snprintf(stem, sizeof stem, "%.*s", n - cut, file + cut);
        root = note_from_name(stem);
    }
    h.root_note = static_cast<uint16_t>(root < 0 ? 60 : root);
    if (j.info.loop_end > j.info.loop_start + 1 && j.info.loop_end <= j.frames) {
        h.loop_start = j.info.loop_start; h.loop_end = j.info.loop_end; h.loop_mode = SMP_LOOP_FWD;
    }
    j.peaks.finish(h.peaks);
    const uint32_t tail = h.blocks() * kSmpBlockFrames - h.frames;
    std::memset(j.buf, 0, kSmpBlockBytes);
    bool ok = !tail || write_all(j.out, j.buf, 2 * tail);
    smp_write_header(reinterpret_cast<uint8_t *>(j.buf), h);
    ok = ok && lseek(j.out, 0, SEEK_SET) == 0 && write_all(j.out, j.buf, kSmpBlockBytes);
    j.src.close();
    ok = ::close(j.out) == 0 && ok;
    j.out = -1;
    ok = ok && std::rename(j.tmp, j.dst) == 0;
    if (!ok) unlink(j.tmp);
    if (!ok || !list_add(j, j.name)) { end(IMPORT_CARD); return false; }
    char dir[AUDIO_NAME_MAX];                                             // where the samples went, as long as it is one folder
    std::snprintf(dir, sizeof dir, "%.*s", static_cast<int>(std::strrchr(j.name, '/') - j.name), j.name);
    if (!g_done.load()) std::memcpy(g_folder, dir, sizeof g_folder);
    else if (std::strcmp(g_folder, dir) != 0) g_folder[0] = 0;
    g_done.fetch_add(1);
    return true;
}

// The walker's file is in the list (and is marked as met). (A `find` per file: the list is in memory.)
bool listed(Job &j) {
    const char *rel = j.walk.rel_path();
    const int i = find(j, key_of(rel, std::strlen(rel)));
    if (i >= 0) j.seen[i] = 1;
    return i >= 0;
}

bool look_step(Job &j) {
    switch (j.walk.next()) {
        case Walker::More: return true;
        case Walker::File: {
            if (listed(j)) return true;
            uint32_t h = g_hash.load();
            for (const char *p = j.walk.rel_path(); *p; p++) h = (h ^ static_cast<uint8_t>(*p)) * 16777619u;
            g_hash.store((h ^ '/') * 16777619u);
            g_found.fetch_add(1);
            return true;
        }
        default: return end_look(j);
    }
}

bool run_step(Job &j) {
    if (j.out < 0) {                                                      // between two files
        if (g_stop.load()) { end(IMPORT_STOPPED); return false; }
        switch (j.walk.next()) {
            case Walker::More: return true;
            case Walker::File: return listed(j) || begin_file(j);
            default: end(IMPORT_OK); return false;
        }
    }
    uint32_t want = kOutFrames - j.fill;                                  // one piece a call: the caller decides how many between the streams' reads
    if (want > j.limit - j.frames - j.fill) want = j.limit - j.frames - j.fill;
    const uint32_t n = want ? j.dec->decode(j.src, j.buf + j.fill, want) : 0;
    j.fill += n;
    if (!n) return j.dec->error() == ImportError::None ? finish_file(j) : give_up_file(j);
    if (j.fill == kOutFrames && !flush(j)) { end(IMPORT_CARD); return false; }
    return true;
}

bool start(int state) {
    if (g_state.load() != IMPORT_IDLE) return false;
    Job *j = job_new();
    if (!j) return false;
    j->src.block = static_cast<uint8_t *>(io_new(kInBytes));
    if (state == IMPORT_RUNNING) j->buf = static_cast<q15 *>(io_new(2 * kOutFrames));
    if (!j->src.block || (state == IMPORT_RUNNING && !j->buf)) { job_free(j); return false; }
    if (state == IMPORT_RUNNING) {
        g_done.store(0);
        g_failed.store(0);
        g_folder[0] = 0;
    } else {
        g_found.store(0);
        g_hash.store(2166136261u);
    }
    g_stop.store(false);
    g_cancel.store(false);
    g_why.store(IMPORT_OK);
    g_job = j;
    g_state.store(state);
    return true;
}

}  // namespace

extern "C" {

bool engine_synth_import_look(void) { return start(IMPORT_LOOKING); }
bool engine_synth_import_start(void) { return start(IMPORT_RUNNING); }
void engine_synth_import_stop(void) { g_stop.store(true); }
void engine_synth_import_cancel(void) { g_cancel.store(true); }

int engine_synth_import_poll(audio_import_t *out) {
    const int s = g_state.load();
    if (out) {
        out->found = g_found.load();
        out->hash = g_hash.load();
        out->done = g_done.load();
        out->failed = g_failed.load();
        out->why = g_why.load();
        std::snprintf(out->folder, sizeof out->folder, "%s", s == IMPORT_DONE ? g_folder : "");
    }
    return s;
}

void engine_synth_import_done(void) { if (g_state.load() == IMPORT_DONE) g_state.store(IMPORT_IDLE); }

void engine_synth_import_abort(void) {
    const int s = g_state.load();
    if (s != IMPORT_LOOKING && s != IMPORT_RUNNING) return;
    job_free(g_job);
    g_job = nullptr;
    g_state.store(IMPORT_IDLE);
}

bool engine_synth_import_step(void) {
    const int s = g_state.load();
    if (s != IMPORT_LOOKING && s != IMPORT_RUNNING) return false;
    if (g_cancel.load()) { engine_synth_import_abort(); return false; }
    if (engine_synth_render_poll(nullptr) == RENDER_RUNNING || engine_synth_capture_poll(nullptr, nullptr) != CAPTURE_IDLE) return false;
    Job &j = *g_job;
    switch (j.phase) {
        case Job::Begin:   return begin_job(j);
        case Job::Load:    return load_step(j);
        case Job::Compact: return compact_step(j);
        default:           return s == IMPORT_LOOKING ? look_step(j) : run_step(j);
    }
}

}  // extern "C"
#endif  // PLATFORM_SIM || ARDUINO_ARCH_ESP32
