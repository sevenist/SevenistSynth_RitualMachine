// The audio output (hal/hal_audio_out.h): a task of its own on core 1 asks the app for sound and streams it to the
// I2S DAC. Pins are in board_pins.h. Whatever uses the controls and the screen runs on core 0 and never waits for this task.
// And the audio input (hal/hal_audio_in.h) on a board with PIN_I2S_DIN: the same I2S port both ways, read by the same task.
#if defined(ARDUINO_ARCH_ESP32)
#include <Arduino.h>
#include <driver/i2s_std.h>
#include <esp_heap_caps.h>
#include <soc/i2s_struct.h>
#include <math.h>
#include <string.h>
#include <atomic>
#include "hal/hal_audio_in.h"
#include "hal/hal_audio_out.h"
#include "hal/hal_mem.h"
#include "boards/esp32/board_esp32.h"
#include "boards/esp32/board_pins.h"

namespace {
// Dev output attenuation, in percent of full scale (build flag DEV_OUTPUT_GAIN_PCT, 0..100): the first prototype's output stage has a very low
// impedance and is loud on headphones. It is the last step before the DAC, so it applies to the app's sound and to the test tone alike.
#ifndef DEV_OUTPUT_GAIN_PCT
#define DEV_OUTPUT_GAIN_PCT 100
#endif
static_assert(DEV_OUTPUT_GAIN_PCT >= 0 && DEV_OUTPUT_GAIN_PCT <= 100, "DEV_OUTPUT_GAIN_PCT is a percentage, 0..100");
constexpr int32_t kOutGainQ15 = DEV_OUTPUT_GAIN_PCT * 32768 / 100;
constexpr int kFrames = 64;                        // frames per I2S write (an engine renders its own block size inside)
// I2S "send queue overflow" events: the DMA re-sent a buffer the task had not refilled (the audio task stalled). Always counted: the VU
// meter shows them (board_audio_stalls); the debug report counts its own since its last report.
volatile uint32_t g_stalls = 0;
#ifdef HWV1_DEBUG_AUDIO
volatile uint32_t g_dma_underruns = 0;
audio_report_fn g_report = nullptr;
#endif
bool IRAM_ATTR dma_underrun_cb(i2s_chan_handle_t, i2s_event_data_t *, void *) {
    g_stalls = g_stalls + 1;
#ifdef HWV1_DEBUG_AUDIO
    g_dma_underruns = g_dma_underruns + 1;
#endif
    return false;
}

i2s_chan_handle_t tx;
TaskHandle_t audio_task;
audio_render_fn g_render = nullptr;
int g_rate = 0;
// The built-in loudspeaker: its LM4871 plays one DAC channel, the left one (user, 2026-10-22), so its level scales that channel.
// Off is gain 0 and the amplifier shut down (board_speaker_on). A board whose speaker shares its channel with other outputs
// (HW_SPK_OWN_CHANNEL 0) keeps the gain at full: the speaker is only on or off there.
#ifndef HW_SPK_OWN_CHANNEL
#define HW_SPK_OWN_CHANNEL 1
#endif
#ifndef HW_I2S_PHILIPS
#define HW_I2S_PHILIPS 0                           // 1 = Philips I2S frames (one bit after the word select), 0 = MSB (left-justified)
#endif
constexpr int kSpeakerCh = 0;                      // 0 = left, 1 = right
std::atomic<int32_t> g_spk_gain{32768};            // Q15, written by the UI, read by the audio task
int g_spk_pct = -1;                                // UI side: the last level applied
// The output is closed while the machine starts (user, 2026-10-11: no sound before the loading screen has ended): the app renders,
// zeros go to the DAC and the amplifier. audio_esp32_open lets it through, faded in over one buffer.
std::atomic<bool> g_out_open{false};
#ifdef HW_HAS_VU
std::atomic<int32_t> g_peak{0};                    // written by the audio task, read and cleared by the LEDs' side
#endif

#ifdef PIN_I2S_DIN
// The input: the receive channel is set up at the start (its clocks are the output's: see audio_out_start for MCLK), but the audio task
// enables its DMA only while the input is on, and disables it again after. While on, its read paces the task (it waits for each new buffer, as
// the output's write did: the send queue stays as full as it was, so the margin for a slow render is the same). Each buffer goes into a
// ring that audio_in_read empties, an engine block at a time.
i2s_chan_handle_t rx = nullptr;
std::atomic<bool> g_in_on{false};                  // written by audio_in_set (control), read by the audio task
bool g_rx_enabled = false;                         // audio task (and audio_out_stop once the task is gone): the receive DMA runs
bool g_in_reading = false;                         // audio task: it reads (it dropped what the DMA had kept when it began)
std::atomic<bool> g_in_dead{false};                // a read timed out: the input reads silence from then on (audio_in_set answers false)
constexpr uint32_t kInRing = 512;                  // frames: the board's buffers and an engine block of up to 256 (a power of two)
int16_t g_in_ring[kInRing * 2];
uint32_t g_in_w = 0, g_in_r = 0;                   // frames written / read since the reading began (audio task only)

void in_receive() {
    if (!rx || !g_in_on.load(std::memory_order_relaxed) || g_in_dead.load(std::memory_order_relaxed)) {
        if (g_rx_enabled) { i2s_channel_disable(rx); g_rx_enabled = false; }
        g_in_reading = false;
        return;
    }
    if (!g_rx_enabled) {
        if (i2s_channel_enable(rx) != ESP_OK) { g_in_dead.store(true, std::memory_order_relaxed); return; }
        g_rx_enabled = true;
        g_in_reading = false;
    }
    static int16_t blk[kFrames * 2];
    size_t got = 0;
    if (!g_in_reading) {                           // what the DMA kept while no one read would be latency: dropped
        while (i2s_channel_read(rx, blk, sizeof blk, &got, 0) == ESP_OK && got == sizeof blk) {}
        g_in_w = g_in_r = 0;
        g_in_reading = true;
    }
    if (i2s_channel_read(rx, blk, sizeof blk, &got, pdMS_TO_TICKS(10)) != ESP_OK || got != sizeof blk) {   // (a buffer is due every 1.5 ms)
        g_in_dead.store(true, std::memory_order_relaxed);
        g_in_reading = false;
        return;
    }
    for (int i = 0; i < kFrames; i++, g_in_w++) {
        const uint32_t k = (g_in_w & (kInRing - 1)) * 2;
        g_in_ring[k] = blk[2 * i];
        g_in_ring[k + 1] = blk[2 * i + 1];
    }
    if (g_in_w - g_in_r > kInRing) g_in_r = g_in_w - kInRing;   // (a reader that stopped: the oldest frames go)
}
#endif

void audio_task_main(void *) {
    static int16_t buf[kFrames * 2];
#ifdef HWV1_DEBUG_AUDIO
    uint32_t t_report = millis(), blocks = 0, worst = 0, total = 0, late = 0;
    const uint32_t budget_us = (uint32_t)(1000000ull * kFrames / g_rate);
#endif
    for (;;) {
#ifdef HWV1_DEBUG_AUDIO
        const uint32_t t0 = micros();
#endif
#ifdef HWV1_TEST_TONE
        for (int i = 0; i < kFrames; i++) {                  // 440 Hz sine, bypasses the app: tests the I2S / DAC / amplifier path alone
            static float ph = 0;
            const int16_t v = (int16_t)(sinf(ph) * 8000);
            ph += 6.2831853f * 440.0f / (float)g_rate;
            if (ph > 6.2831853f) ph -= 6.2831853f;
            buf[2 * i] = buf[2 * i + 1] = v;
        }
#else
#ifdef PIN_I2S_DIN
        in_receive();
#endif
        g_render(buf, kFrames);
#endif
#ifdef HW_HAS_VU
        {   // what the engine makes, before the dev gain and the output's gate: a meter that needs no converter
            int32_t peak = 0;
            for (int i = 0; i < kFrames * 2; i++) {
                const int32_t v = buf[i] < 0 ? -(int32_t)buf[i] : buf[i];
                if (v > peak) peak = v;
            }
            if (peak > g_peak.load(std::memory_order_relaxed)) g_peak.store(peak, std::memory_order_relaxed);
        }
#endif
#ifdef HWV1_DEBUG_AUDIO
        const uint32_t dt = micros() - t0;
        total += dt; blocks++;
        if (dt > worst) worst = dt;
        if (dt > budget_us) late++;
#endif
        if (kOutGainQ15 != 32768)
            for (int i = 0; i < kFrames * 2; i++) buf[i] = (int16_t)(((int32_t)buf[i] * kOutGainQ15) >> 15);
        {   // the speaker channel: ramped over the buffer from the previous gain, so a 5 % step does not click
            static int32_t g_prev = 32768;
            const int32_t g_new = g_spk_gain.load(std::memory_order_relaxed);
            if (g_new != 32768 || g_prev != 32768)
                for (int i = 0; i < kFrames; i++) {
                    const int32_t g = g_prev + (g_new - g_prev) * (i + 1) / kFrames;
                    buf[2 * i + kSpeakerCh] = (int16_t)(((int32_t)buf[2 * i + kSpeakerCh] * g) >> 15);
                }
            g_prev = g_new;
        }
        {   // closed until the start is over
            static int32_t m_prev = 0;
            const int32_t m_new = g_out_open.load(std::memory_order_relaxed) ? 32768 : 0;
            if (m_new != 32768 || m_prev != 32768)
                for (int i = 0; i < kFrames; i++) {
                    const int32_t g = m_prev + (m_new - m_prev) * (i + 1) / kFrames;
                    buf[2 * i] = (int16_t)(((int32_t)buf[2 * i] * g) >> 15);
                    buf[2 * i + 1] = (int16_t)(((int32_t)buf[2 * i + 1] * g) >> 15);
                }
            m_prev = m_new;
        }
#ifdef HWV2
        // A channel that is all zero for a whole buffer goes out as a constant +1 LSB. The ES8388's output makes a click some 100 to 200 ms
        // after a note ends, once its input has been digital silence for a while (the user's scope, 2026-12-25: the engine's stream has no
        // step there, the codec's registers do not change, and +-1 LSB noise or a constant +1 in the silent blocks removed it; the constant
        // is inaudible: one step of DC, no noise). Left in blocks with sound, so the music is untouched.
        for (int ch = 0; ch < 2; ch++) {
            int i = ch;
            while (i < kFrames * 2 && buf[i] == 0) i += 2;
            if (i >= kFrames * 2)
                for (int k = ch; k < kFrames * 2; k += 2) buf[k] = 1;
        }
#endif
        size_t written = 0;
        i2s_channel_write(tx, buf, sizeof buf, &written, portMAX_DELAY);     // blocks until the DMA ring has room: this paces the task
#ifdef HWV1_DEBUG_AUDIO
        if (millis() - t_report >= 1000 && Serial.availableForWrite() > 160) {      // skip the report rather than block when the port is not being read
            if (g_report) {
                const audio_out_stats_t s = {blocks, late, total / blocks, worst, budget_us, (uint32_t)kFrames, g_dma_underruns};
                g_report(&s);
            }
            g_dma_underruns = 0;
            t_report = millis(); blocks = worst = total = late = 0;
        }
#endif
    }
}
}  // namespace

