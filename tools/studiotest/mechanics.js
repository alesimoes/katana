// Testes de cada mecanica (data/studio/game/js), sem jogo pronto. Uso: node tools/studiotest/mechanics.js
//   damage <semente> <n>: imprime os danos, para gameplay.sh comparar com src/studio/game/sim.c
//   trace <pasta do jogo> <semente> <passos>: imprime o resumo do estado a cada 60 passos, para comparar com a versao de Godot
const assert = require("assert"), path = require("path");
const mods = ["core", "control", "combat", "items", "economy", "progress", "puzzle", "story", "save", "camera", "nav", "ai", "sense", "crowd", "brain", "world", "net"];
const [cmd, a, b, c] = process.argv.slice(2);
const mash = (seed, n) => { const s = { rng: seed }, out = []; let m = 0; for (let i = 0; i < n; i++) { if (i % 12 === 0) m = Mech.random(s) & 255 & (Mech.random(s) | 32); if (Mech.int(s, 240) === 0) m |= 256; out.push(m); } return out; };
if (cmd === "trace") {
  const Game = require(path.resolve(a, "load.js")), n = parseInt(c, 10), w = Mech.world.create(Game.world, parseInt(b, 10), 2, 0), keys = mash(parseInt(b, 10), n);
  for (let i = 0; i < n; i++) { Mech.world.step(w, [keys[i], keys[i] >> 1], Game.world); if (i % 60 === 59) console.log("trace " + (i + 1) + " " + Mech.hash(w)); }
  process.exit(0);
}
mods.forEach(m => require("../../data/studio/game/js/" + m + ".js"));
if (cmd === "damage") {
  const s = { rng: parseInt(a, 10) >>> 0 };
  for (let i = 0; i < parseInt(b, 10); i++) console.log(Mech.combat.damage(s, 5 + i % 40, i % 70, { power: 60 + i % 90, vary: i % 30, crit: i % 50, critBy: 150 + i % 100 }, i % 9 * 10)[0]);
  process.exit(0);
}
const M = Mech, S = M.CELL, level = (rows, side) => ({ w: rows[0].length, h: rows.length, rows, side: !!side, door: {}, avoid: {}, risky: 0, things: [], start: [1, 1] });
const run = (n, f) => { for (let i = 0; i < n; i++) f(i); };
const SIDE = { speed: 819, accel: 137, friction: 159, turn: 102, gravity: 101, fall: 2458, jump: 2300, cut: 45, coyote: 6, buffer: 6, airJumps: 0, wallJump: 0, dash: 0, dashFor: 9, dashWait: 48 };
const body = (c, r) => { const x = M.control.body(c * S + 4096, 0, 5120, 7168); x.y = (r + 1) * S - x.h; return x; };
const people = (n, seed) => { const s = { rng: seed }; return Array.from({ length: n }, () => ({ x: 4 * S + M.int(s, 4 * S), y: 4 * S + M.int(s, 4 * S), w: 4096, h: 4096 })); };
const def = { slots: 3, items: { potion: { name: "p", kind: "use", stack: 5, heal: 10, cure: 0, price: 10, mod: {} }, wood: { name: "w", kind: "material", stack: 5, price: 3, mod: {} }, bow: { name: "b", kind: "weapon", stack: 1, price: 30, mod: { atk: 5, "atk%": 50 } } },
  recipes: { bow: { from: { wood: 3 }, item: "bow", n: 1 } }, shops: { s: { stock: { potion: 4 }, markup: 100, payout: 90, swing: 20, restock: 10 } }, base: { hp: 20, atk: 10 }, grow: { hp: 5 }, xp: [10, 30],
  skills: { a: { cost: 1, level: 2, needs: [], mod: { atk: 1 } }, b: { cost: 1, level: 2, needs: ["a"], mod: {} } }, effects: { burn: { damage: 2, every: 10, time: 30, speed: 50, stun: 0 } } };
const hero = () => { const p = { bag: [], wear: {}, skills: {}, level: 1, xp: 0, points: 0, money: 50, hp: 20 }; p.stats = M.progress.stats(p, def); return p; };

