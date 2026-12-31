// O cavalo em que se monta: anda, trota, galopa e salta pelos andamentos do proprio modelo, e leva o cavaleiro preso a sela.
// As mesmas regras de horse.gd (Godot). Cavalo e cavaleiro tem a mesma origem; tocar o mesmo andamento no mesmo instante os mantem juntos.
import { add, axisX, axisZ, clamp, len, lerp, lerpAngle, mad, norm, qaxis, qmul, spin, sub, toward, UP, yawOf } from "./math.js";
import { Car } from "./car.js";

const OF = { sword_ready: "ride_sword_ready", bow_ready: "ride_bow_ready", nock: "ride_bow_nock", aim: "ride_bow_draw", hold: "ride_bow_aim", shoot: "ride_bow_release" };

export class Horse extends Car {
	constructor(game, id, info, at) {
		super(game, id, info, at);
		const h = info.horse; this.horse = h; this.k = h.height / 1.6; this.saddle = (h.seat || [0, 1.58 * h.height / 1.6])[1]; this.gaits = Object.fromEntries(h.gaits); this.top = this.gaits.gallop; this.times = h.clips;
		this.clip = "idle"; this.t = 0; this.serial = 0; this.fast = false; this.jumping = false; this.once = ""; this.phase = ""; this.phaseT = 0; this.onFloor = true; this.arms = null; this.want = 0; this.wait = game.dice.next() * 6;
	}
	has(name) { const p = this.rider, l = p && p.life; return !!l && !!(l.clips[name + "@" + this.id] || l.clips[name]); }
	name(n) { const l = this.rider && this.rider.life; return l && l.clips[n + "@" + this.id] ? n + "@" + this.id : n; }
	get ridden() { return !!this.rider && this.phase === ""; }

	// ---- montar e desmontar ---- da esquerda do cavalo, onde a animacao comeca
	spot() { const a = this.horse.mount ? this.horse.mount.at : [0.8, 0, 0.12]; return this.world([-a[0], 0, -a[2]]); }
	mount(p) {
		this.rider = p; p.car = this; p.solid = false; this.speed = 0; this.phase = "walk"; this.phaseT = 0; p.vel = [0, 0, 0];
		if (p.life) { p.life.block(false); p.life.stand(); p.life.held = null; }
		const a = this.local(p.pos), b = this.local(this.spot()), R = Math.max(0.95 * this.k, 0.8), turn = Math.atan2(b[0], b[2]) - Math.atan2(a[0], a[2]);      // da a volta pelo lado mais curto, sem passar por dentro do cavalo
		this.arc = { a0: Math.atan2(a[0], a[2]), by: Math.atan2(Math.sin(turn), Math.cos(turn)), r0: Math.hypot(a[0], a[2]), r1: Math.hypot(b[0], b[2]), wide: 1.35 * this.k }; this.phaseLen = Math.max(0.15, (Math.abs(this.arc.by) * R + Math.abs(this.arc.r0 - this.arc.r1)) / 2.4);
	}
	dismount() { if (this.phase !== "" || !this.rider) return; this.disarm(); this.speed = 0; if (!this.has("dismount")) { this.game.letDown(); return; } this.phase = "off"; this.phaseT = 0; this.serial++; }
	stepMount(dt) {
		const p = this.rider; this.phaseT += dt;
		if (this.phase === "walk") {
			const u = clamp(this.phaseT / this.phaseLen, 0, 1), a = this.arc, th = a.a0 + a.by * u, end = Math.abs(Math.cos(th)), r = lerp(a.r0, a.r1, u) + Math.sin(Math.PI * u) * Math.max(0, a.wide * end - 0.6), was = p.pos, q = this.world([Math.sin(th) * r, 0, Math.cos(th) * r]), y = this.game.ground.floor(q[0], q[2], this.pos[1] + 1, this.pos[1] - 1);
			p.pos = [q[0], y === null ? this.pos[1] : y, q[2]]; p.vel = [(p.pos[0] - was[0]) / dt, 0, (p.pos[2] - was[2]) / dt]; if (len(p.vel) > 0.2) p.yaw = lerpAngle(p.yaw, u > 0.75 ? this.yaw - Math.PI / 2 : yawOf(p.vel), 1 - Math.exp(-14 * dt));
			if (u >= 1) { p.vel = [0, 0, 0]; if (this.has("mount")) { this.phase = "on"; this.phaseT = 0; this.serial++; } else this.seat(); }
			return;
		}
		const c = p.life.clips[this.name(this.phase === "on" ? "mount" : "dismount")]; p.pos = [...this.pos]; p.yaw = this.yaw;
		if (this.phaseT >= c.time) { if (this.phase === "on") this.seat(); else this.game.letDown(); }
	}
	seat() { this.phase = ""; this.serial++; this.arm(); }
	// montado, a espada e o arco usam os movimentos feitos para a sela; as outras armas ficam guardadas
	arm() {
		const l = this.rider.life; if (!l || !this.has("ride_sword_right")) return;
		this.arms = l.arms; const mine = {}, n = x => this.name(x);
		for (const k in l.arms) { const w = l.arms[k]; if (w.kind === "bow" && l.clips[n("ride_bow_draw")]) mine[k] = { ...w, ready: n(OF.bow_ready), nock: n(OF.nock), aim: n(OF.aim), hold: n(OF.hold), shoot: n(OF.shoot), cancel: "", block: "" }; else if (w.hands !== 2 && w.attacks && w.attacks.length && !w.shot && !w.with) mine[k] = { ...w, ready: n(OF.sword_ready), attacks: [n("ride_sword_right")], block: "" }; }
		l.arms = mine; l.order2 = l.order; l.order = l.order.filter(x => mine[x]); l.mounted = this;
	}
	disarm() { const l = this.rider && this.rider.life; if (!l || !this.arms) return; l.arms = this.arms; l.order = [...l.order2, ...l.order.filter(x => !l.order2.includes(x))]; l.held = l.held && l.arms[l.held.name] ? l.arms[l.held.name] : null; l.mounted = null; if (l.state !== "dead") { l.state = "free"; l.then = ""; } this.arms = null; }

