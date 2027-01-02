// O que o jogo mostra: carrega os modelos do lugar, das pessoas, dos veiculos e das armas, e arruma a cena a cada quadro.
import { add, axisX, axisZ, clamp, lerp, mad, mix, mmul, norm, qaxis, qmul, qrot, sub, trs, UP } from "./math.js";
import { ball, Renderer } from "./gl.js";
import { readGlb, worlds } from "./gltf.js";
import { Actor } from "./actor.js";
import { Far } from "./far.js";
import { say } from "./words.js";
import { Sound } from "./sound.js";

export class View {
	constructor(canvas, files, hud) { this.gl = new Renderer(canvas); this.files = files; this.hud = hud; this.models = new Map(); this.actors = new Map(); this.cars = new Map(); this.shots = new Map(); this.loot = new Map(); this.leaves = []; this.fixed = []; this.game = null; this.hits = []; this.sound = new Sound(files); }
	model(path) {      // null = nao ha, ou nao se le: entra a forma lisa
		if (!this.models.has(path)) this.models.set(path, this.files.bytes(path).then(b => readGlb(b, this.gl.gl)).catch(e => { console.warn(`${path}: ${e.message}`); return null; }));
		return this.models.get(path);
	}
	near(p, r) { const c = this.game.player.cam.pos; return Math.hypot(p[0] - c[0], p[1] - c[1], p[2] - c[2]) < r; }

