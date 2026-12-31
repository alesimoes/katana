// Cavalgar no jogo do navegador, sem tela: montar, andamentos no ritmo do chao, salto, corte e flecha montado, desmontar; e o cavaleiro preso a sela no que se desenha.
//   node ride.mjs <pasta com js/ e data/rules.json> <cavalo.glb> <pessoa.glb com os movimentos da sela>
import { readFileSync } from "node:fs";
import { pathToFileURL } from "node:url";
import { resolve } from "node:path";
const [dir, H, P] = process.argv.slice(2), root = pathToFileURL(resolve(dir) + "/"), mod = f => import(new URL("js/" + f, root));
const { Game, STEP } = await mod("game.js"), { Actor } = await mod("actor.js"), { readGlb } = await mod("gltf.js"), { dist, qaxis, qmul, qrot, sub, UP } = await mod("math.js");
globalThis.createImageBitmap = async () => ({ width: 4, height: 4, close() { } });
const gl = new Proxy({}, { get: (t, k) => k in t ? t[k] : () => ({}) });
const bytes = f => { const b = readFileSync(f); return b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength); };
const extras = f => { const b = readFileSync(f), n = b.readUInt32LE(12), j = JSON.parse(b.subarray(20, 20 + n)); return j.nodes[j.scenes[j.scene || 0].nodes[0]].extras; };
let ok = 0, bad = 0; const check = (what, good, seen) => { good ? ok++ : bad++; console.log(good ? `ok   ${what}` : `FAIL ${what}  seen: ${JSON.stringify(seen)}`); };
const hx = extras(H), px = extras(P), rules = JSON.parse(readFileSync(new URL("data/rules.json", root), "utf8")), k = hx.horse.height / 1.6;
const clips = Object.fromEntries(Object.entries(hx.motion).map(([n, c]) => [n, c.time])), wheel = (x, z) => [x * k, 0, z * k];
const data = { language: "en", player: "lia", place: "field", places: { field: { name: "Field", spawn: [3, 0, 2] } }, items: {}, missions: [], chapters: [],
	characters: { lia: { name: "Lia", role: "player", model: true, life: true, tall: 1.75 }, foe: { name: "Foe", role: "enemy", model: true, life: true, tall: 1.75, health: 100 } },
	vehicles: { storm: { name: "Storm", model: true, place: "field", pos: [0, 0, 0], yaw: 0, radius: 0.35, low: [-0.31 * k, 0, -1.05 * k], high: [0.31 * k, 1.62 * k, 0.92 * k], wheels: { wheel_lf: wheel(-0.15, -0.52), wheel_rf: wheel(0.15, -0.52), wheel_lr: wheel(-0.15, 0.66), wheel_rr: wheel(0.15, 0.66) }, horse: { ...hx.horse, clips } } } };
const keys = { x: 0, y: 0, down: new Set(), now: new Set(), axis(a) { return a === "back" ? this.y : a === "right" ? this.x : 0; }, held(n) { return this.down.has(n); }, hit(n) { return this.now.has(n); } };
const g = new Game(data, rules, { lia: px, foe: px }, null, keys, 5); let wall = null;
g.ground = { low: 0, cars: [], floor: (x, z, h, l) => h >= 0 && l <= 0 ? 0 : null, push(p, r, a, b) { if (!wall || p[1] + a > wall.high || Math.abs(p[2] - wall.z) > r) return false; p[2] = wall.z + (p[2] > wall.z ? r : -r); return true; }, blocked: () => false,
	ray(a, b) { if (a[1] > 0 && b[1] <= 0) { const t = a[1] / (a[1] - b[1]); return { t, p: [a[0] + (b[0] - a[0]) * t, 0, a[2] + (b[2] - a[2]) * t] }; } return null; } };
