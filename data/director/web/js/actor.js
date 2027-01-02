// Uma pessoa na tela: a animacao que life.js escolheu, a passagem de uma para outra, pes no chao de verdade, cabeca que olha, tronco que mira e as armas.
import { angle, clamp, lerp, lerpAngle, mad, mix, mmul, mput, norm, cross, dist, dot, len, qarc, qaxis, qinv, qmul, qnorm, qrot, qslerp, spin, sub, toward, trs, UP } from "./math.js";
import { ball } from "./gl.js";
import { worlds } from "./gltf.js";
import { Sway, wind } from "./sway.js";
import { Far } from "./far.js";

const LEFT = [-1, 0, 0];      // a direita do corpo, no espaco do modelo (que olha para +Z)

export class Actor {
	constructor(view, glb, mover, path = "", lods = 0) {
		this.view = view; this.g = glb; this.mover = mover; this.facts = mover.life ? mover.life.facts : null;
		const n = glb.nodes.length; this.lt = glb.nodes.map(x => [...x.t]); this.lq = glb.nodes.map(x => [...x.q]); this.pt = this.lt.map(x => [...x]); this.pq = this.lq.map(x => [...x]);
		this.gp = new Array(n); this.gq = new Array(n); this.gs = new Array(n).fill(1);
		this.now = ""; this.serial = -1; this.t = 0; this.blend = 1; this.take = 0.15; this.drop = [0, 0]; this.hip = 0; this.look = [0, 0]; this.tilt = 0; this.mix = 0; this.lower = ""; this.stepT = 0; this.at = {};
		if (this.facts) for (const k in this.facts.bones) this.at[k] = glb.nodes.findIndex(x => x.name === this.facts.bones[k]);
		this.legs = []; if (this.at.foot_l >= 0) for (const k of ["thigh_l", "shin_l", "foot_l", "thigh_r", "shin_r", "foot_r"]) { this.legs.push(this.at[k]); if (k.startsWith("foot")) this.legs.push(...glb.nodes[this.at[k]].kids); }
		this.skin = glb.skins[0] || null; this.things = [];
		if (this.skin) { this.bones = view.gl.bones(this.skin.joints.length); this.data = new Float32Array(16 * this.skin.joints.length); }
		for (const x of glb.nodes) if (x.mesh >= 0) this.things.push({ mesh: glb.meshes[x.mesh], node: x.i, skin: x.skin >= 0, m: new Float32Array(16), bones: x.skin >= 0 ? this.bones : null, ball: [0, 0, 0, 1] });
		this.arms = {}; if (this.facts) for (const w of this.facts.weapons) this.forge(w); this.gear = {}; if (this.facts) for (const n of this.facts.gear || []) this.fetch(n);
		view.gl.things.push(...this.things);
		this.far = new Far(view, path, lods, glb, (g, n) => this.copy(g, n));
		const R = mover.horse ? null : mover.game.rules.sway, r = this.rest();
		this.sway = R && R.on !== false ? new Sway(glb.nodes.map(x => x.name), glb.nodes.map(x => x.up), r.P, r.Q, R, this.facts ? this.facts.sway : null) : null;      // capa, saia e cabelo que balancam
		if (this.sway && !this.sway.nets.length) this.sway = null;
	}
	rest() { for (const x of this.g.nodes) { this.lt[x.i] = x.t; this.lq[x.i] = x.q; } this.globals(); return { P: [...this.gp], Q: [...this.gq] }; }
	copy(g, level) {      // a malha de longe no mesmo esqueleto: os ossos tem de ser os mesmos, na mesma ordem
		const s = g.skins[0], same = s && this.skin && s.joints.length === this.skin.joints.length && s.joints.every((j, k) => g.nodes[j].name === this.g.nodes[this.skin.joints[k]].name);
		if (s && !same) { console.warn(`copy ${level} of ${this.mover.bodyOf || this.mover.id} has other bones: not used`); return false; }
		const l = g.nodes.filter(x => x.mesh >= 0).map(x => ({ mesh: g.meshes[x.mesh], node: this.g.nodes.findIndex(y => y.name === x.name), skin: x.skin >= 0, m: new Float32Array(16), bones: x.skin >= 0 ? this.bones : null, ball: [0, 0, 0, 1], level, on: false })).filter(t => t.skin || t.node >= 0);
		this.things.push(...l); this.view.gl.things.push(...l); return l.length > 0;
	}
	async forge(w) {
		const make = async name => { const g = await this.view.model(`assets/weapons/${name}.glb`); if (!g || this.gone) return null; const l = g.nodes.filter(x => x.mesh >= 0).map(x => ({ mesh: g.meshes[x.mesh], node: x.i, m: new Float32Array(16), ball: [0, 0, 0, 1], on: false })); this.view.gl.things.push(...l); return { g, l }; };
		const a = this.arms[w.name] = { w, hand: w.bone ? this.g.nodes.findIndex(x => x.name === w.bone) : -1, back: w.holster_bone ? this.g.nodes.findIndex(x => x.name === w.holster_bone) : -1 };
		a.body = await make(w.name); if (w.ammo) a.ammo = await make(w.ammo);
	}
	async fetch(n) {      // moto, bola, corda...: a coisa tem as mesmas animacoes da pessoa; as duas tocam juntas, no mesmo lugar
		const g = await this.view.model(`assets/gear/${this.mover.bodyOf || this.mover.id}/${n}.glb`); if (!g || this.gone || !g.skins[0]) return;
		const s = g.skins[0], bones = this.view.gl.bones(s.joints.length), l = g.nodes.filter(x => x.mesh >= 0).map(x => ({ mesh: g.meshes[x.mesh], node: x.i, skin: true, m: new Float32Array(16), bones, ball: [0, 0, 0, 1], on: false }));
		this.view.gl.things.push(...l); this.gear[n] = { g, l, s, bones, data: new Float32Array(16 * s.joints.length), lt: g.nodes.map(x => [...x.t]), lq: g.nodes.map(x => [...x.q]), gp: [], gq: [], gs: [] };
	}
	haul(root, on) {
		for (const n in this.gear) {
			const a = this.gear[n], show = on && (this.mover.life.clips[this.now] || {}).gear === n && !!a.g.clips[this.now]; for (const t of a.l) t.on = show; if (!show) continue;
			for (const x of a.g.nodes) { a.lt[x.i] = x.t; a.lq[x.i] = x.q; } this.sample.call(a, this.now, this.t); this.globals.call(a);
			a.s.joints.forEach((i, k) => mmul(trs(a.gp[i], a.gq[i], [a.gs[i], a.gs[i], a.gs[i]]), a.s.inv.subarray(16 * k, 16 * k + 16), a.data.subarray(16 * k, 16 * k + 16)));
			this.view.gl.fill(a.bones, a.s.joints.length, a.data); const p = this.mover.pos; for (const t of a.l) { t.m = root; t.ball = [p[0], p[1] + 0.9, p[2], 3]; }
		}
	}
	remove() { this.gone = this.far.gone = true; for (const a of Object.values(this.gear || {})) { const mine = new Set(a.l); this.view.gl.things = this.view.gl.things.filter(t => !mine.has(t)); this.view.gl.gl.deleteTexture(a.bones); } const all = new Set([...this.things, ...Object.values(this.arms).flatMap(a => [...(a.body ? a.body.l : []), ...(a.ammo ? a.ammo.l : [])])]); this.view.gl.things = this.view.gl.things.filter(t => !all.has(t)); if (this.bones) this.view.gl.gl.deleteTexture(this.bones); }

