// Automatic player: node runtime/bot.js <folder> [levels, like 1,3]. Prints one JSON line for each level.
// It explores the rules themselves: keeps an archive of distinct situations, returns to them and tries every action from there.
var S = require("./load.js")(process.argv[2]), g = S.game;
var only = process.argv[3] ? process.argv[3].split(",").map(Number) : null;
var ACTIONS = g.side
  ? [{ right: true }, { right: true, jump: true }, { left: true }, { left: true, jump: true }, { jump: true }, {}]
  : [{ right: true }, { down: true }, { left: true }, { up: true }, {}];
if (g.player.attack !== "none") ACTIONS.push({ attack: true });
var HOLD = g.side ? 12 : Math.max(4, Math.round(60 / g.player.speed / 2));
var NODES = 40000, STEPS = 2500000;      // budgets in steps of the rules, not in seconds: the verdict is the same on a slow or busy machine

function random(seed) { var s = { seed: seed | 0 }; return function () { return S.random(s); }; }
// Progress of a state as text: what is taken, opened, defeated. Enemies count only when the win asks for them.
function progress(s) {
  var r = "", w = g.win;
  for (var k = 0; k < s.things.length; k++) { var o = s.things[k], q = g.things[o.t].role; if (q === "collect" ? w.collect.indexOf(o.t) >= 0 : q === "key" || q === "door" || (q === "enemy" && w.defeat.indexOf(o.t) >= 0)) r += o.on ? "0" : "1"; }
  if (w.survive) r += "t" + Math.min(Math.ceil(w.survive), Math.floor(s.t));
  return Object.keys(s.x).length ? r + JSON.stringify(s.x).slice(0, 200) : r;
}
function score(s) { var n = 0, w = g.win; for (var k = 0; k < s.things.length; k++) { var o = s.things[k], q = g.things[o.t].role; if (!o.on && (q === "key" || q === "door" || w.collect.indexOf(o.t) >= 0 || w.defeat.indexOf(o.t) >= 0)) n++; } return n + (w.survive ? Math.min(s.t, w.survive) : 0); }
function pose(s) { var p = s.p; return g.side ? Math.floor(p.x * 2) + "," + Math.floor(p.y * 2) + "," + (p.ground ? 0 : p.vy < 0 ? 1 : 2) : Math.floor(p.x * 2) + "," + Math.floor(p.y * 2); }
function cellOf(s) { return Math.floor(s.p.y) * S.levels[s.level].w + Math.floor(s.p.x); }
function fault(s) { var p = s.p, l = S.levels[s.level]; if (!(isFinite(p.x) && isFinite(p.y) && isFinite(p.hp) && isFinite(p.vx) && isFinite(p.vy))) return "the player's place or health is not a number"; if (p.x < 0 || p.x > l.w || p.y < -60 || p.y > l.h + 3) return "the player left the level"; return ""; }
function where(s) { return [Math.floor(s.p.x), Math.floor(s.p.y)]; }

// Explores from a state. Returns the archive, the winning node and the graph of moves between cells.
function explore(from, budget, most, rnd, wantAll) {
  var arch = new Map(), buckets = new Map(), win = null, moves = new Map(), steps = 0, bad = null, late = false;
  function add(s, parent, a, n) {
    var key = pose(s) + "|" + progress(s), old = arch.get(key);
    if (old) { if (s.p.hp > old.s.p.hp && !old.done) { old.s = s; old.parent = parent; old.a = a; old.n = n; } return key; }
    var q = Math.floor(score(s)), node = { key: key, s: s, parent: parent, a: a, n: n, out: [], done: false };
    arch.set(key, node); if (!buckets.has(q)) buckets.set(q, []); buckets.get(q).push(node);
    return key;
  }
  function next() {      // the most progress first; now and then any other, so that a dead end does not hold the search
    var ks = Array.from(buckets.keys()).sort(function (a, b) { return b - a; });
    if (!ks.length) return null;
    var k = ks[rnd() < 0.8 ? 0 : Math.floor(rnd() * ks.length)], b = buckets.get(k), n = b[0];
    b.head = (b.head || 0); n = b[b.head++];
    if (b.head >= b.length) buckets.delete(k); else if (b.head > 512) { var h = b.splice(0, b.head); b.head = 0; h.length = 0; }
    return n;
  }
  add(from, null, 0, 0);
  while (arch.size < budget && steps < most && !bad && (wantAll || !win)) {
    if (win && !late) { late = true; most = Math.min(most, steps + 800000); }      // after a win, only a look around for dead ends
    var node = next(); if (!node) break;
    node.done = true;
    for (var a = 0; a < ACTIONS.length && !bad; a++) {
      var s = S.copy(node.s), c0 = cellOf(s), n = 0;
      if (g.side) s.p.held = false;
      try { for (; n < HOLD && !s.over; n++) { S.step(s, ACTIONS[a]); var c1 = cellOf(s); if (c1 !== c0) { if (!moves.has(c1)) moves.set(c1, new Set()); moves.get(c1).add(c0); c0 = c1; } } }
      catch (e) { bad = { text: String(e.message), at: ((e.stack || "").match(/(\w[\w\/.]*\.js):(\d+)/) || [""])[0] }; break; }
      steps += n; var f = fault(s); if (f) { bad = { text: f, at: "" }; break; }
      if (s.over > 0) {      // the goal is touched from the next cell, so its own cell may never be entered: that last move counts too
        s.things.forEach(function (o) { var c = Math.floor(o.y) * S.levels[s.level].w + Math.floor(o.x); if (o.t === g.win.reach && c !== c0 && Math.hypot(o.x - s.p.x, o.y - s.p.y) < 2) { if (!moves.has(c)) moves.set(c, new Set()); moves.get(c).add(c0); } });
        node.out.push("win"); if (!win) win = { parent: node, a: a, n: n, s: s };
      }
      else if (!s.over) node.out.push(add(s, node, a, n));
    }
  }
  return { arch: arch, win: win, moves: moves, steps: steps, bad: bad, whole: !buckets.size };
}
// The inputs that led to a node, as pairs [action, steps].
function inputs(n) { var r = []; for (; n && n.n; n = n.parent) r.push([n.a, n.n]); return r.reverse(); }
function replay(level, list) { var s = S.create(level); list.forEach(function (q) { if (g.side) s.p.held = false; for (var i = 0; i < q[1]; i++) S.step(s, ACTIONS[q[0]]); }); return s; }