const tests = {
  "a held jump goes higher than a tap, and both land"() {
    const lv = level(Array(12).fill(".".repeat(20)).concat(["#".repeat(20)]), 1), top = hold => { const x = body(5, 11); let y = x.y; M.control.side(x, 0, SIDE, lv, {}); run(90, i => { M.control.side(x, i < hold ? 16 : 0, SIDE, lv, {}); y = Math.min(y, x.y); }); assert.strictEqual(x.ground, 1); return y; };
    assert.ok(top(40) < top(3) - S);
  },
  "a jump just after the ledge (coyote) and just before landing (buffer) works"() {
    const lv = level(Array(12).fill(".".repeat(20)).concat(["#####" + ".".repeat(15)]), 1), x = body(3, 11); let left = -1;
    for (let i = 0; i < 90 && left < 4; i++) { M.control.side(x, 2, SIDE, lv, {}); if (!x.ground) left++; }
    M.control.side(x, 18, SIDE, lv, {}); assert.ok(x.vy < 0, "coyote");
    const f = level(Array(12).fill(".".repeat(20)).concat(["#".repeat(20)]), 1), z = body(5, 9); let up = false; z.coyote = 0;
    for (let i = 0; i < 90 && !up; i++) { const near = z.y + z.h > 12 * S - 4 * Math.max(1, z.vy); M.control.side(z, near && z.vy > 0 ? 16 : 0, SIDE, f, {}); up = z.vy < 0; }
    assert.ok(up, "buffer");
  },
  "fast bodies never enter a wall"() {
    const lv = level(["##########", "#........#", "#...##...#", "#........#", "##########"]), s = { rng: 3 }, x = M.control.body(2 * S, 2 * S, 5000, 5000);
    run(5000, () => { x.vx = M.int(s, 40000) - 20000; x.vy = M.int(s, 40000) - 20000; M.control.move(x, lv, {}, 0); assert.ok(!M.control.hits(lv, {}, x.x, x.y, x.w, x.h)); });
  },
  "poison hurts on time and ends"() { const t = { hp: 50, fx_: { burn: 30 } }; run(40, () => M.combat.effects({}, t, def)); assert.strictEqual(t.hp, 44); assert.deepStrictEqual(t.fx_, {}); assert.strictEqual(t.pace, 100); },
  "the bag stacks, refuses what does not fit, and crafts all or nothing"() {
    const p = hero(); assert.strictEqual(M.items.add(p.bag, def, "wood", 17), 2); assert.strictEqual(M.items.count(p.bag, "wood"), 15);
    assert.ok(!M.items.craft(Object.assign(hero(), { bag: [{ id: "wood", n: 2 }] }), def, "bow")); assert.ok(M.items.take(p.bag, "wood", 5)); assert.ok(M.items.craft(p, def, "bow")); assert.strictEqual(M.items.count(p.bag, "wood"), 7);
    M.items.use(p, def, "bow"); assert.strictEqual(p.stats.atk, 22); M.items.take(p.bag, "bow", 1); M.items.dropWorn(p, def); assert.strictEqual(p.stats.atk, 10);
  },
  "buying and selling in a circle never makes money"() {
    const s = { rng: 5 }, w = { stock: M.economy.open(def), tick: 0 }, p = hero(); let worth = p.money; p.money = 500; worth = 500;
    run(3000, () => { if (M.int(s, 2)) M.economy.buy(w, p, def, "s", "potion"); else M.economy.sell(w, p, def, "s", "potion"); if (M.items.count(p.bag, "potion") === 0) { assert.ok(p.money <= worth); worth = p.money; } });
  },
  "levels and the skill tree"() { const p = hero(); assert.strictEqual(M.progress.gain(p, def, 35), 2); assert.strictEqual(p.stats.hp, 30); assert.ok(!M.progress.learn(p, def, "b")); assert.ok(M.progress.learn(p, def, "a") && M.progress.learn(p, def, "b") && !M.progress.learn(p, def, "a")); },
  "A* finds the shortest way, and the flow field agrees"() {
    const s = { rng: 9 };
    run(60, () => {
      const rows = Array.from({ length: 14 }, (_, y) => Array.from({ length: 18 }, (_, x) => y % 13 === 0 || x % 17 === 0 || M.int(s, 100) < 30 ? "#" : ".").join("")), lv = level(rows), free = []; rows.forEach((r, y) => [...r].forEach((q, x) => { if (q === ".") free.push(y * 18 + x); }));
      const from = free[M.int(s, free.length)], to = free[M.int(s, free.length)], way = M.nav.path(lv, {}, from, to, 1e6), dist = M.nav.flow(lv, {}, to); let cost = 0, at = from;
      way.forEach(i => { const n = M.nav.steps(lv, {}, at % 18, M.div(at, 18)).find(q => q[0] === i); assert.ok(n, "a step that is not allowed"); cost += n[1]; at = i; });
      if (from !== to) assert.strictEqual(way.length ? cost : -1, dist[from]);
    });
  },
  "the mesh covers every free cell once, and its way is free and not longer than the grid"() {
    const s = { rng: 4 }; let found = 0;
    run(60, () => {
      const rows = Array.from({ length: 14 }, (_, y) => Array.from({ length: 18 }, (_, x) => y % 13 === 0 || x % 17 === 0 || M.int(s, 100) < 18 ? "#" : ".").join("")), lv = level(rows), m = M.nav.mesh(lv, {}); let area = 0, free = [];
      rows.forEach((r, y) => [...r].forEach((q, x) => { if (q === ".") free.push(y * 18 + x); })); m.rects.forEach(r => { area += r[2] * r[3]; }); assert.strictEqual(area, free.length);
      const f = free[M.int(s, free.length)], t = free[M.int(s, free.length)], p = [(f % 18) * S + 4096, M.div(f, 18) * S + 4096], q = [(t % 18) * S + 4096, M.div(t, 18) * S + 4096], way = M.nav.route(lv, {}, m, p[0], p[1], q[0], q[1], 1024), grid = M.nav.flow(lv, {}, t)[f];
      let at = p, len = 0; way.forEach(z => { assert.ok(M.nav.wide(lv, {}, at[0], at[1], z[0], z[1], 1024), "the way scrapes a wall"); len += M.len(z[0] - at[0], z[1] - at[1]); at = z; });
      if (grid > 0 && way.length) { found++; assert.ok(len <= grid * S / 10 * 1.35, "far longer than the grid"); assert.deepStrictEqual(at, q); }
    });
    assert.ok(found > 30);
  },
  "sight stops at walls and at the edge of the cone"() {
    const lv = level(["#########", "#...#...#", "#.......#", "#########"]), e = Object.assign(M.control.body(1.5 * S, 1.5 * S, 4096, 4096), { hp: 1 }), t = Object.assign(M.control.body(6.5 * S, 1.5 * S, 4096, 4096), { hp: 1 }), s = { sight: 8 * S, near: S, fov: 120 };
    assert.ok(!M.sense.sees(lv, {}, e, t, s)); e.y += S; t.y += S; assert.ok(M.sense.sees(lv, {}, e, t, s)); e.fx = -256; assert.ok(!M.sense.sees(lv, {}, e, t, s)); s.fov = 360; assert.ok(M.sense.sees(lv, {}, e, t, s));
  },
  "GOAP finds the cheapest plan"() {
    const A = { walk: { cost: 5, needs: {}, makes: { at: 1 } }, ride: { cost: 1, needs: { horse: 1 }, makes: { at: 1 } }, call: { cost: 2, needs: {}, makes: { horse: 1 } }, hit: { cost: 1, needs: { at: 1 }, makes: { won: 1 } } };
    assert.deepStrictEqual(M.ai.plan(A, {}, { won: 1 }, 100), ["call", "ride", "hit"]); assert.strictEqual(M.ai.plan(A, {}, { gold: 1 }, 100), null);
  },
  "the behavior tree resumes, interrupts and cools down"() {
    const log = [], m = {}; let danger = false; const T = ["sel", ["seq", "danger?", "flee"], ["seq", ["cool", 5, "shout"], ["wait", 3], "walk"]], act = n => { log.push(n); return n === "flee" ? 2 : 1; }, ask = () => danger;
    run(6, i => M.ai.tree(T, m, i, ask, act)); danger = true; M.ai.tree(T, m, 6, ask, act); assert.deepStrictEqual(log, ["shout", "walk", "shout", "flee"].filter((x, i) => log[i] === x)); assert.strictEqual(log[log.length - 1], "flee"); assert.strictEqual(log[0], "shout"); assert.deepStrictEqual(Object.keys(m.run), ["r.1"]);
  },
  "utility changes its mind only when it is worth it"() {
    const m = {}; let hp = 60; const U = [{ do: "fight", base: 100, of: [["hp", "up"]] }, { do: "flee", base: 100, of: [["hp", "down"]] }], go = () => M.ai.utility(U, m, () => hp, () => 1);
    assert.strictEqual(go(), 0); hp = 48; assert.strictEqual(go(), 0); hp = 40; assert.strictEqual(go(), 1); hp = 52; assert.strictEqual(go(), 1);
  },
  "a crowd spreads instead of piling up"() {
    const list = people(40, 6), overlaps = () => { let n = 0; list.forEach((p, i) => list.forEach((q, k) => { if (k > i && M.len(p.x - q.x, p.y - q.y) < 3000) n++; })); return n; }, before = overlaps();
    run(300, () => { const b = M.crowd.buckets(list), v = list.map((_, i) => M.crowd.steer(list, b, i, 0, 0)); list.forEach((p, i) => { p.x += M.div(v[i][0] * 300, 256); p.y += M.div(v[i][1] * 300, 256); }); });
    assert.ok(before > 5 && overlaps() === 0, before + " -> " + overlaps());
  },
  "the puzzle undoes every move"() {
    const lv = level(["######", "#....#", "#....#", "######"]); lv.things = [{ role: "block", x: 2, y: 1 }, { role: "target", x: 4, y: 1 }]; const z = M.puzzle.create(lv), first = M.text(z);
    M.puzzle.move(z, lv, 0); M.puzzle.move(z, lv, 0); assert.ok(M.puzzle.done(z)); assert.strictEqual(M.puzzle.move(z, lv, 0), ""); M.puzzle.back(z); M.puzzle.back(z); assert.strictEqual(M.text(z), first);
  },
  "the camera stays inside the level and settles on the player"() {
    const cam = M.camera.create(), k = { deadX: 10, deadY: 10, ahead: 0, smooth: 12, shake: 10 }; run(300, i => { M.camera.hit(cam, 0.2); M.camera.step(cam, i * 5, 200, 1, [640, 400], [1000, 400], k); assert.ok(cam.x >= 0 && cam.x <= 360 && cam.y === 0); }); assert.ok(cam.x === 360);
  }
};
let failed = 0;
for (const name in tests) { try { tests[name](); } catch (e) { failed++; console.log("FAIL " + name + ": " + e.message.split("\n").slice(0, 4).join(" | ")); } }
console.log(Object.keys(tests).length - failed + " mechanics tests passed, " + failed + " failed");
process.exit(failed ? 1 : 0);