	sample(name, t, only = null, k = 1) {      // poe o clipe no instante t em lt e lq; only: so estes ossos, misturado por k
		const c = this.g.clips[name];
		if (!c) return;
		for (const r of c.tracks) {
			if (only && (r.path !== "rotation" || !only.includes(r.node)) || r.path === "scale") continue;
			const T = r.time, V = r.value; let a = 0, b = T.length - 1;
			if (t <= T[0]) b = 0; else if (t >= T[b]) a = b; else while (b - a > 1) { const m = (a + b) >> 1; if (T[m] <= t) a = m; else b = m; }
			const f = b > a && !r.hold ? clamp((t - T[a]) / (T[b] - T[a] || 1), 0, 1) : 0, n = r.path === "rotation" ? 4 : 3, o = i => { const s = (r.cubic ? 3 * i + 1 : i) * n; return n === 4 ? [V[s], V[s + 1], V[s + 2], V[s + 3]] : [V[s], V[s + 1], V[s + 2]]; };
			if (n === 3) this.lt[r.node] = f ? mix(o(a), o(b), f) : o(a);
			else { const q = f ? qslerp(o(a), o(b), f) : o(a); this.lq[r.node] = only ? qslerp(this.lq[r.node], q, k) : q; }
		}
	}
	globals() {
		for (const i of this.g.order) {
			const x = this.g.nodes[i], u = x.up;
			if (u < 0) { this.gp[i] = this.lt[i]; this.gq[i] = this.lq[i]; this.gs[i] = x.s[0]; continue; }
			const p = qrot(this.gq[u], this.lt[i]), s = this.gs[u];
			this.gp[i] = [this.gp[u][0] + p[0] * s, this.gp[u][1] + p[1] * s, this.gp[u][2] + p[2] * s]; this.gq[i] = qmul(this.gq[u], this.lq[i]); this.gs[i] = s * x.s[0];
		}
	}
	turn(i, q) { const u = this.g.nodes[i].up; this.lq[i] = qnorm(qmul(qmul(u < 0 ? [0, 0, 0, 1] : qinv(this.gq[u]), q), this.gq[i])); this.globals(); }      // gira o osso no espaco do modelo, sem sair do lugar

