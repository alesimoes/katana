// Rules of the game: no drawing, no clock, no Math.random. The same level and the same input give the same game.
// Places are in metres from the top left corner of the level; one cell is one metre. y grows downwards here.
var Studio = typeof Studio === "undefined" ? {} : Studio;

Studio.STEP = 1 / 60;
Studio.GRAVITY = 25;
Studio.extra = {};             // extra.js may set start(state) and step(state, input)

Studio.random = function (s) {
  s.seed = (s.seed + 0x6d2b79f5) | 0;
  var t = Math.imul(s.seed ^ (s.seed >>> 15), 1 | s.seed);
  t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
  return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
};

Studio.create = function (number) {
  var g = Studio.game, l = Studio.levels[number], s = {
    level: number, seed: (g.seed + number * 977) | 0, t: 0, over: 0,          // over: 1 won, -1 lost
    p: { x: l.start[0] + 0.5, y: l.start[1] + 0.5, vx: 0, vy: 0, ground: false, hp: g.player.health, safe: 0, cool: 0, boost: 0, fx: 1, fy: 0, coyote: 0, held: false,
         hw: 0.32, hh: g.side ? 0.45 : 0.32, sx: l.start[0] + 0.5, sy: l.start[1] + 0.5 },
    things: [], shots: [], have: {}, shut: {}, events: [], x: {}
  };
  l.things.forEach(function (q) {
    var d = g.things[q.t], o = { t: q.t, x: q.x + 0.5, y: q.y + 0.5, on: true };
    if (d.role === "enemy") {
      var k = Math.floor(Studio.random(s) * 4);
      o.hp = d.health; o.vy = 0; o.x0 = o.x; o.y0 = o.y;
      o.dx = g.side ? (k & 1 ? 1 : -1) : [1, 0, -1, 0][k]; o.dy = g.side ? 0 : [0, 1, 0, -1][k];
    }
    if (d.role === "door") s.shut[q.y * l.w + q.x] = s.things.length + 1;
    s.things.push(o);
  });
  if (Studio.extra.start) Studio.extra.start(s);
  return s;
};

Studio.copy = function (s) {
  var c = Object.assign({}, s), k;
  c.p = Object.assign({}, s.p); c.things = new Array(s.things.length);
  for (k = 0; k < s.things.length; k++) c.things[k] = Object.assign({}, s.things[k]);
  c.shots = s.shots.map(function (q) { return Object.assign({}, q); });
  c.have = Object.assign({}, s.have); c.shut = Object.assign({}, s.shut); c.events = [];
  c.x = Object.keys(s.x).length ? JSON.parse(JSON.stringify(s.x)) : {};
  return c;
};

// Is the cell closed? Outside: walls at the sides, open sky above, a fall below (side view); walls all around (from above).
Studio.solid = function (s, cx, cy) {
  var l = Studio.levels[s.level];
  if (cx < 0 || cx >= l.w) return true;
  if (cy < 0 || cy >= l.h) return !Studio.game.side;
  return l.rows[cy].charCodeAt(cx) === 35 || s.shut[cy * l.w + cx] > 0;
};
Studio.blocked = function (s, x, y, hw, hh) {
  var e = 1e-6, x0 = Math.floor(x - hw + e), x1 = Math.floor(x + hw - e), y0 = Math.floor(y - hh + e), y1 = Math.floor(y + hh - e);
  for (var cy = y0; cy <= y1; cy++) for (var cx = x0; cx <= x1; cx++) if (Studio.solid(s, cx, cy)) return true;
  return false;
};
// Moves a body along one axis up to the wall; true if it touched one.
Studio.slide = function (s, o, dx, dy, hw, hh) {
  if (!Studio.blocked(s, o.x + dx, o.y + dy, hw, hh)) { o.x += dx; o.y += dy; return false; }
  if (dx) o.x = dx > 0 ? Math.max(o.x, Math.floor(o.x + dx + hw) - hw) : Math.min(o.x, Math.floor(o.x + dx - hw) + 1 + hw);
  if (dy) o.y = dy > 0 ? Math.max(o.y, Math.floor(o.y + dy + hh) - hh) : Math.min(o.y, Math.floor(o.y + dy - hh) + 1 + hh);
  return true;
};
Studio.hurt = function (s, amount) {
  if (s.p.safe > 0 || amount <= 0 || s.over) return false;
  s.p.hp -= amount; s.p.safe = 1.2; s.events.push("hurt");
  if (s.p.hp <= 0) { s.p.hp = 0; s.over = -1; s.events.push("lost"); }
  return true;
};
Studio.hit = function (s, o) {
  o.hp -= 1;
  if (o.hp <= 0) { o.on = false; s.events.push("defeat"); } else s.events.push("hit");
};
// What is left to win: a list of names, empty when the level is won.
Studio.left = function (s) {
  var w = Studio.game.win, r = [], k, o;
  for (k = 0; k < s.things.length; k++) {
    o = s.things[k];
    if (o.on && (w.collect.indexOf(o.t) >= 0 || w.defeat.indexOf(o.t) >= 0)) r.push(Studio.game.things[o.t].id);
  }
  if (w.survive && s.t < w.survive) r.push("time");
  return r;
};

