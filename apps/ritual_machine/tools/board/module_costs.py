#!/usr/bin/env python3
"""Measures what each engine node costs on the board, for the cost estimate of a sound (src/platform/engine/rack_cost.h) that the
Studio's RITUAL tab shows: cycles per 32-frame block of one node, per type and variant (an oscillator's wave, a filter's algorithm,
a shaper's mode ...), and the engine's own work.

    C:/.platformio/penv/Scripts/python.exe tools/board/module_costs.py [--port COM16] [--only Osc] [--write]

For each test sound (a saw or a sine into the module under test, a Gain that a flat envelope opens, OUT):
  1. the Studio lists the graph the rack builds for it (studio.exe --ritual-cost: each node's type, variant, per voice or once);
  2. the board loads it (serial `pput`, as presets/Test cost.preset), holds a chord and prints its [PROF] lines: the cycles of each
     node type and how many nodes ran, per block;
  3. a type's cycles / its nodes = one node's cost, filed under the variant the Studio named (a type with two variants in one sound
     is skipped there).
The engine's own work (the render time less the modules') is fitted to a fixed part and a part per voice from the base sound at 0, 1,
2 and 4 notes. Results: tools/board/module_costs.json (every sample); --write puts the medians into src/platform/engine/rack_costs_table.h.
Needs a firmware built with -DDEV_SERIAL_CMD -DHWV1_DEBUG_AUDIO -DENGINE_PROFILE (the [AUDIO] / [PROF] lines), and the Studio built.
"""
import argparse
import json
import os
import re
import statistics
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
RM = os.path.normpath(os.path.join(HERE, "..", ".."))
STUDIO = os.path.normpath(os.path.join(RM, "..", "studio", "build", "studio.exe"))
COST_DIR = os.path.join(RM, "sdcard", "presets", "Cost")          # the test sounds on the simulator's card (the Studio reads them)
TABLE = os.path.join(RM, "src", "platform", "engine", "rack_costs_table.h")
RESULTS = os.path.join(HERE, "module_costs.json")
BOARD_NAME = "Test cost"                                         # the one file the board's tests overwrite

PROF_RE = re.compile(r"\[PROF\] cycles per block \(budget (\d+)\), total (\d+):(.*)")
MOD_RE = re.compile(r" (\S+?)=(\d+)\(x(\d+)\)")
AUDIO_RE = re.compile(r"\[AUDIO\] render avg (\d+) us, worst (\d+) us, budget (\d+) us per (\d+) frames")

SAW, SINE = 3, 0                                                 # Wav positions (rack.c wave_names)


def sound(pre=(), post=(), mods=(), wave=SAW, qual=0, typ=0, voices=4, extra=()):
    """A test sound's preset text. pre: (code, values) between the oscillator and the amp (per voice), post: after it (the end of the
    signal), mods: (code, target, param, values) modulators (target 'osc', 'amp' or an index into pre), extra: more lines."""
    lines = ["# Ritual Machine preset", "patch 3", "type %d voices %d strvoices 32 glide 0 legato 0 fmpatch 0" % (typ, voices)]
    lines += list(extra)
    chain = []
    if typ == 0:
        lines.append("mod 1 OC 0 0 0 0 0 : %d 0.5 1 0 0 0 1 0.5 %d 0.5" % (wave, qual))
        chain.append(1)
    for k, (code, vals) in enumerate(pre):
        lines.append("mod %d %s 0 0 0 0 0 : %s" % (10 + k, code, vals))
        chain.append(10 + k)
    if typ == 0:
        lines += ["mod 40 GN 0 0 0 0 0 : 0 0", "mod 41 EN 0 0 0 40 0 : 1 1 1 100 50 0 0 0 0 0"]
        chain.append(40)
    for k, (code, vals) in enumerate(post):
        lines.append("mod %d %s 0 0 0 0 0 : %s" % (60 + k, code, vals))
        chain.append(60 + k)
    for k, (code, target, param, vals) in enumerate(mods):
        tid = {"osc": 1, "amp": 40}.get(target, 10 + target if isinstance(target, int) else 1)
        lines.append("mod %d %s 0 0 0 %d %d : %s" % (80 + k, code, tid, param, vals))
        if code == "EF":
            lines.append("cable a 1 %d 1" % (80 + k))            # a follower listens to the oscillator
    for a, b in zip(chain, chain[1:]):
        lines.append("cable a %d %d 1" % (a, b))
    if chain:
        lines.append("cable a %d 255 1" % chain[-1])
    return "\n".join(lines) + "\n"


