// Sons em tabela: [frequencia em Hz, inicio em segundos, duracao em segundos].
var Poker = typeof Poker === "undefined" ? {} : Poker;

Poker.TONES = {
  card: [[900, 0, 0.03]], check: [[180, 0, 0.05], [180, 0.09, 0.05]], call: [[520, 0, 0.04], [620, 0.05, 0.04]],
  raise: [[520, 0, 0.04], [660, 0.05, 0.04], [820, 0.1, 0.06]], fold: [[240, 0, 0.06]], turn: [[700, 0, 0.09]],
  win: [[523, 0, 0.1], [659, 0.1, 0.1], [784, 0.2, 0.18]]
};
Poker.audio = null;            // criado no primeiro gesto: antes disso o navegador nao deixa tocar
Poker.wakeAudio = function () { var C = window.AudioContext || window.webkitAudioContext; if (C && !Poker.audio) Poker.audio = new C(); };

Poker.play = function (name) {
  if (!Poker.audio || !Poker.TONES[name] || !document.getElementById("sound").checked) return;
  Poker.TONES[name].forEach(function (n) {
    var o = Poker.audio.createOscillator(), v = Poker.audio.createGain(), at = Poker.audio.currentTime + n[1];
    o.type = "triangle"; o.frequency.value = n[0];
    v.gain.setValueAtTime(0.09, at); v.gain.linearRampToValueAtTime(0, at + n[2]);
    o.connect(v); v.connect(Poker.audio.destination); o.start(at); o.stop(at + n[2]);
  });
};
