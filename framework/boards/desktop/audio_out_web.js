// The browser's side of audio_out_web.c, linked with --js-library: an AudioWorklet that plays the blocks it is sent, in order.
addToLibrary({
  $webAudio: {
    ctx: null, node: null, sent: 0, played: 0, dry: 0,
    // Runs on the browser's audio thread, as text: it sees nothing of the page.
    processor: `
      class SimOut extends AudioWorkletProcessor {
        constructor() {
          super();
          this.q = []; this.at = 0; this.played = 0; this.dry = 0; this.playing = false; this.n = 0; this.l = 0; this.r = 0;
          this.port.onmessage = (e) => { this.q.push(e.data); };
        }
        process(inputs, outputs) {
          const L = outputs[0][0], R = outputs[0][1] || L;
          for (let i = 0; i < L.length; i++) {
            const b = this.q[0];
            if (b) {
              this.l = b[this.at] / 32768; this.r = b[this.at + 1] / 32768;
              this.at += 2; this.played++; this.playing = true;
              if (this.at >= b.length) { this.q.shift(); this.at = 0; }
            } else {                              // dry: the last level fades out, no step to zero
              if (this.playing) { this.playing = false; this.dry++; }
              this.l *= 0.98; this.r *= 0.98;
            }
            L[i] = this.l; R[i] = this.r;
          }
          if (++this.n % 2 === 0) this.port.postMessage([this.played, this.dry]);
          return true;
        }
      }
      registerProcessor('sim-out', SimOut);`,
  },
  web_audio_open__deps: ['$webAudio', 'audio_out_web_pump'],
  web_audio_open: (rate) => {
    const AC = globalThis.AudioContext || globalThis.webkitAudioContext;
    if (!AC) return 0;
    const ctx = new AC({ sampleRate: rate, latencyHint: 'interactive' });
    webAudio.ctx = Module['audioContext'] = ctx;
    if (!ctx.audioWorklet) return 0;              // (an http:// page that is not localhost)
    const url = URL.createObjectURL(new Blob([webAudio.processor], { type: 'text/javascript' }));
    ctx.audioWorklet.addModule(url).then(() => {
      URL.revokeObjectURL(url);
      if (webAudio.ctx !== ctx) return;           // (closed meanwhile)
      const node = new AudioWorkletNode(ctx, 'sim-out', { numberOfInputs: 0, outputChannelCount: [2] });
      node.port.onmessage = (e) => {
        webAudio.played = e.data[0]; webAudio.dry = e.data[1];
        _audio_out_web_pump();
      };
      webAudio.sent = webAudio.played = webAudio.dry = 0;
      webAudio.node = node;
      node.connect(ctx.destination);
    }).catch((e) => err('audio: ' + e));
    return 1;
  },
  web_audio_close__deps: ['$webAudio'],
  web_audio_close: () => {
    if (webAudio.node) webAudio.node.port.onmessage = null;
    if (webAudio.ctx) webAudio.ctx.close();
    webAudio.ctx = webAudio.node = null;
  },
  web_audio_queued__deps: ['$webAudio'],
  web_audio_queued: () => (webAudio.node && webAudio.ctx.state === 'running' ? webAudio.sent - webAudio.played : -1),
  web_audio_dry__deps: ['$webAudio'],
  web_audio_dry: () => webAudio.dry,
  web_audio_start_frames: () => Module['audioBuffer'] | 0,
  web_audio_send__deps: ['$webAudio'],
  web_audio_send: (ptr, frames) => {
    const b = HEAP16.slice(ptr >> 1, (ptr >> 1) + frames * 2);
    webAudio.sent += frames;
    webAudio.node.port.postMessage(b, [b.buffer]);
  },
});
