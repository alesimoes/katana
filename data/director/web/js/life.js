// O corpo que se move e luta: anda, corre, pula, agacha, rola, golpeia, defende, esquiva, apanha, cai, levanta, mira e atira.
// As mesmas regras de life.gd (Godot) e KatanaLife.h (Unreal): os numeros vem de data/rules.json (iguais para todos) e data/motion/<id>.json
// (tempo do golpe, por onde ele passa, combos, armas desta pessoa). Nada aqui desenha: em node, sem tela, a luta e a mesma.
// Espaco dos dados: metros, frente +Z, esquerda +X. Frente do corpo no jogo: -Z.
import { add, angle, axisX, axisZ, clamp, cross, dist, dot, flat, len, lerp, mad, mul, norm, segments, spin, sub, UP, yawOf } from "./math.js";
import { Shot, lob } from "./shot.js";

export function sample(a, x) {      // valor no ponto x (0 a 1) de uma lista de amostras
	const f = clamp(x, 0, 1) * (a.length - 1), i = Math.min(Math.floor(f), a.length - 2), t = f - i;
	return Array.isArray(a[i]) ? a[i].map((v, k) => lerp(v, a[i + 1][k], t)) : lerp(a[i], a[i + 1], t);
}

export class Life {
	constructor(body, arena, data) {
		this.body = body; this.arena = arena; this.R = arena.rules;
		this.clips = data.motion; this.facts = data.life; this.style = data.life.style;
		this.arms = {}; this.order = [];
		for (const w of this.facts.weapons) { this.arms[w.name] = w; if ((this.facts.own || []).includes(w.name) && !this.isPartner(w.name)) this.order.push(w.name); }
		this.held = null;          // a arma na mao; null = maos livres
		this.state = "free"; this.act = ""; this.t = 0; this.span = 1; this.gone = [0, 0, 0];
		this.already = []; this.queued = ""; this.stamina = this.R.stamina.full; this.rest = 0; this.slow = 0; this.crouched = false;
		this.scale = 1;            // o dano desta pessoa: 1 = o que esta nos dados
		this.side = "";            // quem e do mesmo lado nao se acerta
		this.foe = null; this.goal = null; this.loaded = false; this.then = ""; this.air = 0; this.clock = 0; this.brain = 0; this.plan = ""; this.lastHit = 0; this.firm = 0; this.struck = -9;
		this.spent = []; this.strength = {}; this.shownAmmo = false; this.said = what => { if (this.arena.heard) this.arena.heard(this, what); };
		this.serial = 0;           // muda a cada movimento novo: a animacao recomeca
		arena.people.push(this);
	}
	leave() { const i = this.arena.people.indexOf(this); if (i >= 0) this.arena.people.splice(i, 1); }
	isPartner(n) { return this.facts.weapons.some(w => w.with === n); }      // a espada que so acompanha o escudo
	can(what) { return this.R.states[this.state].accepts.includes(what); }
	get heldName() { return this.held ? this.held.name : ""; }

