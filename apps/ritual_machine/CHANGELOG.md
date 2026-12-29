# Update log: the Ritual Machine

What changed for the player and, under "For developers", in the app's code. The library's changes: [framework/CHANGELOG.md](../../framework/CHANGELOG.md).

## beta 3.0 (2026-12-29)

The fifth beta, for the second prototype (HWV2). Everything between here and beta 2.1 below is in it. The main lines:

- **A new navigation**: the sections SYNTH, SYNTH 2, PADS and PADS 2, quick pages on K1..K4, pie menus.
- **Songs and the backtrack**: songs saved by name; a captured song or any sample loops under the synth, with Fit and Overdub.
- **Play modes, six sequencer types, MIDI in and out.**
- **New modules**: Transient, Looper, Scope, Random, Note Follow, Slew, Math, Func, Range, Pitch Quant; tempo sync on the LFO, Random
  and the timed effects.
- **The simulator in a web page.**

## 2026-12-28: Paulstretch runs again

- **Paulstretch, and the Tonal Stretch / Pitch / Fit, were refused** ("Busy, no card or no memory"): the memory they need was no longer free. They now take it from the engine's
  memory for the length of the job, as recording does. Nothing is unloaded.
- **A long job no longer restarts the machine** while the screen is busy (a Paulstretch on the backtrack): it now leaves the screen its time.
- **Paulstretch on a sample that is too long** says how long it may be at the chosen factor (the result is 2 min 46 s at most, at 48 kHz).

For developers: `render_job.cpp` borrows with `engine_synth_borrow` (keeping 64 KB free for a graph), else from the system's PSRAM, else the engine's last bytes.

## 2026-12-28: the backtrack's Start and End, and its sample's EDIT page

- **Start** and **End**, on the OUT's page: the part of the file that loops. While you set them the picture is the whole sample. **Snap** puts them on a zero crossing (Zero), an attack (Attack), or where you turn them (Off). The file itself is not changed.
- **Length** stays as it is while you move them, until the loop would play more than half an octave off its speed: then the nearest length is taken (half of a 2-bar loop becomes 1 bar).
- **Edit sample**, on the same page: the pads' EDIT page on the backtrack's sample (Crop to Start and End, fades, pitch, reverse, its versions ..). The song plays the new version at once.
- **Undo** on the OUT's page takes an edit off too. Every step gives back the Start and End it had.
- Fit and Overdub work on the part that loops.
- Fixed: **Ver** on a Sampler's EDIT page showed another version without the Sampler taking it.

For developers: ADR-093. `backtrack_t.start` / `end`, `backtrack_set_part`; `SMP_ED_TRACK`, `app_track_version`; `audio_track` and `audio_track_from` have the part, `audio_render_part`; `pads_ui_trim_of`, `pads_ui_overview`. track.cfg has `start` and `end` lines (none: the whole file).

## 2026-12-27: Fit: the backtrack at your tempo, its pitch kept

- **Fit**, on the OUT's page: a push makes a version of the loop that lasts its Length at the machine's tempo, without changing its pitch. Left / right chooses **Beat** (drums) or **Tonal** (chords, pads).
- Another Fit starts from the loop as it was before the last one, so changing the tempo several times does not wear the sound out. At the loop's own tempo you get the loop itself back.
- **Undo** takes a Fit off too.
- The loop's ends still meet after a Fit.

For developers: ADR-093, step 3. `app/app_fit.c` on app_render.c's job (`RENDER_TRACK`); `app_version_name` is shared by the EDIT page, the overdub and Fit; `ui.track_fit` / `track_tonal`.

## 2026-12-27: overdub on the backtrack

- **Overdub**, on the OUT's page: a push records one pass of the loop with what you play over it, from the loop's next start. The result becomes the backtrack at a later start of the loop. A push meanwhile gives it up. With the sequencer stopped, it starts it.
- **Undo** takes the last layer off, back to the level it had, also after a restart. Nothing is overwritten: every layer is a new version of the sample.
- The backtrack's Lvl is recorded into the layer, then goes back to 100 %. The synth is recorded in mono.
- A pass that is not whole (stopped, another tempo, a card too slow) is thrown away, and the machine says why.
- **Clean up** no longer deletes a sample version that only another song's backtrack uses.

For developers: ADR-093, step 4. `app/app_overdub.c`; `audio_capture_start_loop`, `audio_track_from`; `ui.track_req` / `track_dub` / `track_layers`. `screen_draw`: a disabled row that is still drawn counts as the list's top.

## 2026-12-27: a page for the backtrack on the OUT

- **Any sample can be the backtrack.** On the map, push the OUT > **Edit**: File (the browser), Play, **Lvl**, **Length** (how many bars the file is; one is proposed from the tempo) and Remove. The song keeps them.
- **The backtrack follows the tempo**, its pitch with it. Before, it was silent at any tempo but its own.
- **A tape reel at the OUT's side** on the map: red with a backtrack, grey when it is off, an empty rim without one. The strip names the file.
- The OUT's menu starts on Edit; Insert is the item after it.

For developers: ADR-093, step 2 and Repitch. `core/backtrack.h`, `core/scr_out.c`, `uw_reel`, `BROWSE_TRACK`; `audio_track(index, ticks, level)`; track.cfg has a `level` line (none: 100). "Clean up" keeps the backtrack's versions.

## 2026-12-27: the backtrack is heard while you record

- **The backtrack plays on while the synth is recorded**, and is not in the recording. Before, it went silent from the moment a recording was armed. "Record at a sound" waits for the synth, not for the backtrack.
- A sound with 8 cables into OUT has its backtrack too.
- **The Sampler's Play: Song is gone** (its SLICE page has Slc, Mode, Edit): the backtrack goes to OUT. A saved sound that used it loads, with that Sampler silent.

For developers: ADR-093, step 1. The backtrack's player goes to `MasterOut`'s monitor input; `MP_SM_PLAY` and `rack_slot_is_track` are gone.

## 2026-12-27: the site has its own address

- The machine's site is at **https://sevenist.github.io/ritual-machine/**. The simulator (**/sim/**) and the installer (now in **/install/**) keep their addresses here.

For developers: its files are no longer in this repository; `.github/workflows/flasher.yml` builds the simulator and the installer only.

## 2026-12-27: Res and Drv glide, tenths of a dB, PW / Timbre and Morph from 0 to 1

- **The filter's Res, the Saturation's Drv and Out glide** to a new value (about 20 ms, like Cut) instead of jumping to it.
- **Drv and Out show tenths of a dB**, and a fine step (Shift + joystick left / right) is 0.1 dB. A normal step is still 1 dB.
- **PW / Timbre runs 0.00 .. 1.00** (it was 0.05 .. 0.95), on the oscillators and on Strings' PW. Where an oscillator was silent or nearly at an end of Timbre or Morph, the end of the knob is
  mapped onto what still sounds: Pulse, Clock, Terra, Grain, PNoise. The values between play as before, except the outer fifths of Clock's Timbre (the top one) and Grain's Morph.
- **Wind** needs breath: its whole Timbre and Morph ranges are mapped onto the part where the reed speaks, at every key. A sound that uses it plays louder and brighter at the same values.
- **Strng** at Timbre 0 could start with its two oscillators cancelling each other: they start together there now.

For developers: `osc_ends` in rack.c (`rack_osc_timbre`, `rack_osc_morph`, `rack_pulse_width`), read by the graph and the previews. Cables add to the mapped value. Tests: test_osc_ends.cpp.

## 2026-12-27: the simulator in a web page

- **https://sevenist.github.io/SevenistSynth_RitualMachine/sim/**: the machine in a browser, HWV2's board, with the five demo samples on its card. Nothing to install; sound starts with the "Switch on" button, for browsers
  allow none before a click. The card is kept in the browser (sounds, patterns, samples; "Erase the card" starts afresh), .wav / .mp3 files dropped on the page join the sample library, one finger works on a touch screen.
  The sound comes about 80 ms after the key. Not in it: the microphone, several fingers at once, F12 (the card out).