def tests():
    t = [("base sine", sound(wave=SINE), (0, 1, 2, 4))]
    for w in range(74):                                          # every Wav (classic waves, engines, Mutable Instruments models)
        t.append(("wave %d" % w, sound(wave=w), (2,)))
    for w in (1, 2, 3, 4, 24):                                    # Tri, SawDn, SawUp, Pulse, Strng: the Mip and Naive qualities
        for q in (1, 2):
            t.append(("wave %d q%d" % (w, q), sound(wave=w, qual=q), (2,)))
    for f in range(1, 10):                                        # every filter type (0 = off)
        t.append(("FL type %d" % f, sound(pre=[("FL", "%d 1200 0.7 0" % f)]), (4,)))
    for m in range(9):                                            # every shaper mode, without and with the lo-fi stage
        t.append(("SA mode %d" % m, sound(pre=[("SA", "%d 12 1 0 16 48000" % m)]), (4,)))
        t.append(("SA mode %d lofi" % m, sound(pre=[("SA", "%d 12 1 0 8 6000" % m)]), (4,)))
    for code in ("TR", "EQ", "RG", "PH", "FG", "CP", "RS", "GL", "GN", "MX", "LM"):     # the cheap ones on the voice's path: per voice
        t.append(("%s voice" % code, sound(pre=[(code, "")]), (4,)))
    for code in ("TR", "EQ", "RG", "PH", "FG", "CP", "DL", "RV", "CH", "SP", "CB", "ES", "HD", "GL", "RS", "FL", "SA", "GN", "LM"):
        t.append(("%s once" % code, sound(post=[(code, "")]), (4,)))   # at the end of the signal: once
    t.append(("LF voice", sound(mods=[("LF", "osc", 0, "")]), (4,)))
    t.append(("EG voice", sound(mods=[("EG", "osc", 0, "")]), (4,)))
    t.append(("VL voice", sound(mods=[("VL", "osc", 1, "")]), (4,)))
    t.append(("NF voice", sound(mods=[("NF", "osc", 1, "4 4 80")]), (4,)))
    t.append(("RN voice", sound(mods=[("RN", "osc", 1, "0 5 0 0 80")]), (4,)))
    t.append(("SL voice", sound(mods=[("SL", "osc", 1, "50 50 0 1")]), (4,)))
    t.append(("MA voice", sound(mods=[("MA", "osc", 1, "0 0 0 1")]), (4,)))
    t.append(("FU voice", sound(mods=[("FU", "osc", 1, "0 12 1")]), (4,)))
    t.append(("RA voice", sound(mods=[("RA", "osc", 1, "-1 1 0 1 0 1 1")]), (4,)))
    t.append(("QN voice", sound(mods=[("QN", "osc", 1, "1 0 0 0 1")]), (4,)))
    t.append(("MS voice", sound(mods=[("MS", "osc", 0, "")]), (4,)))
    t.append(("EF voice", sound(pre=[("FL", "1 1200 0.7 0")], mods=[("EF", 0, 0, "")]), (4,)))
    t.append(("FM", sound(typ=1), (4,)))
    t.append(("Strings", sound(typ=2), (4,)))
    t.append(("Input", sound(typ=3, voices=1), (1,)))
    return t


# ---------------------------------------------------------------- the Studio's node list
def studio_nodes(name):
    out = os.path.join(tempfile.gettempdir(), "module_costs_nodes_%s.txt" % name.replace(" ", "_"))
    env = dict(os.environ)
    if os.name == "nt":
        env["PATH"] = "C:\\msys64\\ucrt64\\bin;" + env.get("PATH", "")     # SDL2.dll
    r = subprocess.run([STUDIO, "--preset", "Cost/" + name, "--ritual-cost", out], capture_output=True, text=True, env=env)
    if r.returncode != 0:
        return None
    nodes = []
    with open(out, encoding="utf-8") as f:
        for line in f:
            p = line.split()
            if p and p[0] == "node":
                nodes.append({"name": p[1], "variant": int(p[2]), "voice": p[3] == "voice", "nodes": int(p[4]), "mod": len(p) > 7 and p[7] == "mod"})
    return nodes


# ---------------------------------------------------------------- the board
def wait_line(port, since, test, timeout):
    t_end = time.time() + timeout
    while time.time() < t_end:
        for _, x in port.take(since):
            if test(x):
                return x
        time.sleep(0.02)
    return None


