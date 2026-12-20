// The wired MIDI port (hal/hal_midi.h) on UART1: the pins of boards/esp32/board_pins.h; a board without them has no MIDI.
#include "hal/hal_midi.h"
#include "boards/esp32/board_pins.h"

#ifdef PIN_MIDI_RX
#include "driver/uart.h"

namespace {
constexpr uart_port_t kPort = UART_NUM_1;
bool g_open = false;
}

extern "C" bool midi_port_open(void) {
    if (g_open) return true;
    uart_config_t cfg = {};
    cfg.baud_rate = 31250;
    cfg.data_bits = UART_DATA_8_BITS;
    cfg.parity = UART_PARITY_DISABLE;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    if (uart_driver_install(kPort, 256, 256, 0, nullptr, 0) != ESP_OK) return false;
    if (uart_param_config(kPort, &cfg) != ESP_OK || uart_set_pin(kPort, PIN_MIDI_TX, PIN_MIDI_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK)
        return false;
    g_open = true;
    return true;
}

extern "C" int midi_port_read(uint8_t *buf, int cap) {
    if (!g_open) return 0;
    const int n = uart_read_bytes(kPort, buf, static_cast<uint32_t>(cap), 0);
    return n > 0 ? n : 0;
}

extern "C" void midi_port_write(const uint8_t *buf, int n) {
    if (!g_open || n <= 0) return;
    size_t room = 0;
    if (uart_get_tx_buffer_free_size(kPort, &room) != ESP_OK || room < static_cast<size_t>(n)) return;
    uart_write_bytes(kPort, buf, static_cast<size_t>(n));
}

#else
extern "C" bool midi_port_open(void) { return false; }
extern "C" int midi_port_read(uint8_t *, int) { return 0; }
extern "C" void midi_port_write(const uint8_t *, int) {}
#endif