For developers: `build_web.ps1` (Emscripten, to `build/web`), `web/index.html` (the page), `main_sim.c` (`web_frame`, in place of the loop), `sim_samples_step` (the loader thread's round, called between the renders),
`engine_synth_set_wait` (what a section switch does while it waits for the audio thread; by default it sleeps, as before). Published by `.github/workflows/flasher.yml` with the installer.

## 2026-12-27: tempo sync, the chorus' Rate and Depth, more saturation

- **Sync** on the LFO, Random, Tremolo, Phaser, Flanger and Delay: **Off**, or a note length at the machine's tempo (8 bars .. 1/32T, dotted and triplet; the delay 1/2 .. 1/32T). While it is on, the **Rate** (the
  delay's **Time**) knob steps through the note lengths; its Hz / ms are kept and come back with Off. The tempo is followed as it changes, an outside MIDI clock's too, and it counts with the sequencer stopped.
  An effect, and an LFO or a Random shared by all the voices, follows the clock's place: on the beat, reached without a jump. A voice's own LFO starts with its note. A synced LFO does not listen to a cable into its Rate.
  A delay longer than its 1 s line at a slow tempo is halved until it fits, so the echo stays on the grid.
- **Chorus: Rate and Dpth.** Rate is a factor of the mode's own speed (x0.1 .. x10, the Hz beside it), Dpth 0 .. 165 % of its depth; both can be modulated, like Mix. As new they sound as before.
- **Saturation: Auto** brings the level back as **Drv** goes up (steady: it follows the knob, not the sound, so it does not pump); **Out** stays a trim after it. Off as before.
- **Five more curves:** **Soft** (a rounder knee than Tanh), **Fuzz** (gated and lopsided), **Tri** (a triangle fold), **Cross** (a dead zone round zero), **Wrap** (over the top, back from the bottom).
- The Saturation's page is two now: **SAT** (Mod, Drv, Auto, Out, Mix) and **SAT LOFI** (Bits, Rate). Older sounds load and play as before.

For developers: `rack_sync_index / _len / _beats`, handled in `rack_mparam_adjust / _norm / _set_norm / _reset / _format`, so every knob, quick page and macro steps the lengths; the new values are appended to each module's. ADR-092.

## 2026-12-26: polymeter on the pads' sequencer

- **A lane of its own length per pad** (Back + pad, the track's tools: **Lane -** / **Lane +**): the pad plays its steps 0 .. n - 1 round, whatever the pattern's length, so a pad on a lane of 3 or 5 steps
  drifts against the pattern and against the other lanes (a hat on 5 over a kick on 16). The lane runs on the clock of the run (it starts again with a new pattern, the same pass after pass), follows the pattern's
  direction (forward, backwards, ping-pong; random picks inside the lane), and "Lane +" up to the pattern's length is the pattern's own again. A lane is at most as long as the pattern.
  On the STEPS grid the steps past the lane are dotted (a hit left there is dim and does not play), the playhead of the pad selected runs on its lane, and a take recorded live on that pad writes its lane's step.
  Shift goes round the lane; a copied track brings its lane; Clear keeps it; Undo takes it back. Saved with the pattern as a line `lanes <pad>=<steps> ..` (a pattern of before reads as no lanes).

For developers: `pseq_pattern_t.lane[64]` (1 KB more for the 16 patterns), `pseq_lane_len / _set / _step`; `Engine::pseq_lanes` (`Cmd::PadSeqLanes`, sent after the hits, with the queued pattern's when queued) and `PadSequencer::lanes`.

## 2026-12-26: recording works again, a lighter reverb

- **Recording was refused every time** ("Busy, no card or no memory"): the memory it needs was no longer free. It now takes it from the engine's
  memory for the length of a take.
- **A slow card write no longer cuts a gap in a take.** The card stalls for up to a second or so now and then; the machine now holds 1.5 s of
  sound while it waits (0.37 s before). In the Pads section, where memory is tight, it holds 0.74 s or 0.37 s, and a long stall can still lose a piece.
- **The reverb costs about 40 % less CPU** and a playing Looper about 40 % less, with the same sound: with four voices of the startup patch the
  load went from 98 % with dropouts to 82 % without.

For developers (measured on HWV2, branch `optimize/firmware`; numbers in docs/OPTIMIZATION_PLAN.md):

- The capture ring and job are borrowed from the engine's bulk heap (`engine_synth_borrow`), the ring 65 536 / 32 768 / 16 384 frames by what
  is free, else from the system heap.
- The fast heap is in internal RAM again (15 KB): the minimum is 12 KB, and the bulk heap is not rounded down to 32 KB steps any more.
- `Reverb::tank` in IRAM (it was left in flash, called every tank sample); the Looper's playback a loop of its own in IRAM; one scratch buffer
  for `cordic_polar_bins` (6 copies before).
- The profiling build (`hwv2_perf`) links again: there, `app` is in PSRAM.
- Serial: `rec start S [keep]` / `rec stat` / `rec stop` (a take that runs beside other commands), the ring's peak in `pad rec`'s reply.
  `board_serial.py` keeps DTR raised on Linux (the native port sent nothing without it).

## 2026-12-26: step conditions, nudge, the follower as a comparator, the scope

- **More conditions on a step** (the step's **Play** field, after "k of n"): **1st** / **Not 1st** (the first pass of the run), **Pre** / **Not pre** (the step before it played, or did not: a step
  that a chance or a condition skipped did not), **Fill** / **Not fill**. **Fill** is a setting of the sequencer's setup list (last line): while it is On the Fill steps play and the Not fill ones do
  not, a fill you switch on in the middle of a loop. The sample sequencer reads the same flag.
- **Nudge** (the step's field after Play, on every type but the Tree): the step is late by 0 .. 50 % of a step, in fives ("On time" at 0): a lazy snare, a hat behind the beat. The note keeps its length, a
  ratchet moves with it. Not earlier than the step, and not on a slide or a tie. Saved with the pattern (older patterns read as before).
- **The Looper** (module **LP**, Space; one shared module, 576 KB of PSRAM: a loop of 3 s at the most, so a bar at 80 BPM or more, two bars at 160 or more; a longer one is cut to 3 s and runs off the bars): Mode Clear / Rec / Play / Dub, Len (half a bar .. 4 bars), Lvl, Fb. **Rec** waits for the next bar line when the clock runs (at once when it is stopped), records Len, then plays the loop over the sound by itself; **Dub** adds the sound to the loop (Fb of the old loop stays); **Play** plays it as it is; **Clear** forgets it. On the bars it follows the clock (a stop and start lands where the clock is). The loop belongs to the module: a rebuild that keeps the Looper keeps its loop; a new one is empty. The page's picture shows what it is doing (WAIT for the bar line, REC, PLAY, DUB) and where it is in the loop.
- **Note repeat on the pads** (TONE page, **Rpt**): Off, 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32. Held by hand, the pad starts again on the clock's lines (the push is the first start; the first line is not within half a step of it), and stops with the key. The clock stopped: at the tempo from the push. Not on a Toggle pad, a grid or Sync pad, or the sequencers' hits. Saved with the pad (`repeat 16t`).
- **Nudge on the pads' sequencer** (a hit's field after Pit, 0 .. 45 % of a step in threes, "On time" at 0): the hit and its ratchet are late; the pad's length follows it. Saved as the hit's last number
  (`hit .. <pitch> <nudge>`); a file of before reads as on time. A full pattern of 160 hits with every value at its extreme no longer fits the card file (27 characters a hit): a nudge on every hit of it needs a smaller pattern.
- **The Follower's Mode: Gate** (a comparator): the follower's level against **Thr** (on above it, off under 70 % of it), the output a gate that drives any parameter: an audio-to-gate. Its Atk / Rel set how
  fast it answers and how long it holds. Env mode is as before.
- **Scope** (code SC, Add / Insert > Level): a module that passes the sound through untouched and draws what plays through it, live, on its page (Cyc: how many cycles). A flat line while silent.

## 2026-12-26: the sequencer click

- **A click once per loop of a sequence is gone.** Recorded on the board through the EVO16 (the line in, AUX0): the Init 303 on a 2 s pattern clicked at one step of every loop (6 to 21 times the
  high-frequency energy around it, a single-sample step from +0.09 to +0.025). The cause: a step where the note ends and the next one starts in the same instant (a tied or full-gate step) restarted
  the voice from zero while its sound was still going out: the oscillator's phase, the envelopes' level and the filter's memory were cleared. Now a voice that still sounds keeps all three
  (the envelopes start their attack from the level they have, the oscillator runs on); after the fix the same recording has no click, in mono and in poly.
- A voice that starts from silence is as before (a fresh start, a hit from zero); the percussive oscillators (Karp, Kick, snares, hats) still re-strike at every note, as they should.

## 2026-12-26: the transient shaper

- **Transient** (code TS, Add / Insert > Level, in the synth rack and in the Pads FX chains): the attack and the tail of a hit, apart. **Atk** and **Sus** go from -100 to +100 %:
  Atk up makes the first milliseconds of every hit louder (a snare that snaps, a kick that clicks), down softens it; Sus up lifts what comes after (a longer, fuller body), down dries it
  (a tighter hit). **Spd** (Fast, Mid, Slow) is how fast it follows: Fast for clicks and hats, Slow for pads and long bodies; **Out** trims the level after it.
- It works on how the sound changes, not on how loud it is, so a quiet hit is shaped as a loud one is, and a steady note or a held chord passes untouched. It is stereo linked in a shared
  place (one gain for both sides), and per voice in a branch.
- **Atk and Sus take a modulator** (an LFO, an envelope, a sequencer lane: Tgt / Prm Atk or Sus, a full cable = 100 %), and the page's graph shows a hit and what the module makes of it.
- For developers: engine `TransientShaper` (`T_TRANSIENT` / `T_TRANSIENT_V`, `TSH_*`, fx2_modules.h): a fast and a slow peak follower, their ratio from the compressor's log table, integer
  throughout. `MOD_TRANSIENT`, `MP_TS_*`. ADR-089. Tests: `transient_shaper_*` (framework/tests/test_fx_effects.cpp), `a_transient_shaper_*` (tests/engine/test_graph_engine.cpp),
  `pads_fx_a_transient_shaper_*` (test_pads.cpp), `transient_shaper_is_an_fx_*` (tests/ui/test_processors.c). Not flashed, not heard; the cost (3500 cycles a block in rack_fx_load_pct) is an estimate.

## 2026-12-25: the compressor's sidechain

- **The Compressor takes a key.** In the synth rack it has a **second audio input, "key"**: cable a module's audio to it (the second cable into a compressor goes to
  the key by itself; Audio to > the compressor > its input shows `in` / `key`). With the key cabled, the compressor listens to that instead of its own signal and ducks
  its signal by what it hears: a kick (a Sampler on a track, the Input, an oscillator) pumps a bass or a pad. With nothing on the key it works as before. The key
  can come from a voice or from a module that runs once (Para); the compressor can run either way.
- **In the Pads FX chains**, where there are no cables, the compressor's cog has **Key**: Own (as before), or **Dry / A / B / C**, the pads' bus: send the kick pad to Dry
  and the pad you want pumped to A, put a Compressor in FXA with Key = Dry.
- **KeyHP** (the cog, both places): a high-pass on what the detector hears (Off, 60, 100, 150, 250, 400 Hz), so the key's lows (or a bass on its own) do not drive
  the gain. It also works without a key cable.
- For developers: engine `Compressor` has 2 x CH inputs now (the key after the signal; unplugged = `ctx.silence`) and `CMP_KEYHP`; `MP_CP_KHP` / `MP_CP_KEY`,
  `rack_audio_input_name`, `rack_comp_keyhp`; rack_graph.cpp feeds port 1 to the key, and the Pads chain takes the bus. ADR-088. Tests: `compressor_key_*` (framework/tests/test_fx_effects.cpp),
  `a_compressors_key_cable_*` (tests/engine/test_graph_engine.cpp), `pads_fx_a_compressor_can_be_keyed_by_the_dry_bus` (test_pads.cpp), `compressor_cog_*` (tests/ui/test_cog.c).
  Not flashed, not heard; the cost of the key (a few more integer operations per sample) is not measured.

## 2026-12-25: the pitch quantizer

- **Pitch Quant** (code QN, in Add mod > Math): a modulator with an input, like Slew, Math, Func and Range. Aim a modulator (a Random, a Note Follow, an LFO) at its **In**,
  aim the Pitch Quant at an oscillator's pitch, and the pitch it adds lands on the notes of a scale. Its page: **Scl** (Chrom = every semitone, Major, Minor, Dorian, Phryg,
  Lydia, Mixol, Locr, HarmM, MelM, MajP, MinP, Blues, Whole), **Root** (C .. B, moves the scale up), **Mode** (Near, Down or Up when the pitch is between two notes; a tie
  goes down), **Span**; its DEST page is the usual Tgt / Prm / Dpth.
- The modulation is an offset from the key you play, so the scale is counted from the played note (Root C: the key itself, a major second, a major third ...), not from a C.
  **Span** is how many semitones the input's full +-1 stands for. **Auto** takes it from the Dpth of the Pitch Quant's target (a pitch in st, a cutoff in octaves x 12), so a Random
  at depth 1 into a Pitch Quant at Dpth 12 st plays whole notes of the scale across one octave up and down; 12, 24, 36, 48 and 96 st fix it (then keep the Dpth the same).
- For developers: engine `Quant` (`T_QUANT_V / _G`, `QNT_*`, synth_modules.h), `MOD_QUANT` / `MP_QN_*` (rack.h), `rack_quant_span`; Auto is worked out in
  rack_graph.cpp from the first target's cable. ADR-087. Tests: `quant_*` (framework/tests/test_math_mods.cpp), `quantizer_puts_...` (tests/engine/test_mod_processors.cpp),
  `pitch_quant_is_a_modulator...` (tests/ui/test_processors.c). Not flashed, not heard; the cost row is in module_costs.py ("QN voice").

## 2026-12-25: sleep mode

- **Sleep mode:** SETUP > MACHINE > **Sleep** is the idle time (Off, 1, 2, 5, 10, 15, 30, 60 min; 10 until you change it), **Sleep now** goes at once. Asleep, the codec is
  powered down and the speaker shut off, the screen shows the logo (the boot image, its colour moving on) with twinkles, and the LEDs run a slow colour wave. A key, push,
  encoder step, a knob you move, or MIDI wakes it; that touch is not acted on, and the sound is back after about half a second. Nothing playing, no held note, no recording and
  no question on the screen: only then does the idle time count.
- For developers: `app_sleep.c`, `power_audio_sleep` (hal_power.h), `codec_es8388_sleep`, `board_audio_sleep`; serial `sleep` / `wake`; `cfg.sleep_min`, `ui->sleep_req`. ADR-086.
  Tests: `tests/ui/test_sleep.c`.

## 2026-12-25: the click 100 to 200 ms after a note

- The board's output no longer rests on digital zero: a silent buffer goes out as a constant +1 LSB (inaudible), which stops the click the ES8388 made once its
  input had been silent for a while (the engine's stream had no step; found with the scope, the dump and the codec's registers). Library: framework/CHANGELOG.md.
- For developers: serial `codec regs`, `codec reg R [V]` read and write the ES8388's registers (SERIAL_COMMANDS.md).

## 2026-12-24: Edit in rack on a pad's EDIT page, and a 303 for a new Modular sound

- **Edit in rack** (a pad editor's EDIT page, the last row): the pad's sample goes to the synth on a **Sampler** of a new sound, through a **filter** (open) and the **amp**
  (a Gain and its envelope) to the output, the map on it: no searching the folders to resample it through the rack. It asks first unless nothing is lost (a preset
  you have not changed); a sound that is such a Sampler already takes the next sample on it and keeps its filter and amp as set.
- **Init** on the Modular engine (and the first Modular sound of an engine) is now **a simple 303**: a saw (down an octave), a resonant ladder low-pass opened by its own
  decaying envelope, the amp; mono with a 50 ms glide and legato, so a held note slides. The device still starts with the four-engine patch.
- **Slower Arp / echo rates**: the Rate row goes down to 1/2, 1/2T, 1/4 and 1/4T (a note every two beats .. every two thirds of a beat), in order of length. Saved sounds keep their rate.
- **Tempo** steps by 1 BPM (was 5) on the SEQ SETUP page and the macros.
- **A note let go on a patch with no amp** (no Gain and envelope) fades out over 20 ms instead of 8: the 8 ms fade ticked on bass notes.
- **Ladr filter** no longer breaks into a loud fizz with a high Res above about 13 kHz: the resonance gives way there (it was unstable at fs / 2).
- **EQ3** no longer clicks when a dB value changes: the filters move to the new setting over 10 ms.
- For developers: `rack_init_303`, `rack_init_sample` (`rack.c`), `app_sample_to_rack` (`app_preset.c`), `ui->pad_rack_req`. ADR-084.
  Tests: `tests/engine/test_init_303.cpp`, `tests/ui/test_pads.c`, `tests/ui/test_preset.c`.

## 2026-12-24: the Voices page, voices that come back, a screen that keeps up

- **Voices page** where the Presets page was (F2 again, or Voices in the menu): Voices, Glide, Legato and the play mode, with the processor's estimate, the
  voices that fit and the load now. The presets stay on SOUND.
- Fixed: after the voice limiter had cut voices, full chords often stayed cut until the voice count was changed.
- Fixed: hanging notes when SeqIn was switched while the sequencer played, or Latch switched off with keys down.
- Fixed: the screen hardly moved while a knob was being turned.
- For developers: ADR-083; `audio_cpu_estimate` / `audio_cpu_live`; `scr_play.c`; `APP_FRAME_DEFER_MS`.

## 2026-12-23: pies in rounded boxes, and the stick alone picks

- **All the way out picks:** push the joystick to the end of its travel towards an item and it is picked, as its push did. Tilt part way to highlight only;
  the push still works. After a pick the stick has to come back to the middle before it picks again.
- **The stick takes the nearest item** (a direction without one no longer does nothing), and a ring in the middle shows where the stick is.
- **Insert and Add mod by category:** a pie of categories, then a scrolling list of that category's modules (up and down, push). Back goes a step back.
  With Menus on List it is as before (left / right the type).
- **Bigger boxes** in the pies, their text centred. Fixed: up did nothing in the list of modules.
- **The stick highlights nothing:** only the charge-up shows what it picks. The highlight is for a push and the encoder.
- **Charge-up:** holding the stick all the way fills the box over 0.35 s; let go sooner and nothing is picked.
- **Delete asks first:** a module's Delete, a Strings voice's Remove and a Tree's Delete node ask "Delete ...?" with No focused. No goes back to the menu.
- **See-through:** each item is in its own rounded box; the screen under the pie stays visible (no more menu background), darkened so the boxes stand out.
- For developers: `pie_draw` takes the stick's position; `popup_stick`, `popup_point_near`, `pie_nearest` (framework); `JOY_PICK`, `JOY_PICK_MS`
  (`core/bindings.h`); `joy_pie` / `joy_pie_poll` (`app/app_input.c`); `ui->del_ask`, `ui->del_ok`, `delete_asked` (`app/app_actions.c`). The highlighted box has a black edge. ADR-079, ADR-080.
  A new module type goes into a category in `k_cats` (`scr_map.c`); left out, it is under Other.
  Tests: `tests/ui/test_pie.c`.

## 2026-12-24: Para is in the module's pie, not on the SOUND tab

- **Para** is an entry of a module's pie (down-right, where the voice has Stack) for every module that can run once: a push steps **off, legato, retrig, off**;
  the pie stays open and its title says which ("FL: Para retrig"). The list menu (Menus: List) and the PORTS tab have it as before. The SOUND tab's Para and Trig
  rows (2026-12-23) are gone: it was not the place anyone looked.
- For developers: `para_cycle`, `PIE_CAND` (`scr_map.c`); the SOUND rows are back where they were before ADR-078 (tests that count rows). ADR-082. Tests: `tests/ui/test_pie.c`.

## 2026-12-23: a Fine target and a Qnt option for the oscillator's pitch modulation

- **Fine** is a new modulation target of the oscillator (in cents): a modulator can now move the fine tune, apart from Pit (semitones).
- **Qnt** on the oscillator's TUNE page: **Off** (the default; as before) a Pit modulation glides between the semitones, **Semi** it steps in whole semitones
  (a Random or an LFO then plays scale steps). Fine is always smooth.
- For developers: `OSC_FINE`, `OSC_PSNAP` (and the OSCX_ and MI_ ones), `pitch_mod_read` (builtin.h), `MP_OC_PSNAP`; ADR-081.
  Tests: `framework/tests/test_math_mods.cpp`, `tests/engine/test_pitch_mod.cpp`.

## 2026-12-23: the voice limiter

- **The voice limiter:** the machine now keeps the voices that fit. When a sound takes too much of the audio time (a long chord on a heavy sound), it ends
  the voice that has been released longest (else the oldest) and plays on with fewer; a new key past that takes the place of the oldest. It gives the voices
  back after a second with room. No more audio tears from too many voices: **Voices** is now the most the sound may use (and 1 stays mono).
- Serial: `limiter 0|1` (alone: the cap and the voices it ended); the [AUDIO] line has them too.
- For developers: `Engine::feed_load`, `voice_limit`, `limit_sheds` (framework), `engine_synth_feed_load` (the app's bridge, called from audio_esp32.cpp's render);
  ADR-078. Tests: `framework/tests/test_voices.cpp`.

## 2026-12-23: Slew, Math, Func and Range: modulators with an input

- **Four new modules that take a modulation IN** (the first the rack has): **Slew (SL)** a lag with Rise and Fall (0.1 to 10000 ms, Mode Exp or Lin),
  **Math (MA)** A op B (A+B, A-B, AxB, Min, Max, Mean, |A-B|, A>B), **Func (FU)** (Abs, Neg, 1-x, x^2, x^3, Sqrt, Sign, Rect+, Rect-, Quant, Floor, Wrap;
  Stp: the divisions of Quant and Floor), **Range (RA)** (In Lo / Hi onto Out Lo / Hi, a curve, Clmp), the catalog's modules of the same names.
- **How to wire one:** the input is a value other modulators are aimed at. On a modulator's DEST page choose the Slew (Tgt) and its **In** (Prm); a Math has
  **A** and **B**. Several sources into one input add up, and with none the input is the module's own base value (Math's A and B rows; the others: 0).
  Then the module's own Tgt / Prm / Dpth send the result on, like an LFO. The depth into an input is 1.0 = the source as it is (up to 2.0). Chains of any
  length work (Random into Slew into Func into the filter's cutoff); a loop between them is cut by a block of delay.
- Where the end of a chain runs once (a reverb's Mix), the processors and their sources run once too; a processor that sends nowhere is not built.
- For developers: `MOD_SLEW / MATH / FUNC / RANGE`, `MP_SL_* / MA_* / FU_* / RA_*`, engine `Slew`, `MathOp`, `Func`, `Range` (synth_modules.*), the mapper's
  processor pass in rack_graph.cpp; tests `tests/engine/test_mod_processors.cpp`, `tests/ui/test_processors.c`, `framework/tests/test_math_mods.cpp`.

## 2026-12-23: two modulators: Note Follow and Random

- **Note Follow (NF)**: the key's pitch as a modulation, like a filter's key tracking. **Ctr** (C1 to C7, C4 by default) is the key where it is zero,
  **Span** (1 to 8 octaves) the distance over which **Dpth** is reached; Dpth is in the target's unit and may be negative (closing on high notes).
  Aimed at a filter's cutoff it is key tracking; at an oscillator's pitch it stretches or squeezes the keyboard (odd scales). It follows a glide.
  Where its target runs once it follows the newest key.
- **Random (RN)**: **Mode** Step (a new value Rate times a second, held), Smth (the same with a line from one to the next), Note (a new value on each
  key, each voice its own) or Nois (a value every sample); **Rate** 0.05 to 30 Hz, **Slew** 0 to 1000 ms (rounds the steps, darkens the noise),
  **Pol** Bi / Uni, **Dpth**. Every Random has its own sequence. Cost on the board: 3.3 to 5.5 k cycles for 4 voices (an LFO: 7.2 k), Note Follow 0.8 k.
- Add them like any modulator (the map's + on a module, or the rack's). Manual: appendix B (modules). For developers: `MOD_NOTEFOL`, `MOD_RANDOM`,
  `MP_NF_*`, `MP_RN_*`; engine `KeyMap` and `Random` (framework/engine/modules/synth_modules.*), `tests/engine/test_mod_sources.cpp`, `tests/ui/test_sources.c`.

## 2026-12-23: play modes: arp, chord, harmonizer, echoes and a scale snap

- **SOUND, under Op: Play** Off / Arp / Chord / Harm / Echo, **Snap** (a note out of the keyboard's scale moves into it: Near / Down / Up) and
  **SeqIn** (the sequencer's notes too). Saved with the sound. Only the rows of the mode on show appear.
- **Arp:** Up, Down, Up/Dn, Random, Played, Chords; 1 to 4 octaves; Rate, Gate, Swing; Latch. On the machine's clock, or its own with the
  transport stopped. **Chord:** one key plays a chord (the 14 of the step entry, a Triad or 7th of the keyboard's scale), with inversions.
  **Harm:** two notes added, in semitones or steps of the scale. **Echo:** 1 to 8 repeats, each quieter. Manual: chapter 11, Play modes.
- MIDI OUT carries an arp's and echoes' notes (the raw keys are then not sent). Serial: `play` (SERIAL_COMMANDS.md).
- Found on the board and fixed: an echo's end cut a key still held on the same pitch.
- Built and host-tested only: not heard on the board.
- **For developers**: `NoteFx` (framework/engine/core/note_fx.*), `Engine::set_note_fx`, `play_cfg_t`, `CFGP_PLAY..CFGP_ECHO_DECAY`,
  `note_fx_of` / `send_note_fx` (engine_synth.cpp). Tests: framework/tests/test_note_fx.cpp, tests/engine/test_play_mode.cpp, tests/ui/test_play.c. ADR-075.

## 2026-12-21: the joystick on the pads, and Shift names the sections in the header (HWV2)

- **PADS 2, F4: JOY.** Shift + push turns the stick into an XY pad on the **kit's** values: a pad's setting (Level, Pan, Cut ...), an FX
  module's value, or the pattern's Swing, Rate and Dir. Bind one by holding the push on it, as in SYNTH. The kit has its own two bindings,
  saved with the pads; the sound's are kept apart. The pattern's Steps cannot be bound. XY mode works on every PADS screen and ends when
  you leave the section; the values go back where they were.
- **Holding Shift** turns the header's tabs into the four sections, each in its colour (the one you are in filled): Shift + F1..F4 go
  there. Let go and the tabs are the screen's again.
- **F1..F4's LEDs follow the header's tabs:** the section's colour (SYNTH green, SYNTH 2 amber, PADS blue, PADS 2 red), bright for the
  tab on show, dim for the others; holding Shift, each key in the colour of the section it goes to. The Section role in the LEDS tab now
  sets only the brightness of the two (the default idle is 25 %).
- **For developers**: `synth_ui_joy_side` / `_set` / `_get`, `qpage_ui_norm` / `_set` / `_name`, `joy_flush`, `hdr_shift`. ADR-074.

## 2026-12-20: four sections, and the same F key again turns a tab's pages (HWV2)

- **Shift + F1..F4 are the four sections:** SYNTH, SYNTH 2 (macros, joystick, the sound's quick pages: the old PERFORM), PADS, PADS 2.
  Shift + F4 no longer opens a list. PADS 2 has the kit's quick pages and stays on the pads, so a pads pattern keeps running.
- **The same F key again goes to the tab's next page, then the first:** SOUND / PRESETS, SEQ / SEQ SETUP, MACROS / GLOBAL, GRID / sample
  files, a longer pattern's pages of 16 steps on STEPS, the quick pages 1, 2, 3. The tab shows the page's name and a mark for each page.
- **A quick page:** its own F key turns its pages; another F key opens its own tab; Back leaves. Older `sections.cfg` files still read
  (`perform` is SYNTH 2).
- **For developers**: `family` / `turn` in `app_sections.c`, `sections_pads`, `pads_ui_steps_turn`, `hdr_pages`. DESIGN.md ADR-074.

## 2026-12-20: full-width screens on HWV2

- **SOUND and PRESETS:** the sound's name on a card (* = not saved as it is), Load / Save / Save as / Init two by two, then full-width
  rows. On SOUND the sample's waveform and the FM operator tree appear at the top while you are on their rows.
- **PATTERNS:** the eight patterns as a grid (filled = the one in hand, dim = has notes), the chain under the rows.
- **SEQ SETUP:** settings two by two, the steps as blocks under them.
- **JOY:** an XY pad with the stick's position and what X and Y drive. The curve picture is gone from this screen.
- **KEYBOARD:** big keys with note and octave. **GLOBAL MACROS:** the knob and curve at the bottom. **MACHINE:** a line that says what
  the selected setting does, and the battery.
- HWV1 looks as before. Decision record: DESIGN.md ADR-073.
- **For developers**: `ui_tall`, `ui_layout_rows`, `ui_card`, `screen_list_move`, `scr_preset_card`.

## 2026-12-20: colour on the pads and the older screens

- **Pads:** the grid follows the keys' LEDs (amber while a pad sounds, red when muted; empty pads dim). Steps: amber hits, green
  playhead. Punch keys: cyan in, red out. The pattern fields, the song list and the pad editor's pictures are coloured too.
- **FX chains:** each module in its family's colour, as on the synth's map.
- **Popups, lists and pies** take the colour of the screen under them; a module's pie takes the module's.
- **SETUP and PERFORM:** the pictures beside the rows are in the tab's colour. The file browser: folders amber, the waveform cyan.
- HWV1 (one colour) looks as before.
- **Long texts slide** where they were cut: the selected pad's sample name, the highlighted file in the browser, the selected line of
  the KEYS and MODIFIERS lists, and MODIFIERS' two help lines (they ran into the picture). Sliding texts now move on the Pads screens,
  the file browser and the knob pages too.
- **For developers**: `gui_style_t.ink`, `ui_style_ink`.

## 2026-12-20: pie menus, optional

- **The step's menu, Tools, the map and SETUP are pies:** an option in each of the joystick's eight directions, and always in the same
  one. Point and push; or push, keep it down, tilt and let go. Encoder B goes round the options, Back goes out a level.
- Where there are more than eight, the rest is behind **More**. In Tools the scope is the option at the top: a push takes the next one.
- **SETUP > Machine > Menus: Pie / List.** List brings the menus back as they were. Pie is the setting at first.
- **A module's menu on the rack's map is a pie too:** Edit up, Insert (or Mute) up-right, Audio to right, Paste / Init / Lowpass /
  Stack down-right, Delete (or Remove) down, Cables down-left, Mod to (or Copy) left, Add mod up-left. Insert and Add mod then ask
  for the type; **Cables** lists the module's cables (level or depth, a push removes one).
- **A module's Ports tab has more:** a cable's level out, a Mixer's input, Para and Env trig.
- Checked by the UI tests and on HWV2 with the stick's directions injected. **The diagonals have not been tried by hand.**
- **For developers**: `popup_pie`, `popup_point`, `pie_draw`, `gst_stick_oct`, `UI_POINT`, `seq_menu_pie`, `seq_tools_pie`,
  `tests/ui/test_pie.c`.

## 2026-12-20: chords on a step, and the Classic sequencer

- **Chord...** in a Poly step's menu fills the step with a chord: Root, Type (14 of them) and Inversion. A turn writes it, a push or
  Back closes. Not on a one-voice sound.
- **A new sequencer type, Classic** (SEQ SETUP > Type): one note a step with accent and slide, up to 64 steps, with a screen of its own.
  Knobs: Note, Acc, Sld, Prob. A new pattern holds a bass line.
- **Notes go in two ways:** on the step keys, or with Rec armed and the sequencer stopped, one note a step from the playing keys;
  joystick up ties the step, down leaves a rest.
- **Slide** glides on a one-voice sound (60 ms when the sound's Glide is off). On the other sounds it only ties, and the screen says
  "Ties".
- Checked by the UI and engine tests; the screens seen on HWV2. **Not heard.**
- **For developers**: `SEQ_MODE_CLASSIC`, `SeqStep.slide`, `seq_step_t.flags`, `seq_chord_*`, `draw_seq_classic`,
  `tests/engine/test_classic.cpp`.

## 2026-12-20: MIDI

- **The wired MIDI IN and OUT work** (HWV2). Before plugging a 3.3 V sender into a rev A board, its MIDI IN needs the 220 Ohm resistor.
- **In:** notes play the section on show and are recorded like the keys, with their velocity; pitch bend is 2 semitones each way; the mod
  wheel plays macro 1. In Pads, notes 36 (C2) upwards are the pads from A1.
- **Out:** the keys and the synth's sequencer on channel 1; every pad that starts on channel 10, note 36 upwards; the clock, with Start and
  Stop, while the machine runs.
- **SETUP > Machine > Clock: Int / Ext.** On Ext the tempo and the place come from MIDI IN, and its Start, Stop and Continue work Play.
- Checked by the UI and engine tests and on HWV2 with bytes and a clock made on the board itself. **Nothing has been sent over the MIDI
  sockets yet.**
- **For developers**: `control/midi.h`, `hal/hal_midi.h`, `engine_synth_midi_*`, `audio_midi_*`, `app/app_midi.c`, the dev serial
  command `midi`.

## 2026-12-20: performing with the effects

- **Punch keys.** In Pads, click encoder A past CHROMA to **PUNCH** (`PU` in the header). The first three rows are the chains FXA, FXB,
  FXC and their four places; the fourth row is FXA, FXB, FXC and **all**. A tap switches an effect out or back in, a hold lasts until
  you let go. What is out stays out until you switch it back or change song.
- **The kit's quick page on K1..K4** there: the page you opened last. Effect values can now go on a kit page: on an effect's screen,
  **Mod + push** on a value.
- **The routing on the FX screen.** It has its own line under the header, and links down the left edge show which chain feeds which.
- Checked by the UI and engine tests and on HWV2 (a reverb's tail measured gone and back), not heard.
- **For developers**: `LAY_PUNCH`, `app_t.punch`, `audio_pads_punch`, `T_PUNCH` behind each module of the pads graph (`RP_PUNCH`),
  `QP_KIND_PFX`, `QP_FX`, `route_link` (`scr_rack.c`).

## 2026-12-20: the backtrack

- **Capture the song.** In Pads, Shift + Play > **Capture song**: the chain plays once from its first entry and is recorded; the take
  is the song's backtrack. Stopped early, nothing is kept. 5 minutes at most.
- **The synth plays over it.** Play in the synth starts it on bar 1; it loops. Shift + Play > **Backtrack: On / Off** switches it, and a
  recording of the synth leaves it out. It is silent at another tempo than the one it was captured at.
- **Put it in the rack.** A Sampler with **Play: Song** (its third page) plays the backtrack where it sits, at its Lvl, through what
  you cable after it. A sound without one sends it straight to OUT.
- Checked by the UI and engine tests; on HWV2 captured and measured with the switch, not heard.
- **For developers**: `app/app_track.c` (`backtrack_t`, `track.cfg`), `T_TRACK`, `RackTrack`, `audio_track`, `MP_SM_PLAY`,
  `CAPTURE_AT_CLOCK`. The dev command `rm` also takes `system/samples/track<N>.smp` and `track.cfg`.

## 2026-12-20: the synth makes samples

- **Record what you play.** Synth REC list > **Playing >**: now, at a sound, or 1 to 8 bars; then the pad or the library.
- **Edit a Sampler's sample.** The Sampler's third page > **Edit**: Normalize, Stretch, Pitch and the rest, with Undo; the new version
  plays on the Sampler.
- Checked by the UI tests and on HWV2 (not heard).
- **For developers**: `app_smp_edit_*` (`app/app_render.c`), `pads_ui_smp_edit_*`, `synth_ui_t.smp_ed` / `smp_pad`, `PRM_EDIT`. A
  render job with `pad` -1 is a Sampler's; it is polled in both sections.

## 2026-12-20: chromatic mode in Pads

- **Play a pad across the 16 keys.** In Pads, click encoder A past STEPS to **CHROMA** (`CH` in the header): the selected pad plays in
  the keyboard's scale (SETUP > KEYBOARD). **Shift + a key** picks which pad; **Shift + joystick up / down** is the octave.
- **Poly**, the pad editor's last PLAY row: notes overlap instead of cutting each other.
- What you play while recording goes into the pattern with its pitch (STEPS' Pit).
- Checked by the UI and engine tests; on HWV2 the pitches were measured, not heard.
- **For developers**: `LAY_CHROMA` (`core/sections.h`), `app_pads_chroma*`, `audio_pad_note`; `synth_ui_t.hdr_steps` is `hdr_keys`.

## 2026-12-20: Clean up, for old sample versions

- **STEPS' cog > Songs > Clean up** deletes the old versions (`name~n`) that no song and no saved sound uses. It says how many and asks
  first; originals always stay. Their Undo steps in the sample editor go with them.
- It saves everything first, and deletes nothing if it cannot read the whole card. 256 versions a run.
- Checked by the UI tests and on HWV2 (one scratch version deleted, its sibling kept).
- **For developers**: `app/app_clean.c`, `history_remove`; `audio_dir_open` lists versions (`~`), any folder (`^`) and can refuse a
  partial list (`!`).

## 2026-12-20: songs saved by name

- **More than one song.** STEPS' cog > **Songs**: the songs on the card (the loaded one marked `*`), **New song**, **Save as new**. A
  song is the pads, the kit's quick pages, the FX chains, the patterns and the song chain, the sample sequencer and the tempo. The
  samples are shared.
- **What you had is Song 1.** Its files stay where they were; the others are folders in `system/songs/`, named `Song 2`, `Song 3` ...
  (rename them on a computer). The loaded song saves itself, and it is the one you find after a restart.
- Loading a song stops what plays.
- Checked by the UI tests and on HWV2 (a test song made, kept over a restart, removed).
- **For developers**: `app/app_songs.c`; `song.cfg` names the loaded song, `tempo.cfg` is a song's. The Pads' files are named by
  `app_song_path`. `audio_dir_open("+")` lists the songs. The simulator's `storage_write` makes missing folders, as the board's.

## 2026-12-20: tools for the pads' patterns, and Undo

- **Hold Back and press a pad** for that pad's track: Copy, Paste, Clear, Shift earlier or later, Undo. Back alone does what it did, now
  as you let it go.
- **The whole pattern**: STEPS' cog > **Tools**: the same, plus **Double** (twice as long, the hits again).
- **While recording, hold Back and a pad** to remove that pad's hits as the playhead passes them.
- **Undo** holds 8 changes: a recording take, a tool, a step's edit. It is kept until the machine is off; there is no Redo.
- **More memory free on HWV2**: about 91 KB after a start (it was 68 KB). The engine's memory is 10 KB smaller.
- Checked by the UI and engine tests, and on HWV2 with injected keys. **The erase while recording was not tried on the board.**
- **For developers**: `pseq_copy` / `paste` / `wipe` / `shift` / `double`, `pseq_edit_begin` / `end`, `pseq_take`, `pseq_undo`
  (`core/pad_seq.h`). `audio_esp32.cpp` asks for the engine's bulk heap in the PSRAM allocator's 32 KB steps: until now the headroom's
  192 and 204 KB left the same bytes free.

## 2026-12-20: a song in the Pads section, and a pitch on each hit

- **16 pads patterns** instead of 8, and **the song**: a list of up to 64 entries, each a pattern, how many times it plays and the pads
  muted in it. STEPS' cog (or the patterns' F key) > **List**. With **Song** On, Play starts at the selected entry and stops after the
  last; an entry or a range can be looped.
- **Each step's hit has a pitch** (STEPS, **Pit**), -48 to +48 semitones over the pad's tune.
- **On HWV2, Mod + pad mutes** (there is no Mute key there). While the song plays it lasts until the next entry.
- Your patterns and the chain are read as they are.
- Checked by the UI and engine tests and on HWV2 with empty patterns; **not heard on the board**.
- **For developers**: `pseq_hit_t` and `PadHit` are 6 bytes (40 hits a command); `audio_pseq_set` / `audio_pseq_queue` take the muted
  pads, `audio_pads_flip` is new; `kBulkHeadroomBytes` 204 KB (was 192). The library's sequencer: see its changelog.

## 2026-12-20: sample versions are no longer deleted by themselves

- **Editing a pad's sample keeps every version** (ADR-068). Until now an edit could delete a version that a saved sound used. A sample holds 32; after that Apply says "Version history is full" (Clean up, not built yet, will free room).
- **Fixed: Undo, Redo and Ver did nothing after a restart**, and for versions not used for a while: they only reached samples already loaded.
- **Fixed: a muted or otherwise set pad with no sample could take another pad's sample at the next start.** A line of `pads.cfg` now ends at its end.
- Checked by the UI tests and on HWV2 (a scratch sample: 10 edits, restart, Undo).
- **For developers**: the history is per sample (`system/samples/<name>.hist`, `history_open`; `history.cfg` still read). New dev serial commands `ev`, `screen`, `cat`, `rm`, `pad rec S keep` and `tools/board/drive.py`, which drive the screens and take screenshots. On Linux, opening the serial port no longer resets the board.

## 2026-12-20: the module pages and the browser wear the sections' header (HWV2)

- **A module's page, the FM and Strings pages and the source picker** have the header the other screens have: the section's badge, the cog, the module's name on its colour, what it is, a line under it. It replaces their own thinner coloured band.
- **The sample and preset browser** has the section's badge and the battery in its header, the folder's name in the middle.
- Checked by the UI tests and on screenshots; firmware not built.

## 2026-12-20: old code removed

- **For developers**: `scr_rack.c` is the Pads' FX chains alone (the synth's rack has been the map since ADR-054); gone: `uw_tile`, `uw_line`, `uw_wire`, `rack_move`, `fine_log_step`, `synth_ui_t.rack_cur`, the `tab_t` and `GP_*` values no screen showed (the others are renumbered: nothing saves them), the old `keys.cfg` in the app's folder. The map's tab is now found by its kind, not by comparing its place with a `tab_t`. Nothing changes on screen (the screenshots are pixel for pixel the same).

## 2026-12-20: a list on "+ add", and "To a key" in the menu (HWV2)

- **Fixed: the LEDs under F1-F4** showed the old key layout's colours. They now light what is on show, dim the other keys that open something and stay dark on an empty one, with Shift and Mod too (the Section colour of the LEDS tab).
- **The "+ add" tile** of a quick page now lists what can go there: a module (or General, Sequencer, Macros; a kit's page: the selected pad, its tone, the pattern), then the value. A value already on the page has a small cross at the end of its line.
- **Shift+Back > To a SYNTH key / To a global key**: then press the F key (with Shift or Mod if you like), or click encoder A, to put the screen you were on there. Back cancels.
- Checked by the UI tests and on screenshots; built and flashed.

## 2026-12-19: step keys on encoder A's click, the F keys edited on the device (HWV2; ADR-066, step 3)

- **Click encoder A** to turn the 16 keys into the sequencer's steps and back (PADS: the selected pad's steps). Shift+key selects a step without changing it; "ST" in the header says the keys are steps.
- **Setup > F keys** (Shift+Back for the menu): what F1-F4 and the click do, alone, with Shift and with Mod, everywhere or in one section, and which key layouts a section has. Press an F key on that screen to pick its row.
- **The jump slots are gone** (the quick pages take their place), on every board.
- Checked by the UI tests and on screenshots, not on the board.

## 2026-12-19: quick pages on K1-K4 (HWV2; ADR-065, step 2)

- **Three pages of values a sound, three a pad kit**, up to 8 a page. Mod+F1..F3 opens them (PADS: the kit's); in PERFORM, F3 and F4 are sound page 1 and kit page 1. Encoder A changes page, Back leaves.
- **K1-K4 play the four values of the half the cursor is in** (they catch them first, unless the knobs are Direct); encoder B steps the value under the cursor.
- **Mod+push** on a value, anywhere, adds it to a page; on a page it removes or moves the value.
- Pages are saved with the sound (a kit's in pads.cfg) and start empty.
- Checked by the UI tests and on screenshots, not on the board.

## 2026-12-19: sections, and F keys that always open the same screen (HWV2; ADR-064, step 1)

- **Three sections: SYNTH, PADS, PERFORM.** F1-F4 open the section's screens (SYNTH: map, sound, sequencer, patterns; PADS: grid, FX, steps, pattern settings; PERFORM: macros, joystick). Shift+F1..F3 change section, onto the screen you left; Shift+F4: presets, or the sample files.
- **B1 = Mod, B2 = Shift, B3 = Back** (they were Menu, Back, Shift). Shift+Back: the menu. Mod+Back: the screen's settings. Mod+Play: stop every latched note and pad.
- **A line of tabs at the top** says what F1-F4 open here, the one on show filled; the badge under it names the section.
- Not built yet: the sound and kit pages (Mod+F1..F3 say so) and the key map editor. The KEYS tab's F row and buttons are ignored meanwhile.
- HWV1 and the simulator are as before. Checked by the UI tests and on screenshots, not on the board.

## 2026-12-18: the types' notes came back wrong from the card

- **Fixed:** after a restart, a note of Euclid, Snake, Chess / Bounce or Tree could come back with extra notes in it (heard, not shown) and another velocity, chance or ratchet, taken from the next saved line. Poly was not affected. It dates from 2026-12-12.
- A pattern that was **edited and saved again after such a restart** has the wrong values written for good: clear those steps, or delete its patternN_types.cfg.
- **A step holding a chord is marked with a `+`** after its note in the Euclid, Snake, Bounce and Tree pictures (they name the first note only).
- **For developers**: `step_from_text` (core/seq.c) reads its own line only; `engine_synth_voice_notes` (diagnostics) and the test `seq_modes_what_sounds_is_what_is_shown`.

### 2026-12-19: the sequencers' colour screens finished to the chosen pictures (ADR-061)

On the colour screen: the SEQUENCER's and SEQ SETUP's header is a panel with the view's badge filled in the type's colour (the sample sequencer's too); the strip under the picture is a panel,
its cog and type name in that colour; Poly's roll goes down to the strip (the playhead a line with a head, no strip below), the sample sequencer's 7 rows fill the height; Euclid shows
"Rot 0" under hits:slots. The one-colour screen is as it was. Checked on screenshots, not on the board.

### 2026-12-19: the settings' cog is in the header (ADR-063)

- **The same cog as the map's, at the top**: after "SQ 1/2" on SEQUENCER, after the tempo on SAMPLES and Pads STEPS. **Joystick up** from the top of the screen reaches it (SEQUENCER: title first, then the cog), up again the view's badge; push opens the settings; Back comes back onto it.
- It is gone from the strip under the sequencer's picture and from STEPS' list of values ("Setup"). Down past the picture now does nothing.

## 2026-12-18: Bounce, in the place of Chess (ADR-062)

- **A ball in a box with a wall for every note** (3 to 16 walls). Each hit plays that wall's note, and the next hit always lands on a step.
- **Every wall has a Width and a Bounce** (on its Edit page): a wider wall is hit more often; off a bouncier one (x1.5 to x4) the ball is faster, so the next note comes sooner; off x0.5 it comes later.
- Settings: **Walls**, **Cross** (the steps a flight across the box takes at x1: the overall pace), **Angle** (the way the ball is launched), **Bars** (launched again every 1 to 8 bars, so the phrase repeats; Free: never).
- On the screen: the walls (a thicker line is bouncier, dotted is x0.5), their notes, the ball on its way.
- **Chess is gone.** A pattern that used it opens as Bounce, its notes on the walls.
- **For developers**: engine/core/seq_bounce.h (integer geometry, used by the engine and the screen); `SEQ_MODE_BOUNCE`; `seq_mode_t.cross / angle / loop / wall[]`; `seq_t.nodes` and `nodes()` are 32 bits (the ball's flight); notes file lines `wall K width rank`. Tests: UI 390, engine 204. Firmware not built.

## 2026-12-18: new sequencer pictures, Euclid isorhythmic (ADR-061)

- **Poly has two views** ("View" in its settings): **Roll**, in colour with a keyboard at its side (bright as far as the velocity, dotted when it may not play); **Lanes**, the notes over bars of length, velocity and chance.
- **Euclid is a ring and a color**: the hits on a circle, the notes in a strip under it. **Color** (how many notes) is set apart from **Hits**: each hit takes the next note, so the two cycle against each other. Patterns from before play as they did.
- **Snake is its path**: circles joined with arrows, the part walked bright.
- **Tree is an outline**: a node a line under the one it grows from, its chance as a bar. Up / down go line by line, left to the node it grows from, right to its first one.
- Chess is as it was. Each type has its colour; in one colour the same shapes are drawn.
- **For developers**: core/ui_seq.c (the sequencer's drawing, out of ui_draw.c); `seq_mode_t.view`, `seq_euclid_hits`, `seq_tree_order`, `seq_walk`; SQP_STEPS is Euclid's "Color" and SQP_HITS its pulse's; the mode line has two more values (Euclid's hits, the view); the engine's `nodes()` is the pulse's slot for Euclid. Tests: UI 389, engine 201. Firmware not built.

## 2026-12-17: the sample sequencer in Pads (ADR-060, stage 3)

- **STEPS has a Samples field** that opens a sequencer for 7 samples: the SEQUENCER page of the synth (every type: Poly, Euclid, Snake, Chess, Tree; the menu, the Edit page, Len under a step, Play every N passes), where a note is a sample and a chord fires several together. Back goes to STEPS.
- **The samples are 7 pads in a row**: "1st pad" in its setup (A1 by default); sample 1 is that pad, sample 2 the next. One shots: a sample plays to its end.
- **Seq On / Off** in its setup. **Live record** with Select + Rec while its page is on show: play its pads and they go into the nearest step (there the pad keys play, they are not STEPS' steps). **Knobs** 1..4: Smp, Len, Vel, Prob of the step. The roll has each row's pad beside it.
- It plays with the Pads clock (Play), only in the Pads section. One pattern, kept on the card (smpseq.cfg, smpseq_types.cfg). It starts blank.
- **For developers**: `seq_t.samples`, `seq_init_samples`, `seq_note_label`, `seq_setup_ids` (core/seq.h); `Engine::sseq_setup / sseq_steps / sseq_step` and `Engine::pad_events` (framework); `audio_sseq_*` (core/audio.h, the three backends and ui_stubs); `app_sseq.c`, KEEP_SSEQ; `seq_page_event / seq_page_draw` (the page lent to Pads). Tests: UI 388, engine 200 (the pads sound through the real Pads module). Firmware not built.

## 2026-12-17: gates under a step, play every N passes, notes in the scale (ADR-060, stage 2)

- **Len goes under a step**: 1/4, 1/2, 3/4, then whole steps. A ratchet's hits let go after the same share.
- **Play**: a step can play always, or in pass 1 of 2, 2 of 2, 1 of 3 .. 4 of 4, 1 of 8, 8 of 8. Each of the 8 patterns counts its own passes. A step with a condition is drawn dotted, like a chance.
- **Notes in the scale**: with a scale on and the keyboard in key, a step's pitch moves over the scale (Note row, encoder B, a new note, the Note knob) and RndNote stays in key.
- **For developers**: `seq_step_t.gate` / `.every` and the engine's `SeqStep` ones, `seq_every_plays` (seq_paths.h), `StepSeq` pass counters by pattern id, text format (gate = negative length, condition in the ratchet number); `seq.c` now needs `keyboard.c` (engine tests and Studio source lists). Tests: UI 379, engine 199 (gate, ratchet gate, every, passes by pattern). Firmware not built.

## 2026-12-17: the sequencer navigated as the map (ADR-060, stage 1)

- **The SEQUENCER page is its picture**, with two lines under it: the type and the step, then the selected note's values. The stick walks the steps, encoder A too, encoder B changes the note.
- **A push on a step opens its menu**: Edit (a page with its note, length, velocity, chance, ratchet; a Tree's node: its roll and its wire back), Add / Remove note, Copy, Paste, Clear, Tools, and the type's settings. A Tree has Add node and Delete node there.
- **The type and its settings are in one place**, behind the cog under the picture. UI-tested, firmware not built.

## 2026-12-17: Strings' voices with their values, zoomed in

- **The map at zoom 1, a Strings sound: the boxes as the plugin draws them** (the user's choice: zoomed in only). The four voices of a key fit side by side,
  each with its pitch and its level ("V2", "+12", "100%"; "mute" when muted; "V4+" for one the key does not play); STR shows the wave, ENV the attack, LP the
  cutoff or "off". They were 84 px tiles with bars, one and a half on the screen. Zooms 0 and -1 as before. Seen in `ui_shots`, 375 UI tests; firmware not built.

## 2026-12-17: the map's zoom on Mod + encoder A

- **Hold Mod and turn encoder A to zoom the map**: right in, left out. It had no control until one was given to it. Change it in MODIFIERS (layer Mod, EncA)
  or put Zoom + / Zoom - on keys in KEYS. UI-tested, firmware not built.

## 2026-12-13: Strings has its own screens (ADR-059)

- **The voices of a key are on the map**: the STR box (the oscillators), up to four voices under it, then the lowpass they go through with the envelope beside it. A dotted box is a free
  voice: push it to add one. R1 to R3 on a voice are its pitch, its detune and its level.
- **A voice's menu**: Edit, Mute, Copy, Paste, Remove.
- **Stack** in the STR box's menu sets all the voices of a key in one go: One, Unison, Octaves, Sub, Fifth, Organ. Then change what you want.
- **Each voice has a level and a pan**, and the first one can be tuned too.
- **Four pages: STRINGS, VOICES, LOWPASS, ENVELOPE.** Left / right on the title goes from one to the next. VOICES shows the four voices on one page; on ENVELOPE you take the points on the picture.
- **Vel on the lowpass**: soft notes are darker.
- **Modulators reach the Strings voice**: an LFO, an envelope, a motion sequencer ... on the pitch, the detune, the pulse width, the level and the lowpass. One LFO moves all the voices together.
- **The STR FILTER page is gone**: a Filter module does the same on the map. A sound saved with that filter opens with the module at the same values and sounds the same.

## 2026-12-12: FM has its own screens (ADR-058)

- **The six operators are on the map**, wired as the algorithm, with the effects under them. Green operators are heard, violet ones modulate, grey ones are
  muted. R1 to R3 on an operator are its level, its ratio and its decay.
- **The FM box over them is the whole sound**: R1 Bright (every modulator's level together), R2 Time (every envelope shorter or longer), R3 feedback. Its menu has
  the patch, the algorithm and **Init**, a plain sine to start a sound from.
- **An operator's menu**: Edit, Mute, Copy, Paste, Add mod.
- **One page per operator**: its envelope and its values. Left / right on the title goes to the next operator. On the envelope, left / right picks a point and R1 / R2 set
  its level and time.
- **OPERATORS**, the FM box's second page, lists the six with their levels, ratios and envelopes.
- **Vel and Key on each operator**: how much the velocity moves its level, and how much it falls up the keyboard.
- **Modulators reach the FM voice**: an LFO, an envelope, a motion sequencer ... on the pitch, the feedback, and each operator's level and ratio.
- Presets made before sound the same.

## 2026-12-12: the sequencer's types: Euclid, Snake, Chess, Tree (ADR-057)

- **SEQUENCER has a type** (encoder B on its second line, or the first row of SEQ SETUP). Each type has its own notes, its own picture and its own
  settings; a pattern keeps the notes of all of them, so a change of type loses nothing.
- **Euclid**: a pulse of Len steps with Hits spread evenly. Each hit is a note: select it with the joystick and edit it like a step. Rot moves the hits
  later. Bars starts the pulse again every 1, 2, 4 or 8 bars, or leaves it Free to wander against the beat.
- **Snake**: 16 steps as a board of 4 x 4, in Zigzag or wandering from square to square.
- **Chess**: a piece moves over the board, from the Queen to the Pawn, or Random; Free takes a legal move each time, Tour a fixed round.
- **Tree**: a pulse starts the first node, and the beat goes on along the branches, each with its chance. Add puts a node on the selected one, then encoder B
  sets its chance. Roll: one roll that takes exactly one of a node's branches, the chances being their shares (two at 100 % = half the time each), or a roll for each branch. Back wires a node to any other, or to itself. Life (SEQ SETUP) is how many nodes further a beat goes before it dies; Off = it never does. 16 nodes at most.
- No type is silent when it is new: Euclid has five hits, Tree its first node, Snake and Chess four notes down the board's diagonal.
- Patterns saved before are read as they are, in Poly.

## beta 2.1 (2026-12-12)

The fourth beta, for the second prototype (HWV2): its flashable image and the simulator are on the release page. Sounds, presets and
settings of beta 2.0 are kept. The main lines of what came since:

- **The map lays modules out properly**: a module's modulators share its two sides again (the known issue of beta 2.0), and the view
  glides even when you move quickly.
- **An oscillator's picture is its real sound**, for every engine, and it plays live while a note sounds, as on an oscilloscope.
- **GENDY no longer clicks** above about 30 % Timbre.
- **The simulator is one window**, drawn like the real board, which can be resized, with the PC keys named as on your keyboard.
- **A web installer**: the firmware from Chrome or Edge, nothing to install on the computer. After an install that was cut short, the
  machine starts on a screen that says so and waits for the installer.
- **Settings are saved one by one**, each 2 s after its own change; a write that fails is tried again.
- **For developers**: a good part of the app is now the library's (`framework/control/`, `ui/notices.h`, `boards/esp32/`,
  `tools/release.ps1`), without a change on the machine.

## beta 2.0 (2026-12-10)

The third beta, and the first for the second prototype (HWV2, the GRV-mini board): its flashable image and the simulator are on
the release page. Everything since beta 1.1 is in the dated entries below; the main lines:

- **The second prototype**: a 128 x 160 colour screen, an ES8388 codec (line out, microphone inputs), 8 pots with LEDs, two
  encoders. Its line out is raised by an output limiter (SETUP > MACHINE > Limit).
- **Free routing** (ADR-054): the synth's rack is a graph of up to 24 modules and 48 cables, edited on one floating node map at
  three zooms; the amp is a Gain module and an envelope; a cable into a Mixer chooses its input. The old row editor is gone
  (ADR-052).
- **New modules**: an envelope follower (EF), Gain (GN), Glitch (GL), a Mixer (MX), a Limiter (LM), a second reverb (Hadamard,
  HD), the SubH and Byte waves, Strings MULTI; the Saturator's Crush and Decim fixed; most oscillators much cheaper, and none
  clicks any more when its Timbre, Morph or pulse width moves.
- **The Input sound type**: the microphone through the rack, and recorded (ADR-053).
- **A sound per engine, 16 macros (12 of the sound, 4 global), key layouts of four pages, scales** (ADR-055); a Shift + Mod
  layer; the pots say what they do; LED roles for every key function, the LEDs' brightness.
- **The card's import folder**: `.wav` / `.mp3` files converted on the machine (ADR-056); Clear on a pad; the sample browser from
  a Sampler.
- **The GUI**: views, a page list and a jump list, cogs for the rare settings, nothing out of reach.

**Known issue:** on the map, modules are sometimes laid out off their place: the modulators of one module can end up on one side
of it, one further out than it should be. Only the drawing; the sound is right. It is the next thing to fix in the layout.

Presets saved by beta 1.1 are not read (the rack's format changed with free routing).

## beta 1.1 (2026-10-13)

The second beta of the Ritual Machine. The flashable image and the simulator are on the release page, with what was tested
on the hardware.

- **The synth's step sequencer** now plays in the engine, on the machine's clock. A step has a note, a length, a velocity,
  a probability, a ratchet and a chord of up to 4 notes. A pattern has up to 64 steps, a rate (1/8 to 1/32, triplets) and
  a direction (forward, reverse, ping-pong, random). Edit tools: copy, paste, clear, shift, reverse, double, random notes,
  humanize, random probability, undo. On the SEQUENCER page the four column knobs set the note, length, velocity and
  probability of the step under the cursor. Shift + Play records: step by step when stopped, live when running.
- **Patterns.** 8 patterns and a chain of 16 for the synth, on the new PATTERNS page. They are saved on the card by
  themselves, not in presets.
- **A Velocity module (VL)** for the rack: the played velocity as a modulation source.
- **A sequencer for the Pads section.** One pattern covers all 64 pads. A hit has a level, a probability, a ratchet and,
  for gate pads, a length. Select + Play (or Shift + Play) opens step mode, where the pad keys are the selected pad's
  steps. Select + Rec records live. 8 patterns and a chain.
- **The simulator draws either board.** The release holds two programs: the first prototype (8 columns of keys, 7 knobs)
  and the next panel (4 columns, encoders).
- **For developers:** the repo is now a library and the apps built on it. Its guide: [framework/CHANGELOG.md](../../framework/CHANGELOG.md), 2026-10-13.

## 2026-12-12: the release script's work moved to the library

For developers: `tools/release/make_release.ps1` is used as before and makes the same files; how they are made is in
`framework/tools/release.ps1`. A merge that fails no longer leaves an older image of the same name.

## 2026-12-12: the battery's and the card's messages moved to the library

Nothing changes on the machine: the same messages at the same moments. For developers: `framework/ui/notices.h`; `app_power.c` keeps the
levels, `app_card.c` the quiet time at the start; `app->batt` replaces `batt_warned` / `batt_ms`. New tests: the card's messages (none
checked them), the battery icon after a reset of the UI.

## 2026-12-12: the holds and the joystick's buttons moved to the library

Nothing changes on the machine: Menu and the push still act at the release when short and after half a second when held, the top left key
held at the start still goes back to Default 1, the joystick has the same dead zone and repeat. For developers: the states are
`app->in.menu`, `.push`, `.reset` and `.joy` (`framework/control/gesture.h`); `JOY_OUT` replaces `JOY_THRESHOLD_LOW` / `_HIGH`. New tests:
the joystick's threshold and repeat, the key held at the start (none checked them).

## 2026-12-11: the keyboard's scales moved to the library

Nothing changes on the machine: the same notes, LEDs, screen and line in `ui.cfg`. For developers: `core/keyboard.h` keeps only the
machine's setting (`keyboard()`, `keyboard_set()`); the rest is `framework/control/scale.h` (`keyboard_semis(i)` is now
`scl_semis(keyboard(), i)`, `KB_*` is `SCL_*`).

## 2026-12-11: the saving moved to the library

The same files on the card with the same contents, 2 s after a change as before. Two small differences: the key layouts, the curves
and `ui.cfg` each wait for their own 2 s (they shared one timer, so an edit to one could be written with another's); a write that fails
when a card is put in is tried again 2 s later, not at once.

### For developers

- `app/app_card.c` holds the table of what the card keeps (`KEEP_*` in `app/app.h`; the library's `framework/control/persist.h`):
  `app->keep` replaces the `*_pending`, `*_ms`, `*_seen` fields and the six autosave functions. A new file is one entry there. An
  edit of the pads: `persist_touch(&app->keep, KEEP_PADS, now)`; is it saved: `persist_changed(&app->keep, KEEP_SEQ)`.
- Gone: `curves_load / _save / _changed` (now `curves_rev`), `pads_load / _save`, `pads_fx_load / _save`, `app_state_load / _save /
  _unsaved`, `app_seq_load / _save / _unsaved / _autosave` and the `app_pseq_` ones. Not in the table: the sounds of the engines that
  are not playing (`app_preset.c`), the sample versions (`history.cfg`), the import list.
- Checked against the code before it on thousands of random runs (edits, cards pulled and put back, restarts, failing writes).

## 2026-12-11: dev tools and the mapping words moved to the library

Nothing changes on the machine or in the simulator (the same screens, the same files on the card, the same test counts).

### For developers

- The mapping as file words (`mapping_to_text` / `mapping_parse`) is now in `core/curves.h`, on the library's `ctl_map_to_text` /
  `ctl_map_parse` (`control/macro.h`): the app gives only its targets' words (`mod`, `glob`, `seq`, `fm`, `cfg`). `patch.c` no longer
  includes `modifiers.h`; the LED palette has its own file (`core/led_palette.h`: `LED_PALETTE`, `LP_*`, `led_palette_name`,
  `led_palette_rgb`), so the sound's file needs the palette, not the key roles. The Studio's build lists 5 files fewer of ours
  (`modifiers`, `keymap`, `controls`, `led_roles`, `keyboard`).
- The boot benchmark, the live performance stream and the USB card reader firmware are the library's (`framework/boards/esp32/`:
  `bench_esp32.*`, `perf_stream_esp32.*`, `card_reader_esp32.cpp`). Flags renamed: `HWV1_BENCH` -> `DEV_BENCH`, `HWV1_CARD_READER`
  -> `CARD_READER_FIRMWARE`. The card reader's title and picture come from `src/platform/esp32/card_reader_app.cpp`; the stream gets
  the engine's host from `engine_synth_host()` (`engine_synth_profile_take` and `engine_synth_tap_read` are gone: it reads the
  engine itself). The envs `hwv2_card_reader`, `hwv1_card_reader` and `hwv2_perf` keep their names: build them again from VS Code.
- `tools/gen/gen_ui_sprites.py` is the library's `framework/tools/gen_ui_sprites.py` (`--app`, `--assets`, `--out`); `build.ps1`,
  `pio_gen_sprites.py`, `import_boot_anim.py` and `make_placeholder_sprites.py` call it. The sprites it writes are the same (only
  the "GENERATED by" line changed).
- `tools/host/ui_shots.c` writes with the library's `host/png.h` (now C as well as C++): the 26 screens are byte for byte the same.
- `tools/board/serial_test.py` takes its port and line reader from `framework/tools/board_serial.py` (`Port`, `wait_for`,
  `open_serial` with DTR / RTS low, `esp_ports`); the scripts built on it are unchanged.

## 2026-12-11: the oscillator's picture plays live

- **While a note plays, an oscillator's picture is the oscillator itself**, as an oscilloscope shows it: its last few periods,
  8 times a second, from the voice started last. A steady wave stands still (the picture starts at the same point of the wave
  every time); GENDY, Rossl, Scan or Byte are seen changing as they play. Notes down to about 57 Hz show their periods; under that,
  and for noise, the signal's outline. When nothing plays, the rendered picture of the values you set comes back.

### For developers

- `audio_osc_scope(rack_id, out, n)` (`engine_synth_scope`): the engine's scope tap on a rack oscillator (its node,
  `rack_module_node()`, stays the same across rebuilds), -1 turns it off; returns the tap's sample count. `synth_ui_scope_tick()`,
  called by the app every step, taps the oscillator whose page is on show and asks for a frame every `SYNTH_UI_SCOPE_MS` (125 ms,
  as the Input meter) while samples come, once more when they stop. `ui_graphs.c draw_osc_scope` finds the period (YIN's
  difference function on the newest 256 samples, lags up to 768) and triggers on the rising zero crossing before a period's peak.
  Checked on PC with every engine at 65 / 110 / 262 / 880 Hz, 5 frames 125 ms apart (the steady engines move by a few pixels).

## 2026-12-11: GENDY without clicks; the engines' pictures are their real sound

- **GENDY no longer clicks** above about 30 % Timbre (most heard on low notes): the wave jumped once a cycle.
- **The oscillator's picture shows what the engine really plays** (Karp .. SubH), as the Mutable models' already did: rendered by
  the engine at the values you set, in place of a drawing that only moved the same way. Each engine is shown the way that suits
  it: a wave a few periods long; GENDY, Rossl, CA, Terra, Scan and Wind later in the note, once they have changed; Karp and Modal
  their decay; Dust, Foley and Byte a longer stretch; SubH as long as its lowest subharmonic. Every picture, the models' too, now
  fills its box (the shape, whatever the level).

### For developers

- `audio_engine_preview()` (`engine_synth_engine_preview`): the engines' picture, a fresh `OscEngines` in the bulk heap under the
  host's lock, freed again. `ui_graphs.c draw_rendered` draws both it and the models from one 2 KB buffer; `draw_engine_preview`'s
  sketches are gone (without an engine, ui_dump and the UI tests show the engine's name, as for the models).
- `engine_synth_tap_osc(n)` / `engine_synth_tap_read()`: the engine's scope tap on the n-th oscillator of the sound (OscEngines, Osc,
  the MI models), for a live picture of the signal. In the `hwv2_perf` build, `perf tap N | off` turns it on with a reader on core 0
  at 30 Hz: measured on HWV2 (patch startup, chord 6) +386 cycles a block, 0.22 % of the budget, no module slower.

## 2026-12-10: the simulator in one window, drawn like the real board

- **One window**: the board with its screen in it, in place of a screen window and a panel window side by side.
- **HWV2 at its real proportions**, from the case's front view: the screen top right, half as large again as the board's so it
  reads well, with the keys and K1..K4 moved a little left and the microphone, R1..R3, the joystick and B1..B3 moved lower to make
  room for it. The speaker slots, the microphone and the power switch are drawn too, and the VU meter plays: its light pipe lights
  green, orange, red with what the synth plays, as on the board. The desktop's own
  board (`-Board panel`) looks the same.
- **Parts that look like parts**: keycaps seen from above, the whole cap lit by its LED; soft-touch encoders;
  knurled pots with a chamfered top and their line an insert at the edge, of a translucent plastic that their LED lights from inside. The LEDs show as light, brighter than a screen's
  colour of the same value, as a LED looks in real life.
- **The PC keys are written on the keys as your keyboard labels them**: on an AZERTY keyboard A Z E R, Q S D F, W X C V (on QWERTY
  Q W E R, A S D F, Z X C V), then 1 2 3 4 and F1..F4; under the encoders and the buttons, their keys. The mouse over a part names it and its keys.
- **The window can be resized**: the board is drawn again at the new size; the screen grows with it, its pixels kept sharp. It
  opens at the largest size where the screen has whole pixels that fits the monitor. F11 or Alt+Enter: full screen.

### For developers

- `framework/boards/desktop/sim_window.c`: the window. `display_sim.c` no longer makes one (nor uses u8g2's SDL backend, so
  `lib/u8g2` needs only `csrc/`); `OLED_SIM_PANEL_SHOT` saves one picture, the board with its screen.

## 2026-12-10: the map: modulators beside their module, a view that always glides

- **A module's modulators share its two sides again**, one column on each side right against it (the known issue of beta 2.0).
  Three or more came out with one stuck a column out, in another's place: a modulator crossing to its side could pass through its
  module but not through what sat above or under it, two of one side pushed each other sideways instead of stacking, and one could
  catch on its module's corner. Checked with 1 to 6 modulators at every zoom.
- **The view glides even when you move quickly.** On HWV2 a frame comes every 40 to 65 ms; a move made while the view was still
  gliding did three quarters of the way in one frame, so it looked like a jump. A frame now shows at most half of the way left.

### For developers

- `test.ps1 -Suite ui,engine`: only the suites named are built and run (library, engine, ui, technogen, synthlab, studio); with
  `-Filter` and no `-Suite`, the Studio's self-test (which has no names to filter) is left out.

## 2026-12-09: no more clicks when an oscillator's values move, a Mixer's input on Audio to

- Pulsar, FM2, Terra, Buzz, Terrn and the Osc's pulse width no longer click when Timbre, Morph or PW move, by hand or from a
  modulator: the values glide over about 3 ms. A Pulsar takes a new width or cycle count at the start of its next period.
- A Braids model's first few samples after a note starts are at the note's pitch and Timbre (they were at C4 and Timbre 0).
- **Audio to a Mixer chooses its input.** The new cable takes the Mixer's first input with nothing in yet (it always took
  input 1), and the popup has an **In** row above Lvl: left / right moves the cable to another input. A module's menu has the
  same In under each of its cables that goes into a Mixer, so an existing cable can change input too.

## 2026-12-09: a louder line out, a Limiter module, the map after the second try (branch `graph-routing`)

- **The output is louder: SETUP > MACHINE > Limit** raises the whole sound by +3 to +12 dB (default +6, or Off) and holds its peaks
  under -0.5 dBFS, with one block of look-ahead so nothing overshoots. HWV2's line out sat about 18 dB under other synths; a loud
  patch now peaks at -0.5 dBFS instead of -6. The rest of the gap needs a line driver on the next board (GRV-mini rev B).
- **A Limiter module (LM)** for the rack and the pads' FX chains: Drv (0 to 24 dB in front), Ceil (-12 to 0 dB), Rel. No look-ahead,
  so no latency. Drv is a modulation target, in dB. Its page draws the curve: the input plus Drv, flat at Ceil.
- **Both limiters hold a peak for 25 ms before releasing.** On the board the LM clicked at a short release (around 20 ms): its gain
  came back between two peaks of a bass note and clipped the next one flat (-24 dB of harmonics on a 41 Hz note). The output
  limiter had the same, milder (-30 dB at +12). Both are now clean on a held note (under -85 dB).
- **The map stops wiggling**: 750 ms after it was set going (a new sound, a zoom, a node added, a `force` change) the nodes freeze
  where they are. The layout's numbers are the ones you tuned on the board with `force`.
- **At zoom 0 a box is only as wide as its values need** (one or two bars: a narrower box, about its place's middle).
- **The cog and the wide tiles as drawn in the mockups**: an 11 px cog with a rim round its hole; the wide tiles framed 2 px in their
  family's colour with rounded corners, the cursor 1 px round them. The map now draws up to the top of the screen (the cog and the
  battery cover their corners), so a tile scrolled up keeps its title.
- **The RACK view has no page ring**: the map is its screen and SOUND its settings, reached by the cog, left by Back. No "1/2", no
  arrows, Page + / - do nothing there.
- **A cable just made closes with a push** on its rows (Prm, Dpth): before, only Back closed them, and Back undid the step before.
- *For developers:* `ui_fill` clips to u8g2's window (a box off the screen no longer wraps round to stripes; `tests/ui/test_offscreen.c`
  draws every map widget across every border). `tools/host/build_ui_shots.ps1` writes 1:1 PNG screenshots of the colour screen into
  `aseprite/screens` for drawing over. The engine tests build with `RM_TESTS_LIMIT_OFF` (they measure levels to the sample); the
  limiter's own tests are `framework/tests/test_limiter.cpp`, `test_dsp.cpp` and `tests/engine/test_limiter_rack.cpp`. The LM cost
  in `rack_fx_load_pct` (2500) is an estimate until `module_costs.py` measures it; LM has a generated sprite, not a drawn one.

## 2026-12-05: the map floats at every zoom, cogs for the settings, a sample heard in any browser (branch `graph-routing`)

- **The map is a floating graph at every zoom.** Three levels instead of four: 1 the wide tiles with their values, 0 boxes with the
  module's number and code in full ("1OC", the number on a dark tab so it never reads as "10C"), -1 the same boxes closer together. A
  zoom keeps the selected module where it is on the screen and the graph spreads or draws in around it; the view glides after the
  cursor instead of jumping. Cables are S curves; the selected module's are bright and drawn over the others. The "+" nodes are gone:
  Insert on the OUT adds at the end of the signal, Add mod on a module adds a modulator (a motion sequencer too: its first lane on
  that module).
- **The cables make the layout**: audio leaves a box's bottom and enters the next box's top, so a signal reads downward and two
  parallel paths sit side by side instead of one hiding the other; modulations enter their target's left or right side, the
  modulators shared out on both sides and stacked. A box a cable runs across moves off it.
- **On the map, a knob's change no longer covers it with a popup**: the name and the new value take the place of the cable list
  under the map for 3/4 of a second, then the cables come back. Other screens keep the popup.
- **The boxes at zoom 0 show the module's three R1..R3 values** as small upright bars at their right end, in the knobs' colours; the
  boxes are a little wider and taller for them. Zoom -1 keeps the small boxes.
- **Another sound on the map is laid out anew** even when it uses the same module numbers (its 3 an LFO where the last sound's 3 was
  an oscillator): before, the nodes kept the old sound's places and could stay tangled. A sound laid out at the wide tiles no longer
  leaves a modulator stuck on a cable.
- **The layout's numbers can be tuned live** from the serial port: `force` prints them, `force NAME VALUE` changes one and the map
  settles again (rest, gap, push, pull, strong, weak, mod, cross, damp; per zoom for rest and gap), `force spawn` lays it out anew,
  `force defaults` goes back. `tools/force_tune/force_tune.py` serves a page with a slider per number (snapshots, the set as
  C text for the defaults).
- **Cogs for the rare settings:** SEQ SETUP is behind a cog on the SEQUENCER page (its second line, with the sequencer's Mode: Poly
  for now), a module's SET page behind a cog left of its title, a pad pattern's settings (Steps, Rate, Swing, Dir, Seq, Chain ...)
  behind a "Setup" cog on STEPS. Back from each returns to its cog.
- **The sample browser plays the highlighted sample on its own with encoder A's push**, wherever it was opened (a Sampler's File,
  SOUND's File); moving the highlight or closing stops it.

## 2026-12-05: Clear on a pad, the browser for a Sampler, the map's cog (branch `graph-routing`)

- **The pad editor's PLAY page has Clear** (its last row, on a pad that holds a sample): it asks, then the pad is empty, its settings back to
  their defaults. The sample stays in the library; the pad's steps in the patterns stay.
- **A push on a Sampler module's File opens the sample browser**, as on a pad: the highlighted sample plays on the sampler (the keys play
  it), a push keeps it, Back puts the sampler's own back. Left / right still go through the samples already in use.
- **A cog in the map's top left corner**: up from the top row of modules reaches it, a push opens SOUND, and Back comes back to it.
  SOUND now starts with the preset's rows (Load, Save, Save as, Init, Seq, the box naming the preset on the right), then the synth's
  settings as before. The PRESETS page is still there too.

## 2026-12-04: the card's import folder (branch `graph-routing`)

- **Put `.wav` or `.mp3` files in the card's `import` folder**, loose or in folders, and they become samples of the library on the machine itself. Up to 10
  new files are converted as soon as the card is read; for more it asks first, and a No is remembered until the folder's files change. It works in the
  background while you play; it waits while you record or process a sample.
- Folders are kept: `import/Drums/kick.wav` is `Drums/kick` in the browser; a loose file goes to `Import`. A sample of the library is never
  replaced (the new one is `kick 2`). The originals stay where they are: `import/converted.txt` lists each one converted and the sample it
  became (or "(not readable)"). Delete a line to have that file converted again; a file deleted from `import` leaves the list at the next start.
- **SETUP > MACHINE > Import** converts what waits, shows how far it is, and is Stop meanwhile.
- WAV: 8 to 32 bits, float, up to 8 channels, its loop and root note. MP3: any rate, without the silence the encoder added. All mixed to mono, 5 minutes at
  most. A note at the end of the name is the root (`pad_c4`).
- *For developers:* `platform/engine/import_job.cpp` (the card's thread), `app/app_import.c`, `framework/engine/offline/import.*`. ADR-056.

## 2026-12-04: each engine its own sound, global macros, keyboard layouts of four pages, scales (branch `graph-routing`)

- **Each engine has its own sound.** SOUND > Type (Modular, FM, Strings, Input) puts the sound that plays away as it is, unsaved edits
  included, and brings back the one the other engine had, after a restart too. A preset is the whole sound: the nodes, macros 1 to 12, the
  joystick and now the **jump views**. Save as puts it in its engine's folder (`presets/FM/Preset 1`); the browser shows every folder, and a
  preset of another engine goes to that engine. Init starts a new sound of the engine you are in.
- **A preset can be linked to a sequence**: PRESETS > Seq, Pat 1 to 8 or "--". Loading the preset (or coming back to its engine) goes to that pattern: at
  once when stopped, at the end of the playing one when it runs; a chain that plays is turned off. The patterns live apart: no preset holds
  one, a note in a pattern is no edit of the preset. A pattern that is not on the card is blank, and a new machine starts with a blank one (it
  had a demo).
- **The LEDs' brightness has four levels**: Eco (20 %), Low (40 %), Medium (60 %), High (100 %), in SETUP > MACHINE. Another value saved before
  becomes the nearest.
- **Macros 13 to 16 are global** (Shift + Mod + K1..K4): the machine's, the same with every sound, in SETUP > GLOBAL. They drive the volume, the
  speaker, the LEDs, the tempo, the swing, and macros 1 to 12 of whatever sound is loaded. A preset's own macros 13 to 16 are no longer read.
- **A keyboard layout is four pages**, each with its keys and its Shift, Mod and Shift + Mod layers. HWV2 shows one page, HWV1 two side by
  side. Two layouts are built in, four more (User 1 to 4) live on the card. **Default 1** has the user's own two pages, F4 goes from one to
  the other; Shift + F4: the keyboard an octave up, Mod + F4: navigation and the tempo. **Default 2** is the keyboard on every page.
  Changing a key of a Default layout makes it the first free User one. The old layouts (Keys 8x4, Two 4x4, Notes+Nav) are gone, and a
  `keys.cfg` of before is not read (Default 1 is what it had).
- **SETUP > KEYBOARD**: a scale (13 of them) and its root, In key (the keys play its notes only) or Chromatic (every semitone, the LEDs show the
  scale), and the direction: Straight, From top, Vertical. A page's "Keys" keys play it; "Keys +1", "Keys -1" ... are its octaves.
- LEDS: a new role, Off key (the notes out of the scale, dark at first).

For developers: `core/keyboard.[ch]`, `core/keymap.[ch]` and the layers of `core/modifiers.[ch]` rewritten, `app_engine_switch`
(`app_preset.c`), `macros_to_text` (`patch.c`). ADR-055.

## 2026-12-04: the rack's map after the first try on the board (branch `graph-routing`)

- **The map is the whole screen**: no top bar on the RACK tab, only the battery and the modifier held (the recording and XY marks while
  they are on) in the corner. SOUND and the other screens: Menu (held: the pages of the view), Shift + Menu, Shift + encoder A.
- **Insert is placed with the joystick**: in a node's menu, Insert with its type (left / right); a push puts the module on the map and
  the joystick moves it, before and after the nodes; a push leaves it, Back takes it out. Before a module is now before everything that
  goes into it. A source added chooses where it goes right away.
- **Add mod** in a module's menu: a modulator of it, then its parameter and depth. From the modulators' "+", the module first.
- **A menu's changes are heard at once**: a modulation's depth, a cable's level, and every other edit (they waited for the menu to close).
- **The panel's buttons Play, B1, B2, B3 take any function**, per key layout, in the KEYS tab with the keys (they were fixed). On that tab
  Back selects itself first; pushed again it goes back. In `keys.cfg`: `key b1 zoom+`.
- **On a module's page R1..R3 follow the page**: its values that have a bar, from the top (they kept the three of the map's tile). A page
  with more than three: put the cursor on the fourth and R1 drives it, the fifth R2, the sixth R3. On the map, on PORTS and on every other
  screen: the tile's three, as before. FM's operators, the multi-stage envelope's points and Strings' pages too.
- **A module's page in the knobs' colours**: the values R1..R3 drive have a bar and their "R1" in the colour of that knob's LED (it was a
  dark shade of it); a modulated value's "~" is amber (the amber line looked like a full R1 bar).
- **Fixed: `ui.cfg` was lost at every start** once a User layout was saved: volume, output, speaker, knob mode, the LEDs' colours and
  brightness, the jump slots and the built-in layouts' Shift / Mod layers went back to their defaults, on the card too. Reading the User
  layouts counted as an edit of `ui.cfg`, so it was written over instead of read (since 2026-11-27).

## 2026-12-03: the LEDs' brightness (branch `graph-routing`)

- **SETUP > MACHINE > LEDs**: the brightness of every LED at once (the keys, the pots, the VU meter), 15 to 100 % in 5 % steps (under 15 %
  the dim colours go dark). 100 % is the brightness the machine had, and the default. Saved with the machine's settings (`ui.cfg`, `bright 100`), not with a sound; a
  knob can drive it (the Shift / Mod layers). The simulator's panel does not dim.

## 2026-12-03: PNoise and the Plaits drums cost less (branch `graph-routing`)

- Measured on HWV2, a voice: PNoise -69 %, PBass and PSnare -41 %, PHat2 -36 %, PSnrS -26 %, PBassS and PHat -23 %. The same sounds (the
  numbers: framework/CHANGELOG.md). The CPU bar's table is measured again.
- PBassS could start a note from a random envelope. Fixed.

## 2026-12-03: VA, VAVcf, PhDist, Grain and Terrn cost much less (branch `graph-routing`)

- Measured on HWV2, a voice: VA -77 %, PhDist -74 %, Grain -72 %, VAVcf -66 %, Terrn -46 %. The same sound (the numbers:
  framework/CHANGELOG.md). The CPU bar's table is measured again.

## 2026-12-02: cheaper oscillators, and a filter that need not clip (branch `graph-routing`)

- **The oscillators cost less**, with the same sound. Measured on HWV2: Pulse -27 %, Tri -24 %, the Mip quality -48 to -65 %, Naive
  about -70 %, SinTri, SawSq, Morph, SqSub, SawSub, Buzz, CSaw and 3Sq about -45 %, the other triples about -33 %, SSaw -29 %, SubH -34 %,
  Tonewheel -68 %, Chip -73 %. The numbers: framework/CHANGELOG.md. The CPU bar's table is measured again (`rack_costs_table.h`).
- `module_costs.py` writes the low median of a node's readings: the first one can straddle the notes' start and read up to twice too high.
- **Chip** could freeze or start with a random voice: one of its five squares was never set up. Fixed.
- **The filter's Clip** (its SET page, in the Studio a knob): Hard is as before, the default, so every preset sounds the same. One
  oscillator at full level makes a resonating filter ask for 3 to 9 dB more than a cable carries, and Hard cuts that off. Soft rounds it
  off above -3 dB (as loud, about as distorted, off the ceiling). Room turns the input down as Res goes up, so the peak fits: clean, up to
  9 dB quieter at Res 10.

## 2026-12-02: "PEnv" is now "Env trig" (branch `graph-routing`)

- The map menu's row under Para has a clearer name: **Env trig**, Legato (the first key starts the envelopes that run once, added keys
  do not) or Retrig (every new key restarts them). Same setting, same presets. SynthLab Studio's RITUAL tab has it too.

## 2026-12-02: the board against the Studio, and what a sound costs (branch `graph-routing`)

- **Same preset, same sound.** `tools/board/preset_check.py make` writes 14 test presets (`Test SA ...`, `Test FL ...`) into the
  simulator's card; `check` sends each to the board over serial, reads it back and captures A3 held, and compares with the Studio's
  RITUAL tab (its own reading and render). Result on HWV2: the texts the same for all 14; the 12 Saturator presets bit-identical
  (8192 of 8192 samples); the two with a filter within 2 LSB on 1 and 5 samples (-113 / -116 dB: floating-point rounding that
  differs between the ESP32 and the PC).
- **The cost table.** `tools/board/module_costs.py` measured 148 test sounds on HWV2 (every oscillator wave and quality, filter type,
  Saturator mode with and without Bits / Rate, effect, modulator, FM, Strings) from the board's `[PROF]` lines and wrote
  `src/platform/engine/rack_costs_table.h`; `rack_cost.h` prices a rack's graph from it (each node per voice x the voices, the
  engine's 5580 cycles + 814 per voice, the cable mixes). Against the board's real render: within 5 % on 53 of 57 sounds, median
  -1.8 %, worst -14 % (Velocity on an oscillator's level). SynthLab Studio's RITUAL tab shows it as a CPU bar.
- Serial commands: `pput` (a preset sent as text: written to the card's presets/, then loaded as the PRESETS page does) and
  `volume`; `patch print` waits for each line (the USB console dropped some); the `[PROF]` line lists 24 module types (was 14).
- Seen on the way, not fixed: a voice once stayed sounding with no key held (it doubled the next captures; a restart cleared it),
  and the board restarted during 256 quick `on` / `off` commands. Neither came back in the later runs.
- Firmware: the board ran the build with `pput`; `volume` and the `patch print` wait are not flashed yet.

## 2026-12-01: the Saturator: Crush and Decim fixed, Out, Bits and Rate (branch `graph-routing`)

- **The bug** (found by the user): Crush and Decim were one piece of code doing both at once (4 bits, a sample held Drv
  times), so they sounded the same. Drv only changed how many samples were held (1 to 16, barely heard), and nothing brought the
  level back down after Drv in the other modes.
- **The SA page has six values**: Mod, **Drv** (the gain in, -12..+36 dB, was x1..x16), **Out** (the gain on the wet signal,
  -24..+12 dB), Mix, **Bits** (16 = off, down to 1) and **Rate** (the sample-and-hold's rate, 48 kHz = off, down to 100 Hz,
  fractional so it sweeps smoothly). Bits and Rate work after every mode (Tanh then crushed, for example). Crush and Decim are now
  one mode, **Lofi**: no curve, only Bits and Rate. The graph shows Bits' steps and Out.
- Saved sounds: an old Saturator's Drv is converted to dB on load; an old Crush or Decim becomes Lofi at 4 bits and the rate its
  hold gave.
- For developers: `core/rack.c` (`sat_mp`, `MP_SA_OUT / BITS / RATE`), `core/patch.c` (`sat_upgrade`), `core/ui_graphs.c`
  (`draw_sat` takes the slot), `platform/engine/rack_graph.cpp` (`sat_params`). Tests: `tests/engine/test_sat_rack.cpp`.

## 2026-12-01: free routing, step 6: the docs (ADR-054; branch `graph-routing`)

- The guides describe the graph: docs/UI.md (the map, its menu on every node, Insert, the voice), docs/DEVELOPING.md's screens, the
  README. Next: trying it on the board.

## 2026-12-01: free routing: Insert on every node (ADR-054; branch `graph-routing`)

- **Insert is on every node of the map** but the "+" places: a module, OUT, the voice. It says where it goes: "Insert before" a
  processor (on the cable into it), OUT (at the end of the signal) or a modulator (a new modulator on its first value); "Insert after"
  an oscillator or a sampler (on the cable out of it) and the voice. Type offers what fits there.
- The Studio's RITUAL tab has the same rules: Insert before... and Insert after... in a module's menu, a right click on OUT or the
  voice (apps/studio/CHANGELOG.md).
- **For developers:** `rack_insert_by` / `rack_insert_place` / `rack_insert_fits` (rack.c) hold the rule for both. 300 UI tests.

## 2026-12-01: free routing, step 5: SynthLab Studio's RITUAL tab on the graph (ADR-054; branch `graph-routing`)

- The Studio draws and edits the synth's graph as the board's map lays it out (apps/studio/CHANGELOG.md).
- **For developers:** `rack_append_amp` (the default patches' amp) is public; `core/nav_graph.c` is linked into the Studio.

## 2026-12-01: free routing, step 4: the voice as a source node (ADR-054; branch `graph-routing`)

- **FM's, Strings' and the Input's voice has a menu** like a module's: Edit opens its page (a push used to open it at once), Audio to
  sends it to another module or OUT as well, and each of its cables has a row: its level by left / right, a push removes it (not the
  last: the voice always goes somewhere). The level of a cable from the voice now plays.
- **Modulators in FM, Strings and Input**: an LFO or an envelope can be added and set on the effects after the voice. A module added
  with no cables yet now shows on the map (it was hidden).
- **For developers:** `rack_voice_into` returns each route's level and OUT when nothing follows the voice; `rack_voice_own` makes the
  routes the voice's own cables; `rack_voice_part` (the per-voice part the map hides); `rack_can_insert` refuses in those types only
  what runs per voice only. 298 UI tests, 155 engine tests.

## 2026-12-01: free routing, step 3: the map draws the graph (ADR-054; branch `graph-routing`)

- **The map lays out the cables**: each module under what feeds it, two oscillators into one filter side by side above it, OUT at
  the bottom, the modulators beside what they modulate. No MIX and no AMP node any more.
- **The same menu at every zoom** (the wide tiles, the tiles, the graph zoomed out): Edit, Type, Insert, Mod to, Audio to, a row per
  cable out of the module (its level or depth, a push removes it), Para, PEnv, Disconnect all, Delete. Mod to and Audio to then take
  a push on their target at any zoom. The header's push adds a module with no cables.
- **For developers:** `nav_graph.c` places nodes in layers by their longest path down the audio cables (`row` is no longer read);
  `scr_map.c` has one menu (`k_items`) for every zoom; `scr_rack.c` keeps only the Pads FX strip; `NAV_AMP`, the AMP page,
  `SYNTH_UI_FOCUS_AMP` and the `RM_*` / `scr_rack_*` exports are gone. 293 UI tests.

## 2026-12-01: free routing, step 2: the graph plays (ADR-054; branch `graph-routing`)

- **The synth plays from its cables**: each module per voice or once as the graph says; where the voices meet something that runs
  once they are summed (up to 4 such places). The amp is the Gain and its envelope: a voice lasts through the envelope's release and
  ends after it. A path with no envelope fades in 8 ms when its key goes up (no drone); into a part that runs once and has its own
  envelope, the voices go through the Para gate (paraphony, as before). A filter set to Off lets the sound through.
- **FM, Strings and Input** play their voice into the effects that run once (where a Modular patch's voices met them, or through the
  voice's own cables).
- An input takes up to 8 cables. The serial `fx` appends at the end of the signal, `fx clear` removes the effects.
- **For developers**: `platform/engine/rack_graph.cpp` rewritten on the cables (the voice buses `RN_BUSIN0..3`, the release fade, the
  Para gates); `test_branches.cpp` became `test_graph_engine.cpp`; the row-built tests are cabled by `rack_cables_from_rows`. Details:
  docs/DESIGN.md ADR-054 "Step 2 as built". Not flashed, not heard on the board.

## 2026-12-01: free routing, step 1: the synth's rack is a graph (ADR-054; branch `graph-routing`, not playable yet)

- **The synth's sound goes where its cables take it**: no rows, no MIX, no AMP. Any sound module feeds any effect or the OUT; the amp
  is a Gain with an envelope on its level (the start patches have one); a new **Mixer (MX)** has four inputs with a level and a pan
  each. Which modules play per voice and which once on all the voices follows from the cables and the Para switch. Up to 24 modules
  and 48 cables. Older presets are not read (`patch 3`).
- **For developers**: step 1 of 6 is the model (`core/rack.c/.h`, `patch.c`) and the UI on it until the map's own layout (step 3); the
  UI tests' `test_rows.c` became `test_graph.c`. The engine bridge, the engine tests, the simulator, the firmware's serial commands and
  SynthLab Studio's RITUAL tab do not build until steps 2 and 5. Details: docs/DESIGN.md ADR-054 "Step 1 as built".

## 2026-12-01: tried on the second prototype (no code change)

Tried by the user on HWV2 and working: the envelope follower (EF), Gain (GN), Glitch (GL), Strings MULTI, the rack map as the only
editor with its 16 macros and the User 1..4 key layouts, Hadamard (HD, "very good" against the plate), the node map's zoom levels and
force graph, the pot and encoder LEDs, the palette colour mode, the Play key on F4, the Strings type's level balance. Not tried yet:
the OSC's SubH and Byte waves, a Mix as a modulation target.

## 2026-12-01: the card's folders list and recording work again on the second prototype

- **The browser found no files and recording refused** ("Busy, no card or no memory") on HWV2: the card was fine, but only 21 KB of
  PSRAM was free after the start (largest block 18 KB), and the folder list (34 KB) and the recording ring (32 KB) each need one block.
- **For developers**: `kBulkHeadroomBytes` (`src/platform/esp32/audio_esp32.cpp`), the PSRAM left outside the engine, 128 -> 192 KB
  (the user's choice over smaller buffers): the engine's bulk heap 1.87 -> 1.80 MB. Measured on HWV2 after the start: 86 788 bytes free,
  largest block 83 956; the samples folder (1806 entries) listed in 0.4 s. HWV1 (also 2 MB of PSRAM) gets the same; not tried there.
- Also on HWV2 (library, framework/CHANGELOG.md): the steady crackle since the Input type, from MCLK on the input's clock divider, fixed.

## 2026-11-30: the Input sound type: the microphone through row M, and recorded (ADR-053)

- **A fourth sound type, Input** (SOUND tab, Type): no voices; the second prototype's input jack (CN3 or CN4) plays through row M's
  effects. On the map, the IN node over row M opens its INPUT page: **Jack** (In 1 = CN3, In 2 = CN4), **Gain** (the codec's mic
  amplifier, 0 .. 24 dB in 3 dB steps; 24 dB suits a dynamic mic like an SM58), **Chan** (L, R, L+R, L-R for a balanced cable,
  Stereo), **Lvl** (0 .. 4, up to +12 dB), **Rec** (Wet = what is heard, Dry = the input before the effects). The page's graph is the
  input's level, -48 .. 0 dBFS, "CLIP" at full scale. R1 / R2 drive Lvl and Gain. The keys play nothing.
- **Shift + Play records the input** (the Input type's own list): Record (until Shift + Play again), Record at a sound, Record 1 / 2 /
  4 / 8 bars (from the next bar when the sequencer runs; the pad loops it), Click. Then, as for a recorded pattern: onto a pad or into
  the library.
- The Pads section turns the input off; coming back to the synth turns it on again. The first prototype has no input (the type plays
  silence there). In the simulator, the Input type plays the PC's default microphone.

For developers:
- `synth_config.h`: `SYNTH_INPUT`, `synth_type_is_input`, `synth_type_has_voice` (FM, Strings, Input: the voice node). `synth_params.h`:
  `in_params_t` (`params.in`), `P_IN_*`, `in_gain_db`; the patch text's `input` line. `rack_graph.cpp`: `RN_AUDIO_IN` (the library's
  `T_AUDIO_IN`) as row M's source, the recording tap on it for Rec Dry (`AIN_TAP`, `MO_TAP`). `core/audio.h`: `audio_input_peak`.
  The platforms hand the HAL's `audio_in_read` to the engine (`engine_synth_set_input`) and switch the input with the type
  (`input_follow` in `audio_esp32.cpp` / `audio_sim.c`). Serial: `patch input`. Tests: `tests/engine/test_input.cpp`, `tests/ui/test_input.c`.

## 2026-11-30: macros 9..16 play; presets made in the Studio

- **Macros 9..16 (the Mod and Shift + Mod layers) now move their destinations.** The library's macro functions refused any macro past
  the eighth: those knobs did nothing, and the MACROS tab's Add row offered links to M1..M8 only. It offers all 16 now.
- **SynthLab Studio's RITUAL tab** edits this synth's presets with the mouse and plays them with this engine (apps/studio/README.md).
  Its Save writes `presets/<name>.preset` on the simulator's card and on the board's card in a card reader.

For developers:
- `rack.h`: `rack_move` (a module to another place of the order and row, with the row rules), `rack_insert_slot` (a copy of a module
  with a new id: the Studio's paste) and `rack_mparam_desc` (a value's descriptor). `synth_ui_macro_default_color` moved from
  `ui_input.c` to `patch.c` (the patch text needs it without the screens). `tests/ui/test_mappings.c`: the Add row's other way ends on
  M16.

## 2026-11-30: clean-up (for developers)

- The firmware's environments are named after the board, and **HWV2 is the default** (in VS Code too): `hwv2`, `hwv2_perf`,
  `hwv2_card_reader`; `hwv1` (was `waveshare_esp32s3_pico`), `hwv1_card_reader` (was `card_reader`), `release` (HWV1's). The first
  build of `hwv1` starts from scratch (its build folder has the new name; the old `.pio/build/waveshare_esp32s3_pico` can go).
- The tools are in folders: `tools/gen` (generators), `tools/board` (serial tests on the prototype), `tools/host` (test builders,
  `ui_dump.c`, `ui_stubs.c`), `tools/release` (`make_release.ps1`). `ui_dump.c` compiles again.
- Removed: `tools/sample_sim_check.cpp`; 14 functions nothing called (found with the simulator's objects, each checked against the
  firmware and the tests): `curve_at`, `curves_rev`, `dx7_env_value`, `dx7_op_label`, `keymap_pads`, `pseq_param_label`,
  `pseq_value_label`, `synth_ui_macro_learn`, `synth_ui_map_knob_slot`, `uw_chip`, `uw_chip_w`, `tab_icon` and `ui_module_sprite`
  (the menu tabs' and the waves' icons, unused since the EDIT view went), `sim_samples_rescan`. The art nothing drew went too:
  `16/tab_*.png` (14), `24/osc_*.png` (74), `8/ui_cog.png`, and their entries in `tools/gen/make_placeholder_sprites.py`.

## 2026-11-29: an envelope follower (EF), two oscillator waves (SubH, Byte), Gain (GN), Glitch (GL), Strings MULTI

- **The envelope follower (EF)**, a new modulator: it follows the level of the audio cabled into it and moves its targets like an LFO
  (Tgt / Prm / Dpth; a negative depth ducks). Cable any audio module into it on the map (Connect > Audio to): an oscillator, a filter,
  an effect of row M. Its page: **Atk** (1 .. 500 ms), **Rel** (10 ms .. 5 s), **Gain** (x0.25 .. x8, the sensitivity), **Dpth**; its
  second page the target. It runs once when it listens to (or moves) something shared, else per voice. It may follow what it moves (its
  own filter, its own oscillator: a compressor, a self-wah): that cable is one block late.
- **Two oscillator waves:** **SubH** (after SawSub): a square and three subharmonic squares, Timb picks the dividers (2 3 4, 2 4 8, 3 4 5,
  2 3 5, 3 5 7, 4 6 8, 5 7 9, 2 8 16), Mrph mixes the square into the subs. **Byte** (after DigMod): bytebeat, 8 formulas (Timb) and
  their constant (Mrph; the middle is the published one), playing from the start at each note, following the key.
- Presets and the working state are now `patch 2`: an older file's oscillators keep their wave (the Wav places after SawSub and after
  DigMod moved up by the two new waves).
- **Byte's default formula** (Timb in the middle) is the classic `t*(t>>5|t>>8)`, which sounds at once (the first one there stayed
  silent for a moment at the start of a note).
- **A Mix can be modulated:** an LFO, an envelope, the follower or any modulator can now move the Mix of the Saturator, the Resonator,
  Ring / Shift, the Phaser, the Flanger, the Delay, the Reverb, the Chorus, Spectral, Cab / Body, the Ensemble and Hadamard (Tgt / Prm
  "Mix", Dpth in %; a motion sequencer lane too). Before, those targets could be picked but did nothing. With the follower and a negative
  depth that ducks an effect under what it listens to, or opens a delay only on the loud notes.
- **For developers:** rack type `MOD_FOLLOW` (code EF, appended), `rack_takes_audio()`; `rack_graph.cpp` builds the followers before the
  audio cables (which wire their inputs: send buses for voice sources of a shared one) and gives a follower's cable `delayed` where it
  closes a loop or reaches the voices from a shared follower. Tests: `tests/engine/test_follower_rack.cpp` (6), `tests/ui/test_preset.c`
  (the `patch 1` places). The Mix targets: `rack_mix_param()`, `mix_dst()` in `rack_graph.cpp`, effects and the resonator registered as
  targets; `tests/engine/test_mix_targets.cpp` (3).
- **Gain (GN)**, a new module: **Lvl** (0 .. 1) and **Gain** (-24 .. +24 dB, a trim after it). Any modulator can move its Lvl (Tgt / Prm
  "Lvl", Dpth in %): an envelope follower at a negative depth ducks a branch under another (sidechain), an LFO makes a tremolo, an
  oscillator an amplitude modulation. It goes anywhere an effect goes: in a branch (per voice, or once after a Para point), in row M,
  in a pads FX chain. Very cheap (about 3 cycles a sample, 5 when modulated).
- **Glitch (GL)**, a new effect (always shared, like the delay): while **Act** is on it plays, instead of the sound coming in,
  - **Rept**: the last **Div** of sound before Act, looped (a beat repeat);
  - **Rev**: that slice backwards, looped;
  - **Stop**: the sound slowing to a halt over a Div (a tape stop), then silence.
  Div is a note length at the tempo (1/2, 1/4, 1/4T, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/32T, 1/64; at most a second). Changing it while
  Act is on changes the loop at its next pass (a roll). **Mix** blends it with the sound; **Dec** (behind the cog) makes each repeat
  quieter. Act is a bar: a macro, a knob of the map or Learn turns it on (from the middle up); any modulator can too (Tgt / Prm "Act": an
  LFO's square, a motion sequencer lane for glitches on chosen steps, the follower on a hit). Each pass and each switch fades over
  1.3 ms, so it does not click.
- **Strings: MULTI**, a page of the STR node (after STRINGS): one key plays up to 4 voices. **Vox** sets how many (1 = as before, the
  default). Under it the page is a table of the key's voices, and the table is where they are edited (no list of values): line 1 is
  the voice as its pages set it (its Det, its LP cutoff: shown, not edited there), lines 2..4 the copies, each with a **Pit** offset
  (-24 .. +24 st), a **Det** offset (-100 .. +100 cents added to the voice's Det, the spread of its two oscillators) and an **LP** offset
  (-4 .. +4 octaves of the voice lowpass's cutoff). The joystick goes from cell to cell (left / right wrap along a line), push latches
  a cell and the joystick changes it (up / down by four), encoder B changes the focused cell. The cells are drawn as the node page's
  values (a tile, the cursor's frame, latched: the value between < >). Copies past Vox are dim; the LP column is dim while the voice LP
  is off (VOICE LP: its offsets do nothing then). The copies come out of the voice count: with 32 voices and Vox 4, 8 keys sound
  together (Vox's row says so). With several copies each plays at 1 / sqrt(Vox) of the
  level, so a key stays about as loud. Mono plays one voice. Presets keep it on a line of their own (`multi`); an older preset plays one
  voice a key. The offsets start as a wider pair (copy 2: Det +10), an octave up (copy 3) and an octave down (copy 4).
- **For developers:** rack types `MOD_GAIN` (GN) and `MOD_GLITCH` (GL), appended; `MP_GN_*`, `MP_GL_*`; both are `rack_is_fx`, GL
  `rack_type_shared_only`. Targets: GN's Lvl (`GAIN_LEVEL`), GL's Act (`GLT_ACT`) and Mix (`rack_mix_param` = 1). Their sprites are
  generated (`gen_module_sprites.py`). Tests: `tests/engine/test_gain_glitch_rack.cpp` (6: Act, Div, Mode move live, no rebuild); GL in `test_mix_targets.cpp`.
  MULTI: `str_params_t.voices`, `cp_pit / cp_det / cp_lp`, `P_STR_VOX`, `P_STR_C2_PIT` .. `P_STR_C4_LP` (appended), page `GP_STR_MULTI`
  (`GRAPH_STR_MULTI`, no rows: its table is elements of the node page, scr_node.c `E_MVOX` .. `E_MC0 + 8`, a cell's `arg` its value;
  `node_move` wraps a line; `screen_grid_move` is the grid's move, public; `scr_node_first_row`; widget `uw_cell`); `RackGraph.copies`
  (sent to `RN_STR` with set_blob) and the copies in `send_voice_mode`; `engine_synth_active_voices()`. Tests: `tests/engine/
  test_strings.cpp` (2 more), `tests/ui/test_multi.c` (4: the joystick through the table, the table inside 128 and 160 px screens).

## 2026-11-27: the rack map is the only editor, 16 macros, User 1..4 key layouts

- **The map is home.** The machine starts on the RACK map, and the old EDIT pages are gone: every module, the amp envelope and the
  FM / Strings voice are edited on the map's node pages. **Menu** goes home from anywhere, and from home back to the screen you
  left (the sequencer at first). **Back** at the top of a screen goes home too. The sequencer keeps its own view (SQ). The views are
  now SQ, RK, PF, PR and ST.
- **A module's node page holds all its pages.** The VALUES tab starts with a page picker ("< FILT ENV > 2/4", left / right): the
  page's picture, then its values. The EG's points and the motion sequencer's lanes and steps are rows there. The module's rarely used
  settings and its **Reset** are its last page, SET (they were behind the cog). Latched, up / down still step a value by four; a held
  push still binds the joystick.
- **The AMP node:** the voices' amp envelope sits between the branches and the MIX (Modular). A push opens its pages, ENV (A D S R)
  and CURVE (Hold and the curves).
- **The voice node:** FM and Strings have one node on top of row M. Its pages are FM SYNTH and each operator with its envelope, or
  the four Strings pages and AMP ENV.
- **R1..R3 drive the module you last selected on the map**, from every screen: its tile's three values. On the MIX they set the two
  branches' levels; on the AMP Atk, Dec, Rel; on FM's voice Algo and Fb; on Strings' voice Det, the filter's Cut and Res. With the
  knob catch on, the value is dim with a white tick where the knob stands until the knob has caught it, and the popup gives the way
  to turn.
- **16 macros.** K1..K4 play macros 1-4; with Shift held 5-8, with Mod 9-12, with Shift + Mod 13-16. "Macro 1..16" can be put on any
  knob in the MODIFIERS tab. The MACROS tab names each macro's layer and knob ("M5 Sh+K1"). Shift + K1 / K2 no longer set the
  speaker and the volume (the speaker is still a key action and a MACHINE setting).
- **Learn** is the Learn button of the MODIFIERS and MACROS tabs (the Shift + Mod + knob chord is gone): it goes to the map, and the
  next push on a value of a node page takes it. Pushes on the map's nodes and menus still work meanwhile, to reach the value.
- **Jump keys** save and reopen node pages: the page and the row. Slots saved on the old EDIT pages open the module's node page.
- **Rack edits are applied as soon as the map's menus are closed** (a popup says "Applied"); before, they waited for the menu to close.
- **User 1..4 key layouts.** Beside the three built-in layouts there are four of your own. Each User layout has its own keys **and its
  own Shift / Mod / Shift + Mod layers**. The built-in layouts share one set of layers (yours so far). Editing a key of a built-in
  layout copies it, with its layers, into the User layout you chose last ("Copied to User 2"). New key functions **Lay U1..U4** go to
  a User layout: give them a key in KEYS or a modifier entry in MODIFIERS. The layouts are saved in `keys.cfg` when you leave the KEYS
  or MODIFIERS tab, or use a layout key. An older `keys.cfg` becomes User 1.
- **Fixed** (`78a34ec`, on `main` before the rest): an LFO on an oscillator's Lvl now moves its volume; a node page shows a
  modulator's depth in its target's unit and each modulation cable's own depth, as the module's pages did.
- For developers: ADR-052 ([docs/DESIGN.md](docs/DESIGN.md)) and the log at the top of [docs/UI.md](docs/UI.md). The main view holds the
  SEQ view's pages only (`SYNTH_UI_MAX_PAGES` 3, no `pg_slot`, no cog); `synth_ui_go_home`, `synth_ui_open_node`, `ui_node_page_list`;
  `synth_ui_focus_target`, `synth_ui_r_knob`, `synth_ui_node_r_target`; `modifiers_use_set` and the five layer sets; `ACT_LAYOUT`.
  Nothing of this was flashed by me.

## 2026-11-23: R1..R3 on the zoomed-in RACK map

- **R1, R2 and R3 drive the selected module on the zoomed-in map.** Zoomed in (zoom 1), each tile shows three values. R1 to R3
  now set those of the module under the cursor, instead of macros 1 to 3. A popup says the name and the value. Zoomed out, or
  on any other screen, they play their macros as before.
- **Each value has its knob's colour:** the first is yellow, the second pink, the third sky blue, on the tile and on the knob's LED.
  The LED follows the Knob role's brightness and, with Value on, the value as saturation.
- **Choose what a tile shows: Mod + Select** on a value of the module's page. The first free place takes it, or the third
  place when all three are taken. Mod + Select on a value already shown takes it off. The page marks a shown value "R1".."R3",
  and its bar takes that knob's colour. Free places show the defaults: the main value, then the others in order. The choice is
  saved with the sound (`show` lines).
- For developers: `rack_slot_t.shown[RACK_SHOWN]`, `synth_ui_map_shown`, `synth_ui_map_knob_slot` (`scr_map.c`),
  `synth_ui_node_show_toggle` (`scr_node.c`), `app_map_knob` (`app_knobs.c`), `UC_R1..3` (`ui_theme.c`), `led_map_knob_shade`
  (`led_roles.c`). `uw_bar_t.col` gives a bar its own colour.

## 2026-11-23: a Shift + Mod layer, keys lit as their layer, and LED roles for every key function

- **Shift + Mod is a layer of its own.** Holding both used to give the Mod layer. Now it has its own entries, set in the
  MODIFIERS tab (Layer: Shift, Mod, Sh+Mod), and the header shows "SM". It starts empty. Shift + Mod + turning a knob still
  learns, but only for a knob whose Sh+Mod entry is Default. A knob with an entry plays it.
- **The key LEDs follow the modifier held.** While Shift, Mod or both are held, a key that has an action in that layer lights
  in the colour of that action's role, a key set to "-" (None) goes dark, and a Default key keeps its colour.
- **Seven new LED roles** in the LEDS tab, for keys that all shared Nav's dim white. Each one brightens when its key acts:
  - **Edit** (Latch, Select, Val, Fine, Reset): a value is latched.
  - **Zoom**: the RACK map is on show and can still zoom that way.
  - **Tempo** (BPM, Tap, Click): Click lights while the click is on; BPM and Tap flash on the beat.
  - **Section**: the Pads section.
  - **Pad fn** (PSel, PMute, Stop): held, or for Stop, a pad is sounding.
  - **Rec**: the Rec key and encoder A while armed or recording. They used Back's red, which has no bright shade, so the
    blink could not be seen.
  - **Joy XY**: XY mode is on.
  
  Nav keeps the cursor keys only: Up, Down, Left, Right, Top, Row and Page.
- **Fixed:** an edited Enc A colour was saved as two words and not read back. Role names are now saved without their spaces
  (`enca`, `padfn`, `joyxy`).
- For developers: the UI test runner held at most 256 tests and quietly skipped the rest (there are 261). It now holds 1024,
  and fails if one is left out.
- For developers: `MODL_BOTH` in `core/modifiers.h` (ui.cfg word `shiftmod`; `modifiers_layer_mark` gives the header's mark).
  `app_active_layer` returns it when both are held. `key_fn_now` in `app/key_leds.c` is the function an LED shows.

## 2026-11-19: a second reverb, Hadamard (HD)

- A new effect for row M (and the Pads' FX chains): **Hadamard**, an eight-line reverb, denser and smoother than a plain Hadamard network:
  its lines are primes that never line up, its matrix is scrambled so no echo pattern repeats, its inputs and outputs keep the stereo
  apart. Its page: Mix, Dec (the decay time, 0.1 .. 30 s), Size, Damp; behind the cog: Diff (the input diffusion) and Mod (two lines
  slowly moving). About a third of the plate's CPU (an estimate until it is measured on the board), with stereo in and out. The plate
  (RV) stays.
- For developers: `MOD_HADAMARD` appended after `MOD_VEL` (code HD; `rack_is_fx` / `rack_type_shared_only` name it beside the
  `MOD_TREM .. MOD_ENSEMBLE` range), engine type `T_HADAMARD` (framework ADR-051), its sprite generated (`tools/gen_module_sprites.py`),
  `[SEC] hadamard:` in the HWV1 profile, `tests/engine/test_hadamard_rack.cpp` (its knobs never rebuild the graph).

## 2026-11-14: a macro can drive another macro

- **Macros in a chain.** A macro's destination can now be another macro: in the MACROS tab, the **Add** row (where Learn was)
  turns to M1..M8, and a push adds that macro. Turning M1 then sets M2 through its own Min / Max / Curve, and M2 moves its
  parameters and the macros it drives in turn. A macro that would end up driving itself is never offered. The links are saved with
  the sound (`macro 1 mac 2 range 0 50`). Add on Learn works as before: back to the pages, push on a row.
- Nothing else changes: the macros, the joystick's axes and the Shift / Mod mappings play exactly as before (checked against the
  old code: 2 million comparisons, none differ).
- For developers: the macros, their mappings and the curves they read are the library's (`framework/control/macro.h`, one model
  with SynthLab Studio). `macro_t` is its `ctl_target_t` (kind `MACRO_MACRO`: another macro), `mapping_t` its `ctl_map_t` (Min / Max
  0..1, shown and saved in percent: `mapping_min` / `mapping_max`), `macro_def_t` its `mac_t` (`d[]`, `n`, `color`, and `pos`, the
  old `macro_pos[]`). `ui_input.c` sets the parameters, the library walks the chain.

## 2026-11-08: the pots say what they do (ADR-047; branch `gui-reorg`)

- **Shift and Mod work in Pads too**: holding one, the knobs do what its layer says, and the legend, the pot LEDs and the
  header's "S" / "M" show it.
- **The pot LEDs follow the legend everywhere**: on the SEQUENCER and the CURVES tab they light; in Pads they show the pad's
  value; behind PERFORM or SETUP over the pads, where the knobs do nothing, they go dark.
- **The legend's tick follows the knob at once**, before the knob has caught the value. Until now it moved only when something
  else redrew the screen.
- For developers: one module, `app/app_knobs.c`, says what every pot drives now; the legend, the LEDs and the catch read it.

## 2026-11-08: the second prototype (GRV-mini) runs the Ritual Machine

- **The firmware runs on the second prototype**, with the controls of the simulator's panel: its 128 x 160 colour screen (the UI as on the
  first board, at its height), the 4 x 4 keys and the function row, the 8 pots with their LEDs, the two push encoders, the joystick and the
  four buttons. Flash it with `.\upload.ps1 -Env hwv2`.
- **The power switch turns it off** on the battery, after saving. On USB the synth goes on; once a battery is in, it can become the card reader
  as on the first board.
- **The LEDs go dark when the power goes**, so they start dark too.
- **A VU meter** on its six LEDs follows what the synth plays (a first version: the codec is not fitted yet, so there is no sound).
- The first prototype is still built and supported: both boards now share their ESP32 code.

## 2026-11-04: the GUI reorganization, part 4: LED colours (ADR-046 phase 6; branch `gui-reorg`)

For boards with LEDs under the pots and encoder A:

- **Macro 1 is Blue by default**, because red means recording. A colour you chose in the MACROS tab stays.
- **Encoder A is Mint in Pads**, because Amber is the column knobs' colour. It can be changed in the LEDS tab.

## 2026-10-30: the GUI reorganization, part 3: nothing out of reach (ADR-046 phase 5; branch `gui-reorg`)

- **Shift + Play in Pads opens a Rec list**: Capture (until you stop it), Capture 1, 2, 4 or 8 bars, Pattern rec, Steps on / off
  and Click. A board without the Rec, Select or Click keys can now do all of it. While something records, Shift + Play stops it.
- **Click (the metronome)** is also the last entry of the synth's Rec list.
- **MACROS has a Value row**: play any macro from the screen, including the ones no knob plays (macros 3 to 8 on the first
  prototype). 5 % a step, Shift for 1 %.
- **Reset to default**: with a value latched, **Shift + push** puts it back to its default. "Reset" is also an action you can put
  on any key or Shift / Mod entry. **Every module now has a cog**; its last row, Reset, puts the whole module back to its
  defaults after asking.
- In Pads, **Shift + joystick left / right** on the grid changes the bank. Tap and BPM can go on any Shift / Mod entry.

## 2026-10-29: the GUI reorganization, part 2: views (ADR-046 phase 3; branch `gui-reorg`)

- **Views**: the screens are grouped by what they are for, in the same order in Synth and Pads: EDIT (the sound's pages; Pads:
  the grid), SEQ (the sequencer's three pages; Pads: the steps), RACK (rack and sound; Pads: the FX chains), PERFORM (macros and
  the joystick), PRESETS, SETUP (keys, LEDs, modifiers, curves, and the new MACHINE page). The badge at the left of the header
  ("ED", "SQ" ...) is the view: push the joystick up from the page name to reach it, then left / right to change view.
- **Left / right on the page name** now stays in the view: the EDIT pages no longer run into the sequencer's.
- **Menu** goes between EDIT and the last other view (at first RACK; in Pads the FX chains, as before). **Back** climbs: from a
  row to the header, from the header home.
- **MACHINE** (in SETUP): Out, Spk and Knob moved here from SOUND, with Storage and the battery.
- **In Pads, PERFORM and SETUP open over the pads**: the pads keep playing while you edit a macro or a setting.
- **Shift + Menu** is now a map with one heading per view; **Menu held** lists the pages of the view on show.

## 2026-10-29: the GUI reorganization, part 1 (ADR-046; branch `gui-reorg`)

- **A knob legend** at the bottom of the screen: what each column knob drives, laid out like the knobs (2 x 2 on the first
  prototype), with a bar of the value and, until the knob has caught it, a tick where the knob stands. Hold Shift or Mod and it
  shows that layer's targets. In the Pads section: Start, End, Tune, Cut.
- **The header** shows the battery, the page's place ("3/22"), "S" / "M" while a modifier is held, and REC (framed: armed,
  filled: recording).
- **Push = Enter** on the synth's pages: a push latches the value (up / down then change it by 4 steps), flips an on / off
  row, opens the cog. It no longer steps the value up. **Hold the push half a second** to bind the row to the joystick's XY.
- **Back never deletes**: on RACK it closes the cell's menu (Delete is there), then goes up to the header, then leaves the
  menu. A "*" in the menu's title marks rack edits waiting; "Applied" says when they are.

## 2026-10-29: LEDs under the pots and encoder A, for the next prototype (ADR-045)

- **The next prototype's pots and encoder A light up** (the simulator draws them as rings). A column knob is dim until it
  has caught the value it drives, bright after, and its colour gets paler as the value goes down. R1..R3 show their macro's
  colour. The volume knob shows the level. Encoder A shows the section, and blinks red while a recording is armed (lit while
  it records).
- **Hold Shift or Mod** and each pot shows what it does in that layer (a macro in its colour, nothing: dark).
- **A colour per macro**: the MACROS tab's new Color row; it is saved with the sound.
- **The LEDS tab** has three new roles, Knob, Volume and Enc A, and a Value switch for the pots' saturation.
- The first prototype has no LED under its pots: nothing changes on it.

## 2026-10-28: a page list, a jump list, the SOUND tab (ADR-044)

- **Shift + Menu opens a list of the machine's screens**: MODES (Synth, Pads), MAIN (Rack, or Pad FX in Pads; Presets;
  Sound; Sequencer, or Steps in Pads; Macros) and ADVANCED > (Keys, LEDs, Modifiers, Joy, Curves, Storage). It opens on
  the screen you are on. Switching Synth <-> Pads is now done there (or with the key function Section).
- **Hold Menu half a second** in the synth for a list of the main view's pages, and jump to one (in Pads, Menu still opens
  the FX chains, however long it is held). A short press still opens the menu,
  now when you let go of the key.
- **The SOUND tab** holds what GENERAL, SAMPLES and ALGORITHM held: one screen, the menu has nine tabs for every synth type.
- **Storage** (in ADVANCED) restarts the machine as the USB card reader, after asking.
- **For developers:** the drawing kit's list popup scrolls past six options, has headings and asks its labels from the
  caller (`popup_choose_labels`); the storage HAL has `storage_card_reader`.

## 2026-10-28: faster Pads, the engine's fast memory back in internal RAM (`perf-pads`, merged)

- **The Pads section costs less CPU.** With one pad playing the Pads player takes a fifth of what it did, and 8 streamed
  pads leave about 20 % more of the budget free. Nothing should sound different (every change is exact).
- **For developers:** the engine's fast heap fits in the first prototype's internal RAM again (it had fallen whole into
  PSRAM): no static instance per module type, the command ring and the rack graphs in the bulk heap, and a section switch
  frees the old graph before building the new one. New dev serial command `nosave` (nothing written to the card, for
  tests); `pads_test.py` uses it. Numbers: ENGINE_DESIGN.md ADR-035 item 10.

## 2026-10-22: the synth sequencer's piano roll, edited with the joystick

- **The joystick picks a note in the roll.** Left / right moves to the previous / next step, up / down over the notes of
  that step's chord, and to an empty slot where a new note would go when the chord has room. Up past the highest note
  reaches the page header. A push removes the selected note, or puts one in the empty slot (the last note entered).
- **The values are on info lines under the roll**, no longer in rows: the selected note, Len, Vel, Prob, Rtch, then Tool and
  On, then the step and the run state. Encoder A picks the value, encoder B changes it; a push on Tool or On runs the tool.
  The Step, Voice and Run rows are gone (the joystick and Play do what they did). The column knobs are unchanged.
- **A taller roll**: 3 pixels a semitone over two octaves. A note is an unfilled box whose inside line is filled to its
  velocity; the selected note is drawn larger. To be tried: the sizes are the user's own proposal, "to put to the test".
- **The speaker amplifier is an LM4871**, not a MAX98357A as the code's comments said. Its shutdown pin (GPIO 5) is active
  high, so Spk Off pulled it the wrong way: the speaker was silent only through a gain of 0. Spk Off now really shuts the
  amplifier down (no idle current, no hiss), and so does a power-off. The build flag `HWV1_SPK_SD_MODE` is gone (set to 1
  it would have shut the speaker down). Not tried on the board yet.

## 2026-10-14: simulator fixes, the sequencer's roll and erase, the repo in a folder with a space

- **The default key layout skips no note on the panel.** *Keys 8x4* counted 8 notes a row on every board, so the panel's
  4 columns played 0..3, 8..11, 16..19, 24..27. A row now goes on where the row under it ends: 16 notes in a row on the
  panel, the same 32 as before on the first prototype. A saved `keys.cfg` with `layout keys8x4` follows by itself.
- **The simulator's panel shows an LED change at once.** The panel window was only drawn again when a control moved, so a
  playhead or a blinking LED stood still until the next key press. As on a board, what `leds_set` sets now shows at the
  next `leds_show()`.
- **The synth sequencer's roll follows the playhead.** While it runs, the SEQUENCER page shows the 16 steps the playhead is
  on and the octaves of what plays there. Moving the cursor or editing its step brings the roll back to the cursor for
  4 seconds. When the playhead is on another page, a mark at that end of its strip says on which side.
- **Record the synth's pattern as a sample.** Shift + Play in the synth section now opens a list: Notes (the note recording
  as before), or the pattern's sound from its first step to its last: once (then the sequencer stops or plays on), once with
  its tail (the recording goes on until the sound has died away), or as a loop (the pattern plays twice and the second pass
  is kept, so the first pass's reverb tail is under its start). Afterwards a second list asks where it goes: the selected pad,
  the next empty pad or the library only. For developers: the drawing kit has a list popup, `popup_choose`; the engine's
  sequencer can mark a pass to record and stop at its end (`record_pass`), and the recording tap can start on it
  (`CaptureTap::arm_seq`).
- **Back held while recording erases.** With Rec armed and the sequencer running, every step the playhead passes while Back
  is held becomes a rest. The Undo tool brings back everything one hold erased.
- **The build and test scripts work in a folder whose name has a space** (`framework/tools/sim_build.ps1`, the three
  test scripts): the paths given to the compiler are quoted, and a header's change is still seen there.
