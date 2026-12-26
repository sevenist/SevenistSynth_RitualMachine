"""The board's serial port from a desktop script: opened without resetting the board, read line by line on a thread.

    import sys; sys.path.insert(0, "<repo>/framework/tools")
    from board_serial import Port, wait_for, esp_ports
    port = Port("COM12", 115200, "run.txt")      # (log file: optional)
    port.send("chord 3")
    line = wait_for(port, "[CMD] chord", 2.0)     # the first line holding the text since the call, None after the timeout
    port.close()

The port is opened with RTS low, so the board is not reset (its auto-reset circuit): DTR is low too on Windows, raised on Linux. One program per port:
close any serial monitor first. Needs pyserial: run the scripts with the PlatformIO python (C:/.platformio/penv/Scripts/python.exe).
The Ritual Machine's board scripts (apps/ritual_machine/tools/board) use it through serial_test.py.
"""
import sys
import threading
import time

try:
    import serial
except ImportError:
    sys.exit("pyserial is missing: run this with the PlatformIO python (C:/.platformio/penv/Scripts/python.exe)")

ESPRESSIF_VID = 0x303A                # the chip's own USB ports (USB-Serial/JTAG, TinyUSB)


def open_serial(name, baud=115200, timeout=0.1):
    """The port, opened without resetting the board."""
    ser = serial.Serial()
    ser.port = name
    ser.baudrate = baud
    ser.timeout = timeout
    ser.rts = False                   # set before open(): opening with DTR/RTS asserted can reset the ESP32 (auto-reset circuit)
    ser.dtr = sys.platform != "win32"
    ser.open()                        # (Linux keeps DTR raised: the chip's native USB port sends nothing with it low; RTS stays low: no reset)
    return ser


def esp_ports():
    """The serial ports of Espressif chips (the board's native USB), as device names."""
    from serial.tools import list_ports
    return [p.device for p in list_ports.comports() if p.vid == ESPRESSIF_VID]


class Port:
    """Reads lines on a thread and keeps them with their arrival time."""

    def __init__(self, name, baud, log):
        self.ser = open_serial(name, baud)
        self.lines = []               # (time, text)
        self.lock = threading.Lock()
        self.log = open(log, "w", encoding="utf-8") if log else None
        self.alive = True
        self.thread = threading.Thread(target=self._run, daemon=True)
        self.thread.start()

    def _run(self):
        buf = b""
        while self.alive:
            try:
                data = self.ser.read(512)
            except serial.SerialException as e:
                print("serial error:", e, file=sys.stderr)
                break
            if not data:
                continue
            buf += data
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                text = raw.decode("utf-8", "replace").strip("\r")
                with self.lock:
                    self.lines.append((time.time(), text))
                if self.log:
                    self.log.write(text + "\n")
                    self.log.flush()

    def send(self, cmd):
        self.ser.write((cmd + "\n").encode())
        self.ser.flush()

    def take(self, since=0.0):
        with self.lock:
            return [(t, x) for (t, x) in self.lines if t >= since]

    def close(self):
        self.alive = False
        self.thread.join(timeout=1)
        self.ser.close()
        if self.log:
            self.log.close()


def wait_for(port, needle, timeout):
    t0 = time.time()
    while time.time() - t0 < timeout:
        for _, x in port.take(t0):
            if needle in x:
                return x
        time.sleep(0.05)
    return None
