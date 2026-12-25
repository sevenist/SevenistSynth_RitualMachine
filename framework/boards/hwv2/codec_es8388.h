#pragma once
// The second prototype's codec, an ES8388 (U6 on GRV-mini; codec_es8388.cpp): playback, and the input through board_audio_in.
#if defined(ARDUINO_ARCH_ESP32) && defined(HWV2)
// Sets it up over I2C, once the I2S clocks run (audio_out_esp32.cpp, through board_audio_started). false: it did not answer.
bool codec_es8388_start(int sample_rate);
// The DAC's own mute. Called before the start, it is remembered and applied by it.
void codec_es8388_mute(bool mute);
// The ADC, after the start: input 1 = jack CN3 (LIN1 / RIN1), 2 = jack CN4 (LIN2 / RIN2); the mic amplifier at gain_db (0 .. 24, 3 dB a
// step). The first call powers the ADC up; later ones only change the jack and the gain. Its data comes on PIN_I2S_DIN. false: no answer.
bool codec_es8388_input(int input, int gain_db);
// Sleep mode: true = muted already, the DAC, its outputs and the ADC powered down and the chip stopped; false = the setup again from the start, still muted
// (the caller unmutes after the outputs settled), the input back on if it was. A start that does not answer leaves it off.
void codec_es8388_sleep(bool sleep);
void codec_es8388_input_off(void);            // the ADC powered down again (a later codec_es8388_input sets it up whole)
#ifdef DEV_SERIAL_CMD
void codec_es8388_diag(void);                 // dev (serial `diag`): how the start went, and the registers now
bool codec_es8388_start_again(void);          // dev (serial `codec start`): its setup again (once a start has given its rate)
int codec_es8388_dev_get(int reg);            // dev (serial `codec reg R`, `codec regs`): one register read, -1 = no answer
bool codec_es8388_dev_put(int reg, int v);    // dev (serial `codec reg R V`): one register written
#endif
#endif