	// ---- medidas ----
	world(p, k = 0) { const b = this.body, x = axisX(b.yaw), z = axisZ(b.yaw); return [b.pos[0] - x[0] * p[k] - z[0] * p[k + 2], b.pos[1] + p[k + 1], b.pos[2] - x[2] * p[k] - z[2] * p[k + 2]]; }
	local(d) { const x = axisX(this.body.yaw), z = axisZ(this.body.yaw); return [dot(d, x), d[1], dot(d, z)]; }
	get ahead() { return mul(axisZ(this.body.yaw), -1); }
	shape() {      // pes, quadril e cabeca agora: e isto que um golpe acerta
		if (this.mounted) return this.mounted.shape();
		const tall = this.facts.who.tall, c = this.clips[this.act];
		let at = [0, tall * 0.53, 0, 0, tall * 0.92, 0.02];
		if (this.state !== "free" && c && c.body) at = sample(c.body, this.t / this.span);
		else if (this.crouched) at = this.clips.crouch && this.clips.crouch.body ? this.clips.crouch.body[0] : [0, tall * 0.33, -0.05, 0, tall * 0.66, 0.2];
		return [mad(this.body.pos, UP, Math.min(0.15, at[1])), this.world(at, 0), this.world(at, 3)];
	}
	reach() {      // ate onde o proximo golpe chega, do centro do corpo
		const list = this.held && this.held.attacks.length ? this.held.attacks : this.style.light;
		let far = 9;
		for (const n of list) if (this.clips[n] && this.clips[n].hit) far = Math.min(far, this.clips[n].hit.reach);
		return far < 9 ? far : 0.8;
	}
	get ranged() { return !!this.held && ["bow", "crossbow", "gun"].includes(this.held.kind); }
	get busy() { return this.R.states[this.state].busy; }
	get alive() { return this.state !== "dead"; }
	against(o) { return this.side !== "" && o.side !== "" && this.side !== o.side; }      // so quem luta, e nunca os do mesmo lado
	label(language) { const n = this.held ? language === "pt" ? this.held.pt || this.held.name : this.held.name : "-"; return n[0].toUpperCase() + n.slice(1); }
	drawn() {      // quanto a corda esta puxada
		const c = this.clips[this.act];
		if ((this.state === "act" || this.state === "aim") && c && c.draw) return sample(c.draw, this.t / this.span);
		return this.held && this.held.kind === "crossbow" && this.loaded ? 1 : 0;
	}
	reaching() { return this.held && this.state === "act" && this.act === this.held.draw && this.t < (this.clips[this.act].event || 0); }      // a mao ainda nao chegou na arma

	carried(items, about) {      // a arma que ele pegou no jogo entra na mao; a que ele nao tem mais, sai
		const carry = this.facts.carry || {};
		for (const i in carry) {
			const w = carry[i], has = (items[i] || 0) > 0, k = this.order.indexOf(w);
			if (has && k < 0 && !this.spent.includes(w)) { this.order.push(w); this.strength[w] = (about[i] && about[i].damage || 25) / 25; if (this.state === "free") this.equip(w); }
			else if (!has && k >= 0 && !(this.facts.own || []).includes(w)) { this.order.splice(k, 1); if (this.heldName === w) this.held = null; }
		}
	}
	stand() { this.state = "free"; this.then = ""; this.stamina = this.R.stamina.full; this.crouched = false; }