// Situations from which no known move leads to a win, although every move from them was tried; each one is searched again alone.
function traps(e, rnd) {
  var good = new Set(), back = new Map(), stack = [], open = new Set();
  e.arch.forEach(function (n) { n.out.forEach(function (k) { if (k === "win") { if (!good.has(n.key)) { good.add(n.key); stack.push(n.key); } } else { if (!back.has(k)) back.set(k, []); back.get(k).push(n.key); } }); });
  function flood(set, st) { while (st.length) (back.get(st.pop()) || []).forEach(function (k) { if (!set.has(k)) { set.add(k); st.push(k); } }); }
  flood(good, stack);
  var st = []; e.arch.forEach(function (n) { if (!n.done) { open.add(n.key); st.push(n.key); } }); flood(open, st);
  var found = [], tried = 0;
  e.arch.forEach(function (n) {
    if (found.length >= 3 || tried >= 12 || good.has(n.key) || open.has(n.key) || !n.out.length) return;
    var w = where(n.s); if (found.some(function (f) { return Math.abs(f[0] - w[0]) + Math.abs(f[1] - w[1]) < 4; })) return;
    if (g.side && !n.s.p.ground) return;
    tried++;
    var fresh = S.copy(n.s); fresh.p.hp = g.player.health;
    if (!explore(fresh, 8000, 400000, rnd, false).win) found.push(w);
  });
  return found;
}

// Guide of the simulated players: distance in cells to the nearest thing still needed, over the moves the exploration saw.
function guide(level, moves) {
  var cache = {}, l = S.levels[level];
  return function (s) {
    var shut = Object.keys(s.shut), need = [], keys = [], w = g.win, left = 0;
    s.things.forEach(function (o) {
      if (!o.on) return; var d = g.things[o.t], c = Math.floor(o.y) * l.w + Math.floor(o.x);
      if (w.collect.indexOf(o.t) >= 0) { need.push(c); left++; } else if (w.defeat.indexOf(o.t) >= 0) { need.push(c); left++; } else if (d.role === "key") keys.push(c);
    });
    if (!left && w.reach >= 0) s.things.forEach(function (o) { if (o.t === w.reach) need.push(Math.floor(o.y) * l.w + Math.floor(o.x)); });
    var id = need.join() + "|" + keys.join() + "|" + shut.join() + "|" + Object.keys(s.have).join();
    if (!cache[id]) {
      var closed = {}; shut.forEach(function (c) { if (!s.have[g.things[s.things[s.shut[c] - 1].t].needs]) closed[c] = 1; });
      var field = function (targets) {
        var d = new Map(), q = []; targets.forEach(function (c) { if (!d.has(c)) { d.set(c, 0); q.push(c); } });
        for (var i = 0; i < q.length; i++) (moves.get(q[i]) || []).forEach(function (c) { if (!d.has(c) && !closed[c]) { d.set(c, d.get(q[i]) + 1); q.push(c); } });
        return d;
      };
      cache[id] = { d: field(need), k: field(keys) };
    }
    var c = cellOf(s), f = cache[id], v = f.d.get(c); if (v === undefined) { v = f.k.get(c); v = v === undefined ? 400 : 200 + v; }
    return { left: left, v: v };
  };
}
// One game by a simulated player: slow to react (delay), sometimes wrong (slip), sometimes blind to danger (sees).
function play(level, look, kind, rnd, limit) {
  var s = S.create(level), stuck = 0, bestv = 1e9;
  while (!s.over && s.t < limit) {
    var a = -1, best = 1e9, i;
    if (rnd() < kind.slip || stuck > 12) { a = Math.floor(rnd() * ACTIONS.length); if (stuck > 30) stuck = 0; }
    else {
      var careful = rnd() < kind.sees, far = 2;
      for (i = 0; i < ACTIONS.length; i++) {
        var c = S.copy(s), n; if (g.side) c.p.held = false;
        for (n = 0; n < HOLD * far && !c.over; n++) S.step(c, ACTIONS[i]);
        if (g.side) for (n = 0; n < 40 && !c.over && !c.p.ground; n++) S.step(c, {});
        var q = look(c), v = q.v + q.left * 1000 + rnd() * 0.4 - (c.over > 0 ? 1e6 : 0);
        if (careful) v += (s.p.hp - c.p.hp) * 60 + (c.over < 0 ? 5000 : 0);
        if (v < best) { best = v; a = i; }
      }
    }
    var h = look(s), now = h.left * 1000 + h.v; if (now < bestv) { bestv = now; stuck = 0; } else stuck++;
    if (g.side) s.p.held = false;
    for (i = 0; i < HOLD + kind.delay && !s.over; i++) S.step(s, ACTIONS[a]);
  }
  return s;
}
var KINDS = [{ name: "careful", delay: 0, slip: 0.04, sees: 0.97 }, { name: "average", delay: 2, slip: 0.12, sees: 0.8 }, { name: "careless", delay: 5, slip: 0.25, sees: 0.5 }], GAMES = 12;