void audio_esp32_open(void) { g_out_open.store(true, std::memory_order_relaxed); }

#ifdef HW_HAS_VU
int board_audio_peak(void) { return g_peak.exchange(0, std::memory_order_relaxed); }
#endif
uint32_t board_audio_stalls(void) { return g_stalls; }

// The loudspeaker's level, 0..100 (0 = off). Off is a zero gain on the speaker channel and the LM4871 shut down (its pin HIGH; until
// 2026-10-22 the pin was pulled LOW, which is its "on": that alone did not silence the speaker on 2026-10-05). The headphones did
// not follow the speaker level in the same test.
void board_speaker_level(int pct) {
    if (pct == g_spk_pct) return;
    if ((pct == 0) != (g_spk_pct == 0) || g_spk_pct < 0) board_speaker_on(pct > 0);
    if (HW_SPK_OWN_CHANNEL) g_spk_gain.store(pct * 32768 / 100, std::memory_order_relaxed);
    Serial.printf("[SPK] %d %%, SD pin (GPIO %d) reads %d\n", pct, PIN_SPK_SD, digitalRead(PIN_SPK_SD));
    g_spk_pct = pct;
}

// [audio thread, in g_render] The latest frames of the ring. Not enough yet (an engine block longer than the board's buffer, at the start):
// silence, and the frames wait. More than a buffer beyond what is asked: the oldest are dropped, so the latency stays at a buffer at most.
extern "C" void audio_in_read(int16_t *stereo, int frames) {
#ifdef PIN_I2S_DIN
    const uint32_t have = g_in_w - g_in_r, n = static_cast<uint32_t>(frames);
    if (g_in_reading && have >= n) {
        if (have > n + kFrames) g_in_r = g_in_w - n - kFrames;
        for (uint32_t i = 0; i < n; i++, g_in_r++) {
            const uint32_t k = (g_in_r & (kInRing - 1)) * 2;
            stereo[2 * i] = g_in_ring[k];
            stereo[2 * i + 1] = g_in_ring[k + 1];
        }
        return;
    }
#endif
    memset(stereo, 0, static_cast<size_t>(frames) * 4);
}

