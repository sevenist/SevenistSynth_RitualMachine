#!/usr/bin/env python3
"""The user manual's diagrams, as SVG files in img/ (python3, no libraries).

    python3 make_diagrams.py

The front panel is drawn from the HWV2's control table (framework/boards/hwv2/hwv2_controls.c: the places px, py are in half key pitches),
with the screen picture inside it when img/nav_synth_map.png exists (embedded: an SVG shown by <img> cannot load a file of its own).
Everything is a plain function below: change a label or a colour here and run it again.
"""
import base64
import os
from xml.sax.saxutils import escape

HERE = os.path.dirname(os.path.abspath(__file__))
IMG = os.path.join(HERE, 'img')

# the screens' colours (core/ui_theme.c)
BG, CARD, EDGE, TEXT, DIM = '#10141b', '#1a2230', '#3a465a', '#e8ecf2', '#8a93a3'
SYNTH, PADS, PERF, REC, VIOLET, SETUP = '#38d27a', '#2fbfef', '#ffb020', '#ff5f5f', '#9b7cff', '#c9b458'
FONT = "font-family=\"ui-monospace, Menlo, Consolas, 'DejaVu Sans Mono', monospace\""


def svg(w, h, body, title):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}" role="img" aria-label="{escape(title)}">\n'
            f'<title>{escape(title)}</title>\n<rect width="{w}" height="{h}" rx="10" fill="{BG}"/>\n{body}</svg>\n')


def text(x, y, s, size=12, fill=TEXT, anchor='middle', weight='normal'):
    return f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" fill="{fill}" text-anchor="{anchor}" font-weight="{weight}" {FONT}>{escape(s)}</text>\n'


def rect(x, y, w, h, fill=CARD, stroke=EDGE, r=6, sw=1.5, dash=None):
    d = f' stroke-dasharray="{dash}"' if dash else ''
    return f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" rx="{r}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"{d}/>\n'


def circle(x, y, r, fill=CARD, stroke=EDGE, sw=1.5):
    return f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r:.1f}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"/>\n'


def line(x1, y1, x2, y2, stroke=EDGE, sw=1.5, dash=None, arrow=False):
    d = f' stroke-dasharray="{dash}"' if dash else ''
    m = ' marker-end="url(#arr)"' if arrow else ''
    return f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="{stroke}" stroke-width="{sw}"{d}{m}/>\n'


ARROW_DEF = (f'<defs><marker id="arr" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse">'
             f'<path d="M0,0 L10,5 L0,10 z" fill="{DIM}"/></marker></defs>\n')


def write(name, content):
    os.makedirs(IMG, exist_ok=True)
    with open(os.path.join(IMG, name), 'w', encoding='utf-8') as f:
        f.write(content)
    print(name)


def png_data(name):
    p = os.path.join(IMG, name)
    if not os.path.exists(p):
        return None
    with open(p, 'rb') as f:
        return 'data:image/png;base64,' + base64.b64encode(f.read()).decode()


