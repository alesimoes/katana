// Sounds are notes in a table: [frequency in Hz, start in seconds, length in seconds].
Game.TONES = {
  start: [[330, 0, 0.09], [440, 0.09, 0.12]],
  spark: [[660, 0, 0.06], [990, 0.06, 0.1]],
  thorn: [[180, 0, 0.12]],
  over: [[300, 0, 0.18], [200, 0.18, 0.3]]
};

Game.audio = null;           // created at the first key press: browsers do not allow sound before it

Game.play = function (name) {
  var Context = window.AudioContext || window.webkitAudioContext;
  if (!Context || !Game.TONES[name]) return;
  if (!Game.audio) Game.audio = new Context();
  var audio = Game.audio;
  Game.TONES[name].forEach(function (note) {
    var tone = audio.createOscillator(), volume = audio.createGain();
    var start = audio.currentTime + note[1], end = start + note[2];
    tone.type = "square";
    tone.frequency.value = note[0];
    volume.gain.setValueAtTime(0.06, start);
    volume.gain.linearRampToValueAtTime(0, end);
    tone.connect(volume);
    volume.connect(audio.destination);
    tone.start(start);
    tone.stop(end);
  });
};