def load(port, text):
    t0 = time.time()
    port.send("pput begin")
    if not wait_line(port, t0, lambda x: x == "[CMD] pput begin", 3):
        sys.exit("no answer to pput: the board needs a firmware with pput (DEV_SERIAL_CMD, 2026-12-02 or later)")
    for line in text.splitlines():
        if line.strip():
            port.send("pput " + line)
            time.sleep(0.02)
    t0 = time.time()
    port.send("pput end " + BOARD_NAME)
    ans = wait_line(port, t0, lambda x: x.startswith("[CMD] pput " + BOARD_NAME + ":"), 10)
    return ans is not None and "NOT" not in ans and "loaded" in ans


def measure(port, notes, settle=1.3, want=2, timeout=6.0):
    port.send("chord %d" % notes)
    time.sleep(settle)
    t0 = time.time()
    profs, audios = [], []
    while time.time() - t0 < timeout and len(profs) < want:
        time.sleep(0.2)
        profs, audios = [], []
        for _, x in port.take(t0):
            m = PROF_RE.match(x)
            if m:
                mods = {}
                for name, cyc, calls in MOD_RE.findall(" " + m.group(3)):
                    if int(calls) > 0:
                        mods[name] = (int(cyc), int(calls))
                profs.append({"total": int(m.group(2)), "mods": mods})
            a = AUDIO_RE.match(x)
            if a:
                audios.append(int(a.group(1)) * 240 * 32 // int(a.group(4)))     # cycles per 32-frame block (240 MHz)
    return profs, audios


# ---------------------------------------------------------------- the table
def write_table(res):
    per = {}                                                     # (name, variant, voice) -> samples
    mix = []
    for t in res["tests"]:
        kinds = {}
        for n in t["nodes"]:
            kinds.setdefault(n["name"], set()).add((n["variant"], n["voice"], n.get("mod", False)))
        for run in t["runs"]:
            for p in run["profs"]:
                for name, (cyc, calls) in p["mods"].items():
                    if name == "(mix)":
                        mix.append(cyc / calls)
                        continue
                    k = kinds.get(name)
                    if not k or len(k) != 1:
                        continue                                 # (not in the Studio's list, or two variants in one sound)
                    (variant, voice, mod), = k
                    per.setdefault((name, variant, voice, mod), []).append(cyc / calls)
    # (the low median: a sound's first reading can straddle the notes' start, its cycles counted over fewer nodes than ran)
    rows = sorted((name, variant, voice, mod, round(statistics.median_low(v))) for (name, variant, voice, mod), v in per.items())
    fixed, per_voice = res["engine"]
    stamp = time.strftime("%Y-%m-%d")
    lines = ["#pragma once",
             "// The cycles per engine block of each node type (and variant) on the board: WRITTEN BY tools/board/module_costs.py --write from the",
             "// board's [PROF] lines (do not edit by hand; rack_cost.h reads it). One node, one voice; `voice`: the type runs per voice; `mod`:",
             "// measured with a cable into one of its values (its modulated path).",
             "#include <stdint.h>",
             "",
             "struct NodeCostEntry { const char *name; int16_t variant; bool voice; bool mod; uint16_t cycles; };",
             "",
             'constexpr const char *kCostSource = "HWV2, ESP32-S3 240 MHz, 44.1 kHz, blocks of 32, %s";' % stamp,
             "constexpr uint32_t kCostEngineFixed = %d, kCostEnginePerVoice = %d, kCostMix = %d;" % (fixed, per_voice, round(statistics.median(mix)) if mix else 0),
             "constexpr NodeCostEntry kNodeCosts[] = {"]
    for name, variant, voice, mod, cyc in rows:
        lines.append('    {"%s", %d, %s, %s, %d},' % (name, variant, "true" if voice else "false", "true" if mod else "false", min(cyc, 65535)))
    lines.append("    {nullptr, 0, false, false, 0}};")
    with open(TABLE, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("wrote %d entries into %s" % (len(rows), TABLE))


def fit_engine(base):
    """The engine's own work (render less the modules) at 0, 1, 2, 4 notes -> (fixed, per voice), least squares."""
    pts = []
    for run in base["runs"]:
        if run["profs"] and run["audios"]:
            mods = statistics.mean(p["total"] for p in run["profs"])
            pts.append((run["notes"], statistics.mean(run["audios"]) - mods))
    n = len(pts)
    if n < 2:
        return (0, 0)
    mx, my = sum(x for x, _ in pts) / n, sum(y for _, y in pts) / n
    sxx = sum((x - mx) ** 2 for x, _ in pts)
    b = sum((x - mx) * (y - my) for x, y in pts) / sxx if sxx else 0.0
    return (round(my - b * mx), round(b))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", default="COM16")
    ap.add_argument("--only", help="only the tests whose name contains this text")
    ap.add_argument("--relist", action="store_true", help="with --write: the Studio lists every test's nodes again first (no board needed)")
    ap.add_argument("--again", action="store_true", help="measure everything again (else a run resumes where module_costs.json stops)")
    ap.add_argument("--write", action="store_true", help="write rack_costs_table.h from module_costs.json (no measuring)")
    args = ap.parse_args()
    if args.write:
        with open(RESULTS, encoding="utf-8") as f:
            res = json.load(f)
        if args.relist:                                          # the Studio's node lists again (a new estimator), the measurements kept
            from concurrent.futures import ThreadPoolExecutor
            for name, text, _ in tests():
                with open(os.path.join(COST_DIR, name + ".preset"), "w", encoding="utf-8", newline="\n") as f:
                    f.write(text)
            with ThreadPoolExecutor(max_workers=8) as ex:
                lists = list(ex.map(studio_nodes, [t["name"] for t in res["tests"]]))
            for t, nodes in zip(res["tests"], lists):
                if nodes is not None:
                    t["nodes"] = nodes
            with open(RESULTS, "w", encoding="utf-8") as f:
                json.dump(res, f, indent=1)
        write_table(res)
        return 0
    sys.path.insert(0, HERE)
    import serial_test as st
    os.makedirs(COST_DIR, exist_ok=True)
    res = {"tests": [], "engine": (0, 0)}
    if os.path.exists(RESULTS) and not args.again:           # (resumes: a test already measured is kept, unless --only names it)
        with open(RESULTS, encoding="utf-8") as f:
            res = json.load(f)
    todo = [x for x in tests() if (not args.only or args.only.lower() in x[0].lower())]
    if args.only:
        res["tests"] = [t for t in res["tests"] if args.only.lower() not in t["name"].lower()]
    done = set(t["name"] for t in res["tests"])
    todo = [x for x in todo if x[0] not in done]
    for name, text, _ in todo:
        with open(os.path.join(COST_DIR, name + ".preset"), "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor(max_workers=8) as ex:            # the Studio's node lists (3 s each), side by side
        lists = dict(zip([x[0] for x in todo], ex.map(studio_nodes, [x[0] for x in todo])))
    print("%d tests to measure (%d kept from %s)" % (len(todo), len(done), os.path.basename(RESULTS)))

    def save():
        base = [t for t in res["tests"] if t["name"] == "base sine"]
        if base:
            res["engine"] = fit_engine(base[0])
        with open(RESULTS, "w", encoding="utf-8") as f:
            json.dump(res, f, indent=1)

    port = st.Port(args.port, 115200, None)
    try:
        for name, text, chords in todo:
            nodes = lists.get(name)
            if nodes is None:
                print("%-18s the Studio cannot build it: skipped" % name)
                continue
            if not load(port, text):
                print("%-18s the board did not load it: skipped" % name)
                continue
            time.sleep(0.4)
            runs = []
            for k in chords:
                profs, audios = measure(port, k)
                runs.append({"notes": k, "profs": profs, "audios": audios})
            port.send("chord 0")
            time.sleep(0.3)
            res["tests"].append({"name": name, "nodes": nodes, "runs": runs})
            save()
            last = runs[-1]
            tot = statistics.mean(p["total"] for p in last["profs"]) if last["profs"] else 0
            ren = statistics.mean(last["audios"]) if last["audios"] else 0
            top = sorted(((c / n, nm) for p in last["profs"][:1] for nm, (c, n) in p["mods"].items()), reverse=True)[:3]
            print("%-18s %d notes: render %6.0f cycles (%4.1f %%), modules %6.0f | %s%s" % (name, last["notes"], ren, 100.0 * ren / 174149, tot,
                  ", ".join("%s %.0f" % (nm, c) for c, nm in top), "" if last["profs"] else "  (NO [PROF] line)"))
    finally:
        port.send("chord 0")
        port.alive = False
    base = [t for t in res["tests"] if t["name"] == "base sine"]
    if base:
        res["engine"] = fit_engine(base[0])
        print("engine's own work: %d cycles a block + %d per voice" % tuple(res["engine"]))
    with open(RESULTS, "w", encoding="utf-8") as f:
        json.dump(res, f, indent=1)
    print("wrote %s (%d tests)" % (RESULTS, len(res["tests"])))
    return 0


if __name__ == "__main__":
    sys.exit(main())
