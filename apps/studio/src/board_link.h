#pragma once
// The board on a COM port (RITUAL's Send): the sound being edited, sent to a Ritual Machine over its USB serial port as its own preset
// text (the board's dev command `pput`: written to its card as presets/<name>.preset, then loaded as its PRESETS page loads one). The
// board needs a firmware with -DDEV_SERIAL_CMD from 2026-12-02 on. The port is opened with DTR and RTS low (no reset), only while
// sending: a serial monitor can hold it the rest of the time (not both at once). Windows only (elsewhere: no ports, Send says so).
#include <string>
#include <vector>

namespace studio::board {

struct Port {
    std::string name;       // "COM16"
    std::string desc;       // what Windows calls it ("USB Serial Device (COM16)")
    bool esp = false;       // the ESP32-S3's own USB (VID 303A): the board's console
};

std::vector<Port> ports();                          // the serial ports present, the board's first
// Sends `text` as presets/<name>.preset on a thread; false: one is still on its way (or no such port). poll() gives its outcome.
bool send(const std::string &port, const std::string &name, const std::string &text);
bool busy();
// The outcome of the last send, once (true: there was one): ok, and a line for the status bar.
bool poll(bool &ok, std::string &msg);
// The same, waiting (the command line's --ritual-send): ok, and the board's answer or what went wrong.
bool send_now(const std::string &port, const std::string &name, const std::string &text, std::string &msg);

}  // namespace studio::board
