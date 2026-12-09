RITUAL MACHINE - simulator, {VERSION} (Windows, 64 bit)

The machine's firmware running on a PC: the same application and the same sound engine as on the hardware, with a drawn front panel
in place of the real one. Sound goes to the default audio output.

START
  Unzip the folder anywhere and run one of the two programs from inside it (the folder "sdcard" next to them is the machine's TF
  card, shared by both):

    ritual-machine-sim-hwv2.exe     the second prototype (HWV2), the board the firmware image of this release is for:
                                    a 128 x 160 colour screen, a function row of 4 keys and a 4 x 4 block, 2 encoders,
                                    8 knobs, a joystick, Play and 3 buttons
    ritual-machine-sim-panel.exe    the same controls with a 128 x 128 screen

  Two windows open: the screen and the front panel. Esc closes the simulator.

THE PANEL
  Every part works with the mouse: click = press, wheel over a knob or an encoder = turn, drag a knob up / down, drag inside the
  joystick, right click on the joystick = its push. Each part shows the keyboard keys that work it (physical keys, QWERTY names:
  on another keyboard, the key at the same place). Both programs take the same keys:

    Function keys          F1 F2 F3 F4                    Shift, Menu, Back, Play
    Keys of the machine    1 2 3 4                        four rows of four:
                           Q W E R                        notes in the synth,
                           A S D F                        pads and banks in the Pads section
                           Z X C V
    Joystick               arrow keys, push = right Ctrl
    Encoder A (rows)       [ ]     push \
    Encoder B (values)     ; '     push /
    Menu / Back / Shift    Enter / Backspace / left Shift
    Play                   Space
    Knobs                  the mouse: wheel, drag
    Card out / in          F12

  Shift + Menu switches between the synth and the Pads section (the sampler pads).
  Shift + joystick up / down changes the octave.
  Menu > PRESETS saves and loads sounds; the sound you leave comes back at the next start.

THE MAP
  The sound is edited on one node map: every module a box, the cables between them. Push on a box for its menu (Edit, Insert,
  Add mod, Audio to, Delete ...); the three knobs R1..R3 play the values of the box you are on.
  Known issue: the boxes are sometimes laid out off their place (modulators on one side of their module, one further out than
  it should be). The sound is not affected; it is only the drawing.

THE SEQUENCERS
  Synth: Play starts the step sequencer of the SEQUENCER page. Shift + Play arms recording: stopped, the keys enter steps (chords
  too); running, they are recorded live. The PATTERNS page holds 8 patterns and a chain.
  Pads section: Play starts the clock and the pads' sequencer. Shift + Play opens step mode: the pad keys are the steps of the
  selected pad. Back leaves it.

THE CARD
  sdcard\system\samples   the sample library (*.smp, and .wav / .mp3 files, which are converted when first used). Five synthetic demo
                          samples are in it: pad_c4, pluck_c4, bell_c5, kick, break8.
  sdcard\import           put .wav / .mp3 files here: they are converted into the sample library while you play.
  sdcard\presets          your presets (*.preset, plain text). Rename and sort them here.
  sdcard\system\config    the machine's settings, the sound as it was left and the sequencers' patterns. Delete the folder's files
                          to start from scratch.

LICENCES
  The simulator contains code by other people: see THIRD_PARTY_NOTICES.md and the folder "licenses". The Braids and Plaits
  oscillator models are the work of Emilie Gillet (Mutable Instruments), MIT licence.