	// ---- cada passo ----
	step(dt) {
		const g = this.game, p = this.rider, k = g.input;
		if (p && this.phase !== "") { this.gait(dt, 0); this.stepMount(dt); this.wheels(dt); return; }
		this.gas = this.gas || 0; let jump = false;
		if (!p) { this.gas = this.turn = 0; this.fast = false; }
		else if (!p.driven) { const mine = g.canAct() && k; this.gas = mine ? k.axis("back", "forward") : 0; this.turn = mine ? k.axis("right", "left") : 0; this.fast = !!mine && k.held("run"); jump = !!mine && k.hit("jump"); this.brakes = mine ? 0 : 1; if (mine && k.hit("throw") && this.speed < 0.3 && this.has("ride_rear")) this.play("rear"); }
		else this.fast = true;
		this.ride(dt, jump);
		if (p) { p.pos = [...this.pos]; p.vel = this.vel; if (p.life) this.fight(dt); p.yaw = this.yaw; }
		if (this.pos[1] < g.ground.low - 60) g.carHome(this);
	}
	play(clip) { this.once = clip; this.jumping = clip === "jump"; this.clip = clip; this.t = 0; this.serial++; }
	ride(dt, jump) {
		const G = this.gaits, H = this.game.rules.horse, v = this.speed, driven = this.rider && this.rider.driven;
		if (this.once && !this.jumping) this.want = 0;
		else if (this.gas > 0.05 && !this.brakes) this.want = driven ? G.canter * this.gas : this.fast ? G.gallop : G.trot * this.gas;
		else if (this.gas < -0.05) this.want = v > 0.3 ? 0 : -0.95 * this.k;
		else this.want = Math.abs(this.turn) > 0.1 && this.rider && !this.brakes ? G.walk * 0.7 : 0;
		if (this.jumping) this.speed = lerp(v, 5.6 * this.k, 1 - Math.exp(-5 * dt));
		else { this.speed = toward(v, this.want, (Math.abs(this.want) < Math.abs(v) ? this.gas < 0 || this.brakes ? H.stop * 1.5 : H.stop * 0.6 : H.gain) * dt); if (jump && v > 2.2) this.play("jump"); }
		this.steer = toward(this.steer, this.turn, 4 * dt); this.yaw += this.steer * lerp(H.turn, H.turn_fast, clamp(Math.abs(v) / G.gallop, 0, 1)) * (this.jumping ? 0.2 : 1) * Math.sign(v || 1) * clamp(Math.abs(v), 0, 1) * dt;
		const z = axisZ(this.yaw), many = Math.max(1, Math.ceil(Math.abs(this.speed) * dt / 0.15)), was = [...this.pos]; let hit = false;
		for (let i = 0; i < many; i++) { this.pos[0] -= z[0] * this.speed * dt / many; this.pos[2] -= z[2] * this.speed * dt / many; if (this.walls()) hit = true; }
		if (hit && dt > 0) { const went = Math.hypot(this.pos[0] - was[0], this.pos[2] - was[2]) / dt; if (went < Math.abs(this.speed)) this.speed = Math.sign(this.speed) * Math.max(went, 0); }      // bate na parede: para, nao patina
		this.gait(dt, this.speed); this.wheels(dt); this.roll *= 0.4;
	}
	air() { const T = this.t / (this.times.jump || 1.6) * 1.6; return this.jumping && T > 0.36 && T < 1.04 ? Math.sin(Math.PI * (T - 0.36) / 0.68) : 0; }
	walls() {      // esferas do peito a garupa; no salto, o que for baixo passa por baixo
		const k = this.k, r = 0.32 * k, g = this.game.ground, was = [...this.pos], low = 0.72 * k + this.air() * 0.75 * k;
		for (const z of [-0.95, -0.35, 0.25, 0.70]) { const p = this.world([0, 0, z * k]), q = [...p]; if (g.push(q, r, low, 1.7 * k)) { this.pos[0] += q[0] - p[0]; this.pos[2] += q[2] - p[2]; } }
		return Math.hypot(this.pos[0] - was[0], this.pos[2] - was[2]) > 0.01;
	}
	gait(dt, v) {      // que andamento o cavalo toca, no ritmo do chao: o casco nao patina
		const G = this.gaits, T = this.times;
		if (this.once) { this.t += dt; if (this.t >= T[this.once]) { this.once = ""; this.jumping = false; } else return; }
		const at = this.clip, mid = (a, b) => Math.sqrt(G[a] * G[b]), up = [0.15, mid("walk", "trot"), mid("trot", "canter"), mid("canter", "gallop")], names = ["idle", "walk", "trot", "canter", "gallop"]; let i = 0;
		while (i < 4 && v > up[i] * (names.indexOf(at) > i ? 0.9 : 1.08)) i++;
		let want = v < -0.05 ? "back" : names[i];
		if (want === "idle" && !this.rider) { this.wait -= dt; if (["rest", "graze"].includes(at)) want = this.wait > 0 ? at : "idle"; else if (this.wait < 0) want = this.game.dice.next() < 0.6 ? "graze" : "rest"; if (want !== at) this.wait = want === "idle" ? 4 + 8 * this.game.dice.next() : 2 * (T[want] || 5); }      // sozinho, pasta e descansa
		if (want !== at) { this.t = this.t / (T[at] || 1) * (T[want] || 1); this.clip = want; if (!G[at] || !G[want]) this.t = 0; }
		const own = want === "back" ? 0.95 * this.k : G[want]; this.t = (this.t + dt * (own ? clamp(Math.abs(v) / own, 0.55, 1.4) : 1)) % (T[want] || 1);
	}
	get tilt() { return qmul(qaxis([1, 0, 0], -this.pitch * 0.8), qaxis([0, 0, 1], -this.roll)); }      // no espaco do modelo, que olha para +Z
	pose() { return { clip: this.clip, at: this.t, speed: 0, lower: "", serial: this.clip, take: 0.25 }; }
	riderPose() {      // o corpo no andamento do cavalo; por cima, o tronco e os bracos de quem luta
		const l = this.rider.life;
		if (this.phase === "walk") return null;
		if (this.phase !== "") return { clip: this.name(this.phase === "on" ? "mount" : "dismount"), at: this.phaseT, speed: 0, lower: "", serial: "m" + this.serial, take: 0.2 };
		if (!l) return { clip: "ride_idle", at: 0, speed: 0, lower: "", serial: 0, take: 0.2 };
		const base = ["rest", "graze", "kick", "die"].includes(this.clip) ? "idle" : this.clip, o = { clip: this.name("ride_" + base), at: this.t, speed: 0, lower: "", serial: base, take: 0.25, upper: "", upperAt: 0 };
		const act = l.clips[l.act];
		if (l.state !== "free" && act) { o.upper = l.act; o.upperAt = Math.min(l.t, l.span); } else if (l.held && l.clips[l.held.ready]) { o.upper = l.held.ready; o.upperAt = l.clock % (l.clips[l.held.ready].time || 1); }
		return o;
	}