	// ---- o que game.js pede (ui) ----
	async place(id, info, ground) {
		this.hud.loading(`${say("loading")}: ${info.name}`);
		const g = info.model ? await this.model(`assets/${id}.glb`) : null, D = this.game.data;
		await Promise.all(Object.keys(D.characters).filter(c => D.characters[c].model && (D.characters[D.characters[c].twin || c].place === id || c === D.player)).map(c => this.model(`assets/${c}.glb`)));      // o elenco entra junto, nao depois
		await Promise.all(Object.keys(D.vehicles).filter(c => D.vehicles[c].model && (this.game.carAt[c] || {}).place === id).map(c => this.model(`assets/${c}.glb`)));
		for (const c of this.cars.values()) this.dropCar(c);
		for (const l of [...this.loot.values(), ...this.shots.values()]) this.forget(l.things);
		this.cars.clear(); this.loot.clear(); this.shots.clear(); this.gl.scenes = []; this.leaves = []; this.fixed = [];
		const plain = (side, y, color) => { const s = side / 2, m = this.gl.mesh([-s, 0, -s, s, 0, -s, s, 0, s, -s, 0, s], [0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0], [0, 2, 1, 0, 3, 2], { base: [...color, 1], rough: 1 }); this.group(m, [trs([0, y, 0], [0, 0, 0, 1], [1, 1, 1])]); };
		if (!g) { plain(600, 0, [0.12, 0.125, 0.13]); this.hud.loading(null); return; }
		plain(9000, ground.low - 0.4, [0.034, 0.04, 0.023]);      // o horizonte, para a cidade nao acabar no vazio
		const root = trs([0, 0, 0], [0, 0, 0, 1], [1, 1, 1]), w = worlds(g, root), by = new Map(), moving = new Set();
		for (const x of g.nodes) if (x.name.startsWith("door_") && x.extras && x.extras.open !== undefined) { const kids = []; const walk = i => { moving.add(i); kids.push(i); g.nodes[i].kids.forEach(walk); }; walk(x.i); this.leaves.push({ g, x, kids, open: +x.extras.open, now: 0, up: x.up < 0 ? root : w[x.up], at: w[x.i].slice(12, 15), groups: kids.filter(i => g.nodes[i].mesh >= 0).map(i => [i, this.group(g.meshes[g.nodes[i].mesh], [w[i]])]) }); }
		for (const i of g.order) { const x = g.nodes[i]; if (x.mesh >= 0 && !moving.has(i)) { if (!by.has(x.mesh)) by.set(x.mesh, []); by.get(x.mesh).push(w[i]); } }
		for (const [m, list] of by) this.group(g.meshes[m], list);
		for (const i of g.order) { const x = g.nodes[i], l = x.light === undefined ? null : g.lights[x.light]; if (l && l.type !== "directional") { const k = Math.min((l.intensity || 1) * 0.02, 6); this.fixed.push({ p: [...w[i].slice(12, 15)], r: Math.min(l.range || 12, 18), c: (l.color || [1, 1, 1]).map(c => c * k) }); } }
		this.hud.loading(null);
	}
	group(mesh, list) { const g = { mesh, list, ball: list.map(m => ball(mesh, m)), data: list.length > 1 ? new Float32Array(16 * list.length) : null }; this.gl.scenes.push(g); return g; }
	dropCar(e) { this.forget(e.things); if (e.far) e.far.gone = true; if (e.actor) e.actor.remove(); }
	forget(things) { const s = new Set(things); this.gl.things = this.gl.things.filter(t => !s.has(t)); }
	async enter(n) {
		const a = { stand: true, remove: () => { a.gone = true; } }; this.actors.set(n, a);
		const info = this.game.data.characters[n.bodyOf] || n.info, g = info.model ? await this.model(`assets/${n.bodyOf}.glb`) : null;
		if (a.gone) return;
		this.actors.set(n, g ? new Actor(this, g, n, `assets/${n.bodyOf}`, info.lods) : new Plain(this, n));
	}
	leave(n) { const a = this.actors.get(n); if (a) a.remove(); this.actors.delete(n); this.hud.tag(n, null); }
	sky(hour, weather) {
		this.weather = weather;
		const up = Math.sin((hour - 6) / 12 * Math.PI), night = up < 0, dull = weather !== "clear", warm = clamp(1 - up * 2.2, 0, 1), S = this.gl.sky, el = Math.max(Math.abs(up), 0.12) * 1.25, az = (-60 + (hour - 12) * 12) * Math.PI / 180;
		S.sun = norm([Math.sin(az) * Math.cos(el), Math.sin(el), Math.cos(az) * Math.cos(el)]);
		const e = (night ? 0.16 : lerp(1.6, 3.6, clamp(up, 0, 1))) * (dull ? 0.3 : 1); S.color = (night ? [0.62, 0.72, 1] : mix([1, 0.95, 0.88], [1, 0.5, 0.22], warm)).map(c => c * e);
		S.top = night ? [0.004, 0.008, 0.03] : mix([0.07, 0.2, 0.5], [0.08, 0.1, 0.24], warm); S.low = night ? [0.012, 0.016, 0.035] : mix([0.42, 0.55, 0.72], [0.8, 0.34, 0.14], warm);
		if (dull) { const g = (S.top[1] + S.low[1]) * 0.5; S.top = mix(S.top, [g, g, g * 1.05], 0.8); S.low = mix(S.low, [g, g, g * 1.05], 0.8); }
		S.expose = night ? 4.2 : dull ? 1.25 : 0.95; S.fog = { fog: 0.022, rain: 0.006, cloudy: 0.0015 }[weather] || 0.0005; S.cloud = { fog: 0, rain: 0.1, cloudy: 0.25 }[weather] === undefined ? 0.56 : { fog: 0, rain: 0.1, cloudy: 0.25 }[weather]; S.rain = weather === "rain"; S.mist = weather === "fog" ? 1 : 0; this.night = night || warm > 0.9;
	}
	note(t) { this.hud.note(t); } card(a, b) { this.hud.card(a, b); } line(a, b) { this.hud.line(a, b); } options(a, b) { this.hud.options(a, b); } closeTalk() { this.hud.closeTalk(); }
	save(d) { try { localStorage.setItem(this.key, JSON.stringify(d)); } catch (e) { console.warn("the game was not saved: " + e.message); } }
	did(who, what) { this.sound.did(who, what); if (this.game && who === this.game.player && who.noted) who.noted(what); } tip(t) { this.hud.tip(t); } hideTip() { this.hud.hideTip(); }
	struck(by, who, damage) { this.sound.struck(who.body); if (this.hits.length < 12) this.hits.push(who); }

