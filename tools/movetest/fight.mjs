// As regras da luta no navegador, as mesmas provas de fight.gd (Godot) e fight.cpp (Unreal), num chao vazio e sem tela.
//   node fight.mjs <pasta do jogo web> <quem bate> <quem apanha> [<quem atira com arco> <com besta>]
import { readFileSync } from "node:fs";
import { pathToFileURL } from "node:url";
import { resolve } from "node:path";

const [dir, A, B, C, D] = process.argv.slice(2), root = pathToFileURL(resolve(dir) + "/");
const { Mover } = await import(new URL("js/people.js", root));
const { Dice, dist, norm, sub } = await import(new URL("js/math.js", root));
const STEP = 1 / 60, PUNCH = "overhand", json = p => JSON.parse(readFileSync(new URL(p, root), "utf8"));
const rules = json("data/rules.json"), motion = {};
for (const id of new Set([A, B, C, D].filter(Boolean))) motion[id] = json(`data/motion/${id}.json`);
let world, ok = 0, bad = 0;
const check = (what, good, seen) => { good ? ok++ : bad++; console.log(good ? "ok   " + what : `FAIL ${what}  seen: ${JSON.stringify(seen)}`); };

function empty() {      // um chao plano, com uma parede opcional
	world = {
		rules, motion, dice: new Dice(3), people: [], shots: [], later: [], time: 0, all: [], cars: new Map(), wall: null, struck() { },
		ground: { low: 0, floor: (x, z, h, l) => h >= 0 && l <= 0 ? 0 : null, push: () => false, ray: (a, b) => world.ray(a, b) },
		bodies() { return this.all; }, after(s, f) { this.later.push([this.time + s, f]); },
		ray(a, b) {
			if (a[1] > 0 && b[1] <= 0) { const t = a[1] / (a[1] - b[1]); return { t, p: [a[0] + (b[0] - a[0]) * t, 0, a[2] + (b[2] - a[2]) * t] }; }
			if (this.wall !== null && (a[2] - this.wall) * (b[2] - this.wall) < 0) { const t = (a[2] - this.wall) / (a[2] - b[2]); return { t, p: [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, this.wall] }; }
			return null;
		},
	};
}
class Fighter extends Mover {
	constructor(id, at, yaw, side) { super(world, id, { tall: motion[id].life.who.tall }, at); this.yaw = yaw; this.health = 100; this.want = [0, 0, 0]; this.pace = 0; this.life.side = side; world.all.push(this); }
	wound(x) { this.health -= x; if (this.health <= 0 && !this.down) { this.down = true; this.life.die(); } }
}
function step() { world.time += STEP; for (const l of [...world.later]) if (world.time >= l[0]) { world.later = world.later.filter(x => x !== l); l[1](); } for (const f of world.all) f.walk(f.want, f.pace, STEP); world.shots = world.shots.filter(s => s.step(STEP, world)); }
const wait = t => { for (let i = 0; i < Math.ceil(t / STEP); i++) step(); };
function pair(a, b, gap) { empty(); const r = [new Fighter(a, [0, 0, 0], 0, "player"), new Fighter(b, [0, 0, -gap], Math.PI, "foe")]; wait(0.2); return r; }
function swing(p, clip, foe = null) { p.life.foe = foe; p.life.state = "free"; p.life.stamina = 100; p.life.swing(clip); wait(p.life.clips[clip].time + 0.1); }