	// ---- lutar montado ---- as mesmas regras de quem esta a pe; so as armas da sela
	fight(dt) {
		const p = this.rider, l = p.life, g = this.game, k = g.input; p.onFloor = true; p.yaw = this.yaw;
		if (!this.arms) { l.state = "free"; return; }
		if (g.canAct() && k && !p.driven) {
			const c = p.cam, far = mad(c.pos, norm(sub(c.at, c.pos)), 60), wall = g.ray(c.pos, far), at = wall ? wall.p : far; l.foe = p.ahead(7);
			if (l.ranged) { l.aim(k.held("block") || k.held("attack"), at); if (k.held("attack")) l.shoot(); }
			else if (k.hit("attack") || k.hit("heavy")) this.cut();
			if (k.hit("weapon")) l.nextWeapon();
		}
		const yaw = this.yaw; l.tick([0, 0, 0], 0, dt); p.yaw = yaw;
		if (l.held && !l.arms[l.held.name]) l.held = null;
	}
	cut() {      // o corte sai para o lado em que o inimigo esta
		const l = this.rider.life, f = l.foe; if (!l.held && l.order.length) { l.equip(l.order[0]); return; } if (!l.held) return;
		const left = f && this.local(f.pos)[0] < 0; l.held.attacks = [this.name(left ? "ride_sword_left" : "ride_sword_right")]; l.foe = null; l.attack(false); l.foe = f;
	}
	shape() { const k = this.k, y = this.saddle, w = p => add(this.pos, spin(p, this.yaw)); return [w([0, 0.95 * k, 0]), w([0, y + 0.1, 0]), w([0, y + 0.8, -0.08])]; }
}