	// ---- pedidos ----
	start(clip, what, after = "") {
		if (!this.clips[clip]) return false;
		this.state = what; this.act = clip; this.t = 0; this.span = Math.max(this.clips[clip].time, 0.05); this.gone = [0, 0, 0]; this.then = after; this.already = []; this.queued = ""; this.serial++;
		return true;
	}
	attack(heavy = false, at = null) {
		if (at) this.foe = at;
		const c = this.clips[this.act];
		if (this.can("combo") && c && c.hit) { if (this.t > c.hit.at[0] * this.R.hit.combo) this.queued = heavy ? "heavy" : "light"; return false; }      // combo: guarda o pedido ate o golpe poder virar o proximo
		if (!this.can("attack") || this.ranged) return false;
		return this.swing(!this.body.onFloor && this.air > 0.05 && !this.held && this.clips[this.style.air] ? this.style.air : this.choice(heavy, ""));
	}
	choice(heavy, from) {
		const d = this.arena.dice, a = this.held ? this.held.attacks : [];
		const list = !a.length ? heavy ? this.style.heavy : this.style.light : heavy || a.length < 2 ? a.slice(-1) : a.slice(0, -1);
		if (from === "") return heavy || d.next() < 0.7 ? list[0] : d.pick(list);
		const next = (this.clips[from].hit.next || []).filter(n => this.clips[n]), both = next.filter(n => list.includes(n));
		if (both.length) return d.pick(both);
		return !heavy && next.length ? d.pick(next) : heavy ? list[0] : "";
	}
	swing(clip) {
		const c = this.clips[clip], S = this.R.stamina;
		if (!c || !c.hit || this.stamina < c.hit.cost * S.attack_least) return false;
		this.stamina = Math.max(0, this.stamina - c.hit.cost); this.rest = S.attack_rest; this.crouched = false; this.said("attack");
		return this.start(clip, "act");
	}
	block(on) {
		if (on && this.can("block") && !this.ranged) { if (this.start(this.held && this.held.block || this.style.block, "block")) this.said("block"); }
		else if (!on && this.state === "block") this.state = "free";
	}
	dodge(dir, side = 0) {      // dir no mundo; parado, esquiva para tras. Correndo, rola. side: rola de lado, -1 esquerda, 1 direita, sem deixar de olhar para a frente
		const S = this.R.stamina, b = this.body, moving = len(dir) > 0.1, l = this.local(dir), capoeira = !this.held && this.style.name === "capoeira";
		if (!this.can("dodge") || this.stamina < S.dodge_least || !b.onFloor) return false;
		let clip = "dodge_back";
		if (side && moving && this.clips.roll_left) { b.yaw = yawOf(cross(UP, mul(dir, side))); clip = side < 0 ? "roll_left" : "roll_right"; }
		else if (moving && (Math.hypot(b.vel[0], b.vel[2]) > this.R.dodge.roll_speed || l[2] < -0.6 || this.held && l[2] < 0)) { b.yaw = yawOf(dir); clip = "roll"; }
		else if (moving && Math.abs(l[0]) > 0.5) clip = capoeira ? this.arena.dice.pick(this.style.dodge) : l[0] < 0 ? "dodge_left" : "dodge_right";
		else if (capoeira) clip = this.arena.dice.pick(this.style.dodge);
		if (!this.clips[clip]) return false;
		this.stamina -= clip.startsWith("roll") ? S.roll : S.dodge; this.rest = S.dodge_rest; this.crouched = false; this.said("dodge");
		return this.start(clip, "act");
	}
	crouch(on) { this.crouched = on && !!this.clips.crouch && this.can("crouch"); }
	equip(what) {      // "" = guardar
		if (!this.can("equip") || what === this.heldName || what !== "" && !this.arms[what]) return false;
		this.said("equip");
		if (this.held) {
			if (this.start(this.held.sheathe || "", "act", "equip:" + what)) return true;
			this.held = null;
			return what !== "" ? this.equip(what) : true;
		}
		this.held = this.arms[what]; this.loaded = this.held.kind === "crossbow";
		this.start(this.held.draw || "", "act");
		return true;
	}
	nextWeapon() { if (this.order.length) { const i = this.order.indexOf(this.heldName) + 1; this.equip(i < this.order.length ? this.order[i] : ""); } }
	aim(on, at) {      // segurar para mirar; a corda ou o virote vem antes, se faltar
		this.goal = at;
		if (!this.ranged) return;
		const h = this.held;
		if (on && this.can("aim")) { if (h.kind === "crossbow") this.start(this.loaded ? h.aim : h.nock, "aim"); else if (!this.start(h.nock, "aim")) this.start(h.aim, "aim"); }
		else if (!on && this.state === "aim" && this.act !== h.nock) this.start(h.cancel || "", "act");
		else if (!on && this.state === "aim" && h.kind === "bow") this.state = "free";
	}
	get ready() { return this.state === "aim" && !!this.held && this.act === this.held.hold; }
	shoot() { if (!this.ready) return false; this.said("shoot"); this.loaded = false; return this.start(this.held.shoot, "act"); }
	throw() { if (!this.can("throw") || !this.held || !this.held.throw) return false; this.said("shoot"); return this.start(this.held.throw, "act"); }      // arremessa a faca ou a lanca que esta na mao

