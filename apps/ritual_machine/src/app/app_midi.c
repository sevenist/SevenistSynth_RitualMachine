// MIDI, the wired IN and OUT (docs/DESIGN.md ADR-070). The engine sends the clock and what the sequencers and the pads play
// (platform/engine/engine_synth.cpp); here what comes in is played and recorded like the keys, and the outside clock runs the section.
// In: notes with their velocity, pitch bend (2 semitones each way), the mod wheel (macro 1), Start / Continue / Stop on the outside clock.
// In the synth every channel plays it; in Pads, notes 36 up are the pads from A1 (as they are sent, on channel 10).
#include "app/app_internal.h"
#include "core/keyboard.h"

#define MIDI_CTL     128            // a received note's place in the recorder, after the controls': MIDI_CTL + note
#define MIDI_PAD_NOTE 36            // pad A1
#define BEND_PITCH   (2 * 256)      // full bend, 1/256 semitone

static void note_in(app_t *app, int note, int velocity, bool on) {
    uint64_t *held = &app->in.midi_note[note >> 6 & 1];
    const uint64_t bit = 1ull << (note & 63);
    const control_id_t ctl = (control_id_t)(MIDI_CTL + note);
    const int pad = note - MIDI_PAD_NOTE;
    const uint64_t pbit = pad >= 0 && pad < PAD_COUNT ? 1ull << pad : 0;
    if (on) {
        if (in_pads(app)) {
            if (!pbit) return;
            app->in.midi_pad |= pbit;
            audio_pad_hit(pad, velocity >> 3, true);
            if (in_samples(app)) app_sseq_pad_down(app, pad); else app_pseq_pad_down(app, pad);
            app->dirty = true;
        } else {
            *held |= bit;
            audio_note_on_vel(note, velocity);
            app_seq_note_down(app, ctl, note);
        }
    } else if (*held & bit) {
        *held &= ~bit;
        app_seq_note_up(app, ctl);
        audio_note_off(note);
    } else if (app->in.midi_pad & pbit) {
        app->in.midi_pad &= ~pbit;
        app_pseq_pad_up(app, pad);
        app_sseq_pad_up(app, pad);
        audio_pad_hit(pad, 0, false);
        app->dirty = true;
    }
}

// The mod wheel plays macro 1 over its whole range.
static void wheel(app_t *app, int value) {
    if (in_pads(app) || app->ui.macro[0].n == 0) return;
    if (synth_ui_macro(&app->ui, &app->params, &app->seq, &app->rack, 0, 0, value * INPUT_VALUE_MAX / 127)) {
        audio_set_params(&app->rack, &app->params);
        app->dirty = true;
        app_catch_stale = true;
    }
}

// Start / Continue / Stop of the outside clock: the section's Play.
static void transport(app_t *app, bool run) {
    if (in_pads(app)) {
        if (app->pads_run != run) { app->pads_run = run; app->dirty = true; }
    } else if (app->seq.running != run) {
        seq_set_running(&app->seq, run);
        app->dirty = true;
    }
}

void app_midi_poll(app_t *app) {
    audio_midi_clock_ext(app->rack.cfg.clock_ext);
    midi_msg_t m;
    while (audio_midi_take(&m)) {
        app_activity(app);
        switch (m.status) {
            case MIDI_NOTE_ON:  note_in(app, m.d1, m.d2, m.d2 > 0); break;
            case MIDI_NOTE_OFF: note_in(app, m.d1, 0, false); break;
            case MIDI_BEND:     audio_bend(((m.d1 | m.d2 << 7) - 8192) * BEND_PITCH / 8192); break;
            case MIDI_CC:       if (m.d1 == MIDI_CC_WHEEL) wheel(app, m.d2); break;
            case MIDI_START:
            case MIDI_CONTINUE: if (app->rack.cfg.clock_ext) transport(app, true); break;
            case MIDI_STOP:     if (app->rack.cfg.clock_ext) transport(app, false); break;
            default: break;
        }
    }
    if (!app->rack.cfg.clock_ext) return;
    const int bpm = (audio_midi_mbpm() + 500) / 1000;                   // the screen's and the patterns' tempo: the clock's, rounded
    if (bpm > 0 && bpm != app->seq.bpm) {
        app->seq.bpm = bpm < 40 ? 40 : bpm > 240 ? 240 : bpm;
        app->dirty = true;
        app_catch_stale = true;
    }
}