function test(l, i) {
  var r = { level: i + 1, won: false, wins: [], times: [] }, rnd = random(g.seed + i * 31), t0 = Date.now();
  try {
    var start = S.create(i), f = fault(start), moved = false;
    ACTIONS.forEach(function (a) { var s = S.create(i), k; for (k = 0; k < 60 && !s.over; k++) S.step(s, a); if (Math.hypot(s.p.x - start.p.x, s.p.y - start.p.y) > 0.4 && !(g.side && Math.abs(s.p.x - start.p.x) < 0.2)) moved = true; });
    r.frozen = !moved;
    if (f) r.fault = { text: f, at: "" };
  } catch (e) { r.fault = { text: String(e.message), at: ((e.stack || "").match(/(\w[\w\/.]*\.js):(\d+)/) || [""])[0] }; }
  if (!r.fault && !r.frozen) {
    var e = explore(S.create(i), NODES, STEPS, rnd, true), try_ = 0;
    while (!e.win && !e.bad && try_++ < 3) { HOLD = Math.max(3, Math.round(HOLD * [0.6, 1.9, 0.5][try_ - 1])); var e2 = explore(S.create(i), NODES, STEPS, rnd, false); if (e2.win || e2.bad) e = e2; }      // another rhythm
    HOLD = g.side ? 12 : Math.max(4, Math.round(60 / g.player.speed / 2));
    if (e.bad) r.fault = e.bad;
    r.states = e.arch.size; r.whole = e.whole; r.steps = e.steps;
    var bestN = null; e.arch.forEach(function (n) { if (!bestN || score(n.s) > score(bestN.s)) bestN = n; });
    if (e.win) {
      var list = inputs(e.win); r.won = replay(i, list).over === 1;
      r.inputs = list; r.seconds = Math.round(e.win.s.t);
      if (!r.won) r.fault = { text: "the same inputs do not give the same game: a rule keeps something outside the state, or uses Math.random or the clock", at: "extra.js" };
      else {
        r.traps = traps(e, rnd);
        var look = guide(i, e.moves), limit = Math.max(40, e.win.s.t * 4 + 20) + (g.win.survive || 0);
        KINDS.forEach(function (k) { var w = 0, t = 0; for (var n = 0; n < GAMES; n++) { var s = play(i, look, k, rnd, limit); if (s.over > 0) { w++; t += s.t; } } r.wins.push(w / GAMES); r.times.push(w ? Math.round(t / w) : 0); });
      }
    } else if (!e.bad) {
      var left = S.left(bestN.s).filter(function (v, q, all) { return all.indexOf(v) === q; });
      r.missing = left.length ? left : [g.win.reach >= 0 ? g.things[g.win.reach].id : "win"]; r.farthest = where(bestN.s);
    }
    var s = S.create(i), t1 = process.hrtime(), n = 0; for (; n < 6000; n++) { if (s.over) s = S.create(i); S.step(s, ACTIONS[(n >> 5) % ACTIONS.length]); }
    var dt = process.hrtime(t1); r.step_us = Math.round((dt[0] * 1e6 + dt[1] / 1e3) / n * 10) / 10;
  }
  r.ms = Date.now() - t0;
  console.log(JSON.stringify(r));
}
var todo = S.levels.map(function (l, i) { return i + 1; }).filter(function (n) { return !only || only.indexOf(n) >= 0; });
if (todo.length === 1) test(S.levels[todo[0] - 1], todo[0] - 1);
else {      // each level in its own process, a few at a time; a whole line is printed at once
  var free = Math.max(1, Math.min(4, require("os").cpus().length - 2));
  var start = function () {
    var n = todo.shift(); if (!n) return;
    require("child_process").execFile(process.execPath, [__filename, process.argv[2], String(n)], { maxBuffer: 1 << 26 }, function (e, out, err) { process.stdout.write(out || String(err)); start(); });
  };
  while (free--) start();
}