	// ---- apanhar: devolve o dano que passou. from: direcao do golpe, no mundo ----
	take(amount, from, hit, who) {
		const c = this.clips[this.act], B = this.R.block, D = this.R.dodge;
		if (this.state === "dead" || this.state === "down") return 0;
		if (this.state === "act" && (c.group === "dodge" || c.group === "floor") && this.t > D.from && this.t < this.span * D.to) return 0;      // no meio da esquiva
		this.lastHit = this.clock;
		const facing = -dot(this.ahead, from) > this.R.hit.front, effect = this.mounted ? "" : hit.effect || "", push = hit.push === undefined ? 1 : hit.push;
		if (this.state === "block" && facing) {
			const keep = (this.held && this.held.guard !== undefined ? this.held.guard : B.guard) * (hit.level === "low" ? B.low : 1);
			if (this.t < B.parry && who && who.parried) { this.said("guard"); who.parried(); return 0; }      // aparou na hora certa
			this.said("guard"); this.stamina -= amount * this.R.stamina.block; this.rest = this.R.stamina.block_rest; this.body.pushed = mad(this.body.pushed, from, push * B.push);
			if (effect === "break" || this.stamina <= 0) { this.stamina = Math.max(this.stamina, 0); this.stun("guard_break", B.broken); }
			return amount * (1 - keep);
		}
		this.body.pushed = mad(this.body.pushed, from, push);
		if ((effect === "knockdown" || effect === "trip") && this.clips.knockdown) { this.said("down"); if (facing) this.body.yaw = Math.atan2(from[0], from[2]); this.topple(from, facing, effect); return amount; }
		if (effect === "slow") this.slow = this.R.slow.time;
		if (effect === "launch") this.body.vel[1] = this.R.launch;
		if (!(this.state === "act" && c.hit && amount < this.R.hit.light && this.t < c.hit.at[0])) this.stun({ low: "hit_leg", mid: "hit_body" }[hit.level] || "hit_head", hit.stun === undefined ? 0.3 : hit.stun);      // golpe leve nao corta um golpe que ja vem
		return amount;
	}
	parried() { this.stun("guard_break", this.R.block.parried); }
	stun(clip, time) {      // quem joga, logo depois de um tranco, sente o golpe mas nao para: dois inimigos nao o prendem
		if (this.side === "player" && this.state !== "block" && this.clock < this.firm) return;
		this.said("stunned"); if (this.start(this.clips[clip] ? clip : "hit_head", "stun")) { this.span = Math.max(this.span, time); this.firm = this.clock + this.span + this.R.hit.firm; }
	}
	die() { if (this.state === "dead") return; if (this.state === "down") this.state = "dead"; else this.start("die", "dead"); }

	// de que jeito cai: de costas se o golpe veio de frente, de cara se veio de tras, de lado se veio de lado ou levou os pes
	topple(from, facing, effect) {
		const l = this.local(from);
		let clip = "knockdown";
		if (facing && effect === "trip" || !facing && Math.abs(l[0]) > Math.abs(l[2])) clip = (Math.abs(l[0]) > 0.1 ? l[0] < 0 : this.arena.dice.pick([true, false])) ? "fall_left" : "fall_right";
		else if (!facing) clip = "fall_front";
		this.drop(this.clips[clip] ? clip : "knockdown");
	}
	drop(clip) { this.start(clip, "down", { fall_front: "get_up_front", fall_left: "get_up_left", fall_right: "get_up_right" }[clip] || "get_up"); }      // vai ao chao e depois levanta do jeito que caiu
	landed(fell) {      // chegou ao chao depois de cair: tropeca, rola para gastar a queda, ou cai de cara
		const F = this.R.fall, b = this.body, going = Math.hypot(b.vel[0], b.vel[2]) > 1;
		if (this.state !== "free" || fell < F.stumble || !this.clips.fall_roll) return;
		this.crouched = false;
		if (fell >= F.hard || fell >= F.roll && !going) { this.said("down"); this.drop("fall_front"); }
		else if (fell >= F.roll) this.start("fall_roll", "act");
		else if (going) this.start("stumble", "act");
	}

