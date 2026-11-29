#pragma once
// The second prototype's codec, an ES8388 (U6 on GRV-mini), used for playback only (codec_es8388.cpp).
#if defined(ARDUINO_ARCH_ESP32) && defined(HWV2)
// Sets it up over I2C, once the I2S clocks run (audio_out_esp32.cpp, through board_audio_started). false: it did not answer.
bool codec_es8388_start(int sample_rate);
// The DAC's own mute. Called before the start, it is remembered and applied by it.
void codec_es8388_mute(bool mute);
#ifdef DEV_SERIAL_CMD
void codec_es8388_diag(void);                 // dev (serial `diag`): how the start went, and the registers now
bool codec_es8388_start_again(void);          // dev (serial `codec start`): its setup again (once a start has given its rate)
#endif
#endif