# ---------------------------------------------------------------- the front panel
def panel():
    u = 32.0
    ox, oy = 2.0 * u, 3.0 * u            # the origin of the table's (px, py)

    def at(px, py):
        return ox + px * u, oy + py * u

    w, h = int(22.4 * u), int(17.6 * u)
    b = rect(8, 8, w - 16, h - 16, fill='#161c27', stroke=EDGE, r=18, sw=2)
    # the screen: 4 x 5 half pitches = 128 x 160 px at u = 32, between the right knobs and the top
    sx, sy = at(13.5, -1.6)
    img = png_data('nav_synth_map.png')
    b += rect(sx - 6, sy - 6, 4 * u + 12, 5 * u + 12, fill='#000', stroke='#4a566b', r=6, sw=2)
    if img:
        b += f'<image x="{sx:.1f}" y="{sy:.1f}" width="{4 * u:.0f}" height="{5 * u:.0f}" href="{img}" style="image-rendering:pixelated"/>\n'
    b += text(sx + 2 * u, sy - 12, 'SCREEN 128 x 160', 11, DIM)

    def label(px, py, s, dx=0, dy=0, fill=TEXT, size=11, anchor='middle'):
        x, y = at(px, py)
        return text(x + dx, y + dy, s, size, fill, anchor)

    # volume, encoders, play
    for px, py, s in ((2, 0, 'VOLUME'),):
        x, y = at(px, py)
        b += circle(x, y, 0.8 * u, '#222c3c', '#6b7a93', 2) + line(x, y, x + 0.45 * u, y - 0.45 * u, '#e8ecf2', 2.5)
        b += label(px, py, s, 0, 1.35 * u)
    for px, py, s in ((2, 6, 'ENC A'), (2, 9, 'ENC B')):
        x, y = at(px, py)
        b += circle(x, y, 0.95 * u, '#222c3c', '#6b7a93', 2) + circle(x, y, 0.45 * u, '#2e394d', '#6b7a93', 1.5)
        b += label(px, py, s, 0, 1.5 * u)
    x, y = at(2, 12)
    b += rect(x - 0.8 * u, y - 0.45 * u, 1.6 * u, 0.9 * u, '#222c3c', '#6b7a93', 8, 2) + text(x, y + 4, 'PLAY', 11)
    # K1..K4
    for k in range(4):
        px = 5 + 2 * k
        x, y = at(px, 0)
        b += circle(x, y, 0.72 * u, '#222c3c', PERF, 2) + line(x, y, x + 0.4 * u, y - 0.4 * u, PERF, 2.5)
        b += label(px, 0, f'K{k + 1}', 0, -1.0 * u, PERF, 12)
    # the keys
    for r in range(5):
        for c in range(4):
            x, y = at(5 + 2 * c, 4 + 2 * r)
            fn = r == 0
            b += rect(x - 0.8 * u, y - 0.8 * u, 1.6 * u, 1.6 * u, '#232d3f' if not fn else '#2b3650', '#6b7a93' if not fn else '#8ea2c8', 7, 2)
            if fn:
                b += text(x, y + 4, f'F{c + 1}', 12, TEXT, 'middle', 'bold')
    kx, ky = at(8, 8)
    b += f'<path d="M{at(4.0, 5.1)[0]:.1f},{at(4.0, 5.1)[1]:.1f} h-8 v{4 * 2 * u - 0.2 * u:.1f} h8" fill="none" stroke="{DIM}" stroke-width="1.5"/>\n'
    b += text(at(8, 13.4)[0], at(8, 13.4)[1], '16 keys: notes, pads or steps', 11, DIM)
    # R1..R3, joystick, B1..B3
    for k, (px, py) in enumerate(((13, 7), (15, 5), (17, 7))):
        x, y = at(px, py)
        b += circle(x, y, 0.72 * u, '#222c3c', VIOLET, 2) + line(x, y, x + 0.4 * u, y - 0.4 * u, VIOLET, 2.5)
        if k == 1:
            b += label(px, py, f'R{k + 1}', 0, -0.95 * u, VIOLET, 12)
        else:
            b += label(px, py, f'R{k + 1}', 0, 1.2 * u, VIOLET, 12)
    x, y = at(15, 8)
    b += circle(x, y, 1.15 * u, '#1d2636', '#6b7a93', 2) + circle(x, y, 0.55 * u, '#2e394d', '#8ea2c8', 2)
    b += text(x, y + 1.9 * u, 'JOYSTICK + push', 11)
    for px, s, fill in ((13, 'B1', PERF), (15, 'B2', SYNTH), (17, 'B3', REC)):
        x, y = at(px, 12)
        b += rect(x - 0.75 * u, y - 0.45 * u, 1.5 * u, 0.9 * u, '#222c3c', fill, 8, 2) + text(x, y + 4, s, 12, fill, 'middle', 'bold')
    for px, s, fill in ((13, 'Mod', PERF), (15, 'Shift', SYNTH), (17, 'Back', REC)):
        x, y = at(px, 12)
        b += text(x, y + 1.05 * u, s, 11, fill)
    # the microphone, between the screen and R2 (the case's front, not on the table)
    return svg(w, h, b, 'The front panel of the Ritual Machine (HWV2)')


