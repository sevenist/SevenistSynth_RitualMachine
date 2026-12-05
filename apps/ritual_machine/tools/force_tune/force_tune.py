"""Tunes the RACK map's floating nodes live: a page with a slider per layout number, sent to the board as the serial command
`force NAME VALUE` (src/core/nav_force.h, docs/SERIAL_COMMANDS.md). The map settles again on the screen as you drag.

  C:\\.platformio\\penv\\Scripts\\python.exe apps\\ritual_machine\\tools\\force_tune\\force_tune.py            the board found on USB
  ... force_tune.py --port COM13          a given port (the page can change it too)
  ... force_tune.py --demo                no board: the page answers itself, to try it

Then open http://localhost:8766. Use PlatformIO's Python (it has pyserial). One program per serial port: close the serial monitor
first. The port is opened with DTR and RTS low, so opening it does not reset the board. Needs a firmware with DEV_SERIAL_CMD (hwv2).
"""
import argparse
import json
import os
import queue
import re
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
FORCE_RE = re.compile(r"\[CMD\] force ((?:[a-z_]+ -?[0-9.e+-]+ ?)+)$")


class Hub:
    """The page's event streams and the open port."""

    def __init__(self):
        self.subs, self.lock = [], threading.Lock()
        self.ser, self.port, self.wlock = None, None, threading.Lock()
        self.demo = None

    def subscribe(self):
        q = queue.Queue(maxsize=500)
        with self.lock:
            self.subs.append(q)
        return q

    def unsubscribe(self, q):
        with self.lock:
            if q in self.subs:
                self.subs.remove(q)

    def publish(self, ev):
        with self.lock:
            for q in self.subs:
                try:
                    q.put_nowait(ev)
                except queue.Full:
                    pass

    def line(self, text):
        ev = {"type": "log", "text": text}
        m = FORCE_RE.match(text)
        if m:
            w = m.group(1).split()
            ev["values"] = {w[i]: float(w[i + 1]) for i in range(0, len(w) - 1, 2)}
        self.publish(ev)

    def status(self):
        self.publish({"type": "status", "port": self.port, "open": bool(self.ser) or bool(self.demo), "demo": bool(self.demo)})

    def send(self, text):
        text = text.strip()[:111]                      # the firmware takes lines up to 111 characters
        if not text:
            return
        self.publish({"type": "log", "text": "> " + text})
        if self.demo:
            self.demo(text)
            return
        if not self.ser:
            self.publish({"type": "log", "text": "(no port open)"})
            return
        with self.wlock:
            try:
                self.ser.write((text + "\n").encode())
            except Exception as e:
                self.publish({"type": "log", "text": f"serial error: {e}"})

    def open(self, port, baud=115200):
        import serial
        self.close()
        ser = serial.Serial()
        ser.port, ser.baudrate, ser.timeout = port, baud, 0.1
        ser.dtr = False                                # before open(): DTR/RTS asserted can reset the ESP32
        ser.rts = False
        ser.open()
        self.ser, self.port = ser, port
        threading.Thread(target=self._read, args=(ser,), daemon=True).start()
        self.status()

    def close(self):
        ser, self.ser = self.ser, None
        if ser:
            try:
                ser.close()
            except Exception:
                pass
        self.status()

    def _read(self, ser):
        buf = b""
        while self.ser is ser:
            try:
                data = ser.read(1024)
            except Exception as e:                     # unplugged, board reset
                self.publish({"type": "log", "text": f"serial error: {e}"})
                if self.ser is ser:
                    self.ser = None
                    self.status()
                return
            buf += data
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                self.line(raw.decode("utf-8", "replace").strip("\r"))


def list_ports():
    from serial.tools import list_ports as lp
    return [{"device": p.device, "desc": p.description, "esp": p.vid == 0x303A} for p in lp.comports()]


def find_port():
    ports = list_ports()
    esp = [p["device"] for p in ports if p["esp"]]
    return esp[0] if esp else None