	// ---- cada quadro ----
	async car(c) {
		const e = { things: [], c }; this.cars.set(c.id, e);
		const g = c.info.model ? await this.model(`assets/${c.id}.glb`) : null;
		if (this.cars.get(c.id) !== e) return;
		if (g && c.horse) { e.actor = new Actor(this, g, c, `assets/${c.id}`, c.info.lods); return; }      // pele e esqueleto, como uma pessoa
		const part = (p, level) => p.nodes.filter(x => x.mesh >= 0).map(x => ({ mesh: p.meshes[x.mesh], node: level ? g.nodes.findIndex(y => y.name === x.name) : x.i, m: new Float32Array(16), ball: [0, 0, 0, 1], level, on: !level })).filter(t => t.node >= 0);
		if (g) { e.g = g; e.things = part(g, 0); e.far = new Far(this, `assets/${c.id}`, c.info.lods, g, (p, level) => { const l = part(p, level); e.things.push(...l); this.gl.things.push(...l); return l.length > 0; }); }
		else { const L = c.info.low, H = c.info.high; e.box = [[0.34, 0.4], [0.72, 0.34]].map(([y, h], k) => { const t = { mesh: box(this.gl, (H[0] - L[0]) * (k ? 0.84 : 1), (H[1] - L[1]) * h, (H[2] - L[2]) * (k ? 0.5 : 1), [0.09, 0.11, 0.15]), y: L[1] + (H[1] - L[1]) * y, m: null, ball: null }; return t; }); e.things = e.box; }
		this.gl.things.push(...e.things);
	}
	drawCar(e) {
		if (e.actor) { e.actor.update(this.dt); return; }
		const c = e.c, root = trs(c.pos, qmul(qaxis(UP, c.yaw), qmul(qaxis([1, 0, 0], c.pitch), qaxis([0, 0, 1], c.roll))), [1, 1, 1]);
		if (e.g) {
			const local = {}; for (const x of e.g.nodes) if (x.name in c.info.wheels) local[x.i] = trs(x.t, qmul(x.name.endsWith("f") ? qaxis(UP, c.steer) : [0, 0, 0, 1], qmul(qaxis([1, 0, 0], -c.spin), x.q)), x.s);
			const w = worlds(e.g, root, local), level = e.far.look(c.pos); for (const t of e.things) { t.on = t.level === level; if (!t.on) continue; t.m = w[t.node]; t.ball = ball(t.mesh, t.m); }
		} else if (e.box) for (const t of e.box) { t.m = mmul(root, trs([0, t.y, 0], [0, 0, 0, 1], [1, 1, 1])); t.ball = ball(t.mesh, t.m); }
	}
	async item(l) {
		const e = { things: [], l }; this.loot.set(l, e);
		const life = this.game.player.life, own = this.game.data.items[l.item].model, blade = !own && life && (life.facts.carry || {})[l.item];      // arma sem modelo proprio: a mesma que vai para a mao
		const g = own ? await this.model(`assets/${l.item}.glb`) : blade ? await this.model(`assets/weapons/${blade}.glb`) : null;
		if (this.loot.get(l) !== e) return;
		if (g) { const root = own ? trs(l.pos, [0, 0, 0, 1], [1, 1, 1]) : trs(mad(l.pos, UP, 0.78), qmul(qaxis(UP, 0.6), qaxis([1, 0, 0], 3.0)), [1, 1, 1]), part = (p, level) => { const w = worlds(p, root); return p.nodes.filter(x => x.mesh >= 0).map(x => ({ mesh: p.meshes[x.mesh], m: w[x.i], ball: ball(p.meshes[x.mesh], w[x.i]), level, on: !level })); }; e.things = part(g, 0);
			if (own) e.far = new Far(this, `assets/${l.item}`, this.game.data.items[l.item].lods, g, (p, level) => { if (this.loot.get(l) !== e) return false; const q = part(p, level); e.things.push(...q); this.gl.things.push(...q); return q.length > 0; }); }
		else { const m = trs(mad(l.pos, UP, 0.7), [0, 0, 0, 1], [1, 1, 1]); this.dot = this.dot || round(this.gl, 0.12, 0.24, { base: [1, 0.85, 0.5, 1], glow: [2.5, 1.7, 0.7] }); e.things = [{ mesh: this.dot, m, ball: ball(this.dot, m) }]; }
		this.gl.things.push(...e.things);
	}
	async shot(s) {
		const e = { things: [], s }; this.shots.set(s, e);
		const g = await this.model(`assets/weapons/${s.model}.glb`);
		if (this.shots.get(s) !== e || !g) return;
		e.g = g; e.things = g.nodes.filter(x => x.mesh >= 0).map(x => ({ mesh: g.meshes[x.mesh], node: x.i, m: new Float32Array(16), ball: [0, 0, 0, 1] })); this.gl.things.push(...e.things);
	}
	same(map, list, make) { for (const k of list) if (!map.has(k)) make(k); for (const [k, e] of map) if (!list.includes(k)) { this.forget(e.things); map.delete(k); } }
	frame(dt) {
		const g = this.game, gl = this.gl; if (!g.ground) return;
		g.player.view(dt); this.dt = dt;
		if (!this.actors.has(g.player)) this.enter(g.player);
		for (const c of g.cars.values()) if (!this.cars.has(c.id) || this.cars.get(c.id).c !== c) { if (this.cars.has(c.id)) this.dropCar(this.cars.get(c.id)); this.car(c); }
		for (const e of this.cars.values()) this.drawCar(e);
		for (const e of this.loot.values()) if (e.far) { const n = e.far.look(e.l.pos); for (const t of e.things) t.on = t.level === n; }
		this.same(this.loot, g.loot, l => this.item(l)); this.same(this.shots, g.shots, s => this.shot(s));
		for (const e of this.shots.values()) if (e.g) {      // a ponta do modelo e +Y
			const y = e.s.dir, x = norm(Math.abs(y[1]) > 0.999 ? [1, 0, 0] : [-y[2], 0, y[0]]), z = [x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2], x[0] * y[1] - x[1] * y[0]];
			const w = worlds(e.g, mmul(new Float32Array([...x, 0, ...y, 0, ...z, 0, ...e.s.pos, 1]), trs([0, 0, 0], qaxis([1, 0, 0], e.s.turn), [1, 1, 1]))); for (const t of e.things) { t.m = w[t.node]; t.ball = ball(t.mesh, t.m); }
		}
		this.time = (this.time || 0) + dt; this.swaying = 0;      // para o pano: o vento, e quantas pessoas balancam neste quadro
		for (const [n, a] of this.actors) if (a.update && (n === g.player || this.near(n.pos, 90))) a.update(dt);
		for (const l of this.leaves) {
			const want = Math.hypot(...sub(l.at, g.player.pos)) < 2.3 ? l.open : 0, was = l.now; l.now = lerp(l.now, want, 1 - Math.exp(-5 * dt));
			if (Math.abs(l.now - was) < 1e-4) continue;
			const m = { [l.x.i]: mmul(l.up, trs(l.x.t, qmul(l.x.q, qaxis(UP, l.now)), l.x.s)) };
			for (const i of l.kids) if (i !== l.x.i) { const x = l.g.nodes[i]; m[i] = mmul(m[x.up], x.rest || trs(x.t, x.q, x.s)); }
			for (const [i, q] of l.groups) { q.list[0] = m[i]; q.ball[0] = ball(q.mesh, m[i]); }
		}
		this.sound.frame(g, dt);
		gl.lamps = [...this.fixed, ...g.loot.map(l => ({ p: mad(l.pos, UP, 0.7), r: 2.5, c: [1.2, 0.9, 0.5] }))];
		if (this.night) for (const c of g.cars.values()) if (c.rider && !c.horse) for (const k of [-0.6, 0.6]) gl.lamps.push({ p: c.world([k, 0.7, c.info.low[2] - 3]), r: 16, c: [9, 8, 6.5] });
		const c = g.player.cam; gl.draw({ pos: c.pos, dir: norm(sub(c.at, c.pos)), fov: 62 * Math.PI / 180 }, dt);
		this.hud.frame(g, (p, edge) => this.spot(p, edge));
	}
	spot(p, edge = false) {      // ponto do mundo -> pontos da tela, preso a borda quando fica fora
		const V = this.gl.V, c = this.gl.canvas, W = c.clientWidth, H = c.clientHeight, w = V[3] * p[0] + V[7] * p[1] + V[11] * p[2] + V[15], k = 1 / Math.max(Math.abs(w), 1e-3);
		let x = ((V[0] * p[0] + V[4] * p[1] + V[8] * p[2] + V[12]) * k + 1) * W / 2, y = (1 - (V[1] * p[0] + V[5] * p[1] + V[9] * p[2] + V[13]) * k) * H / 2;
		if (w < 0) y = H - 70;
		if (edge) { x = clamp(x, 90, W - 90); y = clamp(y, 110, H - 100); }
		return [x, y, Math.hypot(...sub(p, this.game.player.cam.pos)), w < 0];
	}
}