	// ---- cada passo da fisica ---- dir, speed: o que quem manda pediu. Devolve [dir, speed, giro livre] que o corpo deve fazer
	tick(dir, speed, dt) {
		const b = this.body;
		this.clock += dt; this.rest -= dt; this.slow -= dt;
		if (this.rest <= 0) this.stamina = Math.min(this.R.stamina.full, this.stamina + this.R.stamina.back * dt);
		if (b.onFloor) { if (this.air > 0.3) this.landed(Math.min(this.top - b.pos[1], 0.5 * this.R.move.gravity * this.air * this.air + 1.1)); this.air = 0; this.top = b.pos[1]; }
		else { this.air += dt; this.top = Math.max(this.top === undefined ? b.pos[1] : this.top, b.pos[1]); }
		if (this.state !== "free") {
			let before = this.t;
			const c = this.clips[this.act];
			this.t += dt;
			if (c.loop && this.t >= this.span) { this.t %= this.span; before = Math.min(before, this.t); }
			if (c.hit && this.state === "act") {
				this.blade(before, Math.min(this.t, this.span), c.hit);
				if (this.queued !== "" && this.t >= c.hit.cancel) { const next = this.choice(this.queued === "heavy", this.act); this.queued = ""; if (next !== "" && this.swing(next)) before = 0; }
			}
			if (c.event !== undefined && this.act && this.clips[this.act] === c && before < c.event && this.t >= c.event) this.event(c);
			if (this.state === "act" && this.foe && c.hit && this.t < c.hit.at[0]) b.face(add(b.pos, spin(sub(this.foe.pos, b.pos), -this.slant(c.hit))), dt * 2.5);      // vira para quem vai acertar
			if (this.t >= this.span && !this.clips[this.act].loop) this.done();
		}
		this.shownAmmo = this.ammo();
		const S = this.R.states[this.state];
		let out = dir, v = speed;
		if (S.travels) { out = this.root(dt); v = 1; }
		else if (S.speed !== undefined) v = Math.min(speed, S.speed);
		if (this.state === "aim" && this.goal) b.face(this.goal, dt * 3);
		if (this.crouched && this.state === "free") v = Math.min(v, this.clips.crouch_walk ? this.clips.crouch_walk.speed : this.R.move.crouch);
		if (this.slow > 0 && this.state === "free") v *= this.R.slow.speed;
		return [out, v, S.turns];
	}
	slant(hit) {      // um corte passa de lado: para onde ele alcanca mais longe e que tem de apontar para o alvo
		let far = hit.b[0];
		for (const p of hit.b) if (p[2] > far[2]) far = p;
		return clamp(Math.atan2(far[0], far[2]), -0.45, 0.45);
	}
	root(dt) {      // o deslocamento do proprio movimento, e um passo a mais para alcancar o alvo
		const c = this.clips[this.act];
		let v = [0, 0, 0];
		if (c.travel) { const p = sample(c.travel, this.t / this.span), to = [-p[0], 0, -p[1]]; v = mul(spin(sub(to, this.gone), this.body.yaw), 1 / Math.max(dt, 0.001)); this.gone = to; }
		if (c.hit && this.state === "act" && this.t < c.hit.at[1] && this.foe) {
			const d = sub(this.foe.pos, this.body.pos); d[1] = 0;
			let ends = 0;
			if (c.travel) { const e = sample(c.travel, c.hit.at[1] / this.span); ends = Math.hypot(e[0], e[1]) - len(this.gone); }
			const gap = len(d) - c.hit.reach * 0.85 - ends;
			if (gap > 0 && gap < 1) v = mad(v, norm(d), Math.min(gap / Math.max(c.hit.at[1] - this.t, 0.05), this.R.hit.lunge));
		}
		return v;
	}
	done() {
		const after = this.then, h = this.held;
		this.then = "";
		if (this.state === "dead") { this.t = this.span; return; }
		if (this.state === "aim") {
			if (this.act === h.nock && h.kind === "bow") this.start(h.aim, "aim");
			else if (this.act === h.nock) { this.loaded = true; this.start(h.aim, "aim"); }
			else if (this.act === h.aim) this.start(h.hold, "aim");
			return;
		}
		if (after.startsWith("get_up")) { if (this.start(after, "act")) this.said("up"); else this.state = "free"; return; }
		this.state = "free";
		if (after.startsWith("equip:")) { this.held = null; if (after !== "equip:") this.equip(after.slice(6)); }
	}
	event(c) {
		if (c.group === "shoot" || c.group === "throw") this.fire(c.group === "throw");
		else if (c.group === "reload") this.loaded = true;
	}
	put() { const c = this.clips[this.act]; return this.state === "act" && this.then.startsWith("equip:") && c && c.group === "equip" && this.t >= (c.event || 0); }      // a arma ja voltou para o corpo
	ammo() {
		const h = this.held, c = this.clips[this.act];
		if (!h || !h.ammo) return false;
		if (h.kind === "crossbow") return this.loaded && !(this.state === "aim" && this.act === h.nock && this.t < (c.event || 0));
		return (this.state === "act" || this.state === "aim") && !!c && !!c.ammo && this.t >= c.ammo[0] && this.t <= c.ammo[1];
	}

