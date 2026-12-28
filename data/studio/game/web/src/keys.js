// Teclas e sons das mecanicas, por cima das tabelas do esqueleto.
Game.KEYS = {
  ArrowLeft: "left", KeyA: "left", ArrowRight: "right", KeyD: "right", ArrowUp: "up", KeyW: "up", ArrowDown: "down", KeyS: "down",
  Space: "jump", KeyJ: "attack", KeyX: "attack", KeyE: "use", Enter: "use", ShiftLeft: "dash", KeyK: "dash", KeyI: "bag", Tab: "bag", F5: "save", F9: "load"
};
Object.assign(Game.TONES, {
  hit: [[180, 0, 0.06]], crit: [[180, 0, 0.05], [420, 0.05, 0.08]], block: [[90, 0, 0.05]], shoot: [[720, 0, 0.04]], kill: [[240, 0, 0.05], [120, 0.05, 0.12]],
  collect: [[660, 0, 0.05], [990, 0.05, 0.08]], coin: [[880, 0, 0.05]], key: [[520, 0, 0.06], [780, 0.06, 0.06], [1040, 0.12, 0.1]], open: [[260, 0, 0.1], [390, 0.1, 0.12]],
  heal: [[440, 0, 0.08], [660, 0.08, 0.1]], use: [[440, 0, 0.08]], equip: [[300, 0, 0.05]], level: [[440, 0, 0.08], [550, 0.08, 0.08], [660, 0.16, 0.16]], quest: [[500, 0, 0.1]],
  questdone: [[523, 0, 0.1], [659, 0.1, 0.1], [784, 0.2, 0.2]], stage: [[392, 0, 0.1], [523, 0.1, 0.2]], won: [[523, 0, 0.12], [659, 0.12, 0.12], [784, 0.24, 0.12], [1046, 0.36, 0.3]],
  dead: [[200, 0, 0.2], [120, 0.2, 0.3]], push: [[110, 0, 0.05]], no: [[130, 0, 0.08]], chest: [[330, 0, 0.08], [660, 0.08, 0.12]], boost: [[600, 0, 0.05], [800, 0.05, 0.05]]
});