Studio.movePlayer = function (s, input) {
  var g = Studio.game, p = s.p, dt = Studio.STEP, v = g.player.speed * (p.boost > 0 ? 1.5 : 1);
  var mx = (input.right ? 1 : 0) - (input.left ? 1 : 0), my = (input.down ? 1 : 0) - (input.up ? 1 : 0);
  if (g.side) {
    p.vx += Math.max(-v * 10 * dt, Math.min(v * 10 * dt, mx * v - p.vx));
    if (mx) p.fx = mx;
    p.coyote = p.ground ? 0.08 : p.coyote - dt;                               // a jump just after the edge still counts
    if (input.jump && !p.held && p.coyote > 0) { p.vy = -Math.sqrt(2 * Studio.GRAVITY * g.player.jump); p.coyote = 0; s.events.push("jump"); }
    p.held = !!input.jump;
    p.vy = Math.min(18, p.vy + Studio.GRAVITY * dt);
    if (Studio.slide(s, p, p.vx * dt, 0, p.hw, p.hh)) p.vx = 0;
    p.ground = false;
    if (Studio.slide(s, p, 0, p.vy * dt, p.hw, p.hh)) { p.ground = p.vy > 0; p.vy = 0; }
    if (p.ground && !Studio.near(s, p, "hazard", 1.6)) { p.sx = p.x; p.sy = p.y; }
    if (p.y > Studio.levels[s.level].h + 1) {                                 // fell: one health, back to the last ground
      p.safe = 0; Studio.hurt(s, 1); p.x = Math.floor(p.sx) + 0.5; p.y = p.sy; p.vx = p.vy = 0;
    }
    return;
  }
  var n = mx && my ? Math.SQRT1_2 : 1, dx = mx * v * n * dt, dy = my * v * n * dt;
  if (mx || my) { p.fx = mx; p.fy = my; }
  p.vx = dx / dt; p.vy = dy / dt;
  var bx = dx && Studio.slide(s, p, dx, 0, p.hw, p.hh), by = dy && Studio.slide(s, p, 0, dy, p.hw, p.hh), c;
  // pushing against a corner slides into the opening, so a corridor needs no exact aim
  if (bx && !my && !Studio.solid(s, Math.floor(p.x) + mx, Math.floor(p.y))) { c = Math.floor(p.y) + 0.5 - p.y; Studio.slide(s, p, 0, Math.max(-v * dt, Math.min(v * dt, c)), p.hw, p.hh); }
  if (by && !mx && !Studio.solid(s, Math.floor(p.x), Math.floor(p.y) + my)) { c = Math.floor(p.x) + 0.5 - p.x; Studio.slide(s, p, Math.max(-v * dt, Math.min(v * dt, c)), 0, p.hw, p.hh); }
};
Studio.near = function (s, p, role, r) {
  for (var k = 0; k < s.things.length; k++) { var o = s.things[k]; if (o.on && Studio.game.things[o.t].role === role && Math.abs(o.x - p.x) < r && Math.abs(o.y - p.y) < r) return true; }
  return false;
};

Studio.moveEnemy = function (s, o, d) {
  var dt = Studio.STEP, pace = Studio.levels[s.level].pace || 1, v = d.speed * pace * dt, p = s.p, dx = p.x - o.x, dy = p.y - o.y, far = Math.hypot(dx, dy), side = Studio.game.side, r = 0.35;
  if (d.move === "fly") {                                                      // circles around its place
    o.x = o.x0 + Math.sin(s.t * d.speed * pace + o.y0) * 1.5; o.y = o.y0 + Math.sin(s.t * d.speed * pace * 2 + o.x0) * (side ? 0.5 : 1);
    return;
  }
  var hunt = d.move === "chase" && far < 7;
  if (side) {
    o.vy = Math.min(18, o.vy + Studio.GRAVITY * dt);
    var land = Studio.slide(s, o, 0, o.vy * dt, r, 0.45); if (land) o.vy = 0;
    if (o.y > Studio.levels[s.level].h + 1) { o.on = false; return; }
    if (d.move === "still" || !land) return;
    if (hunt && Math.abs(dx) > 0.2) o.dx = dx > 0 ? 1 : -1;
    var edge = !Studio.solid(s, Math.floor(o.x + o.dx * (r + 0.1)), Math.floor(o.y + 0.6));
    if (edge && hunt) return;
    if (edge || Studio.slide(s, o, o.dx * v, 0, r, 0.45)) o.dx = -o.dx;
    return;
  }
  if (d.move === "still") return;
  if (hunt) {
    if (Math.abs(dx) > 0.05) Studio.slide(s, o, Math.sign(dx) * Math.min(Math.abs(dx), v * Math.abs(dx) / far), 0, r, r);
    if (Math.abs(dy) > 0.05) Studio.slide(s, o, 0, Math.sign(dy) * Math.min(Math.abs(dy), v * Math.abs(dy) / far), r, r);
    return;
  }
  if (Studio.slide(s, o, o.dx * v, o.dy * v, r, r)) {                          // a wall: turn to any open side
    var turn = [[1, 0], [0, 1], [-1, 0], [0, -1]].filter(function (q) { return !Studio.solid(s, Math.floor(o.x) + q[0], Math.floor(o.y) + q[1]); });
    if (turn.length) { turn = turn[Math.floor(Studio.random(s) * turn.length)]; o.dx = turn[0]; o.dy = turn[1]; o.x = Math.floor(o.x) + 0.5; o.y = Math.floor(o.y) + 0.5; }
  }
};