	// ---- golpes: o caminho da mao, do pe ou da lamina entre dois passos ----
	blade(t0, t1, hit) {
		const a = Math.max(t0, hit.at[0]), b = Math.min(t1, hit.at[1]), wide = hit.at[1] - hit.at[0], H = this.R.hit;
		if (b <= a) return;
		for (let i = 0; i < 4; i++) {
			const x = (lerp(a, b, i / 3) - hit.at[0]) / wide, p = this.world(sample(hit.a, x)), q = this.world(sample(hit.b, x));
			for (const o of [...this.arena.people]) {
				if (o === this || this.already.includes(o) || !o.alive || !this.against(o) || dist(o.body.pos, this.body.pos) > H.far) continue;
				const s = o.shape();
				let d = Infinity;
				for (let k = 0; k < 2; k++) { const [m, n] = segments(p, q, s[k], s[k + 1]); d = Math.min(d, dist(m, n) + (k === 1 && dist(n, s[2]) < H.head_near ? H.head_thin : 0)); }      // a cabeca e mais fina que o tronco
				if (d < H.body + H.edge) {
					this.already.push(o);
					const way = sub(o.body.pos, this.body.pos); way[1] = 0;
					this.hurt(o, hit.damage * this.scale * this.facts.who.power * (hit.part === "weapon" && this.held ? this.held.damage * (this.strength[this.held.name] || 1) : 1), norm(way), hit);
				}
			}
		}
	}
	hurt(o, power, way, hit) { const passed = o.take(power, way, hit, this); if (passed > 0) { this.arena.struck(this, o, passed); o.body.wound(passed); } }

	// ---- flecha, virote, faca e lanca ----
	muzzle() { if (this.mounted) return add(this.body.pos, spin([-0.2, this.mounted.saddle + 0.62, -0.45], this.body.yaw)); return add(this.body.pos, spin([-0.05, this.facts.who.tall * (this.ranged ? 0.86 : 0.95), -0.45], this.body.yaw)); }
	fire(thrown) {
		const h = this.held;
		if (!h || !h.shot) return;
		const from = this.muzzle();
		if (this.foe && !this.goal) this.goal = mad(this.foe.pos, UP, 1.1);
		const to = this.goal || mad(from, this.ahead, 20);
		this.arena.shots.push(new Shot(this, h.shot, this.scale * (this.strength[h.name] || 1), from, lob(from, to, h.shot.speed, h.shot.gravity), thrown ? h.name : h.ammo));
		if (thrown) { this.spent.push(h.name); delete this.arms[h.name]; this.order = this.order.filter(n => n !== h.name); this.held = null; }      // a arma foi embora
	}

	// ---- que animacao mostrar: {clip, speed, lower (passo das pernas), at (instante; null = corre sozinha)} ----
	pose() {
		if (this.R.states[this.state].busy) return { clip: this.act, at: this.t, speed: 1, lower: "", serial: this.serial };
		const b = this.body, v = Math.hypot(b.vel[0], b.vel[2]), l = this.local([b.vel[0], 0, b.vel[2]]), C = this.clips, h = this.held;
		if (this.state === "block" || this.state === "aim") return { clip: this.act, at: Math.min(this.t, this.span), speed: 1, serial: this.serial, lower: v < 0.25 ? "" : Math.abs(l[2]) > Math.abs(l[0]) ? l[2] < 0 ? "walk" : "walk_back" : l[0] < 0 ? "walk_left" : "walk_right" };
		const war = this.fighting();
		let want;
		if (this.air > 0.22 && C.fall) want = b.vel[1] < 1.5 ? "fall" : "jump";
		else if (this.crouched) want = v < 0.2 ? "crouch" : "crouch_walk";
		else if (v < 0.2) want = h ? h.ready : war ? this.style.stance : "idle";
		else if (v < 2.6) want = war && l[2] > 0.3 ? "walk_back" : war && Math.abs(l[0]) > Math.abs(l[2]) * 1.4 ? l[0] < 0 ? "walk_left" : "walk_right" : h ? h.walk || "walk" : war && C.guard_walk && v < 1.6 ? "guard_walk" : "walk";
		else want = v > 4.6 && C.sprint ? "sprint" : "run";
		if (!C[want]) want = "idle";
		return { clip: want, at: null, speed: C[want] && C[want].speed ? clamp(v / C[want].speed, 0.5, 1.7) : 1, lower: "", serial: 0 };      // o passo acompanha o chao: o pe nao patina
	}
	fighting() { return this.lastHit > 0 && this.clock - this.lastHit < 5 || !!this.foe && dist(this.foe.pos, this.body.pos) < 5; }