// [control] The board sets its converter up (board_audio_in: the codec, over I2C), then the audio task reads or stops reading.
extern "C" bool audio_in_set(bool on, int jack, int gain_db) {
#ifdef PIN_I2S_DIN
    static int s_on = -1, s_jack = -1, s_gain = -1;
    static bool s_ok = false;
    if (!rx || g_in_dead.load()) return false;
    if (s_on == (on ? 1 : 0) && (!on || (s_jack == jack && s_gain == gain_db))) return s_ok;
    s_ok = board_audio_in(on, jack, gain_db);
    s_on = on ? 1 : 0; s_jack = jack; s_gain = gain_db;
    g_in_on.store(on && s_ok, std::memory_order_relaxed);
    return s_ok;
#else
    (void)on; (void)jack; (void)gain_db;
    return false;
#endif
}

extern "C" void audio_out_set_report(audio_report_fn report) {
#ifdef HWV1_DEBUG_AUDIO
    g_report = report;
#else
    (void)report;
#endif
}

extern "C" bool audio_out_start(audio_render_fn render, int sample_rate) {
    if (!render || sample_rate <= 0 || audio_task) return false;
    g_render = render;
    g_rate = sample_rate;
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.dma_desc_num = 6;
    chan.dma_frame_num = kFrames;
#ifdef PIN_I2S_DIN
    if (i2s_new_channel(&chan, &tx, &rx) != ESP_OK) { Serial.println("[AUDIO] i2s_new_channel failed"); return false; }   // both ways: one set of clocks
#else
    if (i2s_new_channel(&chan, &tx, nullptr) != ESP_OK) { Serial.println("[AUDIO] i2s_new_channel failed"); return false; }
#endif
    {   // count the real underruns: the DMA ring ran empty and re-sent old data (a render over its budget alone is not one: the ring absorbs it)
        i2s_event_callbacks_t cbs = {};
        cbs.on_send_q_ovf = dma_underrun_cb;
        i2s_channel_register_event_callback(tx, &cbs, nullptr);
    }
    i2s_std_config_t cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(static_cast<uint32_t>(sample_rate)),
#if HW_I2S_PHILIPS
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
#else
        .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
#endif
        .gpio_cfg = {.mclk = PIN_I2S_MCLK >= 0 ? static_cast<gpio_num_t>(PIN_I2S_MCLK) : I2S_GPIO_UNUSED, .bclk = static_cast<gpio_num_t>(PIN_I2S_BCLK),
                     .ws = static_cast<gpio_num_t>(PIN_I2S_LRC), .dout = static_cast<gpio_num_t>(PIN_I2S_DOUT),
#ifdef PIN_I2S_DIN
                     .din = static_cast<gpio_num_t>(PIN_I2S_DIN),
#else
                     .din = I2S_GPIO_UNUSED,
#endif
                     .invert_flags = {false, false, false}},
    };
    i2s_channel_init_std_mode(tx, &cfg);