function hands(a, b) {
	const clips = motion[a].motion;
	const near = c => { const h = clips[c].hit, m = clips[c].travel ? clips[c].travel.at(-1)[1] : 0; return [Math.max(0.62, h.reach * 0.9 + Math.max(0, m) * 0.5), h.reach + Math.abs(m) + 1.2]; };
	for (const c in clips) {      // cada golpe acerta quem esta ao alcance e nao acerta quem esta longe
		if (!clips[c].hit || c === "attack" || clips[c].hit.part === "weapon") continue;
		const [n, f] = near(c);
		let r = pair(a, b, n); swing(r[0], c); check(`${c} hits at its reach`, r[1].health < 100, r[1].health);
		r = pair(a, b, f); swing(r[0], c); check(`${c} misses from far`, r[1].health === 100, r[1].health);
	}
	let r = pair(a, b, 0.7); swing(r[0], PUNCH);
	const open = 100 - r[1].health;
	r = pair(a, b, 0.7); r[1].life.block(true); wait(0.4); swing(r[0], PUNCH);
	const shut = 100 - r[1].health;
	check("a block takes most of a punch", shut < open * 0.5 && open > 0, [open, shut]);
	r = pair(a, b, 0.7); r[1].yaw = 0; r[1].life.block(true); wait(0.4); swing(r[0], PUNCH);
	check("a block does not cover the back", 100 - r[1].health > shut + 1, 100 - r[1].health);
	r = pair(a, b, 0.7); r[0].life.swing(PUNCH); wait(clips[PUNCH].hit.at[0] - 0.08); r[1].life.block(true); wait(0.2);
	check("a block at the last moment turns the blow", r[1].health === 100 && r[0].life.state === "stun", [r[1].health, r[0].life.state]);
	r = pair(a, b, 1);
	if (r[1].life.clips.cocorinha) { r[1].life.start("cocorinha", "stun"); r[1].life.span = 99; r[1].life.t = 50;
	swing(r[0], "cross"); check("a punch at the head passes over who is down on his heels", r[1].health === 100, r[1].health); }
	if (clips.sweep) {
		r = pair(a, b, 0.75); swing(r[0], "sweep"); check("a sweep takes him down", r[1].life.state === "down" || r[1].life.act === "get_up", [r[1].life.state, r[1].life.act]);
		wait(4); check("he gets up", r[1].life.state === "free", r[1].life.state);
	}
	r = pair(a, b, 0.8); r[0].life.swing(PUNCH); wait(clips[PUNCH].hit.at[0] - 0.12); r[1].life.dodge([0, 0, -1]); wait(0.5);
	check("a dodge in time", r[1].health === 100, r[1].health);
	r = pair(a, b, 0.8);
	const said = []; r[0].life.said = w => said.push(w);
	for (let i = 0; i < 90; i++) { if (i % 8 === 0) r[0].life.attack(false, r[1]); step(); }
	check("a combo: more than one blow without waiting", said.filter(w => w === "attack").length >= 2, said);
	check("blows tire", r[0].life.stamina < 100, r[0].life.stamina);
	r = pair(a, b, 0.8); r[1].life.side = "player"; swing(r[0], PUNCH); check("the same side is not hurt", r[1].health === 100, r[1].health);
	for (const w of motion[a].life.weapons) for (const c of w.attacks) {      // cada golpe de cada arma, com ela na mao
		r = pair(a, b, 0.62); r[0].life.equip(w.name); wait(2); r[1].pos = [0, 0, -near(c)[0]]; wait(0.1); swing(r[0], c, r[1]);
		check(`${w.name}, ${c}`, r[0].life.heldName === w.name && r[1].health < 100, [r[0].life.heldName, r[1].health]);
	}
	if (r[0].life.arms.knife) {
		r = pair(a, b, 6); r[0].life.equip("knife"); wait(2); r[0].life.foe = r[1]; r[0].life.throw(); wait(2);
		check("a thrown knife hits and leaves the hand", r[1].health < 100 && !r[0].life.held, [r[1].health, r[0].life.heldName]);
	}
	r = pair(a, b, 3); for (const x of r) x.life.order = [];
	for (let i = 0; i < 60 * 40; i++) {      // os dois lutam sozinhos, de maos vazias, ate um cair
		if (!r[0].down && !r[1].down) for (const k of [0, 1]) { const d = sub(r[1 - k].pos, r[k].pos); [r[k].want, r[k].pace] = r[k].life.fight(r[1 - k], dist(r[0].pos, r[1].pos), 4, STEP, norm(d)); }
		step();
	}
	check("left alone, two people fight until one falls", r[0].down || r[1].down, [r[0].health, r[1].health]);
	r = pair(a, b, 0.8); r[1].wound(500); wait(3); check("he falls and stays", r[1].life.state === "dead" && r[1].life.shape()[2][1] < 0.6, [r[1].life.state, r[1].life.shape()]);
}
function shots(a, b, name) {
	const bolt = name === "crossbow", ready = (s, at, most) => { let t = 0; while (!s.ready && t < most) { s.aim(true, at); t += STEP; step(); } return t; };
	for (const far of [6, 18, 35]) {
		const r = pair(a, b, far), s = r[0].life, at = [0, 1.1, -far];
		s.equip(name); wait(2); ready(s, at, 10); s.shoot(); wait(0.2 + far / 20);
		check(`${name} hits at ${far} m`, r[1].health < 100, r[1].health);
		if (far > 7) continue;
		check(`${name} is empty after the shot`, !s.loaded && !s.ready, s.state);
		const t = ready(s, at, 12); check(`${name} is ready again after the time of the hands`, t < 12 && t > (bolt ? 2 : 0.5), t);
	}
	const r = pair(a, b, 18), s = r[0].life; s.equip(name); wait(2); world.wall = -9; ready(s, [0, 1.1, -18], 10); s.shoot(); wait(1.5);
	check(`a wall stops the shot of the ${name}`, r[1].health === 100 && world.shots.length === 1 && !world.shots[0].flying, [r[1].health, world.shots.length]);
}
hands(A, B);
if (D) { shots(C, B, "bow"); shots(D, B, "crossbow"); }
console.log(`fight: ${ok} of ${ok + bad}`);
process.exit(bad ? 1 : 0);