	update(dt) {
		const m = this.mover, l = m.life, C = this.g.clips, speed = Math.hypot(m.vel[0], m.vel[2]);
		let p;
		const horse = m.horse ? m : m.car && m.car.horse ? m.car : null; if (horse) p = m.horse ? m.pose() : horse.riderPose();
		if (p) { if (!C[p.clip]) p = { ...p, clip: C.sit ? "sit" : "idle", upper: "" }; } else if (l) p = l.pose();
		else { const w = speed < 0.2 ? "idle" : speed > 3.2 && C.run ? "run" : "walk"; p = { clip: C[w] ? w : "idle", at: null, speed: w === "idle" ? 1 : clamp(speed / (w === "walk" ? 1.4 : 4.5), 0.6, 1.6), lower: "", serial: 0 }; }
		if (p.clip !== this.now || p.serial !== this.serial) {
			const facts = l ? l.clips : {}, a = facts[this.now], b = facts[p.clip], gait = a && b && a.speed && b.speed;
			this.pt = this.lt.map(x => x); this.pq = this.lq.map(x => x); this.blend = this.now ? 0 : 1; this.take = p.at === null ? gait ? 0.22 : 0.18 : p.take || 0.1;
			this.t = gait ? this.t / (a.time || 1) * b.time : 0;      // de um passo para outro: o mesmo pe continua na frente
			this.now = p.clip; this.serial = p.serial;
		}
		const c = C[this.now];
		this.t += dt * p.speed;
		if (c) { if (p.at !== null) this.t = Math.min(p.at, c.time); else if (this.t > c.time) this.t = !l || !l.clips[this.now] || l.clips[this.now].loop ? this.t % (c.time || 1) : c.time; }
		for (const x of this.g.nodes) { this.lt[x.i] = x.t; this.lq[x.i] = x.q; }
		this.sample(this.now, this.t);
		this.mix = toward(this.mix, p.lower ? 1 : 0, dt * 6);
		if (p.lower) this.lower = p.lower;
		if (this.mix > 0 && C[this.lower]) { const v = l.clips[this.lower].speed || 1; this.stepT = (this.stepT + dt * clamp(speed / v, 0.4, 1.6)) % C[this.lower].time; this.sample(this.lower, this.stepT, this.legs, this.mix); }      // as pernas andam enquanto os bracos miram ou defendem
		if (p.upper && C[p.upper] || this.over > 0) {      // montado: as pernas seguem a sela, o tronco e os bracos lutam
			if (p.upper) { this.top = p.upper; this.topT = p.upperAt; } this.over = toward(this.over || 0, p.upper ? 1 : 0, dt * 7);
			if (!this.trunk) { const T = new Set([this.at.spine]); for (const i of this.g.order) if (T.has(this.g.nodes[i].up)) T.add(i); this.trunk = [...T]; }
			this.sample(this.top, this.topT, this.trunk, this.over);
		}
		if (this.blend < 1) { this.blend = Math.min(1, this.blend + dt / this.take); const k = this.blend * this.blend * (3 - 2 * this.blend); for (let i = 0; i < this.lt.length; i++) { this.lt[i] = mix(this.pt[i], this.lt[i], k); this.lq[i] = qslerp(this.pq[i], this.lq[i], k); } }
		this.globals();
		if (l && !(horse && horse.ridden) && !(horse && horse.phase !== "" && horse.phase !== "walk") && this.at.hips >= 0 && this.view.near(m.pos, 30)) { this.feet(dt, speed); this.eyes(dt); }
		if (this.sway) {
			const R = this.sway.R, v = this.view;
			if ((!m.car || horse) && this.view.near(m.pos, R.far) && v.swaying < R.people) { v.swaying++; this.sway.step(dt, this.gp, this.gq, m.pos, qaxis(UP, m.yaw + Math.PI), wind(v.time, R.wind[v.weather] ?? 0.8), m.onFloor ? m.pos[1] : m.pos[1] - 100); }      // no ar nao ha chao debaixo dos pes para a barra bater
			else this.sway.forget();      // longe: fica o balanco gravado na animacao
		}
		this.place();
	}
	feet(dt, speed) {      // so parado ou devagar, no chao: cada pe na altura do degrau ou da rampa
		const m = this.mover, l = m.life, on = m.onFloor && ["free", "block", "aim"].includes(l.state) && speed < 2.6, want = [0, 0], A = this.at, feet = [A.foot_l, A.foot_r];
		if (on) for (let i = 0; i < 2; i++) { const p = this.gp[feet[i]], w = mad(m.pos, spin(p, m.yaw + Math.PI), 1), y = m.game.ground.floor(w[0], w[2], m.pos[1] + 0.45, m.pos[1] - 0.4); if (y !== null) want[i] = clamp(y - m.pos[1], -0.28, 0.35); }
		const soft = 1 - Math.exp(-14 * dt);
		for (let i = 0; i < 2; i++) this.drop[i] = lerp(this.drop[i], want[i], soft);
		this.hip = lerp(this.hip, Math.min(want[0], want[1], 0), soft);
		if (Math.abs(this.drop[0]) + Math.abs(this.drop[1]) + Math.abs(this.hip) < 0.004) return;
		const to = feet.map((f, i) => mad(this.gp[f], UP, this.drop[i])), sole = feet.map(f => this.gq[f]), u = this.g.nodes[A.hips].up, d = u < 0 ? [0, this.hip, 0] : qrot(qinv(this.gq[u]), [0, this.hip / this.gs[u], 0]);
		this.lt[A.hips] = mad(this.lt[A.hips], d, 1); this.globals();
		this.leg("l", to[0], sole[0]); this.leg("r", to[1], sole[1]);
	}
	leg(side, to, sole) {
		const a = this.at["thigh_" + side], b = this.at["shin_" + side], c = this.at["foot_" + side], P = this.gp, pa = P[a], pb = P[b], pc = P[c], l1 = dist(pa, pb), l2 = dist(pb, pc), d = clamp(dist(pa, to), Math.abs(l1 - l2) + 0.01, (l1 + l2) * 0.998);
		let axis = cross(sub(pb, pa), sub(pc, pb));      // o joelho dobra no plano em que ja esta
		axis = len(axis) < 1e-4 ? qrot(this.gq[this.at.hips], [1, 0, 0]) : norm(axis);
		const bend = Math.acos(clamp((l1 * l1 + l2 * l2 - d * d) / (2 * l1 * l2), -1, 1)), was = Math.PI - Math.acos(clamp(dot(norm(sub(pb, pa)), norm(sub(pc, pb))), -1, 1));
		this.turn(b, qaxis(axis, was - bend));
		const from = norm(sub(this.gp[c], pa)), want = norm(sub(to, pa));
		if (dot(from, want) < 0.99999) this.turn(a, qarc(from, want));
		this.turn(c, qmul(sole, qinv(this.gq[c])));
	}
	eyes(dt) {
		const m = this.mover, l = m.life, A = this.at; let want = [0, 0], pitch = 0;
		if ((l.state === "free" || l.state === "block") && l.foe && !l.foe.gone) { const d = spin(sub(mad(l.foe.pos, UP, 1.5), m.pos), -m.yaw); d[1] -= l.facts.who.tall * 0.92; const yaw = Math.atan2(-d[0], -d[2]); if (Math.abs(yaw) < 1.7 && len(d) < 14) want = [clamp(yaw, -1, 1), clamp(Math.atan2(d[1], Math.hypot(d[0], d[2])), -0.4, 0.5)]; }
		if (l.state === "aim" && l.goal) { const d = sub(l.goal, l.muzzle()); pitch = clamp(Math.atan2(d[1], Math.hypot(d[0], d[2])), -0.8, 0.9); }
		const soft = 1 - Math.exp(-7 * dt);
		this.look = [lerp(this.look[0], want[0], soft), lerp(this.look[1], want[1], soft)]; this.tilt = lerp(this.tilt, pitch, soft);
		if (Math.abs(this.tilt) > 0.005) for (const b of [A.spine, A.chest]) this.turn(b, qaxis(LEFT, this.tilt * 0.5));
		if (Math.hypot(...this.look) > 0.005) for (const [b, k, h] of [[A.neck, 0.45, 0.4], [A.head, 0.4, 0.4]]) this.turn(b, qmul(qaxis(UP, this.look[0] * k), qaxis(LEFT, this.look[1] * h)));
	}
	place() {      // matrizes para o desenho
		const m = this.mover, horse = m.horse ? m : m.car && m.car.horse && m.car.phase !== "walk" ? m.car : null, on = !m.car || !!m.car.horse, turn = qaxis(UP, m.yaw + Math.PI), root = trs(m.pos, horse ? qmul(turn, horse.tilt) : turn, [1, 1, 1]), one = i => mmul(root, trs(this.gp[i], this.gq[i], [this.gs[i], this.gs[i], this.gs[i]]));
		if (this.skin) {
			const J = this.skin.joints, t = new Float32Array(16);
			for (let k = 0; k < J.length; k++) { const i = J[k], s = this.gs[i]; trs(this.gp[i], this.gq[i], [s, s, s], t); mmul(t, this.skin.inv.subarray(16 * k, 16 * k + 16), this.data.subarray(16 * k, 16 * k + 16)); }
			this.view.gl.fill(this.bones, J.length, this.data);
		}
		const level = this.far.look(m.pos);
		for (const t of this.things) { t.on = on && (t.level || 0) === level; if (!t.on) continue; t.m = t.skin ? root : one(t.node); t.ball = t.skin ? [m.pos[0], m.pos[1] + 0.9, m.pos[2], 1.8] : ball(t.mesh, t.m); }
		const l = m.life;
		if (!l) return;
		this.haul(root, on);
		for (const n in this.arms) {
			const a = this.arms[n], h = l.held, held = !!h && !l.reaching() && !l.put() && (h.name === n || h.with === n), i = held ? a.hand : a.back, show = on && i >= 0 && !!l.arms[n];
			if (!a.body) continue;
			let M = null;
			if (show) { const p = held ? a.w.hand : a.w.holster, s = this.gs[i]; M = mmul(one(i), trs(p.slice(0, 3), qnorm(p.slice(3)), [1 / s, 1 / s, 1 / s])); }
			this.pose(a.body, M, held ? l.drawn() : 0);
			if (a.ammo) { const k = held && l.shownAmmo && M && a.w.nock_at, d = l.drawn(), [x, y] = a.w.nock_at || []; this.pose(a.ammo, k ? mmul(M, trs(mix(x, y, d), qslerp(qnorm(x.slice(3)), qnorm(y.slice(3)), d), [1, 1, 1])) : null, 0); }
		}
	}
	pose(part, M, pull) { if (!M) { for (const t of part.l) t.on = false; return; } const w = worlds(part.g, M); for (const t of part.l) { t.on = true; t.m = w[t.node]; t.pull = pull; t.ball = ball(t.mesh, t.m, 1.3); } }
}