def demo(hub):
    """No board: answers `force` the way the firmware does (the names, the ranges of nav_force.c)."""
    ranges = {"rest_out": (2, 200), "rest": (2, 200), "rest_in": (2, 300), "gap_out": (0, 40), "gap": (0, 40), "gap_in": (0, 60),
              "push": (0, 5), "pull": (0, 0.2), "strong": (0, 1), "weak": (0, 1), "mod": (0, 4), "cross": (0, 2), "damp": (0.1, 0.98)}
    defaults = {"rest_out": 8, "rest": 12, "rest_in": 14, "gap_out": 3, "gap": 4, "gap_in": 6,
                "push": 0.05, "pull": 0.002, "strong": 0.5, "weak": 0.2, "mod": 1, "cross": 0.5, "damp": 0.6}
    vals = dict(defaults)

    def answer(text):
        w = text.split()
        if w[:1] != ["force"]:
            hub.line(f"[CMD] unknown '{w[0] if w else ''}'")
            return
        if len(w) > 1:
            name = w[1]
            if name == "defaults":
                vals.update(defaults)
            elif name != "spawn":
                try:
                    v = float(w[2])
                    lo, hi = ranges[name]
                    if not lo <= v <= hi:
                        raise ValueError
                    vals[name] = v
                except (IndexError, KeyError, ValueError):
                    hub.line(f"[CMD] force: no {name}, or out of its range")
        hub.line("[CMD] force " + " ".join(f"{k} {vals[k]:g}" for k in ranges))
    hub.demo = answer
    hub.port = "demo"


def serve(hub, port):
    class H(BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def reply(self, code, body=b"", kind="application/json"):
            self.send_response(code)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path in ("/", "/index.html"):
                with open(os.path.join(HERE, "index.html"), "rb") as f:
                    self.reply(200, f.read(), "text/html; charset=utf-8")
            elif self.path == "/ports":
                try:
                    ports = list_ports()
                except ImportError:
                    ports = []
                self.reply(200, json.dumps({"ports": ports, "port": hub.port, "open": bool(hub.ser) or bool(hub.demo)}).encode())
            elif self.path == "/events":
                self.send_response(200)
                self.send_header("Content-Type", "text/event-stream")
                self.send_header("Cache-Control", "no-cache")
                self.end_headers()
                q = hub.subscribe()
                hub.status()
                try:
                    while True:
                        try:
                            self.wfile.write(b"data: " + json.dumps(q.get(timeout=5)).encode() + b"\n\n")
                        except queue.Empty:
                            self.wfile.write(b": keepalive\n\n")
                        self.wfile.flush()
                except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
                    pass
                finally:
                    hub.unsubscribe(q)
            else:
                self.send_error(404)

        def do_POST(self):
            text = self.rfile.read(int(self.headers.get("Content-Length", 0))).decode("utf-8", "replace")
            if self.path == "/cmd":
                for line in text.splitlines():
                    hub.send(line)
                    time.sleep(0.02)                   # a set of 12: one line at a time for the firmware's reader
                self.reply(204)
            elif self.path == "/open":
                if hub.demo:
                    self.reply(204)
                    return
                try:
                    hub.open(text.strip())
                    self.reply(204)
                except Exception as e:
                    hub.close()
                    self.reply(409, json.dumps({"error": f"cannot open {text.strip()}: {e} (is a serial monitor holding it?)"}).encode())
            elif self.path == "/close":
                hub.close()
                self.reply(204)
            else:
                self.send_error(404)

    srv = ThreadingHTTPServer(("127.0.0.1", port), H)
    srv.daemon_threads = True
    print(f"force tuning on http://localhost:{port}  (Ctrl+C to stop)")
    srv.serve_forever()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", help="serial port (default: the first ESP32 native USB port, VID 303A)")
    ap.add_argument("--http", type=int, default=8766, help="the page's port on localhost")
    ap.add_argument("--demo", action="store_true", help="no board: the page answers itself")
    args = ap.parse_args()
    hub = Hub()
    if args.demo:
        demo(hub)
    else:
        try:
            port = args.port or find_port()
        except ImportError:
            sys.exit("pyserial is missing: run this with PlatformIO's python (C:\\.platformio\\penv\\Scripts\\python.exe)")
        if port:
            try:
                hub.open(port)
                print(f"reading {port}")
                threading.Timer(0.5, hub.send, args=("force",)).start()
            except Exception as e:
                print(f"cannot open {port}: {e} (is a serial monitor holding it?) -- pick a port on the page", file=sys.stderr)
        else:
            print("no ESP32 native USB port found (VID 303A): pick one on the page", file=sys.stderr)
    try:
        serve(hub, args.http)
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