# ---------------------------------------------------------------- the 16 keys, five ways
def layouts():
    cell, gap = 38, 4
    gw = 4 * cell + 3 * gap
    pad = 26
    names = [
        ('NOTES', SYNTH, 'SYNTH, PERFORM', [['C5', 'C#5', 'D5', 'D#5'], ['G#4', 'A4', 'A#4', 'B4'], ['E4', 'F4', 'F#4', 'G4'], ['C4', 'C#4', 'D4', 'D#4']]),
        ('PADS', PADS, 'PADS', [[str(r * 4 + c + 1) for c in range(4)] for r in range(4)]),
        ('STEPS', PERF, 'SYNTH, PADS', [[str(r * 4 + c + 1) for c in range(4)] for r in range(4)]),
        ('CHROMA', VIOLET, 'PADS', [['+12', '+13', '+14', '+15'], ['+8', '+9', '+10', '+11'], ['+4', '+5', '+6', '+7'], ['0', '+1', '+2', '+3']]),
        ('PUNCH', REC, 'PADS', [['A1', 'A2', 'A3', 'A4'], ['B1', 'B2', 'B3', 'B4'], ['C1', 'C2', 'C3', 'C4'], ['FXA', 'FXB', 'FXC', 'ALL']]),
    ]
    w = pad * 2 + len(names) * gw + (len(names) - 1) * 26
    h = 252
    b = ''
    for i, (name, col, where, rows) in enumerate(names):
        x0 = pad + i * (gw + 26)
        b += text(x0 + gw / 2, 28, name, 15, col, 'middle', 'bold') + text(x0 + gw / 2, 46, where, 10, DIM)
        for r in range(4):
            for c in range(4):
                x, y = x0 + c * (cell + gap), 58 + r * (cell + gap)
                s = rows[r][c]
                dim = name == 'PUNCH' and r < 3 and c > 1
                b += rect(x, y, cell, cell, '#232d3f', col if not dim else EDGE, 6, 2) + text(x + cell / 2, y + cell / 2 + 4, s, 11 if len(s) < 4 else 10, TEXT if not dim else DIM)
    b += text(w / 2, h - 14, 'Encoder A\'s click steps through the layouts a section has. Top row of each grid is the top row of keys.', 11, DIM)
    return svg(w, h, b, 'The 16 keys in the five layouts')


# ---------------------------------------------------------------- pies
def pies():
    pw = 300
    items = [
        ('Step menu', SYNTH, 'the sequencer page, push on a step', ['Edit', 'Note +/-', 'Paste', 'Clear', 'Setup', 'Tools', 'Copy', 'Chord']),
        ('Menu (Shift + Back)', PADS, 'the map of every screen', ['Rack', 'Sequencer', 'Pads', 'Presets', 'Setup', 'More', 'Synth', 'Sound']),
        ('A module on the map', PERF, 'push on a module', ['Edit', 'Insert', 'Audio to', 'Paste', 'Delete', 'Cables', 'Mod to', 'Add mod']),
    ]
    import math
    w, h = len(items) * pw + 20, 330
    b = ''
    for i, (title, col, sub, labels) in enumerate(items):
        cx, cy = 10 + i * pw + pw / 2, 175
        b += text(cx, 28, title, 14, col, 'middle', 'bold') + text(cx, 46, sub, 10, DIM)
        b += circle(cx, cy, 120, '#161c27', EDGE, 2) + circle(cx, cy, 26, '#222c3c', '#6b7a93', 2)
        for k in range(8):
            a = math.radians(-90 + 45 * k)
            b += line(cx + 28 * math.cos(a), cy + 28 * math.sin(a), cx + 108 * math.cos(a + math.radians(22.5)), cy + 108 * math.sin(a + math.radians(22.5)), '#2a3447', 1) if False else ''
            lx, ly = cx + 88 * math.cos(a), cy + 88 * math.sin(a)
            b += text(lx, ly + 4, labels[k], 11, col if k == 0 else TEXT)
        b += f'<path d="M{cx:.1f},{cy - 6:.1f} l-6,12 l12,0 z" fill="{col}"/>\n'
    b += text(w / 2, h - 12, 'Tilt the stick to a direction and push, or push, keep it down, tilt and let go. An item is always in the same direction.', 11, DIM)
    return svg(w, h, b, 'Pie menus: what is in each direction')


# ---------------------------------------------------------------- the workflow
def workflow():
    w, h = 900, 330
    b = ARROW_DEF

    def box(x, y, bw, bh, title, sub, col):
        s = rect(x, y, bw, bh, '#1a2230', col, 10, 2.5)
        s += text(x + bw / 2, y + 26, title, 14, col, 'middle', 'bold')
        for i, t in enumerate(sub):
            s += text(x + bw / 2, y + 46 + i * 15, t, 11, TEXT)
        return s

    b += box(20, 40, 190, 100, 'SYNTH', ['modular, FM, Strings', 'a sound, a sequencer', 'REC: what you play'], SYNTH)
    b += box(355, 40, 190, 100, 'THE LIBRARY', ['samples on the card', 'import/ folder, capture', 'every edit a version'], VIOLET)
    b += box(690, 40, 190, 100, 'PADS', ['64 pads in 4 banks', 'chop, edit, patterns', '3 FX chains'], PADS)
    b += box(690, 200, 190, 100, 'THE SONG', ['16 patterns, 64 entries', 'repeats, muted pads', 'saved by name'], PADS)
    b += box(355, 200, 190, 100, 'BACKTRACK', ['one pass of the song', 'a Sampler: Play: Song', 'loops under the synth'], PERF)
    b += box(20, 200, 190, 100, 'PERFORM', ['macros, joystick', 'quick pages on K1..K4', 'punch the effects'], PERF).replace('stroke-width="2.5"', 'stroke-width="2.5" stroke-dasharray="6 5"', 1)
    b += text(115, 318, 'on top of whichever section plays', 11, DIM)
    for (x1, y1, x2, y2, s) in ((210, 90, 355, 90, 'record, resample'), (545, 90, 690, 90, 'play on a pad'),
                                (785, 140, 785, 200, 'arrange'), (690, 250, 545, 250, 'Capture song')):
        b += line(x1, y1, x2, y2, DIM, 2, None, True)
        mx, my = (x1 + x2) / 2, (y1 + y2) / 2
        b += text(mx, my - 8, s, 11, DIM) if y1 == y2 else text(mx + 10, my + 4, s, 11, DIM, 'start')
    b += line(400, 200, 215, 142, DIM, 2, '5 4', True) + text(120, 172, 'plays under the synth', 11, DIM, 'start')
    return svg(w, h, b, 'The workflow: synth, library, pads, song, backtrack')


