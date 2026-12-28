// Testes das regras: node tests.js
const assert = require("assert");
const Game = require("./load.js");
const Mech = globalThis.Mech, W = Game.world;

const whole = (v, at) => {                                          // so inteiros no estado: fracao ou NaN quebraria a rede e a gravacao
  if (typeof v === "number") assert.ok(Number.isSafeInteger(v) && !Object.is(v, -0), "not a whole number at " + at + ": " + v);
  else if (v && typeof v === "object") for (const k in v) whole(v[k], at + "." + k);
};
const mash = (seed, n) => { const s = { rng: seed }, out = []; let m = 0; for (let i = 0; i < n; i++) { if (i % 12 === 0) m = Mech.random(s) & 255 & (Mech.random(s) | 32); if (Mech.int(s, 240) === 0) m |= 256; out.push(m); } return out; };
const play = (w, keys) => { keys.forEach(m => Mech.world.step(w, w.players.map((p, i) => i ? (m >> 1) & 511 : m), W)); return w; };

const tests = {
  "every level can be finished (the recorded proof wins)"() {
    Mech.LEVELS.forEach((level, i) => {
      if (level.proof.length === 0) return;
      const one = Mech.world.load(Mech.RULES, [level]), w = Mech.world.create(one, 1, 1, 1);
      let steps = 0;
      level.proof.forEach(run => { for (let k = 0; k < run[1] && !w.won; k++, steps++) Mech.world.step(w, [run[0]], one); });
      assert.ok(w.won, "level " + (i + 1) + " was not finished after " + steps + " steps");
    });
  },
  "the same seed and keys give the same game"() { const k = mash(5, 1500); assert.strictEqual(Mech.hash(play(Game.create(7), k)), Mech.hash(play(Game.create(7), k))); },
  "random keys never break the state"() { for (let s = 1; s <= 4; s++) { const w = play(Game.create(s, 2), mash(s, 1200)); whole(w, "state"); w.players.forEach(p => assert.ok(p.hp >= 0 && p.hp <= p.stats.hp && p.money >= 0)); } },
  "a saved game continues the same, and a damaged one is refused"() {
    const store = Mech.save.memory(), k = mash(9, 900), w = play(Game.create(3), k);
    assert.ok(Mech.save.write(store, "a", w, Mech.RULES));
    const r = Mech.save.read(store, "a", Mech.RULES);
    assert.strictEqual(Mech.hash(play(r.state, k)), Mech.hash(play(w, k)));
    store.set("a", store.get("a").replace("tick", "tock"));
    assert.strictEqual(Mech.save.read(store, "a", Mech.RULES).error, "damaged");
  },
  "two players over a bad network see the same game"() {
    if (Mech.RULES.view === "grid") return;
    const net = { rng: 11 }, s = [0, 1].map(me => Mech.net.create(W, 4, 2, me, 2, 10)), keys = [mash(21, 900), mash(22, 900)], wire = [];
    for (let t = 0; t < 900; t++) {
      for (let i = wire.length - 1; i >= 0; i--) if (wire[i][0] <= t) { Mech.net.receive(s[wire[i][1]], JSON.parse(wire[i][2])); wire.splice(i, 1); }
      s.forEach((x, i) => { const r = Mech.net.advance(x, keys[i][x.frame] || 0); if (Mech.int(net, 100) >= 10) wire.push([t + 3 + Mech.int(net, 4), 1 - i, JSON.stringify(r.send)]); });
    }
    assert.ok(s[0].back > 0, "the test never had to go back");
    assert.deepStrictEqual([s[0].desync, s[1].desync], [-1, -1]);
    assert.ok(s[0].sum[0] >= 600 && s[1].sum[0] >= 600, "the players advanced only to " + s[0].sum[0]);
  }
};

let failed = 0;
for (const name of Object.keys(tests)) {
  try { tests[name](); } catch (e) { failed++; console.log("FAIL " + name + ": " + e.message); }
}
console.log(Object.keys(tests).length - failed + " passed, " + failed + " failed");
process.exit(failed ? 1 : 0);
