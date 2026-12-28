// A sound is a list of notes: [frequency in Hz, start in seconds, length in seconds]. Recorded sounds in Studio.sounds (WAV in base64) win over notes.
Studio.TONES = {
  jump: [[300, 0, 0.06], [420, 0.05, 0.07]], collect: [[660, 0, 0.06], [990, 0.06, 0.1]], key: [[520, 0, 0.08], [780, 0.08, 0.08], [1040, 0.16, 0.12]],
  open: [[200, 0, 0.1], [300, 0.1, 0.16]], hurt: [[180, 0, 0.16]], attack: [[500, 0, 0.04]], hit: [[260, 0, 0.05]], defeat: [[400, 0, 0.06], [240, 0.06, 0.12]],
  heal: [[440, 0, 0.08], [660, 0.08, 0.12]], boost: [[440, 0, 0.05], [550, 0.05, 0.05], [660, 0.1, 0.12]], won: [[523, 0, 0.12], [659, 0.12, 0.12], [784, 0.24, 0.24]], lost: [[300, 0, 0.18], [200, 0.18, 0.3]]
};
Studio.play = function (name) {
  var C = window.AudioContext || window.webkitAudioContext; if (!C) return;
  if (!Studio.audio) Studio.audio = new C();
  var a = Studio.audio, wav = Studio.sounds && Studio.sounds[name];
  if (wav) {
    if (wav.duration) { var b = a.createBufferSource(), q = a.createGain(); b.buffer = wav; b.loop = name === "music"; q.gain.value = b.loop ? 0.4 : 0.8; b.connect(q); q.connect(a.destination); b.start(); return; }
    if (typeof wav === "string") { Studio.sounds[name] = {}; a.decodeAudioData(Studio.bytes(wav).buffer, function (w) { Studio.sounds[name] = w; if (name === "music") Studio.play(name); }, function () { delete Studio.sounds[name]; }); }
  }
  (Studio.TONES[name] || []).forEach(function (n) {
    var o = a.createOscillator(), v = a.createGain(), t = a.currentTime + n[1];
    o.type = "triangle"; o.frequency.value = n[0]; v.gain.setValueAtTime(0.12, t); v.gain.linearRampToValueAtTime(0, t + n[2]);
    o.connect(v); v.connect(a.destination); o.start(t); o.stop(t + n[2]);
  });
};