	// ---- o inimigo que luta sozinho ---- devolve [direcao, velocidade]: chega na distancia da arma, cerca, bate em combo, defende o que ve vindo, recua sem folego e atira de longe
	fight(who, gap, speed, dt, along) {
		const d = this.arena.dice, b = this.body, o = who.life, to = sub(who.pos, b.pos), still = [[0, 0, 0], 0];
		this.foe = who; this.brain -= dt; to[1] = 0;
		const ahead = norm(to);
		if (this.state === "block" && this.brain <= 0) this.block(false);
		if (this.state !== "free" && this.state !== "aim") return still;
		if (!this.held && this.order.length && gap < 25) { this.equip(this.order[0]); return still; }
		if (this.ranged) return this.snipe(who, gap, speed, along, ahead);
		const far = Math.max(this.reach() * 0.8 + 0.12, 0.7);      // dois corpos encostados ficam a 0,56: menos que isto nunca chega
		if (this.held && this.held.throw && this.held.shot && gap > 4 && gap < 11 && this.brain <= 0) { this.brain = 2.5; if (d.next() < 0.25) { this.goal = mad(who.pos, UP, 1.1); this.throw(); return still; } }
		if (gap > far + 1.6) return [along, speed];
		b.face(who.pos, dt * 1.6);
		const c = o && o.clips[o.act];
		if (o && o.state === "act" && c.hit && o.t < c.hit.at[0] && this.plan !== o.act) {      // ve o golpe vindo, uma vez por golpe
			this.plan = o.act;
			const r = d.next(), x = axisX(b.yaw);
			if (r < 0.3) { this.brain = 0.55; this.block(true); return still; }
			if (r < 0.45 && this.dodge(d.pick([x, mul(x, -1), axisZ(b.yaw)]))) return still;
		} else if (o && o.state !== "act") this.plan = "";
		if (this.stamina < 25) return [mul(ahead, -1), 1.2];
		if (gap > far) return [ahead, Math.min(speed, 1.9)];
		if (this.brain <= 0 && this.crowd()) this.brain = 0.3;      // um de cada vez: os outros cercam
		if (this.brain <= 0) { this.brain = d.range(0.7, 1.5); if (this.attack(d.next() < 0.25, who)) { this.struck = this.clock; if (d.next() < 0.55) this.again(); } return still; }
		return [mul(cross(ahead, UP), Math.floor(this.clock * 0.4) % 2 === 0 ? 1 : -1), 0.8];
	}
	crowd() { return this.arena.people.some(n => n !== this && n.side === this.side && (n.state === "act" && n.clips[n.act].hit || n.clock - n.struck < this.R.hit.apart)); }
	again() { const c = this.clips[this.act]; if (this.state === "act" && c.hit) this.arena.after(c.hit.at[0] * 0.7, () => { if (this.state === "act") this.attack(false); }); }      // o inimigo tambem emenda
	snipe(who, gap, speed, along, ahead) {
		const at = mad(who.pos, UP, 1.05), d = this.arena.dice;
		if (gap > 26 || this.arena.ray(this.muzzle(), at)) { this.aim(false, at); return [along, speed]; }
		this.goal = mad(at, [who.vel[0], 0, who.vel[2]], gap / Math.max(this.held.shot.speed, 1) * 0.7);
		if (gap < 3 && this.state === "free") return [mul(ahead, -1), speed * 0.7];
		this.aim(true, this.goal);
		if (this.ready && this.brain <= 0 && this.t > 0.35) { this.goal = add(this.goal, [d.range(-1, 1) * gap * 0.022, d.range(-0.4, 0.5) * gap * 0.022, d.range(-1, 1) * gap * 0.022]); this.shoot(); this.brain = d.range(0.8, 1.8); }
		return [[0, 0, 0], 0];
	}
}
