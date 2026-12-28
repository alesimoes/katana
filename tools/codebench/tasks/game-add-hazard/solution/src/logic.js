// Rules of the game: no drawing, no DOM, no clock. The same seed and the same input give the same game.
var Game = typeof Game === "undefined" ? {} : Game;

Game.STEP = 1 / 60;          // seconds of one step
Game.WIDTH = 640;
Game.HEIGHT = 400;
Game.SPEED = 220;            // pixels per second
Game.THORNS = 3;
Game.THORN_COST = 0.2;       // light lost at each touch
Game.SAFE = 1;               // seconds without harm after a touch
Game.FADE = 0.08;            // light lost per second

// Seeded random numbers from 0 to 1; the seed lives in the state.
Game.random = function (state) {
  state.seed = (state.seed + 0x6d2b79f5) | 0;
  var t = Math.imul(state.seed ^ (state.seed >>> 15), 1 | state.seed);
  t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
  return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
};

Game.placeSpark = function (state) {
  state.spark = {
    x: 30 + Game.random(state) * (Game.WIDTH - 60),
    y: 30 + Game.random(state) * (Game.HEIGHT - 60),
    r: 8
  };
};

// Thorns are at least 80 pixels away from the player.
Game.placeThorns = function (state, count) {
  while (state.thorns.length < count) {
    var thorn = { x: 20 + Game.random(state) * (Game.WIDTH - 40), y: 20 + Game.random(state) * (Game.HEIGHT - 40), r: 10 };
    if (Math.hypot(thorn.x - state.player.x, thorn.y - state.player.y) >= 80) state.thorns.push(thorn);
  }
};

Game.create = function (seed) {
  var state = {
    seed: seed | 0,
    player: { x: Game.WIDTH / 2, y: Game.HEIGHT / 2, r: 14 },
    spark: null,
    thorns: [],
    safe: 0,                 // seconds until a thorn can hurt again
    light: 1,
    score: 0,
    over: false,
    events: []               // what happened in the last step, for the sounds
  };
  Game.placeThorns(state, Game.THORNS);
  Game.placeSpark(state);
  return state;
};

Game.touches = function (a, b) {
  var dx = a.x - b.x, dy = a.y - b.y, r = a.r + b.r;
  return dx * dx + dy * dy <= r * r;
};

// Advances one step. input: { left, right, up, down } as booleans.
Game.step = function (state, input) {
  state.events = [];
  if (state.over) return state;
  var dx = (input.right ? 1 : 0) - (input.left ? 1 : 0);
  var dy = (input.down ? 1 : 0) - (input.up ? 1 : 0);
  var length = Math.hypot(dx, dy) || 1, p = state.player;
  p.x = Math.min(Game.WIDTH - p.r, Math.max(p.r, p.x + dx / length * Game.SPEED * Game.STEP));
  p.y = Math.min(Game.HEIGHT - p.r, Math.max(p.r, p.y + dy / length * Game.SPEED * Game.STEP));
  if (Game.touches(p, state.spark)) {
    state.score += 1;
    state.light = Math.min(1, state.light + 0.25);
    state.events.push("spark");
    Game.placeSpark(state);
  }
  state.safe = Math.max(0, state.safe - Game.STEP);
  if (state.safe < 1e-9 && state.thorns.some(function (thorn) { return Game.touches(p, thorn); })) {
    state.light = Math.max(0, state.light - Game.THORN_COST);
    state.safe = Game.SAFE;
    state.events.push("thorn");
  }
  state.light = Math.max(0, state.light - Game.FADE * Game.STEP);
  if (state.light === 0) {
    state.over = true;
    state.events.push("over");
  }
  return state;
};

if (typeof module !== "undefined") module.exports = Game;