const { Horse } = await mod("horse.js"); g.canAct = () => true; g.place = "field"; g.state = "play"; const horse = new Horse(g, "storm", data.vehicles.storm, { pos: [0, 0, 0], yaw: 0 }), p = g.player; g.cars.set("storm", horse); p.pos = [2.2, 0, 1.4];
const view = { gl: { gl, things: [], bones: () => ({}), fill() { } }, near: () => true, model: async () => null, swaying: 9, weather: "clear" };
const hg = await readGlb(bytes(H), gl), pg = await readGlb(bytes(P), gl), ha = new Actor(view, hg, horse), pa = new Actor(view, pg, p);
const node = (G, n) => G.nodes.findIndex(x => x.name === n), at = (a, i, off = [0, 0, 0]) => { const m = a.mover, h = m.horse ? m : m.car, turn = qaxis(UP, m.yaw + Math.PI), R = h && h.phase !== "walk" ? qmul(turn, h.tilt) : turn, q = qrot(R, [0, 1, 2].map(c => a.gp[i][c] + qrot(a.gq[i], off)[c])); return [m.pos[0] + q[0], m.pos[1] + q[1], m.pos[2] + q[2]]; };
const B = px.life.bones, seat = hx.horse.seat, sad = node(hg, hx.horse.saddle_bone), rest = hg.nodes, up0 = i => { let q = [0, 0, 0]; for (; i >= 0; i = rest[i].up) q = q.map((c, e) => c + rest[i].t[e]); return q; }, soff = sub(seat, up0(sad));
let far = 0, low = 9, foot = 0; const st = [node(hg, "stirrup_L"), node(hg, "stirrup_R")], so = st.map((i, e) => sub(hx.horse.stirrups[e], up0(i)));
function step(t = STEP) {
	const n = Math.max(1, Math.round(t / STEP)); for (let i = 0; i < n; i++) {
		g.time += STEP; for (const l of [...g.later]) if (g.time >= l[0]) { g.later = g.later.filter(x => x !== l); l[1](); }
		horse.step(STEP); p.step(STEP); for (const f of g.foes) f.walk([0, 0, 0], 0, STEP); g.shots = g.shots.filter(s => s.step(g, STEP)); keys.now.clear(); ha.update(STEP); pa.update(STEP);
		if (horse.ridden && ha.blend >= 1 && pa.blend >= 1) { const hip = at(pa, pa.at.hips), d = dist(hip, at(ha, sad, soff)); far = Math.max(far, d); low = Math.min(low, d); for (let e = 0; e < 2; e++) foot = Math.max(foot, dist(at(pa, pa.at[e ? "foot_r" : "foot_l"]), at(ha, st[e], so[e]))); }
	}
}
const speed = () => +horse.speed.toFixed(2);
g.prompt = g.findPrompt(); check("the prompt offers to ride", g.prompt && g.prompt.text === "[E] Ride Storm", g.prompt && g.prompt.text); g.use();
let t = 0; while (!horse.ridden && t < 12) { step(); t += STEP; } check(`mounted from the far side in ${t.toFixed(1)} s`, horse.ridden && t > 2.7 && t < 9, t);
step(1); check("sits still", horse.clip === "idle" && speed() === 0, [horse.clip, speed()]);
for (const [name, y, run, secs, want] of [["trot", 1, false, 4, 3.7], ["gallop", 1, true, 6, 11]]) { keys.y = y; run ? keys.down.add("run") : keys.down.delete("run"); step(secs); check(`${name} at ${speed()} m/s`, horse.clip === name && Math.abs(speed() - want * Math.sqrt(1)) < want * 0.1, [horse.clip, speed()]); check(`the rider plays ride_${name} at the same instant`, pa.now.startsWith("ride_" + name) && Math.abs(pa.t - horse.t) < 1e-6, [pa.now, pa.t, horse.t]); }
const seen = new Set(); keys.down.delete("run"); keys.y = 0; for (let i = 0; i < 400; i++) { step(); seen.add(horse.clip); } check("slows down through every gait", ["canter", "trot", "walk", "idle"].every(x => seen.has(x)), [...seen]);
keys.x = 1; const y0 = horse.yaw; keys.y = 1; step(2); check("left turns left", horse.yaw - y0 > 0.8, horse.yaw - y0); keys.x = 0;
horse.yaw = 0; horse.pos = [0, 0, 0]; horse.speed = 5; wall = { z: -9, high: 0.95 }; keys.down.add("run"); while (horse.pos[2] > -7.2 && t++ < 1e4) step(); keys.now.add("jump"); step(1.6); check("jumps a 0.95 m wall", horse.pos[2] < -10, horse.pos); keys.down.delete("run");
horse.pos = [0, 0, 0]; horse.yaw = 0; step(4); check("without the jump the wall stops it", horse.pos[2] > -9 && speed() < 0.5, [horse.pos, speed()]); wall = null; keys.y = 0; step(2);
keys.y = -1; step(2); check("steps back", horse.clip === "back" && speed() < -0.5, [horse.clip, speed()]); keys.y = 0; step(1);
const { Mover } = await mod("people.js"); const enemy = (x, z) => { const f = new Mover(g, "foe", data.characters.foe, [x, 0, z]); f.health = 100; f.wound = d => { f.health -= d; }; f.life.side = "foe"; g.foes = [f]; return f; };
if (px.life.weapons.some(w => w.name === "sword")) for (const [side, x] of [["right", 1.25], ["left", -1.05]]) { horse.pos = [0, 0, 0]; horse.yaw = 0; p.cam.yaw = 0; step(0.1); if (!p.life.held || p.life.held.name !== "sword") { p.life.equip("sword"); step(2.5); } const f = enemy(x, -0.7); keys.now.add("attack"); step(); const act = p.life.act; step(1.2); check(`the sword reaches a person on foot on the ${side}`, act === "ride_sword_" + side && f.health < 100, [act, f.health, p.life.heldName, p.life.state]); f.remove(); g.foes = []; }
if (px.life.weapons.some(w => w.name === "bow")) { for (let i = 0; i < 4 && p.life.heldName !== "bow"; i++) { p.life.equip("bow"); step(2.5); } const f = enemy(-4, -7); p.cam.yaw = 0.52; keys.down.add("block"); keys.y = 1; step(3.5); check("aims at the trot, the legs ride", p.life.ready && pa.now.startsWith("ride_trot"), [p.life.state, p.life.act, pa.now]); keys.now.add("attack"); keys.down.add("attack"); step(0.1); keys.down.delete("attack"); check("the arrow leaves", g.shots.length === 1, [g.shots.length, p.life.act]); keys.down.delete("block"); keys.y = 0; step(2); f.remove(); g.foes = []; }
check(`hips stay on the saddle: ${(low * 1000).toFixed(0)} to ${(far * 1000).toFixed(0)} mm from the seat point`, far < 0.26, far); check(`feet stay on the stirrups: at most ${(foot * 1000).toFixed(0)} mm from ankle to tread`, foot < 0.20, foot);
step(3); g.prompt = g.findPrompt(); check("the prompt offers to dismount", g.prompt && g.prompt.do === "out", [g.prompt, speed()]); g.use(); step(3.2); check("on foot, at the left of the horse", !p.car && !horse.rider && dist(p.pos, horse.pos) < 1.1 && horse.local(p.pos)[0] < 0, [p.pos, horse.pos]); check("the weapons are back", Object.keys(p.life.arms).length === px.life.weapons.length, Object.keys(p.life.arms));
console.log(`${ok} of ${ok + bad}`); process.exit(bad ? 1 : 0);