# ---------------------------------------------------------------- the modular signal path
def signal():
    w, h = 900, 330
    b = ARROW_DEF
    def mod(x, y, code, name, col):
        return rect(x, y, 86, 44, '#1a2230', col, 8, 2.5) + text(x + 43, y + 20, code, 14, col, 'middle', 'bold') + text(x + 43, y + 36, name, 10, TEXT)
    # per voice
    b += rect(14, 100, 520, 200, '#121823', EDGE, 12, 1.5, '6 5') + text(274, 120, 'once for each voice', 11, DIM)
    b += rect(560, 100, 326, 200, '#121823', EDGE, 12, 1.5, '6 5') + text(723, 120, 'once, on the sum of the voices', 11, DIM)
    b += mod(30, 140, 'OC', 'Oscillator', SYNTH) + mod(30, 220, 'SM', 'Sampler', SYNTH)
    b += mod(170, 180, 'FL', 'Filter', VIOLET) + mod(300, 180, 'SA', 'Saturation', VIOLET) + mod(430, 180, 'GN', 'Gain', VIOLET)
    b += mod(580, 180, 'DL', 'Delay', PADS) + mod(690, 180, 'RV', 'Reverb', PADS) + mod(800, 180, 'LM', 'Limiter', PADS)
    for x1, x2 in ((116, 170), (256, 300), (386, 430), (516, 580), (666, 690), (776, 800)):
        b += line(x1, 202, x2, 202, DIM, 2, None, True)
    b += line(116, 162, 150, 162, DIM, 2) + line(150, 162, 150, 200, DIM, 2) + line(116, 242, 150, 242, DIM, 2) + line(150, 242, 150, 204, DIM, 2)
    b += line(150, 202, 170, 202, DIM, 2, None, True)
    b += rect(806, 260, 70, 30, '#2a1a1d', REC, 8, 2.5) + text(841, 280, 'OUT', 13, REC, 'middle', 'bold')
    b += line(843, 224, 843, 260, DIM, 2, None, True)
    # modulators
    for i, (code, name) in enumerate((('LF', 'LFO'), ('EN', 'Envelope'), ('EG', 'Multi Env'), ('MS', 'Motion Seq'), ('VL', 'Velocity'), ('EF', 'Follower'))):
        x = 30 + i * 100
        b += rect(x, 20, 86, 44, '#1a2230', PERF, 8, 2.5) + text(x + 43, 40, code, 14, PERF, 'middle', 'bold') + text(x + 43, 56, name, 10, TEXT)
    for x, tx in ((73, 213), (173, 213), (273, 343), (373, 343), (473, 343), (573, 213)):
        pass
    b += line(73, 64, 190, 180, PERF, 1.8, '5 4', True) + line(173, 64, 215, 180, PERF, 1.8, '5 4', True) + line(273, 64, 340, 180, PERF, 1.8, '5 4', True)
    b += line(373, 64, 470, 180, PERF, 1.8, '5 4', True) + line(573, 64, 610, 180, PERF, 1.8, '5 4', True)
    b += text(660, 40, 'a modulator moves any value', 11, PERF, 'start') + text(660, 56, '(dashed: modulation, solid: audio)', 11, DIM, 'start')
    b += text(450, 320, 'A typical patch. The rack is free: any audio into any module, up to 24 modules and 48 cables.', 11, DIM)
    return svg(w, h, b, 'A modular patch: per voice, then shared')


