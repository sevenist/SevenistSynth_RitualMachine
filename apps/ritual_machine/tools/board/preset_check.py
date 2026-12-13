#!/usr/bin/env python3
"""The board against SynthLab Studio's RITUAL tab: the same preset must read and sound the same on both.

    python tools/board/preset_check.py make                      the test presets into the simulator's card (sdcard/presets/Test *.preset),
                                                                 where the Studio's RITUAL tab lists them
    C:/.platformio/penv/Scripts/python.exe tools/board/preset_check.py check [--port COM16] [--only "SA Lofi"]

For each test preset, `check`:
  1. asks the Studio (apps/studio/build/studio.exe --ritual-text / --ritual-render) for the preset as the RITUAL tab reads it (its text
     written back) and as it plays it (A3 held, the left channel);
  2. sends the file to the board (serial `pput`: written to the board's card as presets/<name>.preset, then loaded as the PRESETS page
     loads one), sets the board's master volume to the Studio's (`volume 1`: a machine setting, not in a preset), reads the sound back
     (`patch print`) and captures A3 held (`dump`);
  3. compares the two texts line by line, and the two signals: the board's capture found in the Studio's render (the capture starts
     some time after the note), then how many samples are equal and the difference in dB under the signal.
The board needs a firmware with -DDEV_SERIAL_CMD (pput, volume, dump, patch print) and a card. The test presets stay on its card
(PRESETS > Load: "Test ..."); the sound playing at the end is the last one (load your own back from PRESETS).
"""
import argparse
import os
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
RM = os.path.normpath(os.path.join(HERE, "..", ".."))
STUDIO = os.path.normpath(os.path.join(RM, "..", "studio", "build", "studio.exe"))
CARD_PRESETS = os.path.join(RM, "sdcard", "presets")
NOTE = 57                                   # A3
DUMP_N = 8192

# ---------------------------------------------------------------- the test presets
# One saw (OC, Wav 3 = SawUp) -> [a filter] -> the Saturator -> a Gain that a flat envelope opens -> OUT. One note, no LFO, no delay or
# reverb: what a voice plays is the same from its first block on both (a voice resets its modules when it starts).
SA_TESTS = [   # name, (mode, drive dB, out dB, bits, rate Hz)   modes: 0 Tanh 1 Clip 2 Fold 3 Lofi 4 Tube 5 Tape 6 Diode 7 Cheb 8 Rect
    ("Test SA Tanh 0dB", (0, 0, 0, 16, 48000)),
    ("Test SA Tanh 24dB", (0, 24, 0, 16, 48000)),
    ("Test SA Tanh 24dB Out-12", (0, 24, -12, 16, 48000)),
    ("Test SA Clip 12dB", (1, 12, 0, 16, 48000)),
    ("Test SA Fold 12dB", (2, 12, 0, 16, 48000)),
    ("Test SA Tube 12dB", (4, 12, 0, 16, 48000)),
    ("Test SA Tape 12dB", (5, 12, 0, 16, 48000)),
    ("Test SA Rect 6dB", (8, 6, 0, 16, 48000)),
    ("Test SA Lofi 4bit", (3, 0, 0, 4, 48000)),
    ("Test SA Lofi 2kHz", (3, 0, 0, 16, 2000)),
    ("Test SA Lofi 300Hz 6bit", (3, 6, -6, 6, 300)),
    ("Test SA Tanh 3bit", (0, 12, 0, 3, 48000)),
]
FL_TESTS = [   # name, (filter type, cutoff Hz, resonance), then the Saturator as Tanh 12 dB
    ("Test FL Ladder Tanh", (7, 1200, 0.6)),
    ("Test FL LP24 Tanh", (4, 800, 0.3)),
]


def g(x):
    return ("%g" % x)


def preset_text(sa, fl=None):
    mode, drive, out, bits, rate = sa
    lines = ["# Ritual Machine preset", "patch 3", "type 0 voices 4 strvoices 32 glide 0 legato 0 fmpatch 0",
             "mod 1 OC 0 0 0 0 0 : 3 0.5 1 0 0 0 1 0.5 0 0.5"]
    if fl:
        lines.append("mod 5 FL 0 0 0 0 0 : %d %s %s 0 5 300 0 200 55 60 60 0" % (fl[0], g(fl[1]), g(fl[2])))
    lines += ["mod 2 SA 0 0 0 0 0 : %d %s 1 %s %d %s" % (mode, g(drive), g(out), bits, g(rate)),
              "mod 3 GN 0 0 0 0 0 : 0 0",
              "mod 4 EN 0 0 0 3 0 : 1 1 1 100 50 0 0 0 0 0",      # A 1 ms, D 1, S 1, depth 100 % of the Gain's Lvl, R 50 ms
              "cable a 1 %d 1" % (5 if fl else 2)]
    if fl:
        lines.append("cable a 5 2 1")
    lines += ["cable a 2 3 1", "cable a 3 255 1"]
    return "\n".join(lines) + "\n"