#ifdef PIN_I2S_DIN
    if (i2s_channel_init_std_mode(rx, &cfg) != ESP_OK) { Serial.println("[AUDIO] the I2S input did not start: no audio input"); i2s_del_channel(rx); rx = nullptr; }
    // MCLK back on the transmit side's divider, the one BCLK and LRCK come from. The receive side's setup (ESP-IDF 5.5.5, full duplex)
    // binds MCLK to its own divider: same frequency, not locked to LRCK, and the ES8388 then added a steady crackle to every sound that grew
    // with the signal (HWV2, 2026-11-30, from the input's commit afedd4d; found by flashing older builds, the register read 1 after the setup).
    I2S0.rx_clkm_conf.mclk_sel = 0;               // (i2s_ll_mclk_bind_to_tx_clk)
#endif
    i2s_channel_enable(tx);                       // (the receive channel: enabled by the audio task while the input is on)
    board_audio_started(sample_rate);             // a codec is set up on running clocks (MCLK = 256 x the rate: the default multiple)
    Serial.printf("[AUDIO] running; internal free %u (largest block %u)\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    // Core 1 belongs to the audio task alone; a missed buffer is a click, so it runs above everything else.
    return xTaskCreatePinnedToCore(audio_task_main, "audio", 8192, nullptr, configMAX_PRIORITIES - 2, &audio_task, 1) == pdPASS;
}

extern "C" void audio_out_stop(void) {
    if (audio_task) { vTaskDelete(audio_task); audio_task = nullptr; }
    if (tx) { i2s_channel_disable(tx); i2s_del_channel(tx); tx = nullptr; }
#ifdef PIN_I2S_DIN
    if (rx) { if (g_rx_enabled) i2s_channel_disable(rx); i2s_del_channel(rx); rx = nullptr; }
    g_rx_enabled = g_in_reading = false;
#endif
}

// Large application data (hal/hal_mem.h): PSRAM when it has room left (an engine's bulk heap may have taken most of it), else the internal heap.
extern "C" void *mem_bulk_alloc(size_t bytes) {
    void *p = heap_caps_calloc(1, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : calloc(1, bytes);
}
#endif // ARDUINO_ARCH_ESP32