# ---------------------------------------------------------------- the song and the backtrack
def song():
    w, h = 900, 300
    b = ARROW_DEF
    b += text(20, 26, 'PATTERNS (16)', 12, PADS, 'start', 'bold')
    for i in range(8):
        on = i < 3
        b += rect(20 + i * 52, 36, 44, 36, '#1a2230', PADS if on else EDGE, 6, 2) + text(42 + i * 52, 59, f'P{i + 1}', 12, TEXT if on else DIM)
    b += text(436, 59, '...', 12, DIM, 'start')
    b += text(20, 112, 'THE SONG (up to 64 entries)', 12, PADS, 'start', 'bold')
    rows = (('1', 'P1', 'x2', ''), ('2', 'P1', 'x2', 'pad 3 muted'), ('3', 'P2', 'x1', ''), ('4', 'P3', 'x4', 'pads 1, 2 muted'))
    b += text(30, 136, 'entry', 10, DIM, 'start') + text(100, 136, 'pattern', 10, DIM, 'start') + text(180, 136, 'plays', 10, DIM, 'start') + text(240, 136, 'muted pads', 10, DIM, 'start')
    for i, (n, p, t, m) in enumerate(rows):
        y = 146 + i * 34
        b += rect(20, y, 400, 28, '#1a2230', EDGE, 6, 1.5) + text(36, y + 19, n, 12, DIM, 'start') + text(100, y + 19, p, 12, TEXT, 'start') + text(180, y + 19, t, 12, TEXT, 'start') + text(240, y + 19, m or '-', 12, TEXT if m else DIM, 'start')
    b += text(20, 290, 'Play starts at the selected entry and stops after the last one. A mute by hand lasts until the next entry.', 11, DIM, 'start')
    # backtrack
    b += line(430, 200, 520, 200, DIM, 2, None, True) + text(475, 190, 'Capture song', 11, DIM)
    b += rect(520, 150, 360, 100, '#1a2230', PERF, 10, 2.5) + text(700, 176, 'BACKTRACK', 14, PERF, 'middle', 'bold')
    # a waveform
    import math
    pts = []
    for i in range(0, 320):
        a = 14 * abs(math.sin(i / 9.0)) * (0.35 + 0.65 * abs(math.sin(i / 47.0)))
        pts.append((540 + i, 218, a))
    b += ''.join(line(x, y - a, x, y + a, PERF, 1.5) for x, y, a in pts)
    b += text(700, 270, 'one pass of the chain, at its tempo', 11, DIM)
    return svg(w, h, b, 'Patterns, the song list and the backtrack')


# ---------------------------------------------------------------- catch mode
def catch():
    w, h = 900, 250
    b = ARROW_DEF

    def bar(y, label, value, knob, caught, note):
        x0, bw = 120, 380
        s = text(20, y + 14, label, 12, TEXT, 'start')
        s += rect(x0, y + 4, bw, 14, '#1a2230', EDGE, 4, 1.5)
        s += rect(x0, y + 4, bw * value, 14, '#2a6a4a' if caught else '#2a3447', 'none', 4, 0)
        if not caught:
            s += f'<path d="M{x0 + bw * knob:.1f},{y + 2} l-6,-10 l12,0 z" fill="{PERF}"/>\n'
            s += line(x0 + bw * knob, y + 4, x0 + bw * knob, y + 18, PERF, 2)
        else:
            s += f'<path d="M{x0 + bw * knob:.1f},{y + 2} l-6,-10 l12,0 z" fill="{SYNTH}"/>\n'
        s += text(x0 + bw + 16, y + 15, note, 11, DIM, 'start')
        return s
    b += text(20, 26, 'Catch mode: a knob does not write a value until it has reached it', 13, TEXT, 'start', 'bold')
    b += bar(50, '1  you open', 0.62, 0.15, False, 'value 62 %, knob at 15 %: the LED is dim')
    b += bar(100, '2  you turn', 0.62, 0.45, False, 'nothing changes yet; a small arrow shows the way')
    b += bar(150, '3  it meets', 0.62, 0.62, True, 'caught: the LED lights up')
    b += bar(200, '4  from here', 0.80, 0.80, True, 'the knob drives the value')
    b += f'<path d="M0,0" />'
    return svg(w, h, b, 'Catch mode')


def main():
    write('panel.svg', panel())
    write('layouts.svg', layouts())
    write('pies.svg', pies())
    write('workflow.svg', workflow())
    write('signal.svg', signal())
    write('song.svg', song())
    write('catch.svg', catch())


if __name__ == '__main__':
    main()
