# New ideas: cheap creative effects and generators

Candidate modules for the groovebox, picked for a low CPU cost on the ESP32-S3.

The list leaves out what the engine already has (as of 2026-11-20): tanh / fold / bit-crush (Shaper), ring mod and
frequency shifter (Shifter), Chorus, Ensemble, Flanger, Phaser, Tremolo / auto-pan, Delay, Reverb, Hadamard, Granular,
Convolver, TunedComb, Vocoder, SpectralFx, Compressor, Eq3, and the Braids / DX7 / Strings oscillators.

Cost scale, per sample at 48 kHz:

- **free**: a few operations
- **cheap**: about one SVF filter
- **medium**: a few filters

## Buffer effects (almost no CPU, only memory)

These are the most groovebox-like. They are just reads from a buffer; 1 s of mono 16-bit audio is 96 KB.

| Effect | Cost | What it does |
|---|---|---|
| **Beat repeat / stutter** | free | Captures a slice locked to the tempo (1/4 to 1/64) and loops it. Per-repeat pitch drop or level decay and a chance knob make it sound more alive. |
| **Tape stop / spin-up** | free | Reads the buffer at a speed that ramps down to 0, with linear interpolation. A great performance button. |
| **Reverse delay** | free | Reads chunks backwards, with a short crossfade at each chunk edge. |
| **Pitch shifter (2 crossfaded taps)** | cheap | The classic delay-line pitch shifter. The Reverb's shimmer may already have one; if so, expose it as its own module. Also gives octave-up/down "harmonizer" sounds. |
| **Dub-delay feedback chain** | cheap | An SVF and a drive stage inside the Delay's feedback loop. Pushing the feedback makes it self-oscillate in a musical way. |
| **Rotary speaker (Leslie)** | cheap | A delay modulated for Doppler, plus amplitude modulation, at two speeds with a ramp between them. |

Notes:

- The repeat grid comes from the tempo (BPM and PPQ give the slice length in samples), not from wall-clock time.
- Stutter works best on percussive material: drum loops and short vocal hits.

## Distortion and lo-fi

| Effect | Cost | What it does |
|---|---|---|
| **Analog-style sub-octave** | free | A flip-flop toggles at each zero crossing, then multiplies the signal. A sub-octave like an analog octave pedal, glitchy on chords. |
| **Rectifier** | free | Half-wave or full-wave rectification. Full-wave gives an octave up. |
| **μ-law / 12-bit companding** | free | The classic early-sampler character, warmer than plain bit-crushing. |
| **Slew limiter** | free | Limits how fast the signal can change, which softens or distorts transients. Doubles as a portamento mod source. |
| **Chebyshev harmonics** | free | A polynomial waveshaper where each knob adds the 2nd, 3rd or 4th harmonic. Precise and musical. |
| **Lo-fi macro** | cheap | Sample-rate reduction with jitter, companding, noise and wow/flutter, all from one knob. |

The rectifier, companding and Chebyshev shapes could be new Shaper modes rather than new modules.

## Filters

| Effect | Cost | What it does |
|---|---|---|
| **Formant / vowel filter** | medium | 2 or 3 bandpass SVFs with one knob that morphs through A-E-I-O-U. Very expressive on drums and bass. |
| **Allpass dispersion ("laser")** | cheap | 4 to 16 allpass stages in series smear the pitch on transients: zaps and chirps on kicks and snares. |
| **Auto-wah** | cheap | An envelope follower drives the existing Filter. |
| **DJ filter** | cheap | One knob: lowpass to the left, highpass to the right, flat in the middle. Can be a macro on Filter. |

## Dynamics and rhythm

| Effect | Cost | What it does |
|---|---|---|
| **Envelope follower (mod source)** | free | Enables auto-wah, ducking, and side-chaining any parameter. The highest reuse value of anything here. |
| **Ducker (side-chain pump)** | free | A gain envelope fired by a trigger or the kick, with no detection needed. |
| **Trance gate** | free | A step-sequenced gain pattern locked to the tempo, with smoothed edges. |
| **Transient shaper** | cheap | Two envelope followers (fast minus slow) give attack and sustain knobs. |
| **M/S stereo width / Haas** | free | Adds width to the mix bus. |

## Generators

| Generator | Cost | What it does |
|---|---|---|
| **Bytebeat** | free | Integer formulas on t, such as `t*(t>>5\|t>>8)`, with 8 presets and 3 parameters. Extremely creative for almost no cost. |
| **Noise colours** | free | Pink noise (the 3-pole Paul Kellet filter), brown noise, and velvet noise. |
| **Dust / crackle** | free | Random impulses at a set density, for vinyl crackle or as random triggers. |
| **Subharmonic dividers** | free | Square waves at f/2 to f/16, mixed together (Trautonium / Subharmonicon style). Deep, organ-like sound. |
| **Phase distortion (CZ-style)** | free | A bent phase driving a sine lookup gives a resonant sweep without a filter. |
| **Chaos (logistic map, Lorenz)** | free | As an LFO (organic drift) or at audio rate (noisy tones). |
| **Turing machine** | free | A looping random shift register with a "lock" knob, as a mod or note source. |
| **Euclidean rhythm generator** | free | Steps, hits and rotation produce a gate pattern. |

## Where to start

1. **Envelope follower.** It makes many existing modules more useful.
2. **Beat repeat** and **tape stop.** Performance effects, almost no CPU, a natural fit for a groovebox.
3. **Bytebeat** and **subharmonic dividers.** Unusual sounds for very little code.
4. **Formant filter.** The most expressive filter on this list.

New modules follow ADR-050 (float32, typed Q15/F32 signals) and get a cost entry for the cycles wallet.

## References

The algorithms and costs above are standard techniques; the sources below are general background.

- [Mutable Instruments Shruthi DSP notes](https://pichenettes.github.io/mutable-instruments-diy-archive/shruthi/dsp): bit crusher, foldback, comb filters; a flanger as an LFO-modulated comb
- [Applied-EE: Audio DSP on MCUs](https://applied-ee.github.io/embedded/docs/audio-projects/audio-dsp/)
- [Applied-EE: Audio Effects & Mixing](https://applied-ee.github.io/embedded/docs/audio-projects/audio-dsp/audio-effects-mixing/): feedback combs, mutually prime delay times
- [musicdsp.org effects index](https://www.musicdsp.org/en/latest/Effects/index.html): decimator, bit reduction, foldback distortion
- [Tiliqua DSP effects](https://apfaudio.github.io/tiliqua/dsp/effects.html)
- [Effects Database: sample rate reducers](https://www.effectsdatabase.com/type/samplerate)
- [Stutter edit (Wikipedia)](https://en.wikipedia.com/wiki/Stutter_edit)
- [Gross Beat manual](https://www.image-line.com/fl-studio-learning-content/fl-studio-online-manual/html/plugins/GrossBeat_MainOptions.htm): rolling buffer with time and volume envelopes
- [Stanford CCRMA 220C stutter VST project](https://ccrma.stanford.edu/~chanson9/220C/220C.html): tempo-locked slice timing
- [Beads is now open source (CDM)](https://cdm.link/beads-is-now-open-source/): Mutable Instruments code, MIT licence for the STM32 modules