class Plain {      // forma lisa no lugar do modelo que ainda nao foi feito
	constructor(view, n) { this.view = view; this.n = n; const bad = n.info.role === "enemy"; this.t = { mesh: round(view.gl, 0.28, n.tall, { base: bad ? [0.26, 0.07, 0.06, 1] : [0.21, 0.26, 0.34, 1] }), m: null, ball: [0, 0, 0, 1] }; this.fall = 0; this.place(); view.gl.things.push(this.t); }
	place() { const n = this.n, up = n.car && n.car.horse && n.car.phase !== "walk" ? 0.75 * n.car.k : 0; this.t.on = !n.car || !!n.car.horse; this.t.m = trs(add(mad(n.pos, UP, up), qrot(qaxis(axisX(n.yaw), -this.fall), [0, n.tall / 2, 0])), qmul(qaxis(axisX(n.yaw), -this.fall), qaxis(UP, n.yaw)), [1, 1, 1]); this.t.ball = [n.pos[0], n.pos[1] + 0.9, n.pos[2], 1.5]; }
	update(dt) { if (this.n.down) this.fall = Math.min(1.5, this.fall + dt * 3); this.place(); this.view.hud.tag(this.n, this.n === this.view.game.player ? null : this.view.gl.V ? this.view.spot(mad(this.n.pos, UP, this.n.tall + 0.2)) : null); }
	remove() { this.view.forget([this.t]); }
}
function round(gl, r, tall, mat) {
	const P = [], N = [], I = [], a = 16, b = 12, half = tall / 2 - r;
	for (let y = 0; y <= b; y++) { const t = Math.PI * y / b; for (let x = 0; x <= a; x++) { const p = 2 * Math.PI * x / a, n = [Math.sin(t) * Math.cos(p), Math.cos(t), Math.sin(t) * Math.sin(p)]; N.push(...n); P.push(n[0] * r, n[1] * r + (y <= b / 2 ? half : -half), n[2] * r); } }
	for (let y = 0; y < b; y++) for (let x = 0; x < a; x++) { const i = y * (a + 1) + x; I.push(i, i + 1, i + a + 1, i + 1, i + a + 2, i + a + 1); }
	return gl.mesh(P, N, I, mat);
}
function box(gl, x, y, z, color) {
	const P = [], N = [], I = [];
	for (let f = 0; f < 6; f++) { const a = f >> 1, s = f & 1 ? 1 : -1, u = (a + 1) % 3, v = (a + 2) % 3, h = [x / 2, y / 2, z / 2], at = P.length / 3; for (const [i, j] of [[-1, -1], [1, -1], [1, 1], [-1, 1]]) { const p = [0, 0, 0], n = [0, 0, 0]; p[a] = s * h[a]; p[u] = i * h[u]; p[v] = j * h[v]; n[a] = s; P.push(...p); N.push(...n); } I.push(at, at + 1, at + 2, at, at + 2, at + 3); }
	return gl.mesh(P, N, I, { base: [...color, 1], rough: 0.6 });
}