// One step of 1/60 s. input: { left, right, up, down, jump, attack } as booleans.
Studio.step = function (s, input) {
  var g = Studio.game, p = s.p, dt = Studio.STEP, k, i, o, d, dx, dy;
  s.events = [];
  if (s.over) return s;
  s.t += dt; p.safe = Math.max(0, p.safe - dt); p.cool = Math.max(0, p.cool - dt); p.boost = Math.max(0, p.boost - dt);
  Studio.movePlayer(s, input);
  if (input.attack && p.cool === 0 && g.player.attack !== "none") {
    p.cool = 0.4; s.events.push("attack");
    if (g.player.attack === "shoot") { d = Math.hypot(p.fx, g.side ? 0 : p.fy) || 1; s.shots.push({ x: p.x, y: p.y, vx: p.fx / d * 10, vy: g.side ? 0 : p.fy / d * 10, life: 0.9 }); }
    else for (k = 0; k < s.things.length; k++) { o = s.things[k]; if (o.on && g.things[o.t].role === "enemy" && Math.hypot(o.x - p.x - p.fx * 0.6, o.y - p.y - (g.side ? 0 : p.fy * 0.6)) < 1.1) Studio.hit(s, o); }
  }
  for (i = s.shots.length - 1; i >= 0; i--) {
    o = s.shots[i]; o.x += o.vx * dt; o.y += o.vy * dt; o.life -= dt;
    var gone = o.life <= 0 || Studio.solid(s, Math.floor(o.x), Math.floor(o.y));
    for (k = 0; k < s.things.length && !gone; k++) { d = s.things[k]; if (d.on && g.things[d.t].role === "enemy" && Math.hypot(d.x - o.x, d.y - o.y) < 0.55) { Studio.hit(s, d); gone = true; } }
    if (gone) s.shots.splice(i, 1);
  }
  for (k = 0; k < s.things.length && !s.over; k++) {
    o = s.things[k]; if (!o.on) continue;
    d = g.things[o.t];
    if (d.role === "enemy") { Studio.moveEnemy(s, o, d); if (!o.on) continue; }
    dx = Math.abs(o.x - p.x); dy = Math.abs(o.y - p.y);
    if (d.role === "door") {
      if (s.have[d.needs] && dx < 1.05 && dy < 1.15) { o.on = false; delete s.shut[Math.floor(o.y) * Studio.levels[s.level].w + Math.floor(o.x)]; s.events.push("open"); }
      continue;
    }
    if (dx > 0.7 || dy > (g.side ? 0.85 : 0.7)) continue;
    if (d.role === "enemy") {
      if (g.side && p.vy > 1 && p.y < o.y - 0.25) { Studio.hit(s, o); p.vy = -8; }      // landed on it
      else if (dx < 0.6 && dy < 0.7) Studio.hurt(s, d.amount);
    } else if (d.role === "hazard") { if (dx < 0.6 && dy < 0.6) Studio.hurt(s, d.amount); }
    else if (d.role === "collect") { o.on = false; s.events.push("collect"); }
    else if (d.role === "key") { o.on = false; s.have[d.id] = 1; s.events.push("key"); }
    else if (d.role === "heal") { if (p.hp < g.player.health) { p.hp = Math.min(g.player.health, p.hp + d.amount); o.on = false; s.events.push("heal"); } }
    else if (d.role === "boost") { p.boost = d.amount; o.on = false; s.events.push("boost"); }
    else if (d.role === "goal" && g.win.reach === o.t && !Studio.left(s).length) { s.over = 1; s.events.push("won"); }
  }
  if (Studio.extra.step && !s.over) Studio.extra.step(s, input);
  if (!s.over && g.win.reach < 0 && !Studio.left(s).length) { s.over = 1; s.events.push("won"); }
  if (!s.over && g.time && s.t >= g.time) { s.over = -1; s.events.push("lost"); }
  return s;
};
if (typeof module !== "undefined") module.exports = Studio;