def presets():
    out = [(n, preset_text(sa)) for n, sa in SA_TESTS]
    out += [(n, preset_text((0, 12, 0, 16, 48000), fl)) for n, fl in FL_TESTS]
    return out


def make():
    os.makedirs(CARD_PRESETS, exist_ok=True)
    for name, text in presets():
        with open(os.path.join(CARD_PRESETS, name + ".preset"), "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    print("wrote %d presets into %s" % (len(presets()), CARD_PRESETS))


# ---------------------------------------------------------------- the Studio
def studio(name, work):
    txt, raw = os.path.join(work, "studio.txt"), os.path.join(work, "studio.raw")
    env = dict(os.environ)
    if os.name == "nt":
        env["PATH"] = "C:\\msys64\\ucrt64\\bin;" + env.get("PATH", "")     # SDL2.dll
    r = subprocess.run([STUDIO, "--preset", name, "--ritual-text", txt, "--ritual-render", raw, "--note", str(NOTE), "--secs", "1.6"],
                       capture_output=True, text=True, env=env)
    if r.returncode != 0:
        sys.exit("the Studio failed on %s: %s %s" % (name, r.stdout, r.stderr))
    with open(txt, encoding="utf-8") as f:
        text = f.read()
    with open(raw, "rb") as f:
        b = f.read()
    sig = [int.from_bytes(b[i:i + 2], "little", signed=True) for i in range(0, len(b), 2)]
    return text, sig


# ---------------------------------------------------------------- the board
def wait_line(port, since, test, timeout):
    t_end = time.time() + timeout
    while time.time() < t_end:
        for _, x in port.take(since):
            if test(x):
                return x
        time.sleep(0.02)
    return None


def board(port, name, text, studio_text):
    t0 = time.time()
    port.send("pput begin")
    if not wait_line(port, t0, lambda x: x == "[CMD] pput begin", 3):
        sys.exit("no answer to pput: does the board run a firmware with pput (DEV_SERIAL_CMD, 2026-12-02 or later)?")
    for line in text.splitlines():
        if line.strip():
            port.send("pput " + line)
            time.sleep(0.02)                    # (the USB console's receive buffer)
    t0 = time.time()
    port.send("pput end " + name)
    ans = wait_line(port, t0, lambda x: x.startswith("[CMD] pput " + name + ":"), 10)
    if not ans or "loaded" not in ans or "NOT" in ans:
        sys.exit("the board did not load %s: %s" % (name, ans))
    time.sleep(0.5)                             # (the rebuild)
    t0 = time.time()
    port.send("volume 1")
    vol = wait_line(port, t0, lambda x: x.startswith("[CMD] volume") or x.startswith("[CMD] unknown 'volume'"), 3)
    if not vol or "unknown" in vol:
        print("  (the board has no `volume` command: its master volume stays as set, the comparison fits the level)")
    # The sound read back. The USB console can drop a whole line of a fast print (2026-12-02: one or two of the ~16): several prints,
    # every line kept; a line the board really lacks never comes, one it has extra comes in any print.
    want = set(l for l in studio_text.splitlines() if l.strip())
    got = []
    for _ in range(8):
        t0 = time.time()
        port.send("patch print")
        wait_line(port, t0, lambda x: x == "[CMD] patch print end", 2)       # (its end line can be the one lost)
        for _, x in port.take(t0):
            if x.startswith("[PATCH] ") and x[len("[PATCH] "):] not in got:
                got.append(x[len("[PATCH] "):])
        if set(got) >= want:
            break
    printed = "\n".join(got) + "\n"
    port.send("on %d" % NOTE)
    time.sleep(0.6)
    sig = None
    for _ in range(4):                          # a capture with a lost line is taken again (the note still held: the same sound)
        t0 = time.time()
        port.send("dump %d" % DUMP_N)
        wait_line(port, t0, lambda x: x == "[DUMP] end", 30)
        part, ok = [], True
        for _, x in port.take(t0):
            if not x.startswith("[DUMP] @"):
                continue
            head, *vals = x[len("[DUMP] @"):].split()
            if not head.isdigit() or int(head) != len(part) or len(vals) != 32:
                ok = False
                break
            part += [int(v) for v in vals]
        if ok and len(part) == DUMP_N:
            sig = part
            break
    port.send("off %d" % NOTE)
    if sig is None:
        sys.exit("no whole capture of %s from the board in 4 tries" % name)
    time.sleep(0.4)                             # (the release)
    t0 = time.time()                            # nothing must sound now: a voice left playing would add to the next preset's capture
    port.send("dump 1024")
    wait_line(port, t0, lambda x: x == "[DUMP] end", 10)
    rest = [int(v) for _, x in port.take(t0) if x.startswith("[DUMP] @") for v in x.split()[2:]]
    after = max([abs(v) for v in rest] or [0])
    if after > 64:
        print("  %s: the board still sounds after the note's release (peak %d): a voice left playing" % (name, after))
    return printed, sig


# ---------------------------------------------------------------- the comparison
def sgn(v):
    return 1 if v > 0 else (-1 if v < 0 else 0)


def align(b, s, key_len=24):
    """Where the board's capture b starts in the Studio's render s (None: not found): candidates by the signs of key_len samples
    (a gain does not change them), the best by the summed absolute difference over 2048 samples."""
    key = tuple(sgn(v) for v in b[:key_len])
    n = min(2048, len(b))
    best, best_err = None, None
    signs = [sgn(v) for v in s]
    for L in range(int(0.1 * 44100), len(s) - len(b)):
        if signs[L] != key[0] or tuple(signs[L:L + key_len]) != key:
            continue
        err = sum(abs(b[k] - s[L + k]) for k in range(n))
        if best_err is None or err < best_err:
            best, best_err = L, err
            if err == 0:
                break
    return best


def compare(b, s):
    L = align(b, s)
    if L is None:
        return None
    w = s[L:L + len(b)]
    n = len(b)
    equal = sum(1 for i in range(n) if b[i] == w[i])
    worst = max(abs(b[i] - w[i]) for i in range(n))
    sig = sum(v * v for v in b) / n
    err = sum((b[i] - w[i]) ** 2 for i in range(n)) / n
    import math
    db = -999.0 if err == 0 else 10 * math.log10(err / max(sig, 1e-9))
    ss = sum(v * v for v in w)
    gain = sum(b[i] * w[i] for i in range(n)) / ss if ss else 0.0             # the board's level against the Studio's
    gerr = sum((b[i] - gain * w[i]) ** 2 for i in range(n)) / n
    gdb = -999.0 if gerr == 0 else 10 * math.log10(gerr / max(sig, 1e-9))
    return {"lag": L, "equal": equal, "n": n, "worst": worst, "db": db, "rms": math.sqrt(sig), "gain": gain, "gdb": gdb}


def check(args):
    sys.path.insert(0, HERE)
    import serial_test as st
    if not os.path.exists(STUDIO):
        sys.exit("no Studio at %s: build it (apps/studio/build.ps1)" % STUDIO)
    work = os.path.join(tempfile.gettempdir(), "preset_check")
    os.makedirs(work, exist_ok=True)
    port = st.Port(args.port, 115200, None)
    rows, failed = [], 0
    try:
        for name, text in presets():
            if args.only and args.only.lower() not in name.lower():
                continue
            if not os.path.exists(os.path.join(CARD_PRESETS, name + ".preset")):
                sys.exit("%s is not on the simulator's card: run `preset_check.py make` first" % name)
            s_text, s_sig = studio(name, work)
            b_text, b_sig = board(port, name, text, s_text)
            text_same = set(l for l in s_text.splitlines() if l.strip()) == set(l for l in b_text.splitlines() if l.strip())
            if not text_same:
                sl, bl = s_text.splitlines(), b_text.splitlines()
                print("  %s: the texts differ" % name)
                for line in [x for x in sl if x not in bl]:
                    print("    Studio only: %s" % line)
                for line in [x for x in bl if x not in sl]:
                    print("    board only:  %s" % line)
            c = compare(b_sig, s_sig)
            with open(os.path.join(work, name.replace(" ", "_") + ".board.txt"), "w") as f:
                f.write("\n".join(str(v) for v in b_sig))
            identical = text_same and c is not None and c["equal"] == c["n"]
            failed += 0 if identical else 1
            rows.append((name, text_same, c))
    finally:
        port.alive = False
    print("\n%-28s %-6s %-14s %-8s %-10s %-7s %-7s %-12s" % ("preset", "text", "equal samples", "worst", "diff", "rms", "gain", "diff at gain"))
    for name, same, c in rows:
        if c is None:
            print("%-28s %-6s %s" % (name, "same" if same else "DIFF", "the board's capture is not in the Studio's render"))
            continue
        print("%-28s %-6s %5d / %-6d %-8d %-10s %-7.0f %-7.4f %-12s" % (name, "same" if same else "DIFF", c["equal"], c["n"], c["worst"],
              "identical" if c["db"] < -900 else "%.1f dB" % c["db"], c["rms"], c["gain"],
              "identical" if c["gdb"] < -900 else "%.1f dB" % c["gdb"]))
    print("\n%s" % ("every preset identical on the board and in the Studio" if not failed else "%d preset(s) differ" % failed))
    return 1 if failed else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=["make", "check"])
    ap.add_argument("--port", default="COM16")
    ap.add_argument("--only", help="only the presets whose name contains this text")
    args = ap.parse_args()
    if args.what == "make":
        make()
        return 0
    return check(args)


if __name__ == "__main__":
    sys.exit(main())
